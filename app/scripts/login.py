"""Authenticate the local WriterOS user on the appliance virtual terminal."""

import hashlib
import hmac
import os
from contextlib import contextmanager
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import termios
import time

AUTH = Path("/data/.writeros-login")
RUNTIME = Path("/run/writeros-auth")
NETWORK = Path("/run/writeros-network")
MIN_PASSWORD = 12


def password_digest(password, salt):
    return hashlib.scrypt(password.encode("ascii"), salt=salt, n=32768, r=8, p=1, maxmem=64 * 1024 * 1024)


def load_account():
    try:
        descriptor = os.open(AUTH, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    except FileNotFoundError:
        return None
    with os.fdopen(descriptor, "rb") as account:
        status = os.fstat(account.fileno())
        if not stat.S_ISREG(status.st_mode) or status.st_size != 80:
            raise ValueError("The local account file is invalid.")
        record = account.read(81)
    if len(record) != 80:
        raise ValueError("The local account file is invalid.")
    return record[:16], record[16:]


def save_account(password):
    salt = os.urandom(16)
    record = salt + password_digest(password, salt)
    with tempfile.NamedTemporaryFile(dir=AUTH.parent, prefix=".login-", delete=False) as account:
        try:
            os.fchmod(account.fileno(), 0o600)
            account.write(record)
            account.flush()
            os.fsync(account.fileno())
            os.replace(account.name, AUTH)
            descriptor = os.open(AUTH.parent, os.O_DIRECTORY | os.O_CLOEXEC)
            try:
                os.fsync(descriptor)
            finally:
                os.close(descriptor)
        finally:
            Path(account.name).unlink(missing_ok=True)


@contextmanager
def hidden_input(terminal):
    # The broker owns VT1. Read only from its already opened terminal descriptor.
    attributes = termios.tcgetattr(terminal)
    no_echo = attributes[:]
    no_echo[3] &= ~termios.ECHO
    termios.tcsetattr(terminal, termios.TCSAFLUSH, no_echo)
    try:
        yield
    finally:
        termios.tcsetattr(terminal, termios.TCSADRAIN, attributes)


def read_password(prompt, terminal):
    print(prompt, end="", flush=True)
    line = terminal.readline(4096)
    print(flush=True)
    if not line:
        raise EOFError()
    return line.removesuffix("\n")


def password_input(prompt, terminal):
    with hidden_input(terminal):
        return read_password(prompt, terminal)


def setup_dialog(terminal, message):
    """Draw on the sign-in VT so password setup works before the GUI starts."""
    try:
        columns, rows = os.get_terminal_size(terminal.fileno())
    except OSError:
        columns, rows = 0, 0
    content = (
        "Set up your WriterOS password",
        "",
        "WriterOS saves this password for future sign-ins.",
        "Use it with the writeros account for network file",
        "sharing when sharing is enabled.",
        "",
        f"Use {MIN_PASSWORD} to 64 printable ASCII characters, then press Enter.",
        "Your typing is hidden.",
        "",
        "New password:      ____________________________",
        "Confirm password:  ____________________________",
        "",
        message,
    )
    width = 64
    if columns < width or rows < len(content) + 2:
        print("\033[2J\033[H" + "\n".join(content[:8]), flush=True)
        if message:
            print(message, flush=True)
        return "New password: ", "Confirm password: "

    top = (rows - len(content) - 2) // 2 + 1
    left = (columns - width) // 2 + 1
    print("\033[0m\033[2J", end="")
    for index, text in enumerate(("", *content, "")):
        colour = "\033[1;97;42m" if index == 1 else "\033[30;47m"
        print(f"\033[{top + index};{left}H{colour}   {text:<{width - 6}}   \033[0m", end="")
    print(end="", flush=True)
    return (f"\033[{top + 10};{left + 22}H", f"\033[{top + 11};{left + 22}H")


def create_password(terminal):
    message = ""
    with hidden_input(terminal):
        while True:
            new_prompt, confirm_prompt = setup_dialog(terminal, message)
            password = read_password(new_prompt, terminal)
            if not (MIN_PASSWORD <= len(password) <= 64 and password.isascii() and password.isprintable()):
                message = "Use 12 to 64 printable ASCII characters."
                continue
            if read_password(confirm_prompt, terminal) == password:
                save_account(password)
                return password
            message = "The passwords did not match. Try again."


def authenticate(terminal):
    account = load_account()
    if account is None:
        if not os.access(AUTH.parent, os.W_OK):
            raise ValueError("Start normally once to create a password for this disk.")
        return create_password(terminal)
    salt, digest = account
    while True:
        password = password_input("Password for writeros: ", terminal)
        if (MIN_PASSWORD <= len(password) <= 64 and password.isascii() and password.isprintable()
                and hmac.compare_digest(password_digest(password, salt), digest)):
            return password
        print("Incorrect password.", flush=True)
        time.sleep(2)


def main():
    print("\033cWriterOS sign-in\n", flush=True)
    try:
        password = authenticate(sys.stdin)
    except (ValueError, OSError, EOFError) as error:
        print(error or "Sign-in ended.", flush=True)
        time.sleep(4)
        return 1
    if Path("/run/writeros-internal-writable").is_file():
        RUNTIME.mkdir(mode=0o700, exist_ok=True)
        NETWORK.mkdir(mode=0o755, exist_ok=True)
        arguments = ["smbpasswd", "-c", "/etc/writeros-smb.conf", "-s", "-a", "writeros"]
        result = subprocess.run(arguments, input=(password + "\n" + password + "\n").encode("ascii"),
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        if result.returncode != 0:
            print("Wired sharing could not initialise. You can still use WriterOS locally.", flush=True)
            time.sleep(4)
    print("\033[2J\033[H", end="", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
