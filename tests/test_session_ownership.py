"""Linux process lifecycle checks in temporary checkouts. No PSP required."""

from pathlib import Path
import os
import secrets
import shutil
import socket
import subprocess
import tempfile
import time
import unittest

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"


# Poll a readiness condition against a five-second monotonic deadline. The test can
# proceed as soon as its background process is ready.
def wait_until(condition):
    deadline = time.monotonic() + 5
    while not condition():
        if time.monotonic() >= deadline:
            raise AssertionError("Session did not reach the expected state")
        time.sleep(0.05)


# Read the process state after the closing parenthesis of its name. A zombie still has a
# process entry although it has finished running.
def alive(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"
    except FileNotFoundError:
        return False


class SessionTests(unittest.TestCase):
    # Give each test a temporary checkout, home and search path. Putting the fake tools
    # first lets the launchers run without a PSP build.
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.tools = self.root / "scripts"
        shutil.copytree(SCRIPTS, self.tools)
        self.psp = self.root / ".psplink"
        self.emu = self.root / ".ppsspp"
        for directory in (self.psp, self.emu, self.root / "release"):
            directory.mkdir()
        (self.root / "release/EBOOT.PBP").touch()
        self.env = dict(PATH=f"{self.root}:{os.environ['PATH']}", HOME=str(self.root),
                        PSPLINK_SKIP_BUILD="1", PPSSPP_SKIP_BUILD="1",
                        PSPLINK_USB_TIMEOUT="2", PSPLINK_PSPSH_TIMEOUT="2")

    # Write a small executable stand-in on the temporary search path. The body controls
    # how that particular tool responds during the test.
    def tool(self, name, body):
        script = self.root / name
        script.write_text("#!/usr/bin/env bash\n" + body + "\n")
        script.chmod(0o755)
        return script

    # Run a copied launcher with a timeout and captured diagnostics. Expected failure
    # cases can inspect the return code by disabling the automatic success check.
    def invoke(self, name, *args, check=True):
        return subprocess.run([self.tools / name, *args], env=self.env, timeout=10,
                              capture_output=True, text=True, check=check)

    # Plant another session's process number alongside a mismatched token. Even repeated
    # cleanup must leave that process alive.
    def test_stale_and_foreign_identifiers(self):
        for name in ("pspsh", "usbhostfs_pc", "Xephyr", "PPSSPPSDL"):
            program = self.tool(name, "read -r -t 30 line")
            with subprocess.Popen([program, ":99", str(self.root / "release/EBOOT.PBP")],
                                  stdin=subprocess.PIPE, start_new_session=True) as foreign:
                try:
                    for directory, roles in [(self.psp, ["pspsh", "usbhostfs_pc", "entr", "pspsh_fifo_keeper"]),
                                             (self.emu, ["ppsspp", "xephyr"])]:
                        for role in roles:
                            for extension in ("pid", "pgid"):
                                (directory / f"{role}.{extension}").write_text(str(foreign.pid))
                            (directory / f"{role}.owner").write_text(f"{foreign.pid} {'a'*32}\n")
                    for _ in range(2):
                        self.invoke("psplink-clean.sh")
                        self.invoke("ppsspp-stop.sh")
                    self.assertIsNone(foreign.poll())
                finally:
                    foreign.terminate()

    # Supply malformed ownership records and ordinary data at the pipe path. Cleanup
    # must discard stale IDs while preserving the ordinary file.
    def test_bad_state_and_regular_file(self):
        for directory, role in [(self.psp, "pspsh"), (self.emu, "xephyr")]:
            (directory / f"{role}.pid").write_text("-1")
            (directory / f"{role}.owner").write_bytes(b"broken\xff")
        (self.psp / "pspsh.in").write_text("keep me")
        self.invoke("psplink-clean.sh")
        self.invoke("ppsspp-stop.sh")
        self.assertEqual((self.psp / "pspsh.in").read_text(), "keep me")
        self.assertFalse((self.psp / "pspsh.pid").exists())
        self.assertFalse((self.emu / "xephyr.pid").exists())

    # Occupy the candidate port and check that no connection arrives. This distinguishes
    # a local availability check from attaching to a different session.
    def test_foreign_port(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(.1)
            self.env["PSPLINK_SHELL_PORT"] = str(listener.getsockname()[1])
            result = self.invoke("psplink-host.sh", "start", check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unavailable", result.stderr)
            with self.assertRaises(TimeoutError):
                listener.accept()

    # Simulate a USB bridge with a child process and a shell that echoes commands. Their
    # output supplies the same readiness signals the launcher waits for.
    def fake_psplink(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            self.env["PSPLINK_SHELL_PORT"] = str(listener.getsockname()[1])
        self.tool("usbhostfs_pc", 'sleep 45 & echo $! > child.pid; echo "Connected to device"; wait')
        self.tool("pspsh", 'echo "host0:/>"; while read -r cmd; do echo "$cmd"; done')
        self.addCleanup(self.invoke, "psplink-clean.sh")

    # Start the bridge twice to check reuse, then verify that cleanup reaches its child
    # as well as the session leader.
    def test_host_and_child_stop(self):
        self.fake_psplink()
        self.invoke("psplink-host.sh", "start")
        wait_until(lambda: (self.root / "tmp/child.pid").exists())
        host = int((self.psp / "usbhostfs_pc.pid").read_text())
        child = int((self.root / "tmp/child.pid").read_text())
        self.invoke("psplink-host.sh", "status")
        self.invoke("psplink-host.sh", "start")
        self.assertEqual(int((self.psp / "usbhostfs_pc.pid").read_text()), host)
        self.invoke("psplink-host.sh", "stop")
        self.invoke("psplink-host.sh", "stop")
        self.assertFalse(alive(host) or alive(child))

    # Copy the launcher and ownership files to another path. The original process must
    # survive because its marker includes the checkout path.
    def test_copied_checkout_cannot_stop_original(self):
        self.fake_psplink()
        self.invoke("psplink-host.sh", "start")
        pid = int((self.psp / "usbhostfs_pc.pid").read_text())
        copy = self.root / "copy"
        shutil.copytree(self.tools, copy / "scripts")
        shutil.copytree(self.psp, copy / ".psplink")
        subprocess.run([copy / "scripts/psplink-clean.sh"], env=self.env, capture_output=True,
                       check=True, timeout=5)
        self.assertTrue(alive(pid))

    # Let the fake bridge ignore the first signal and replace the legacy PID with a
    # stranger's. Forced termination must still reach only the owned process.
    def test_only_owned_process_gets_forced_stop(self):
        self.fake_psplink()
        self.tool("usbhostfs_pc", """trap '' TERM
echo ready
exec sleep 30""")
        self.invoke("psplink-host.sh", "start")
        wait_until(lambda: "ready" in (self.psp / "usbhostfs_pc.log").read_text())
        pid = int((self.psp / "usbhostfs_pc.pid").read_text())
        with subprocess.Popen(["sleep", "30"], start_new_session=True) as other:
            try:
                (self.psp / "usbhostfs_pc.pid").write_text(str(other.pid))
                self.invoke("psplink-host.sh", "stop")
                self.assertFalse(alive(pid))
                self.assertIsNone(other.poll())
            finally:
                other.terminate()

    # Exercise both startup paths. A debug session can close a bridge it created while a
    # pre-existing manual bridge survives.
    def test_debug_stop_closes_only_its_own_bridge(self):
        self.fake_psplink()
        self.tool("pspsh", "exit 0")
        self.invoke("psplink-debug-prepare.sh")
        owner = self.psp / "usbhostfs_pc.owner"
        self.assertTrue(owner.exists())
        self.invoke("psplink-host.sh", "stop-debug")
        self.assertFalse(owner.exists())
        self.invoke("psplink-host.sh", "start")
        self.invoke("psplink-debug-prepare.sh")
        self.invoke("psplink-host.sh", "stop-debug")
        self.invoke("psplink-host.sh", "status")

    # Force the debug command to fail after bridge startup. Check that the failure code
    # survives cleanup and both ownership records disappear.
    def test_debug_prepare_failure_closes_bridge(self):
        self.fake_psplink()
        self.tool("pspsh", 'if [[ "$*" == *debug* ]]; then exit 3; fi')
        result = self.invoke("psplink-debug-prepare.sh", check=False)
        self.assertEqual(result.returncode, 3)
        self.assertFalse((self.psp / "usbhostfs_pc.owner").exists())
        self.assertFalse((self.psp / "debug.owner").exists())

    # Simulate a silent shell. A timeout must report that the debugger request was
    # unconfirmed so the caller can decide what to do next.
    def test_unconfirmed_debugger(self):
        self.env["PSPLINK_PSPSH_TIMEOUT"] = "0.1"
        self.tool("pspsh", "exec sleep 5")
        result = self.invoke("psplink-send.sh", "debug ./psplayer.prx", check=False)
        self.assertEqual(result.returncode, 124)
        self.assertIn("unconfirmed", result.stderr)

    # Simulate an X display with a private socket. Check that a foreign socket survives,
    # reload replaces only the emulator and repeated Stop leaves no owned processes.
    @unittest.skipUnless(Path("/tmp/.X11-unix").is_dir(), "needs X11 socket directory")
    def test_emulator_reload_and_stop(self):
        # A private placeholder socket exercises readiness without a GUI.
        number = str(10000 + secrets.randbelow(40000))
        self.env.update(PSPLAYER_PPSSPP_DISPLAY=":" + number, PSPLAYER_PPSSPP_XEPHYR_TIMEOUT="2")
        path = Path("/tmp/.X11-unix") / ("X" + number)
        self.tool("Xephyr", """exec python3 -c '
import socket, sys, time
s = socket.socket(socket.AF_UNIX)
s.bind("/tmp/.X11-unix/X" + sys.argv[1][1:])
time.sleep(30)' "$1" """)
        self.tool("ppsspp", "exec sleep 30")
        with socket.socket(socket.AF_UNIX) as foreign:
            foreign.bind(str(path))
            self.addCleanup(path.unlink, missing_ok=True)
            self.assertNotEqual(self.invoke("ppsspp-run.sh", check=False).returncode, 0)
            self.assertTrue(path.is_socket())
        path.unlink()
        self.addCleanup(self.invoke, "ppsspp-stop.sh")
        self.invoke("ppsspp-run.sh")
        wrapper = int((self.emu / "xephyr.pid").read_text())
        old = int((self.emu / "ppsspp.pid").read_text())
        self.invoke("ppsspp-reload.sh")
        new = int((self.emu / "ppsspp.pid").read_text())
        self.assertTrue(alive(wrapper) and alive(new))
        self.assertFalse(alive(old))
        self.invoke("ppsspp-stop.sh")
        self.invoke("ppsspp-stop.sh")
        self.assertFalse(alive(wrapper) or alive(new))

    # Follow the command pipe from initial launch through a rejected second launch to
    # cleanup. The first session must stay alive until explicitly stopped.
    def test_managed_run(self):
        self.fake_psplink()
        with subprocess.Popen([self.tools / "psplink-run.sh"], env=self.env, stdout=subprocess.DEVNULL) as run:
            try:
                log = self.psp / "pspsh.log"
                wait_until(lambda: log.exists() and "./psplayer.prx" in log.read_text())
                self.assertTrue((self.psp / "pspsh.in").is_fifo())
                pids = [int((self.psp / f"{name}.pid").read_text()) for name in ("pspsh", "usbhostfs_pc")]
                self.assertNotEqual(self.invoke("psplink-run.sh", check=False).returncode, 0)
                self.assertTrue(all(map(alive, pids)))
                self.invoke("psplink-clean.sh")
                self.assertEqual(run.wait(timeout=4), 0)
                self.assertFalse(any(map(alive, pids)))
                self.assertFalse((self.psp / "pspsh.in").exists())
            finally:
                if run.poll() is None:
                    run.terminate()

    # Terminate the foreground launcher after it sends the launch command. Check that it
    # exits cleanly and releases its tools and command pipe.
    def test_held_launcher_signal(self):
        self.fake_psplink()
        with subprocess.Popen([self.tools / "psplink-run.sh"], env=self.env, stdout=subprocess.DEVNULL) as run:
            try:
                log = self.psp / "pspsh.log"
                wait_until(lambda: log.exists() and "./psplayer.prx" in log.read_text())
                pids = [int((self.psp / f"{name}.pid").read_text()) for name in ("pspsh", "usbhostfs_pc")]
            finally:
                run.terminate()
            self.assertEqual(run.wait(timeout=5), 0)
            self.assertFalse(any(map(alive, pids)))
            self.assertFalse((self.psp / "pspsh.in").exists())

    # Use a fake shell to exercise both outcomes of the reader handshake.
    # No module or USB command can reach the real device in this test.
    def test_volume_reader_handshake(self):
        self.fake_psplink()
        self.env["PSP_APP_NAME"] = "psplayer-volume"
        (self.root / "tmp").mkdir(exist_ok=True)
        for name in ("psplayer-volume.prx", "volume-reader.prx", "power-guard.prx"):
            (self.root / "tmp" / name).touch()
        log = self.psp / "pspsh.log"
        # An unconfirmed reader must prevent the player import from loading.
        result = self.invoke("psplink-run.sh", check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("ldstart host0:/volume-reader.prx", log.read_text())
        self.assertNotIn("./psplayer-volume.prx", log.read_text())
        # The successful shell reports the module ID after the load command.
        self.tool("pspsh", """echo 'host0:/>'
while read -r cmd; do
    echo "$cmd"
    if [[ $cmd == 'ldstart host0:/volume-reader.prx' ]]; then
        echo 'Load/Start host0:/volume-reader.prx UID: 0x01'
    elif [[ $cmd == 'ldstart host0:/power-guard.prx' ]]; then
        echo 'Load/Start host0:/power-guard.prx UID: 0x02'
    fi
done""")
        with subprocess.Popen([self.tools / "psplink-run.sh"], env=self.env, stdout=subprocess.DEVNULL) as run:
            try:
                wait_until(lambda: "./psplayer-volume.prx" in log.read_text())
                text = log.read_text()
                self.assertLess(text.index("UID: 0x01"), text.index("UID: 0x02"))
                self.assertLess(text.index("UID: 0x02"), text.index("./psplayer-volume.prx"))
            finally:
                run.terminate()
            self.assertEqual(run.wait(timeout=5), 0)
