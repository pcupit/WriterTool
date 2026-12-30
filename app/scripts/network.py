"""Manage explicit local file sharing and the appliance's LAN connections."""

import hashlib
import ipaddress
import json
import os
from pathlib import Path
import pwd
import re
import signal
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import time

STATE = Path("/run/writeros-network")
DATA = Path("/data")
PROFILE = DATA / ".writeros-wifi.json"
PASSWORD_FILE = Path("/run/writeros-auth/smbpasswd")
INTERNAL = Path("/run/writeros-internal-writable")
NAME = re.compile(r"[a-zA-Z0-9][a-zA-Z0-9_.-]{0,14}")
OFF = {"enabled": False, "ssid": "", "password": ""}


def publish(name, text):
    path = STATE / name
    try:
        if path.read_text() == text:
            return
    except FileNotFoundError:
        pass
    pending = path.with_name(path.name + ".next")
    pending.write_text(text)
    pending.replace(path)


def ip(*args):
    return subprocess.run(["ip", *args], stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL, check=False).returncode


def terminate(process, session=False):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(4)
    except subprocess.TimeoutExpired:
        if session:
            os.killpg(process.pid, signal.SIGKILL)
        else:
            process.kill()
        process.wait()


def lease_update(event):
    """Apply only the given interface's IPv4 lease and its directly connected subnet."""
    interface = os.environ.get("interface", "")
    if not NAME.fullmatch(interface):
        return 1
    name = f"lease-{interface}"
    path = STATE / name
    if event == "deconfig":
        path.unlink(missing_ok=True)
        return ip("-4", "addr", "flush", "dev", interface, "scope", "global")
    if event not in {"bound", "renew"}:
        return 0
    try:
        address = ipaddress.IPv4Interface(f"{os.environ['ip']}/{os.environ['subnet']}")
    except (KeyError, ValueError):
        return 1
    if address.ip.is_loopback or address.ip.is_multicast or address.ip.is_unspecified:
        return 1
    if path.exists() and path.read_text() == str(address):
        return 0
    if ip("-4", "addr", "flush", "dev", interface, "scope", "global") != 0:
        return 1
    if ip("addr", "add", str(address), "dev", interface) != 0:
        return 1
    publish(name, str(address))
    return 0


def valid_profile(ssid, password):
    return (1 <= len(ssid.encode("utf-8")) <= 32 and ssid.isprintable()
            and 8 <= len(password) <= 63 and password.isascii() and password.isprintable())


