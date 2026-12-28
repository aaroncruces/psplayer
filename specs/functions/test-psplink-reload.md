# Testing reload without a device

[Function index](README.md)

The test process takes the place of a shell and sends replies through private
files. Compare each scenario with [the reload
commands](../001-development-tools/reload-review.md).

## `tests/test_psplink_reload.py`

### [`setUp`](../../tests/test_psplink_reload.py#L23)

Copy the reload tools into an isolated directory with placeholder PRX files.
Starting the log with an old success message lets tests catch accidental reuse of
that message.

<details>
<summary>Read the full function</summary>

```python
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        (self.root / "scripts").mkdir()
        (self.root / "tmp").mkdir()
        for name in ("psplink-rebuild-reload.sh", "psplink-reload.py"):
            shutil.copy2(ROOT / "scripts" / name, self.root / "scripts" / name)
        self.script = self.root / "scripts/psplink-rebuild-reload.sh"
        for name in ("psplayer.prx", "psplayer-usb.prx"):
            (self.root / "tmp" / name).touch()
        self.fifo = self.root / "command pipe"
        self.log = self.fifo.with_suffix(".log")
        self.log.write_bytes(LOADED + PROMPT)
        self.env = dict(PATH=os.environ["PATH"], PSPLINK_FIFO=str(self.fifo),
                        PSPLINK_SKIP_BUILD="1", PSPLINK_RELOAD_TIMEOUT="0.7")
```

</details>

### [`reader`](../../tests/test_psplink_reload.py#L42)

Open both ends of a private named pipe in nonblocking mode. This supplies a reader
for the launcher without needing a real PSP shell.

<details>
<summary>Read the full function</summary>

```python
    def reader(self):
        os.mkfifo(self.fifo)
        fd = os.open(self.fifo, os.O_RDWR | os.O_NONBLOCK)
        self.addCleanup(os.close, fd)
        return fd
```

</details>

### [`check_failure`](../../tests/test_psplink_reload.py#L50)

Bound the wait and verify both a failing status and a recovery hint. A missing
reader must never leave the test hanging. The message should point to
the exact **PSPLink: Run YAPMP** entry the developer can choose in VS Code.

<details>
<summary>Read the full function</summary>

```python
    def check_failure(self):
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"PSPLink: Run YAPMP", result.stderr)
```

</details>

### [`test_missing_and_abandoned`](../../tests/test_psplink_reload.py#L57)

Compare an absent pipe with an existing pipe that has no reader. Both require
starting a shell before a reload can succeed.

<details>
<summary>Read the full function</summary>

```python
    def test_missing_and_abandoned(self):
        self.check_failure()
        os.mkfifo(self.fifo)
        self.check_failure()
```

</details>

### [`test_full_pipe`](../../tests/test_psplink_reload.py#L64)

Fill the pipe until a nonblocking write would stall. A reload must report failure
promptly when the shell stops consuming commands.

<details>
<summary>Read the full function</summary>

```python
    def test_full_pipe(self):
        fd = self.reader()
        while True:
            try:
                os.write(fd, b"x" * 4096)
            except BlockingIOError:
                break
        self.check_failure()
```

</details>

### [`test_concurrent_reload_rejected`](../../tests/test_psplink_reload.py#L75)

Hold the coordination lock from another descriptor. A second launcher must leave
the command stream untouched.

<details>
<summary>Read the full function</summary>

```python
    def test_concurrent_reload_rejected(self):
        fd = self.reader()
        fcntl.flock(fd, fcntl.LOCK_EX)
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"already in progress", result.stderr)
        with self.assertRaises(BlockingIOError):
            os.read(fd, 4096)
```

</details>

### [`test_build_failure_sends_nothing`](../../tests/test_psplink_reload.py#L86)

Substitute a failing build wrapper and inspect the pipe afterwards. A failed build
must leave the running player alone.

<details>
<summary>Read the full function</summary>

```python
    def test_build_failure_sends_nothing(self):
        fd = self.reader()
        build = self.root / "pspdev.sh"
        build.write_text("#!/bin/sh\nexit 2\n")
        build.chmod(0o755)
        self.env.update(PSPLINK_SKIP_BUILD="0", PSPLAYER_SKIP_THEME_PREPARE="1")
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"Build failed", result.stderr)
        with self.assertRaises(BlockingIOError):
            os.read(fd, 4096)
```

