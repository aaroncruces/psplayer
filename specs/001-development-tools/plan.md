# 001 · Technical plan

Use the [acceptance checks](spec.md#acceptance-checks) to review each
increment independently. Keep test files and process fixtures isolated
from the developer's active sessions.

## Emulator first, then physical controls

Use the [PPSSPP debugger protocol](https://github.com/hrydgard/ppsspp/blob/master/docs/WebSocketDebugger.md)
from a VS Code test launch. In PPSSPP Headless 1.20.4 the software backend
could not return a screenshot of this prototype. Read the two framebuffer
regions in the test emulator, wait for stable pixels, and crop the stride
padding. Update this check when the renderer changes.

Run the same navigation flow manually on the PSP-3000 after the emulator
passes. Keep [RemoteJoy](https://github.com/pspdev/psplinkusb/blob/master/tools/remotejoy/README)
optional. A successful host send still needs visual confirmation on the PSP.

Use a [separate test build](usb-input-review.md) for direct USB taps.
Link the input code only into `psplayer-usb.prx`. Check receipts and
compare the resulting PSP screenshots against the PPSSPP test. Verify
the regular EBOOT and PRX stay byte-for-byte unchanged.

## 1. Bound PSPLink reload waits

Reproduce the abandoned pipe with a temporary FIFO and no reader. In
`scripts/psplink-rebuild-reload.sh`, bound both opening and writing to the
pipe. A timeout around the write alone misses the case where opening the
pipe blocks. Report a nonzero result with the command to restart the
session. Verify that a live reader gets exactly one PRX command.

## 2. Isolate session cleanup

Review PSPLink and PPSSPP separately. Record the processes started by this
checkout and verify their identity before signaling them. Include the shell,
logger, and pipe keeper in the PSPLink lifecycle. Remove global name-based
cleanup once the owned-session tests pass. Distinguish a command timeout
from a confirmed debugger connection.

## 3. Make builds reproducible

Generate compiler dependency files for C and C++ objects. Use one SDK
image setting for builds, headers, and GDB. Route normal build and launch
paths through one preparation step. Verify that the generic Docker shell
and clean commands still work without preparing graphics.

Inventory local artwork before changing ignore rules. Provide a reproducible
default using approved project assets. Keep generated textures in build
output. Track which files the build owns so stale generated files can be
removed without deleting user themes or resetting settings.

## 4. Retire obsolete code and verify both targets

Remove the isolated hello-world demo and its private initializer after
checking references again. Preserve any manually used command names when
consolidating duplicate builds. Update setup instructions and repeat the
launch, reload, stop, and debugger checks. Record host, emulator, and
physical hardware results separately in [tasks.md](tasks.md).