def load_profile():
    try:
        descriptor = os.open(PROFILE, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    except OSError:
        return OFF.copy()
    with os.fdopen(descriptor, "rb") as file:
        info = os.fstat(file.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077 or info.st_size > 1024:
            return OFF.copy()
        try:
            profile = json.load(file)
            if type(profile["enabled"]) is bool and valid_profile(profile["ssid"], profile["password"]):
                return profile
        except (ValueError, KeyError, TypeError, AttributeError):
            pass
    return OFF.copy()


def save_profile(profile):
    with tempfile.NamedTemporaryFile(dir=DATA, prefix=".wifi-", delete=False) as file:
        try:
            file.write(json.dumps(profile).encode("utf-8"))
            file.flush()
            os.fsync(file.fileno())
            os.replace(file.name, PROFILE)
            directory = os.open(DATA, os.O_DIRECTORY | os.O_CLOEXEC)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
        finally:
            Path(file.name).unlink(missing_ok=True)


def supplicant_config(profile):
    ssid = profile["ssid"].encode("utf-8")
    password = profile["password"].encode("ascii")
    psk = hashlib.pbkdf2_hmac("sha1", password, ssid, 4096, 32).hex()
    # Hostap's P-string syntax decodes these bytes without treating quotes as syntax.
    sae = "".join(f"\\x{byte:02x}" for byte in password)
    return (f"ctrl_interface={STATE / 'wpa'}\n"
            "network={\n"
            f"    ssid={ssid.hex()}\n"
            "    proto=RSN\n    key_mgmt=WPA-PSK SAE\n    ieee80211w=1\n"
            f"    psk={psk}\n"
            f'    sae_password=P"{sae}"\n'
            "}\n")


def network_devices():
    wired, wifi = [], []
    for device in sorted(Path("/sys/class/net").iterdir()):
        try:
            if not NAME.fullmatch(device.name) or not (device / "device").exists():
                continue
            if (device / "type").read_text().strip() != "1":
                continue
            wireless = (device / "phy80211").exists() or (device / "wireless").exists()
            (wifi if wireless else wired).append(device)
        except FileNotFoundError:
            continue
    return wired, wifi


def prepare_shares():
    account = pwd.getpwnam("writeros")
    folders = [DATA / name for name in ("Books", "exports", "Incoming")]
    created = subprocess.run(["/bin/mkdir", "-m", "700", "-p", "--", *folders],
                             user=account.pw_uid, group=account.pw_gid, extra_groups=[],
                             capture_output=True, check=False)
    if created.returncode != 0:
        raise ValueError("WriterOS could not create its shared folders.")
    for folder in folders:
        entry = folder.lstat()
        if not stat.S_ISDIR(entry.st_mode) or entry.st_uid != account.pw_uid:
            raise ValueError(f"The {folder.name} folder is unavailable.")


class Link:
    def __init__(self, device):
        self.device = device
        self.name = device.name
        self.lease = STATE / f"lease-{self.name}"
        self.dhcp = None
        self.up = False
        self.carrier = False

    def update(self):
        if not self.up:
            self.up = ip("link", "set", self.name, "up") == 0
        try:
            self.carrier = self.up and (self.device / "carrier").read_text().strip() == "1"
        except OSError:
            self.carrier = False
        if not self.carrier:
            self.stop_dhcp()
            return None
        if self.dhcp is None or self.dhcp.poll() is not None:
            self.stop_dhcp()
            self.dhcp = subprocess.Popen(["/bin/busybox", "udhcpc", "-f", "-R", "-t", "4", "-T", "3",
                                          "-i", self.name, "-s", "/usr/libexec/writeros-dhcp"])
        try:
            return ipaddress.IPv4Interface(self.lease.read_text())
        except (OSError, ValueError):
            return None

    def stop_dhcp(self):
        if self.dhcp is not None:
            terminate(self.dhcp)
            self.dhcp = None
            self.lease.unlink(missing_ok=True)
            ip("-4", "addr", "flush", "dev", self.name, "scope", "global")

    def close(self):
        self.stop_dhcp()
        if self.up:
            ip("link", "set", self.name, "down")


class Network:
    def __init__(self):
        self.profile = load_profile()
        self.internal = INTERNAL.is_file()
        self.wired = {}
        self.wifi = None
        self.supplicant = None
        self.next_wifi_start = 0
        self.smb = None
        self.shared = ()
        self.sharing = False
        self.share_error = ""
        self.running = True

    def stop(self, _signal=None, _frame=None):
        self.running = False

    def stop_wifi(self):
        if self.wifi is not None:
            self.wifi.stop_dhcp()
        terminate(self.supplicant)
        self.supplicant = None
        if self.wifi is not None:
            self.wifi.close()
            self.wifi = None
        (STATE / "supplicant.conf").unlink(missing_ok=True)

    def wifi_status(self, devices):
        if not self.profile["enabled"]:
            return None, "Wi-Fi is off."
        if not devices:
            self.stop_wifi()
            return None, "No Wi-Fi adapter available."
        if self.wifi is not None and self.wifi.device not in devices:
            self.stop_wifi()
        if self.supplicant is not None and self.supplicant.poll() is not None:
            self.stop_wifi()
        if self.wifi is None:
            if time.monotonic() < self.next_wifi_start:
                return None, "Retrying the Wi-Fi connection..."
            self.next_wifi_start = time.monotonic() + 8
            subprocess.run(["rfkill", "unblock", "wifi"], capture_output=True, check=False)
            self.wifi = Link(devices[0])
            config = STATE / "supplicant.conf"
            descriptor = os.open(config, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
            with os.fdopen(descriptor, "w") as file:
                file.write(supplicant_config(self.profile))
            self.supplicant = subprocess.Popen(["wpa_supplicant", "-D", "nl80211",
                                                "-i", self.wifi.name, "-c", str(config), "-q"])
        address = self.wifi.update()
        if address is not None:
            return address, f"Connected at {address.ip}"
        if self.wifi.carrier:
            return None, "Joined Wi-Fi. Waiting for an IPv4 address from your router..."
        return None, "Connecting to Wi-Fi. Check the network name and password if this continues."

    def update_sharing(self, addresses, message):
        configured = tuple(sorted(set(addresses), key=str)) if self.sharing else ()
        if configured != self.shared:
            terminate(self.smb, session=True)
            self.smb = None
            self.shared = configured
            if configured:
                publish("interface.conf", "interfaces = 127.0.0.1 " + " ".join(map(str, configured)) + "\n")
                self.smb = subprocess.Popen(["smbd", "--foreground", "--no-process-group",
                                             "--log-basename=/run/writeros-network",
                                             "--configfile=/etc/writeros-smb.conf"], start_new_session=True)
        if self.smb is not None and self.smb.poll() is not None:
            self.smb = None
            self.sharing = False
            self.shared = ()
            self.share_error = "The file server could not start."
        if self.smb is not None:
            lines = "\n".join(f"\\\\{item.ip}\\Books" for item in self.shared)
            publish("status", f"1\nWindows Explorer\n{lines}\nUse the same address for Exports and Incoming.")
        elif self.sharing:
            publish("status", f"2\n{message}")
        else:
            publish("status", f"0\n{self.share_error or message}")

    def update(self):
        wired, wifi = network_devices()
        for device in list(self.wired):
            if device not in wired:
                self.wired.pop(device).close()
        if self.internal:
            for device in wired:
                if device not in self.wired:
                    self.wired[device] = Link(device)
        wired_ips = [address for link in self.wired.values() if (address := link.update()) is not None]
        wifi_ip, wifi_message = self.wifi_status(wifi)
        publish("links", f"{int(bool(wired_ips))}{int(wifi_ip is not None)}\n")
        publish("wifi", f"{int(self.profile['enabled'])}\n{self.profile['ssid']}\n{wifi_message}")
        addresses = wired_ips + ([wifi_ip] if wifi_ip is not None else [])
        if addresses:
            message = "LAN connected. Start sharing to open Books, Exports and Incoming."
        elif any(link.carrier for link in self.wired.values()):
            message = "Ethernet cable connected. Waiting for an IPv4 address from your router."
        elif self.wired:
            message = "Ethernet adapter found. Connect a cable or enable Wi-Fi from Tools."
        else:
            message = "Connect a supported Ethernet adapter or enable Wi-Fi from Tools."
        self.update_sharing(addresses, message)

    def command(self, request):
        if request == b"H":
            if not self.internal or not PASSWORD_FILE.is_file():
                return False
            prepare_shares()
            self.sharing = True
            self.share_error = ""
        elif request == b"T":
            self.sharing = False
            self.share_error = ""
        elif request == b"D":
            if self.profile["ssid"]:
                updated = {**self.profile, "enabled": False}
                save_profile(updated)
                self.profile = updated
            self.stop_wifi()
        elif request == b"E" or request[:1] == b"C":
            if request == b"E":
                ssid, password = self.profile["ssid"], self.profile["password"]
            else:
                if len(request) < 3 or not 1 <= request[1] <= min(32, len(request) - 2):
                    return False
                ssid = request[2:2 + request[1]].decode("utf-8")
                password = request[2 + request[1]:].decode("ascii")
            if not valid_profile(ssid, password):
                return False
            updated = {"enabled": True, "ssid": ssid, "password": password}
            save_profile(updated)
            self.profile = updated
            self.stop_wifi()
            self.next_wifi_start = 0
        else:
            return False
        return True

    def close(self):
        terminate(self.smb, session=True)
        self.stop_wifi()
        for link in self.wired.values():
            link.close()
        for name in ("control", "interface.conf", "links", "status", "wifi"):
            (STATE / name).unlink(missing_ok=True)


def run_network():
    STATE.mkdir(mode=0o755, exist_ok=True)
    account = pwd.getpwnam("writeros")
    controller = Network()
    signal.signal(signal.SIGTERM, controller.stop)
    signal.signal(signal.SIGINT, controller.stop)
    control = STATE / "control"
    control.unlink(missing_ok=True)
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as server:
        server.bind(str(control))
        os.chmod(control, 0o600)
        os.chown(control, account.pw_uid, account.pw_gid)
        server.listen(4)
        server.settimeout(0.5)
        try:
            while controller.running:
                controller.update()
                try:
                    client, _ = server.accept()
                except TimeoutError:
                    continue
                with client:
                    client.settimeout(0.25)
                    _, uid, _ = struct.unpack("3i", client.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
                    if uid == account.pw_uid:
                        try:
                            request = client.recv(128)
                            client.sendall(b"K" if controller.command(request) else b"E")
                        except (OSError, ValueError):
                            try:
                                client.sendall(b"E")
                            except OSError:
                                pass
        finally:
            controller.close()
    return 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--lease":
        raise SystemExit(lease_update(sys.argv[2]))
    raise SystemExit(run_network())
