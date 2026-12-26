"""Test reload with private FIFOs and logs. No PSP, Docker or VS Code needed."""

import fcntl
import os
from pathlib import Path
import select
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROMPT = b"host0:/> "
LOADED = b"Load/Start host0:/psplayer.prx UID: 0x04 Name: psplayer\r\n"
RUNNING = b"UID: 0x04 Attr: 0000 - Name: psplayer\r\n"
ABSENT = b"ERROR: Invalid module @psplayer\r\n"


class ReloadTests(unittest.TestCase):
    # Copy the reload tools into an isolated directory with placeholder PRX files.
    # Starting the log with an old success message lets tests catch accidental reuse of
    # that message.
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

    # Open both ends of a private named pipe in nonblocking mode. This supplies a reader
    # for the launcher without needing a real PSP shell.
    def reader(self):
        os.mkfifo(self.fifo)
        fd = os.open(self.fifo, os.O_RDWR | os.O_NONBLOCK)
        self.addCleanup(os.close, fd)
        return fd

    # Bound the wait and verify both a failing status and a recovery hint. A missing
    # reader must never leave the test hanging.
    def check_failure(self):
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"PSPLink: Run psplayer", result.stderr)

    # Compare an absent pipe with an existing pipe that has no reader. Both require
    # starting a shell before a reload can succeed.
    def test_missing_and_abandoned(self):
        self.check_failure()
        os.mkfifo(self.fifo)
        self.check_failure()

    # Fill the pipe until a nonblocking write would stall. A reload must report failure
    # promptly when the shell stops consuming commands.
    def test_full_pipe(self):
        fd = self.reader()
        while True:
            try:
                os.write(fd, b"x" * 4096)
            except BlockingIOError:
                break
        self.check_failure()

    # Hold the coordination lock from another descriptor. A second launcher must leave
    # the command stream untouched.
    def test_concurrent_reload_rejected(self):
        fd = self.reader()
        fcntl.flock(fd, fcntl.LOCK_EX)
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"already in progress", result.stderr)
        with self.assertRaises(BlockingIOError):
            os.read(fd, 4096)

    # Substitute a failing build wrapper and inspect the pipe afterwards. A failed build
    # must leave the running player alone.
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

    # Put ordinary data at the expected pipe path. The file must survive unchanged when
    # reload rejects its type.
    def test_regular_file_survives(self):
        self.fifo.write_bytes(b"keep")
        self.check_failure()
        self.assertEqual(self.fifo.read_bytes(), b"keep")

    # Without a session log the tool can confirm only that it sent one launch line.
    # Check both the line and the warning.
    def test_custom_fifo_gets_one_launch(self):
        fd = self.reader()
        result = subprocess.run([self.script], env=self.env, capture_output=True, timeout=3, check=True)
        self.assertIn(b"unverified", result.stdout)
        self.assertEqual(os.read(fd, 4096), b"./psplayer.prx\n")

    # Act as the shell by reading each expected command and appending its scripted
    # reply. Comparing the final status tests the full exchange without a device.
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

    # Report a running module, acknowledge its reset and confirm the USB PRX. The
    # ordering catches an early launch before reset completes.
    def test_running_usb_player(self):
        self.env["PSP_APP_NAME"] = "psplayer-usb"
        self.session([(b"modinfo @psplayer", RUNNING + PROMPT),
                      (b"reset", b"Resetting psplink\r\n" + PROMPT),
                      (b"./psplayer-usb.prx", LOADED.replace(b".prx", b"-usb.prx") + PROMPT)])

    # Reply that the module is absent. The next expected command launches the player
    # immediately because there is nothing to reset.
    def test_already_exited(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT), (b"./psplayer.prx", LOADED + PROMPT)])

    # Withhold a fresh launch reply. The old success line from setup must leave the new
    # request unconfirmed.
    def test_stale_log_never_confirms_launch(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT), (b"./psplayer.prx", b"")], False)

    # Return a prompt with a reset error. A prompt shows the shell responded, while the
    # missing reset confirmation blocks the launch.
    def test_failed_reset_prevents_launch(self):
        self.session([(b"modinfo @psplayer", RUNNING + PROMPT), (b"reset", b"error\n" + PROMPT)], False)

    # Acknowledge the USB executable when the regular executable was requested. The
    # filename must match even when the reply contains a valid module ID.
    def test_wrong_prx_never_confirms_launch(self):
        self.session([(b"modinfo @psplayer", ABSENT + PROMPT),
                      (b"./psplayer.prx", LOADED.replace(b".prx", b"-usb.prx") + PROMPT)], False)
