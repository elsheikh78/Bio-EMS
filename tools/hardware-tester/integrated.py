"""Read-only acquisition through operational Main USB console; no platform required."""
import json
import re
import time

PROTOCOL = 'bioems-main-scan/1'
DIRECT_PROTOCOL = 'bioems-direct-scan/1'
DIRECT_FIRMWARE = ('0.1.0-pilot.13', '0.1.0-pilot.14')
SCAN_PREFIX = {'simscan': 'BIOEMS_SIM_SCAN:', 'directscan': 'BIOEMS_DIRECT_SCAN:'}


class MainFramingError(ValueError):
    """Missing or malformed console reply; physical serial write errors are separate."""


def exchange(port, command, stop, timeout=12, clock=time.monotonic):
    # Only these read-only commands are permitted in this transport.
    if command not in ('status', 'simscan', 'directscan'):
        raise ValueError('Unsupported integrated test command')
    port.reset_input_buffer()
    request = (command + '\n').encode('ascii')
    written = port.write(request)
    if written is not None and written != len(request):
        raise OSError('Short UART write for Main ' + command)
    deadline = clock() + timeout
    lines = []
    total = 0
    pending = bytearray()
    while not stop.is_set() and clock() < deadline:
        raw = port.read_until(b'\n', size=4097)
        if not raw:
            continue
        total += len(raw)
        pending.extend(raw)
        if len(pending) > 4096 or total > 32768:
            raise MainFramingError('Main output exceeded capture limit')
        text = re.sub(r'\x1b\[[0-9;]*[A-Za-z]', '', pending.decode('utf-8', errors='replace'))
        # pyserial can return partial lines on timeout. Keep the partial read and
        # require a real newline before accepting a scan; a console prompt after
        # status is normally not newline-terminated.
        if command == 'status':
            status = ''.join(lines) + text
            version = re.search(r'^\s*firmware:\s*(\S+)\s*$', status, re.M)
            have_uid = re.search(r'^\s*hardware-uid:\s*[0-9a-fA-F]{12,64}\s*$', status, re.M)
            if version and have_uid:
                if text in ('BIOEMS_STATUS_END\n', 'BIOEMS_STATUS_END\r\n'):
                    return status
                if version[1] != '0.1.0-pilot.14' and re.match(r'^bioems> ', text):
                    return status
        if not raw.endswith(b'\n'):
            continue
        pending.clear()
        lines.append(text)
        if command in SCAN_PREFIX and SCAN_PREFIX[command] in text:
            return text.split(SCAN_PREFIX[command], 1)[1].strip()
    if command in SCAN_PREFIX and SCAN_PREFIX[command].encode() in pending:
        raise MainFramingError('Truncated SIM scan' if command == 'simscan' else 'Truncated direct scan')
    raise MainFramingError('Main ' + command + ' timed out or stopped')


def identify(text):
    def field(name):
        found = re.search(r'^\s*' + name + r':\s*(\S+)\s*$', text, re.M)
        if not found:
            raise ValueError('Missing Main ' + name + '; install operational firmware')
        return found.group(1)
    uid, firmware = field('hardware-uid'), field('firmware')
    if not re.fullmatch(r'[0-9a-fA-F]{12,64}', uid):
        raise ValueError('Invalid Main hardware UID')
    if firmware not in ('0.1.0-pilot.7','0.1.0-pilot.8','0.1.0-pilot.10','0.1.0-pilot.11','0.1.0-pilot.12') + DIRECT_FIRMWARE:
        raise ValueError('Main firmware is not in the validated operational compatibility set')
    return uid, firmware


def read_main_identity(port, stop, on_retry=None):
    """Allow a command interrupted by ESP boot to be reissued once."""
    try:
        return identify(exchange(port, 'status', stop, timeout=8))
    except MainFramingError as exc:
        if stop.is_set():
            raise
        if on_retry:
            on_retry(str(exc))
    return identify(exchange(port, 'status', stop))