</details>

### [`test_regular_file_survives`](../../tests/test_psplink_reload.py#L100)

Put ordinary data at the expected pipe path. The file must survive unchanged when
reload rejects its type.

<details>
<summary>Read the full function</summary>

```python
    def test_regular_file_survives(self):
        self.fifo.write_bytes(b"keep")
        self.check_failure()
        self.assertEqual(self.fifo.read_bytes(), b"keep")
```

</details>

### [`test_custom_fifo_gets_one_launch`](../../tests/test_psplink_reload.py#L107)

Without a session log the tool can confirm only that it sent one launch line.
Check both the line and the warning.

<details>
<summary>Read the full function</summary>

```python
    def test_custom_fifo_gets_one_launch(self):
        fd = self.reader()
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3, check=True)
        self.assertIn(b"unverified", result.stdout)
        self.assertEqual(os.read(fd, 4096), b"./psplayer.prx\n")
```

</details>

### [`session`](../../tests/test_psplink_reload.py#L115)

Act as the shell by reading each expected command and appending its scripted
reply. Comparing the final status tests the full exchange without a device.

<details>
<summary>Read the full function</summary>

```python
    def session(self, steps, success=True):
        fd = self.reader()
        self.env["PSPLINK_LOG"] = str(self.log)
        with subprocess.Popen([self.script], env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
            try:
                for command, response in steps:
                    self.assertTrue(select.select([fd], [], [], 2)[0], command)
                    self.assertEqual(os.read(fd, 4096), command + b"\n")
                    with self.log.open("ab") as log:
                        log.write(response)
                out, err = process.communicate(timeout=3)
                self.assertEqual(process.returncode == 0, success, err)
                self.assertEqual(b"confirmed launch" in out, success)
                with self.assertRaises(BlockingIOError):
                    os.read(fd, 4096)
            finally:
                if process.poll() is None:
                    process.kill()
```

</details>

### [`test_running_usb_player`](../../tests/test_psplink_reload.py#L136)

Report a running module, acknowledge its reset and confirm the USB PRX. The
ordering catches an early launch before reset completes.

<details>
<summary>Read the full function</summary>

```python
    def test_running_usb_player(self):
        self.env["PSP_APP_NAME"] = "psplayer-usb"
        self.session([(b"modinfo @psplayer", RUNNING + PROMPT),
                      (b"reset", b"Resetting psplink\r\n" + PROMPT),
                      (b"./psplayer-usb.prx", LOADED.replace(b".prx", b"-usb.prx") + PROMPT)])
```

</details>

### [`test_already_exited`](../../tests/test_psplink_reload.py#L144)

Reply that the module is absent. The next expected command launches the player
immediately because there is nothing to reset.

<details>
<summary>Read the full function</summary>

```python
    def test_already_exited(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT), (b"./psplayer.prx", LOADED + PROMPT)])
```

</details>

### [`test_stale_log_never_confirms_launch`](../../tests/test_psplink_reload.py#L149)

Withhold a fresh launch reply. The old success line from setup must leave the new
request unconfirmed.

<details>
<summary>Read the full function</summary>

```python
    def test_stale_log_never_confirms_launch(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT), (b"./psplayer.prx", b"")], False)
```

</details>

### [`test_failed_reset_prevents_launch`](../../tests/test_psplink_reload.py#L154)

Return a prompt with a reset error. A prompt shows the shell responded, while the
missing reset confirmation blocks the launch.

<details>
<summary>Read the full function</summary>

```python
    def test_failed_reset_prevents_launch(self):
        self.session([(b"modinfo @psplayer", RUNNING + PROMPT), (b"reset", b"error\n" + PROMPT)], False)
```

</details>

### [`test_wrong_prx_never_confirms_launch`](../../tests/test_psplink_reload.py#L159)

Acknowledge the USB executable when the regular executable was requested. The
filename must match even when the reply contains a valid module ID.

<details>
<summary>Read the full function</summary>

```python
    def test_wrong_prx_never_confirms_launch(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT),
                      (b"./psplayer.prx", LOADED.replace(b".prx", b"-usb.prx") + PROMPT)], False)
```

</details>
