"""Linux process ownership for the PSPLink and PPSSPP launchers."""

from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import re
import secrets
import signal
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


@contextmanager
def locked(directory):
    """Serialize changes to one checkout's launcher state."""
    directory.mkdir(exist_ok=True)
    with (directory / "session.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield


class Process:
    """A tool and its children, identified by launch, checkout and Linux session."""

    # Keep the ownership record and log under this checkout's state directory.
    def __init__(self, directory, name):
        self.name = name
        self.record = directory / (name + ".owner")
        self.log = directory / (name + ".log")

    def identity(self):
        """Old numeric PID files alone cannot establish ownership."""
        try:
            data = self.record.read_bytes()
        except FileNotFoundError:
            return None
        match = re.fullmatch(rb"([1-9][0-9]{0,9}) ([a-f0-9]{32})\n", data)
        if match and 1 < int(match[1]) < 2**31:
            return int(match[1]), match[2].decode()
        return None

    # Bind the launch token to both the checkout path and the tool name.
    def marker(self, token):
        return f"{ROOT}:{self.name}:{token}"

    def start(self, args, *, cwd=ROOT, stdin=subprocess.DEVNULL, **env):
        """Start a new session with a unique marker inherited by its children."""
        token = secrets.token_hex(16)
        with self.log.open("wb") as log:
            child = subprocess.Popen(
                args, cwd=cwd, stdin=stdin, stdout=log, stderr=subprocess.STDOUT,
                start_new_session=True,
                env={**os.environ, **env, "PSPLAYER_LAUNCH": self.marker(token)},
            )
        try:
            self.record.with_suffix(".pid").write_text(f"{child.pid}\n")
            temporary = self.record.with_suffix(".tmp")
            temporary.write_text(f"{child.pid} {token}\n")
            temporary.replace(self.record)
        except OSError:
            child.kill()
            child.wait()
            raise
        print(f"Started {self.name} (PID {child.pid}). Log in {self.log}", flush=True)
        return child

    def matches(self, pid, identity):
        """Check session membership before reading the launch marker."""
        sid, token = identity
        try:
            if os.getsid(pid) != sid:
                return False
            fields = Path(f"/proc/{pid}/environ").read_bytes().split(b"\0")
            return os.fsencode("PSPLAYER_LAUNCH=" + self.marker(token)) in fields
        except (FileNotFoundError, ProcessLookupError, PermissionError):
            return False

    # Accept a live session leader only when it still carries the saved launch marker.
    def running(self):
        identity = self.identity()
        return bool(identity and self.matches(identity[0], identity))

    def members(self, identity):
        """Include surviving children even if the session leader exited."""
        return [int(p.name) for p in Path("/proc").iterdir()
                if p.name.isdecimal() and self.matches(int(p.name), identity)]

    def stop(self):
        """Pin each candidate with a pidfd and recheck it before signaling."""
        identity = self.identity()
        if identity:
            for sig in (signal.SIGTERM, signal.SIGKILL):
                for pid in self.members(identity):
                    try:
                        fd = os.pidfd_open(pid)
                        try:
                            if self.matches(pid, identity):
                                signal.pidfd_send_signal(fd, sig)
                        finally:
                            os.close(fd)
                    except ProcessLookupError:
                        continue
                deadline = time.monotonic() + 2
                while self.members(identity) and time.monotonic() < deadline:
                    time.sleep(0.05)
                if not self.members(identity):
                    break
            else:
                raise RuntimeError(f"Could not stop {self.name}. Keeping its ownership record.")
        for suffix in (".owner", ".pid", ".pgid"):
            self.record.with_suffix(suffix).unlink(missing_ok=True)
