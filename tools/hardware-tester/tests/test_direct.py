import json
import threading
import unittest

from core import parse_frame
from integrated import DirectScan, exchange

UID = '3030F95BF948'
FW = '0.1.0-pilot.13'


def probe(n, *, bus=None, mapped=False):
    data = dict(sensorBus=bus or (n - 1) % 8 + 1, sensorRom=f'28{n:014X}',
                status=0, value=21.5)
    if mapped:
        data['channel'] = n
    return data


def scan(probes, **updates):
    return json.dumps(dict(hardwareUid=UID, acquisition='direct-ds18b20',
                           truncated=False, probes=probes) | updates)


class DirectTest(unittest.TestCase):
    def test_sixteen_configured_channels(self):
        scanner = DirectScan(16)
        raw = scan([probe(n, mapped=True) for n in range(16, 0, -1)])
        actual = scanner.frame(raw, UID, FW, 1, 1000)
        parsed = parse_frame(json.dumps(actual), 'main-direct')
        self.assertEqual([x['channel'] for x in parsed['channels']], list(range(1, 17)))
        self.assertEqual(parsed['channels'][15]['rom'], probe(16)['sensorRom'])
        self.assertEqual(parsed['channel_source'], 'configured')

    def test_missing_probe_does_not_move_another_slot(self):
        scanner = DirectScan(2)
        scanner.frame(scan([probe(2), probe(1)]), UID, FW, 1, 1000)
        actual = scanner.frame(scan([probe(2)]), UID, FW, 2, 2000)
        self.assertEqual(actual['channels'][0]['status'], 'missing')
        self.assertIsNone(actual['channels'][0]['temperature_c'])
        self.assertEqual(actual['channels'][1]['rom'], probe(2)['sensorRom'])

    def test_rejects_wrong_population_duplicate_and_truncation(self):
        for raw in [scan([probe(1)]), scan([probe(1), probe(1)]),
                    scan([probe(1), probe(2)], truncated=True),
                    scan([probe(1), probe(2)], hardwareUid='another')]:
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                DirectScan(2).frame(raw, UID, FW, 1, 1000)

    def test_rejects_replacements_and_detects_changed_binding(self):
        scanner = DirectScan(2)
        scanner.frame(scan([probe(1), probe(2)]), UID, FW, 1, 1000)
        with self.assertRaisesRegex(ValueError, 'Probe inventory changed'):
            scanner.frame(scan([probe(1), probe(3)]), UID, FW, 2, 2000)
        with self.assertRaisesRegex(ValueError, 'mapping changed'):
            scanner.frame(scan([probe(1, mapped=True), probe(2, mapped=True)]), UID, FW, 2, 2000)

    def test_read_only_direct_exchange(self):
        class Port:
            def reset_input_buffer(self):
                pass

            def write(self, value):
                self.written = value

            def read_until(self, *_args, **_kwargs):
                return b'BIOEMS_DIRECT_SCAN: {}\n'

        port = Port()
        self.assertEqual(exchange(port, 'directscan', threading.Event()), '{}')
        self.assertEqual(port.written, b'directscan\n')
        with self.assertRaisesRegex(ValueError, 'Unsupported'):
            exchange(port, 'gsmtest', threading.Event())

    def test_partial_serial_reads_are_assembled_to_a_complete_line(self):
        class Port:
            reads = iter([b'BIOEMS_DIR', b'ECT_SCAN: {"hardware', b'Uid":"123"}\n'])

            def reset_input_buffer(self):
                pass

            def write(self, _value):
                pass

            def read_until(self, *_args, **_kwargs):
                return next(self.reads)

        self.assertEqual(exchange(Port(), 'directscan', threading.Event()), '{"hardwareUid":"123"}')

    def test_sparse_configured_channels_preserve_system_identity(self):
        scanner = DirectScan(3)
        actual = scanner.frame(scan([probe(16, mapped=True), probe(1, mapped=True),
                                     probe(10, mapped=True)]), UID, FW, 1, 1000)
        self.assertEqual([row['channel'] for row in actual['channels']], [1, 2, 3])
        self.assertEqual([row['system_channel'] for row in actual['channels']], [1, 10, 16])

    def test_direct_error_is_explicit(self):
        with self.assertRaisesRegex(ValueError, 'Use unbound bench'):
            DirectScan(1).frame('{"error":"Use unbound bench"}', UID, FW, 1, 1000)