def frame(raw, uid, firmware, address, seq, elapsed_ms):
    """Keep raw scan as evidence. No invented sensor ROM or Nano hardware UID."""
    data = json.loads(raw)
    if not isinstance(data, dict) or data.get('hardwareUid') != uid:
        raise ValueError('Main identity changed')
    modules = data.get('modules')
    if not isinstance(modules, list) or len(modules) != 4:
        raise ValueError('Incomplete SIM scan')
    by_address = {}
    for module in modules:
        a = module.get('address')
        if type(a) is not int or a not in range(1, 5) or a in by_address or type(module.get('responding')) is not bool:
            raise ValueError('Invalid/duplicate module address or response flag')
        by_address[a] = module
    module = by_address[address]
    channels = []
    if module['responding']:
        inputs = module.get('inputs')
        if not isinstance(inputs, list) or len(inputs) != 4:
            raise ValueError('Expected four SIM inputs')
        seen = set()
        for item in inputs:
            ch = item.get('input')
            status = item.get('status')
            if type(ch) is not int or ch not in range(1, 5) or ch in seen or type(status) is not int or status not in range(4):
                raise ValueError('Invalid/duplicate input or sensor status')
            if item.get('channel') != (address - 1) * 4 + ch:
                raise ValueError('SIM channel mapping mismatch')
            seen.add(ch)
            channels.append(dict(channel=ch, status=('ok', 'missing', 'crc', 'invalid')[status],
                                 temperature_c=item.get('value'), sim_address=address,
                                 system_channel=item['channel']))
    else:
        channels = [dict(channel=ch, status='missing', sim_address=address,
                         system_channel=(address-1)*4+ch) for ch in range(1, 5)]
    return dict(protocol=PROTOCOL, board='main-rs485', uid=uid, firmware=firmware,
                seq=seq, uptime_ms=elapsed_ms, sim_address=address,
                module_responding=module['responding'], channels=channels,
                sequence_source='host scan counter; not device uptime', raw_scan=data)


class DirectScan:
    """Track direct-bus probe identity for one USB evidence run."""

    def __init__(self, count):
        if type(count) is not int or not 1 <= count <= 16:
            raise ValueError('Unsupported direct test population')
        self.count = count
        self.slots = None
        self.configured = None

    def frame(self, raw, uid, firmware, seq, elapsed_ms):
        data = json.loads(raw)
        if isinstance(data, dict) and isinstance(data.get('error'), str) and data['error']:
            raise ValueError('Main Direct-16: ' + data['error'][:160])
        if (not isinstance(data, dict) or data.get('hardwareUid') != uid
                or data.get('acquisition') != 'direct-ds18b20'):
            raise ValueError('Main identity or Direct-16 scan profile mismatch')
        if data.get('truncated') is not False:
            raise ValueError('Direct probe inventory was truncated')
        probes = data.get('probes')
        if not isinstance(probes, list) or len(probes) > 16:
            raise ValueError('Invalid direct probe inventory')
        by_rom, declared = {}, {}
        for probe in probes:
            if not isinstance(probe, dict):
                raise ValueError('Invalid direct probe record')
            bus, rom, state = (probe.get(k) for k in ('sensorBus', 'sensorRom', 'status'))
            if (type(bus) is not int or not 1 <= bus <= 8 or not isinstance(rom, str)
                    or not re.fullmatch(r'28[0-9A-F]{14}', rom)
                    or rom in by_rom or type(state) is not int or state not in range(4)):
                raise ValueError('Invalid or duplicate Direct-16 probe identity/status')
            by_rom[rom] = probe
            if 'channel' in probe:
                channel = probe['channel']
                if type(channel) is not int or not 1 <= channel <= 16 or channel in declared:
                    raise ValueError('Invalid or duplicate configured Direct-16 channel')
                declared[channel] = (bus, rom)
        configured = bool(declared)
        if self.slots is None:
            if configured:
                if len(declared) != self.count:
                    raise ValueError('Configured channels do not match the selected Direct-16 test population')
                slots = declared
            else:
                if len(by_rom) != self.count:
                    raise ValueError(f'Found {len(by_rom)} of {self.count} Direct-16 probes; check wiring or scope')
                slots = dict(enumerate(sorted((p['sensorBus'], rom) for rom, p in by_rom.items()), 1))
            self.slots, self.configured = slots, configured
        elif configured != self.configured or (configured and declared != self.slots):
            raise ValueError('Direct-16 mapping changed; start a separate run')
        if not configured and set(by_rom) - {rom for _, rom in self.slots.values()}:
            raise ValueError('Probe inventory changed; start a separate run')
        channels = []
        for slot, (source_channel, (bus, rom)) in enumerate(sorted(self.slots.items()), 1):
            probe = by_rom.get(rom)
            if probe and probe['sensorBus'] != bus:
                raise ValueError('Probe moved to a different bus; start a separate run')
            status = ('ok', 'missing', 'crc', 'invalid')[probe['status']] if probe else 'missing'
            item = dict(channel=slot, sensor_bus=bus, rom=rom, status=status,
                        temperature_c=probe.get('value') if probe and status == 'ok' else None)
            if configured:
                item['system_channel'] = source_channel
            channels.append(item)
        return dict(protocol=DIRECT_PROTOCOL, board='main-direct', uid=uid, firmware=firmware,
                    seq=seq, uptime_ms=elapsed_ms, channels=channels, raw_scan=data,
                    sequence_source='host scan counter; not device uptime',
                    channel_source='configured' if configured else 'bench-only stable bus and ROM order')
