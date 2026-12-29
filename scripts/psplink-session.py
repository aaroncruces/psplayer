"""Manage one USB bridge and an optional interactive PSP shell in this checkout."""

import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import time

from session_process import ROOT, Process, locked

STATE = ROOT / ".psplink"
BUILD = ROOT / "tmp"
FIFO = STATE / "pspsh.in"
DEBUG_OWNER = STATE / "debug.owner"
HOST = Process(STATE, "usbhostfs_pc")
SHELL = Process(STATE, "pspsh")
STOP = False


# Let startup waits and the session loop observe termination before releasing the
# bridge.
def request_stop(signum, frame):
    global STOP
    STOP = True


def clean():
    """Called under the state lock. A legacy PID never authorizes a signal."""
    SHELL.stop()
    HOST.stop()
    for name in ("entr.pid", "pspsh_fifo_keeper.pid", DEBUG_OWNER.name):
        (STATE / name).unlink(missing_ok=True)
    if FIFO.is_fifo():
        FIFO.unlink()


def start_host():
    """Do not adopt another project's USB bridge or connect to its shell."""
    BUILD.mkdir(exist_ok=True)
    port = int(os.getenv("PSPLINK_SHELL_PORT", "10000"))
    if not 1 <= port <= 65528:
        raise ValueError("PSPLINK_SHELL_PORT must allow eight consecutive TCP ports.")
    for number in range(port, port + 8):
        with socket.socket() as probe:
            probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                probe.bind(("127.0.0.1", number))
            except OSError as error:
                raise RuntimeError(f"PSPLink port {number} unavailable. Check other sessions.") from error
    args = ["usbhostfs_pc"]
    if port != 10000:
        args.extend(["-b", str(port)])
    return HOST.start(args, cwd=BUILD)


def wait_for(tool, child, text, seconds):
    """Wait for readiness without losing a stop request during startup."""
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline and not STOP and child.poll() is None:
        output = tool.log.read_text(errors="replace")
        if re.search(r"Failed at claiming USB interface|Permission denied|Failed to Load/Start|"
                     r"Error invalid file|bind: Address already in use", output):
            break
        if text in output and tool.running():
            return
        time.sleep(0.1)
    raise RuntimeError(f"Missing {text!r}. Check {tool.log}")


def start_shell():
    """The shell itself holds both ends of stdin. No keeper or tee is needed."""
    os.mkfifo(FIFO, 0o600)
    args = ["stdbuf", "-o0", "-e0", "pspsh"] if shutil.which("stdbuf") else ["pspsh"]
    if "PSPLINK_SHELL_PORT" in os.environ:
        args.extend(["-p", os.environ["PSPLINK_SHELL_PORT"]])
    with FIFO.open("r+b", buffering=0) as stream:
        return SHELL.start(args, cwd=BUILD, stdin=stream)


