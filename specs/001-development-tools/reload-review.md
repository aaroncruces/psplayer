# PSPLink reload walkthrough

The [shell entry point](../../scripts/psplink-rebuild-reload.sh) changes
to the project root and starts Python 3. This keeps the existing terminal
and VS Code commands. The player itself stays in C.

Managed reload follows `reload_player → restart → exchange → send`.
Read the functions below from the smallest operation up to the whole
reload. The [tests](../../tests/test_psplink_reload.py) use temporary
pipes, isolated build folders and simulated PSP replies.

## 1. [`send`](../../scripts/psplink-reload.py#L14)

A FIFO is a named pipe. The shell reads commands from it. Each command here
is short enough for Linux to accept the whole line in one write or report
an error. A failed send stops the reload. Retrying could run a command twice.

```python
def send(pipe, command):
    """Write one short command atomically. Never retry an uncertain launch."""
    data = (command + "\n").encode()
    if os.write(pipe, data) != len(data):
        raise RuntimeError("Incomplete PSPLink command")
```

## 2. [`exchange`](../../scripts/psplink-reload.py#L21)

The managed session copies the shell output to a log. Seeking to its end
before sending a command skips old success messages. The prompt can arrive
in several reads, so we keep the bytes until the prompt is complete.
Every command uses the same deadline from a monotonic clock.

```python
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
```

## 3. [`restart`](../../scripts/psplink-reload.py#L36)

Both test and regular PRXs identify themselves as `psplayer`. This is the
module name PSPLink looks up even though the VS Code command says YAPMP.
An explicit missing-module reply is expected after SELECT. If the player is present,
PSPLink resets the PSP-side session. The USB bridge and host shell stay
open. After the launch we check the requested filename and a module UID.
A repeated UID is possible after reset. The new log data identifies the
launch. A screenshot is a separate check of what reached the LCD.

```python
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
        raise RuntimeError("Could not determine whether YAPMP is running")

    reply = exchange(pipe, log, f"./{app}.prx", deadline)
    if not re.search(rf"Load/Start host0:/{re.escape(app)}\.prx UID: 0x[0-9A-Fa-f]+\b", reply):
        raise RuntimeError(f"Launch unconfirmed for {app}.prx. Check {log.name}")
    print(f"PSPLink confirmed launch of {app}.prx.")
```

## 4. [`reload_player`](../../scripts/psplink-reload.py#L54)

This is the entry point. Opening a pipe for writing can block before the
first write if the reader has disappeared. The nonblocking flag covers
both operations. The lock prevents simultaneous reloads of the same
session. The `finally` block closes the file descriptor and releases its
lock even when the compiler fails. Only a successful build proceeds to
`restart` or a single custom-pipe `send`.

```python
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
```

## Command-line options

| Environment variable | Behavior |
| --- | --- |
| `PSP_APP_NAME` | Defaults to `psplayer`. Use `psplayer-usb` for the USB test build. |
| `PSPLINK_RELOAD_TIMEOUT` | Seconds shared by all PSP replies after building. Defaults to 12. |
| `PSPLINK_SKIP_BUILD=1` | Use an existing PRX. |
| `PSPLAYER_SKIP_THEME_PREPARE=1` | Skip asset generation and still run make. |
| `PSPLINK_FIFO` | Defaults to `.psplink/pspsh.in`. With only a custom pipe, send one launch command to a caller-managed idle shell. No reset or device confirmation occurs. |
| `PSPLINK_LOG` | Set this alongside a custom pipe to enable managed reload. The regular session uses `.psplink/pspsh.log`. |

## Verification

Run `python3 -B -m unittest discover -s tests` to check the host tools.
The PSP-3000 test used a dedicated FIFO and log with PSPLink 3.2.1.
Reload restarted a running USB build, launched the regular PRX after
Start without a second reset, then switched back to USB input. Both
Home frames and the subsequent Cross and Circle screens matched PPSSPP.
The VS Code interface and GDB remain separate checks.
