"""Check LAN state transitions with disposable files and mocked network commands."""

import ipaddress
import os
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import Mock, patch


NETWORK = runpy.run_path(str(Path(__file__).resolve().parents[1] / "scripts/network.py"))
STATE = NETWORK["lease_update"].__globals__


class NetworkTest(unittest.TestCase):
    def test_ethernet_and_wifi_leases_are_independent(self):
        lease = NETWORK["lease_update"]
        command = Mock(return_value=0)
        with tempfile.TemporaryDirectory() as work, patch.dict(STATE, {"STATE": Path(work), "ip": command}):
            with patch.dict(os.environ, {"interface": "eth0", "ip": "192.0.2.10",
                                         "subnet": "255.255.255.0", "router": "192.0.2.1"}, clear=True):
                self.assertEqual(lease("bound"), 0)
                self.assertEqual(lease("renew"), 0)
            with patch.dict(os.environ, {"interface": "wlan0", "ip": "192.0.2.20",
                                         "subnet": "255.255.255.0"}, clear=True):
                self.assertEqual(lease("bound"), 0)
            with patch.dict(os.environ, {"interface": "eth0"}, clear=True):
                self.assertEqual(lease("deconfig"), 0)
            self.assertFalse((Path(work) / "lease-eth0").exists())
            self.assertEqual((Path(work) / "lease-wlan0").read_text(), "192.0.2.20/24")
            self.assertEqual(command.call_count, 5)
            self.assertFalse(any("route" in entry.args for entry in command.call_args_list))

    def test_wifi_settings_remain_available_after_disable(self):
        save = Mock()
        internal = Mock()
        internal.is_file.return_value = True
        with patch.dict(STATE, {"save_profile": save, "load_profile": lambda: NETWORK["OFF"].copy(),
                               "INTERNAL": internal}):
            controller = NETWORK["Network"]()
            with patch.object(controller, "stop_wifi"):
                self.assertTrue(controller.command(b"C\x07Exampletest-passphrase"))
                self.assertTrue(controller.command(b"D"))
                self.assertFalse(controller.profile["enabled"])
                self.assertEqual(controller.profile["ssid"], "Example")
                self.assertTrue(controller.command(b"E"))
                self.assertTrue(controller.profile["enabled"])
                self.assertFalse(controller.command(b"C\x07Examplebad"))
                self.assertEqual(save.call_count, 3)

    def test_supplicant_configuration_encodes_user_values(self):
        config = NETWORK["supplicant_config"]({"ssid": "Name #1", "password": 'sample"\\pass'})
        self.assertIn("ssid=4e616d65202331\n", config)
        self.assertIn("key_mgmt=WPA-PSK SAE", config)
        self.assertIn(r"\x22\x5c", config)
        self.assertNotIn('sample"\\pass', config)

    def test_samba_binds_both_local_addresses(self):
        process = Mock()
        process.poll.return_value = None
        spawn = Mock(return_value=process)
        with tempfile.TemporaryDirectory() as work, patch.dict(STATE, {"STATE": Path(work)}), \
                patch.object(STATE["subprocess"], "Popen", spawn):
            controller = NETWORK["Network"]()
            controller.sharing = True
            addresses = [ipaddress.IPv4Interface("192.0.2.10/24"), ipaddress.IPv4Interface("192.0.2.20/24")]
            controller.update_sharing(addresses, "")
            expected = "interfaces = 127.0.0.1 192.0.2.10/24 192.0.2.20/24\n"
            self.assertEqual((Path(work) / "interface.conf").read_text(), expected)
            controller.update_sharing(addresses[::-1], "")
            self.assertEqual(spawn.call_count, 1)
            controller.sharing = False
            controller.update_sharing(addresses, "")
            process.terminate.assert_called_once()


if __name__ == "__main__":
    unittest.main()
