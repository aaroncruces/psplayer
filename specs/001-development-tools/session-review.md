# How Run, reload and Stop share a session

A process ID is a number Linux can assign again. The old scripts also
searched for matching process names, so another checkout could lose its
shell or display. The launchers now verify a per-launch marker in the
same Linux session before sending a signal. This code runs on the PC.
The PSP player has no additional work to do.

Start with [the shared checks](#shared-checks), then follow either the
[PSPLink launcher](#psplink-launcher) or the [emulator launcher](#emulator-launcher).
The existing shell entry points use `exec` to hand control to Python.
The functions below are shown in full for review.

## Shared checks

### [`locked`](../../scripts/session_process.py#L16)

Only one launcher at a time changes the files in this directory. The operating
system releases the lock when the handle closes. The empty file can remain on
disk.

```python
@contextmanager
def locked(directory):
    """Serialize changes to one checkout's launcher state."""
    directory.mkdir(exist_ok=True)
    with (directory / "session.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield
```

### [`Process.__init__`](../../scripts/session_process.py#L29)

Each tool has an ownership record and a log under its backend's state directory.
Running the same scripts in a second checkout gives those tools a separate
directory.

```python
    def __init__(self, directory, name):
        self.name = name
        self.record = directory / (name + ".owner")
        self.log = directory / (name + ".log")
```

### [`Process.identity`](../../scripts/session_process.py#L34)

Parse the session leader's number and the random token together. Missing and
malformed records provide no authority to signal a process. The separate PID
file is for human inspection.

```python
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
```

### [`Process.marker`](../../scripts/session_process.py#L46)

The resolved source directory distinguishes two checkouts even if someone copies
the hidden state directories. The tool name distinguishes the shell from the
bridge.

```python
    def marker(self, token):
        return f"{ROOT}:{self.name}:{token}"
```

### [`Process.start`](../../scripts/session_process.py#L49)

Python creates a new Linux session whose initial leader is the process it
starts. Each child normally inherits the environment marker. Publishing the
record by renaming a temporary file keeps a partial record out of view.

```python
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
```

### [`Process.matches`](../../scripts/session_process.py#L70)

First check the Linux session. Only then read the candidate's environment and
compare the complete marker. If the process has already exited or the
information is inaccessible, leave it alone.

```python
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
```

### [`Process.running`](../../scripts/session_process.py#L82)

The startup and hold loops use the recorded leader to check whether their own
tool is still there.

```python
    def running(self):
        identity = self.identity()
        return bool(identity and self.matches(identity[0], identity))
```

### [`Process.members`](../../scripts/session_process.py#L86)

A launcher can exit while its children keep running. This check finds children
that still have both the session ID and the launch marker. A child that creates
another session or clears the marker is left alone.

```python
    def members(self, identity):
        """Include surviving children even if the session leader exited."""
        return [int(p.name) for p in Path("/proc").iterdir()
                if p.name.isdecimal() and self.matches(int(p.name), identity)]
```

### [`Process.stop`](../../scripts/session_process.py#L91)

A PID can be reused between a check and a signal. A Linux process descriptor, or
pidfd, stays attached to one process. We acquire the descriptor, verify the
marker again and deliver the signal through that descriptor. After two seconds
we check ownership again before escalating to a forced stop.

```python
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
```

## PSPLink launcher

### [`request_stop`](../../scripts/psplink-session.py#L25)

The signal handler sets a flag. The main loop handles shutdown outside the
signal handler.

```python
def request_stop(signum, frame):
    global STOP
    STOP = True
```

### [`clean`](../../scripts/psplink-session.py#L30)

Close the shell before the USB bridge. Old watcher and pipe-keeper files can be
discarded without signaling the old PIDs. Preserve an ordinary file if it
occupies the expected pipe path.

```python
def clean():
    """Called under the state lock. A legacy PID never authorizes a signal."""
    SHELL.stop()
    HOST.stop()
    for name in ("entr.pid", "pspsh_fifo_keeper.pid", DEBUG_OWNER.name):
        (STATE / name).unlink(missing_ok=True)
    if FIFO.is_fifo():
        FIFO.unlink()
```

### [`start_host`](../../scripts/psplink-session.py#L40)

The bridge uses eight adjacent TCP ports. Check them by binding briefly on
loopback. Connecting to another bridge to test availability could disturb its
active shell. The bridge serves the build folder as `host0:/`.

```python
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
```

### [`wait_for`](../../scripts/psplink-session.py#L59)

Watch the tool log for readiness while checking process identity and the
timeout. Report the log location if startup fails.

```python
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
```

### [`start_shell`](../../scripts/psplink-session.py#L73)

The Linux FIFO is opened for reading and writing. The shell holds its own writer
open between reloads. This removes the separate pipe keeper. Its output goes
directly to a log, so the saved PID belongs to the actual shell.

```python
def start_shell():
    """The shell itself holds both ends of stdin. No keeper or tee is needed."""
    os.mkfifo(FIFO, 0o600)
    args = ["stdbuf", "-o0", "-e0", "pspsh"] if shutil.which("stdbuf") else ["pspsh"]
    if "PSPLINK_SHELL_PORT" in os.environ:
        args.extend(["-p", os.environ["PSPLINK_SHELL_PORT"]])
    with FIFO.open("r+b", buffering=0) as stream:
        return SHELL.start(args, cwd=BUILD, stdin=stream)
```

### [`launch`](../../scripts/psplink-session.py#L83)

Wait for the prompt and ensure this is still the same run before opening the
command pipe. The [volume test](../003-device-status.md) checks all three PRXs
and waits for module IDs from the volume reader and POWER guard. Both
must be present when the PSP links the player’s imports.
On firmware 6.61 with both WMA modules available, the launcher waits
for the file reader and temporary helper too. The [decoder](../wma-playback.md)
waits until a song is chosen. RemoteJoy remains a separate option. The foreground process mirrors the
shell log to VS Code.

```python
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
```

### [`run`](../../scripts/psplink-session.py#L137)

Run chooses the build target from the requested app name and owns both
tools. Shutdown compares the original launch with the current
record under the lock. This prevents a late exit handler from removing a
replacement session.

```python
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
```

### [`main`](../../scripts/psplink-session.py#L168)

The existing shell commands select a managed run, a standalone debug bridge, a
status check or cleanup. Debug preparation refuses to displace a running player
shell.

```python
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
```

## Emulator launcher

### [`request_stop`](../../scripts/ppsspp-session.py#L24)

The signal handler sets a flag. The main loop handles shutdown outside the
signal handler.

```python
def request_stop(signum, frame):
    global STOP
    STOP = True
```

### [`stop_all`](../../scripts/ppsspp-session.py#L30)

Stop the emulator first. Then close the nested display and remove the saved
display name and title.

```python
def stop_all():
    PLAYER.stop()
    WRAPPER.stop()
    for name in ("display", "window-id"):
        (STATE / name).unlink(missing_ok=True)
```

### [`start_wrapper`](../../scripts/ppsspp-session.py#L37)

If the requested X socket already exists, leave that server alone. Otherwise
launch Xephyr and wait for its socket while checking that the new server is
still running.

```python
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
```

### [`run`](../../scripts/ppsspp-session.py#L55)

Build before replacing the emulator. Reuse a verified Xephyr window on its
configured display. A held VS Code runner watches the window so reload can
replace the emulator without ending the run. The explicit Stop task closes both
tools.

```python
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
```

## Verification

Run `python3 -B -m unittest discover -s tests` on Linux. The
[session tests](../../tests/test_session_ownership.py) create temporary
checkouts, local sockets and disposable processes. They need no console.
The emulator socket check requires the X11 socket directory.

The real emulator test ran PPSSPP 1.20.4 inside Xephyr on a separate Xvfb
display. An occupied display was refused. Reload changed the PPSSPP PID
and preserved the Xephyr PID. Terminating the held runner closed PPSSPP,
a second launch reused the window, and explicit Stop closed both tools.
A second Stop left the outer X server running.

The standalone USB bridge passed start, status and two stops. The
earlier manual bridge and shell survived cleanup from another checkout.
They were then closed through their original terminals. The console was
disconnected, so managed launch on hardware and a debugger breakpoint
are still open checks. A simulated debugger timeout failed with status
124. See [the command helper](../../scripts/psplink-send.sh).
