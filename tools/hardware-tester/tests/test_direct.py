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


class DirectRecoveryTest(unittest.TestCase):
    def test_pilot14_status_waits_for_solicited_end_not_boot_prompt(self):
        from integrated import identify

        class Port:
            def __init__(self):
                self.reads = iter([
                    b'  firmware: 0.1.0-pilot.14\r\n',
                    b'  hardware-uid: 3030F95BF948\r\n',
                    b'bioems> ',
                    b'\r\n',
                    b'  firmware: 0.1.0-pilot.14\r\n',
                    b'  hardware-uid: 3030F95BF948\r\n',
                    b'BIOEMS_STA',
                    b'TUS_END\r\n',
                ])

            def reset_input_buffer(self):
                pass

            def write(self, value):
                return len(value)

            def read_until(self, *_args, **_kwargs):
                return next(self.reads)

        reply = exchange(Port(), 'status', threading.Event())
        self.assertIn('BIOEMS_STATUS_END', reply)
        self.assertEqual(identify(reply), (UID, '0.1.0-pilot.14'))

    def test_serial_write_failure_is_not_retried_as_bad_frame(self):
        from unittest.mock import patch
        from integrated import read_main_identity

        with patch('integrated.exchange', side_effect=OSError('serial write failed')) as send:
            with self.assertRaisesRegex(OSError, 'serial write failed'):
                read_main_identity(object(), threading.Event())
            self.assertEqual(send.call_count, 1)

    def test_startup_timeout_retries_status_once(self):
        from unittest.mock import Mock, patch
        from integrated import MainFramingError, read_main_identity

        on_retry = Mock()
        response = f'firmware: 0.1.0-pilot.14\nhardware-uid: {UID}\nBIOEMS_STATUS_END\n'
        with patch('integrated.exchange', side_effect=[MainFramingError('startup'), response]) as send:
            self.assertEqual(read_main_identity(object(), threading.Event(), on_retry), (UID, '0.1.0-pilot.14'))
        self.assertEqual([call.args[1] for call in send.call_args_list], ['status', 'status'])
        on_retry.assert_called_once_with('startup')

    def test_worker_logs_corrupt_frame_then_accepts_only_verified_samples(self):
        from queue import Queue
        from unittest.mock import Mock, patch
        from app import App

        obj = Mock(messages=Queue())
        cfg = {'profile': 'Main Direct / 1 DS18B20', 'sim_address': 1}
        stop = Mock()
        stop.wait.side_effect = [False, False, True]
        stop.is_set.return_value = False
        with patch('integrated.read_main_identity', return_value=(UID, '0.1.0-pilot.14')), \
                patch('integrated.exchange', side_effect=['{"probes": [', scan([probe(1)])]) as send:
            App.integrated_worker(obj, stop, cfg, object(), 'test')
        self.assertEqual(send.call_count, 2)
        _, kind, fault = obj.messages.get_nowait()
        self.assertEqual(kind, 'fault')
        self.assertIn('reply rejected', fault)
        _, kind, accepted = obj.messages.get_nowait()
        self.assertEqual(kind, 'line')
        accepted = json.loads(accepted)
        self.assertEqual(accepted['seq'], 1)
        self.assertEqual(accepted['channels'][0]['rom'], probe(1)['sensorRom'])
        self.assertTrue(obj.messages.empty())
