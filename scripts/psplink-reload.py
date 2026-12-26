"""Rebuild and restart PSPlayer through a running PSPLink session."""

import fcntl
import math
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import time


def send(pipe, command):
    """Write one short command atomically. Never retry an uncertain launch."""
    data = (command + "\n").encode()
    if os.write(pipe, data) != len(data):
        raise RuntimeError("Incomplete PSPLink command")


def exchange(pipe, log, command, deadline):
    """Wait for the next host prompt, ignoring replies from earlier launches."""
    if time.monotonic() >= deadline:
        raise TimeoutError(f"Reload deadline expired before {command!r}")
    log.seek(0, os.SEEK_END)
    send(pipe, command)
    reply = b""
    while time.monotonic() < deadline:
        reply += log.read(4096)
        if b"host0:/>" in reply:
            return reply.decode(errors="replace")
        time.sleep(0.05)
    raise TimeoutError(f"No fresh PSPLink prompt after {command!r}")


def restart(pipe, log, app, timeout):
    """Reset only a running player, then require a fresh load confirmation."""
    deadline = time.monotonic() + timeout
    status = exchange(pipe, log, "modinfo @psplayer", deadline)
    if re.search(r"UID: 0x[0-9A-Fa-f]+ Attr: \w+ - Name: psplayer\s", status):
        print("Restarting the PSPLink session on the PSP...", flush=True)
        reply = exchange(pipe, log, "reset", deadline)
        if "Resetting psplink" not in reply:
            raise RuntimeError("PSPLink reset was not confirmed")
    elif "ERROR: Invalid module @psplayer" not in status:
        raise RuntimeError("Could not determine whether PSPlayer is running")

    reply = exchange(pipe, log, f"./{app}.prx", deadline)
    if not re.search(rf"Load/Start host0:/{re.escape(app)}\.prx UID: 0x[0-9A-Fa-f]+\b", reply):
        raise RuntimeError(f"Launch unconfirmed for {app}.prx. Check {log.name}")
    print(f"PSPLink confirmed launch of {app}.prx.")


def reload_player(app):
    """Check the connection before building and serialize competing reloads."""
    fifo = Path(os.environ.get("PSPLINK_FIFO", ".psplink/pspsh.in"))
    # A caller supplying only a custom pipe owns the shell and its lifecycle.
    log_path = os.environ.get("PSPLINK_LOG")
    if "PSPLINK_FIFO" not in os.environ:
        log_path = log_path or ".psplink/pspsh.log"
    timeout = float(os.environ.get("PSPLINK_RELOAD_TIMEOUT", "12"))
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("PSPLINK_RELOAD_TIMEOUT must be a positive number of seconds")
    if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}", app):
        raise ValueError("Invalid PSP_APP_NAME")

    # O_NONBLOCK covers both open (no reader) and write (full pipe).
    pipe = os.open(fifo, os.O_WRONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    try:
        if not stat.S_ISFIFO(os.fstat(pipe).st_mode):
            raise RuntimeError(f"Expected a command pipe at {fifo}")
        try:
            fcntl.flock(pipe, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            sys.exit("A reload is already in progress. Wait for it to finish.")

        if log_path and not Path(log_path).is_file():
            raise RuntimeError(f"Missing PSPLink session log {log_path}")

        if os.environ.get("PSPLINK_SKIP_BUILD") != "1":
            target = "usb-input" if app == "psplayer-usb" else "all"
            subprocess.run(["./pspdev.sh", "make", target], check=True)

        if log_path:
            if not Path(f"tmp/{app}.prx").is_file():
                sys.exit(f"Missing tmp/{app}.prx. Build it before restarting the player.")
            with open(log_path, "rb") as log:
                restart(pipe, log, app, timeout)
        else:
            send(pipe, f"./{app}.prx")
            print("Launch sent to custom pipe. Device response unverified.")
    finally:
        os.close(pipe)


if __name__ == "__main__":
    app = os.environ.get("PSP_APP_NAME", "psplayer")
    try:
        reload_player(app)
    except subprocess.CalledProcessError as error:
        sys.exit(f"Build failed ({error.returncode}). No reload commands sent.")
    except (OSError, ValueError, RuntimeError) as error:
        action = "Run with USB input" if app == "psplayer-usb" else "Run psplayer"
        sys.exit(f"PSPLink reload failed. {error}\nCheck USB and restart 'PSPLink: {action}' in VS Code.")
