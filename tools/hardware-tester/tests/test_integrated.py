import threading
import unittest
from integrated import DIRECT_FIRMWARE, exchange, identify


class IdentifyTests(unittest.TestCase):
    def test_reads_known_direct_releases(self):
        for version in DIRECT_FIRMWARE:
            self.assertEqual(identify('hardware-uid: aabbccddeeff\nfirmware: '+version+'\n'),
                             ('aabbccddeeff', version))

    def test_rejects_pre_direct_and_qc_images(self):
        for version in ('0.1.0-pilot.12', 'qc-sensors-0.1.0'):
            with self.assertRaises(ValueError):
                identify('hardware-uid: aabbccddeeff\nfirmware: '+version+'\n')

    def test_transport_will_not_send_unsupported_commands(self):
        with self.assertRaisesRegex(ValueError, 'Unsupported'):
            exchange(object(), 'settime 1', threading.Event())

    def test_pilot15_status_waits_for_completion_marker(self):
        class Port:
            def reset_input_buffer(self): pass
            def write(self, request): return len(request)
            def read_until(self, *_a, **_k): return next(self.chunks)
        p = Port()
        p.chunks = iter((b'firmware: 0.1.0-pilot.15\n',
                         b'hardware-uid: 005533117799\n',
                         b'bioems> ', b'\n', b'BIOEMS_STATUS_END\n'))
        self.assertIn('BIOEMS_STATUS_END', exchange(p, 'status', threading.Event()))
