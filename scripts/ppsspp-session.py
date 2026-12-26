"""Launch PPSSPP in a reusable Xephyr window owned by this checkout."""

import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import time

from session_process import ROOT, Process, locked

STATE = ROOT / ".ppsspp"
EBOOT = ROOT / "release/EBOOT.PBP"
WRAPPER = Process(STATE, "xephyr")
PLAYER = Process(STATE, "ppsspp")
DISPLAY = os.getenv("PSPLAYER_PPSSPP_DISPLAY", ":99")
WINDOW = os.getenv("PSPLAYER_PPSSPP_WINDOW_ID", "psplayer-ppsspp")
STOP = False


# Defer cleanup to the launcher loop, which can check that it still owns the window.
def request_stop(signum, frame):
    global STOP
    STOP = True


# Stop the emulator before closing its display and discarding the display labels.
def stop_all():
    PLAYER.stop()
    WRAPPER.stop()
    for name in ("display", "window-id"):
        (STATE / name).unlink(missing_ok=True)


def start_wrapper(socket_path):
    """Reserve a fresh display or leave its current owner alone."""
    if socket_path.exists():
        raise RuntimeError(f"Display {DISPLAY} is in use. Choose another PSPLAYER_PPSSPP_DISPLAY.")
    width = os.getenv("PSPLAYER_PPSSPP_WIDTH", "960")
    height = os.getenv("PSPLAYER_PPSSPP_HEIGHT", "544")
    child = WRAPPER.start(["Xephyr", DISPLAY, "-screen", f"{width}x{height}",
                   "-title", WINDOW, "-name", WINDOW, "-noreset", "-ac", "-br", "-no-host-grab"])
    (STATE / "window-id").write_text(WINDOW + "\n")
    (STATE / "display").write_text(DISPLAY + "\n")
    deadline = time.monotonic() + float(os.getenv("PSPLAYER_PPSSPP_XEPHYR_TIMEOUT", "10"))
    while time.monotonic() < deadline and child.poll() is None and not STOP:
        if socket_path.is_socket() and WRAPPER.running():
            return
        time.sleep(0.1)
    raise RuntimeError(f"Xephyr failed to open {DISPLAY}. Check {WRAPPER.log}")


def run():
    """Replace the current emulator only after its replacement is available."""
    if os.getenv("PPSSPP_SKIP_BUILD") != "1":
        subprocess.run(["./pspdev.sh", "make", "all"], cwd=ROOT, check=True)
    if not EBOOT.is_file():
        raise RuntimeError(f"Missing {EBOOT}")
    candidates = (os.getenv("PPSSPP_BIN"), "ppsspp", "PPSSPPQt", "PPSSPPSDL")
    binary = next((name for name in candidates if name and shutil.which(name)), None)
    if not binary:
        raise RuntimeError("PPSSPP was not found on PATH.")
    flags = os.getenv("PPSSPP_FLAGS", "").split() or ["--fullscreen"]
    match = re.fullmatch(r":([0-9]+)(?:\.[0-9]+)?", DISPLAY)
    if not match:
        raise ValueError("Expected a local X display such as :99.")
    socket_path = Path("/tmp/.X11-unix") / ("X" + match[1])

    with locked(STATE):
        reuse = WRAPPER.running()
        if reuse:
            if (STATE / "display").read_text().strip() != DISPLAY or not socket_path.is_socket():
                raise RuntimeError("The active wrapper uses a different display or lost its socket. Stop it first.")
        else:
            stop_all()
        try:
            if not reuse:
                start_wrapper(socket_path)
            PLAYER.stop()
            PLAYER.start([binary, *flags, str(EBOOT)], DISPLAY=DISPLAY, SDL_VIDEODRIVER="x11")
        except (OSError, ValueError, RuntimeError):
            if not reuse:
                stop_all()
            raise
        owner = WRAPPER.identity()

    if os.getenv("PSPLAYER_PPSSPP_HOLD") == "1":
        while not STOP and WRAPPER.identity() == owner and WRAPPER.running():
            time.sleep(0.2)
        with locked(STATE):
            # A delayed Stop from an old window must leave a newer one alone.
            if WRAPPER.identity() == owner:
                if not WRAPPER.running() or os.getenv("PSPLAYER_PPSSPP_HOLD_TERM_ACTION") == "stop-all":
                    stop_all()
                else:
                    PLAYER.stop()


if __name__ == "__main__":
    try:
        if sys.argv[1] == "stop":
            with locked(STATE):
                stop_all()
            print("PPSSPP cleanup complete.")
        else:
            if os.getenv("PSPLAYER_PPSSPP_HOLD") == "1":
                for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
                    signal.signal(sig, request_stop)
            run()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"PPSSPP: {error}")