def launch(owner, shell):
    """Start the requested module and mirror shell output in the terminal.

    The volume build can also play WMA on firmware 6.61. Ask PSPLink for
    that version before loading its own ASF reader and our temporary helper.
    Only selecting a WMA song loads the decoder itself. Older builds without
    these files keep the normal volume-reader startup path.
    """
    timeout = float(os.getenv("PSPLINK_PSPSH_TIMEOUT", "10"))
    wait_for(SHELL, shell, "host0:/>", timeout)
    app = os.getenv("PSP_APP_NAME", "psplayer")
    if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9_.-]{0,99}", app):
        raise ValueError("Invalid PSP_APP_NAME")
    # Check both user imports before starting either kernel service.
    # Diagnostics without the listening player need neither helper.
    if app == "psplayer-volume":
        for name in ("volume-reader.prx", "power-guard.prx", "psplayer-volume.prx"):
            if not (BUILD / name).is_file():
                raise RuntimeError(f"Missing {name}. Build volume-test first.")
    remote = os.getenv("PSPLAYER_REMOTEJOY_PRX")
    with locked(STATE):
        if STOP or HOST.identity() != owner:
            return
        fd = os.open(FIFO, os.O_WRONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    with os.fdopen(fd, "w", buffering=1) as pipe:
        print("cd host0:/", file=pipe)
        if app == "psplayer-volume":
            # Wait for each load confirmation. Starting the player with
            # either import missing would strand it before the first frame.
            for module in ("host0:/volume-reader.prx", "host0:/power-guard.prx"):
                print(f"ldstart {module}", file=pipe)
                wait_for(SHELL, shell, f"Load/Start {module} UID:", timeout)
            # These modules must be present before the on-demand decoder
            # can resolve its firmware imports. They disappear on reset.
            if (BUILD / "wma/helper.prx").is_file() and (BUILD / "codecs/wma.prx").is_file():
                print("pspver", file=pipe)
                wait_for(SHELL, shell, "Version: ", timeout)
                if "0x06060110" in SHELL.log.read_text(errors="replace"):
                    for module in ("flash0:/kd/libasfparser.prx", "host0:/wma/helper.prx"):
                        print(f"ldstart {module}", file=pipe)
                        wait_for(SHELL, shell, f"Load/Start {module} UID:", timeout)
        if remote:
            if not re.fullmatch(r"ms0:/[a-zA-Z0-9_/-]+/remotejoy\.prx", remote):
                raise ValueError("Expected a Memory Stick path ending in /remotejoy.prx")
            print(f"ldstart {remote}", file=pipe)
            wait_for(SHELL, shell, f"Load/Start {remote} UID:", timeout)
        print(f"./{app}.prx", file=pipe)
    print("PSPLink session running. Use a reload task to rebuild.", flush=True)
    with SHELL.log.open(errors="replace") as log:
        while not STOP and HOST.identity() == owner and SHELL.running() and HOST.running():
            print(log.read(), end="", flush=True)
            time.sleep(0.2)


def run():
    """Only the launcher that started this bridge may clean it up on exit."""
    with locked(STATE):
        if HOST.running() or SHELL.running():
            raise RuntimeError("PSPLink is already running here. Use reload or Stop.")
        clean()
        host = start_host()
        owner = HOST.identity()
    shell = None
    try:
        wait_for(HOST, host, "Connected to device", float(os.getenv("PSPLINK_USB_TIMEOUT", "30")))
        if os.getenv("PSPLINK_SKIP_BUILD") != "1":
            # Keep the standard player independent of both test variants.
            targets = {"psplayer-usb": "usb-input", "psplayer-volume": "volume-test"}
            target = targets.get(os.getenv("PSP_APP_NAME"), "all")
            subprocess.run(["./pspdev.sh", "make", target], cwd=ROOT, check=True)
        with locked(STATE):
            if STOP or owner != HOST.identity() or not HOST.running():
                return
            shell = start_shell()
        launch(owner, shell)
    finally:
        with locked(STATE):
            if owner == HOST.identity():
                clean()
        if shell:
            shell.poll()
        host.poll()


# Dispatch a launcher action. Use the debug ownership receipt to preserve a manually
# started bridge when debugging ends.
def main(action):
    if action == "run":
        for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, request_stop)
        run()
        return
    with locked(STATE):
        if action == "stop":
            clean()
            print("PSPLink cleanup complete.")
        elif action in ("start", "start-debug"):
            if SHELL.running():
                raise RuntimeError("Stop the active PSPLink run before starting the debugger.")
            if not HOST.running():
                clean()
                start_host()
                if action == "start-debug":
                    # Keep a separate receipt so VS Code only closes the bridge
                    # it created. A manually started bridge stays available.
                    try:
                        DEBUG_OWNER.write_bytes(HOST.record.read_bytes())
                    except OSError:
                        clean()
                        raise
            elif action == "start-debug" and DEBUG_OWNER.exists():
                raise RuntimeError("A debug session already owns this bridge. Use PSPLink: stop first.")
        elif action == "stop-debug":
            if (DEBUG_OWNER.exists() and HOST.identity() and not SHELL.running()
                    and DEBUG_OWNER.read_bytes() == HOST.record.read_bytes()):
                clean()
        elif action == "status":
            if not HOST.running():
                sys.exit("No managed USB bridge running here.")
            print(f"usbhostfs_pc running, PID {HOST.identity()[0]}")
        else:
            sys.exit("Use start, stop, status, start-debug or stop-debug.")


if __name__ == "__main__":
    try:
        main(sys.argv[1])
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        if not STOP:
            sys.exit(f"PSPLink: {error}")
