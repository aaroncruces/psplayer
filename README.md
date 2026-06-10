## psplayer

A learning project for building toward a Sony Playstation Portable handheld videogame system (PSP) music player.

## Prerequisites

Setup `pspdev` toolchain, [see docs](https://psp-dev.org/doku.php?id=tutorial:toolchain_setup).

You can use the included `pspdev.sh` helper script to build through the [pspdev](https://github.com/pspdev/pspdev) Docker image without installing the toolchain locally.

## How to build
- Clone this repo and `cd` into the repo folder.
- If you used the `docker` alternative, run:

```shell
./pspdev.sh make
```

You should see an output similar to:

```shell
psp-gcc ... -c src/main.c -o tmp/main.o
psp-gcc ... tmp/main.o ... -o tmp/psplayer.elf
psp-fixup-imports tmp/psplayer.elf
psp-prxgen tmp/psplayer.elf tmp/psplayer.prx
mksfoex -d MEMSIZE=1 'psplayer' tmp/PARAM.SFO
pack-pbp release/EBOOT.PBP tmp/PARAM.SFO NULL  \
	NULL NULL NULL  \
	NULL  tmp/psplayer.prx NULL
[0]        316 bytes | tmp/PARAM.SFO
[1]          0 bytes | NULL
[2]          0 bytes | NULL
[3]          0 bytes | NULL
[4]          0 bytes | NULL
[5]          0 bytes | NULL
[6]      86842 bytes | tmp/psplayer.prx
[7]          0 bytes | NULL
```

## VS Code

This repo includes shared VS Code configuration:

- Install the recommended extensions when VS Code prompts you.
- Run `Terminal: Run Task` and choose `PSP: sync SDK headers` once to copy PSP SDK headers from the Docker image into `.pspsdk/`.
- Use `Terminal: Run Build Task` and choose `PSP: build (Docker)` to build with `./pspdev.sh`.

The `.pspsdk/` folder is ignored by git. It is only a local header cache for IntelliSense; builds still run through Docker, so your normal host machine remains available for USB tools like psplink.

### Run and Debug buttons

Use the VS Code Run and Debug panel:

- `PPSSPP: Run psplayer` builds the project, starts the `psplayer-ppsspp` wrapper window if needed, and launches `release/EBOOT.PBP` inside it.
- `PPSSPP: reload psplayer` rebuilds the project, keeps the wrapper window alive, and restarts PPSSPP inside it.
- `PSPLink: Run psplayer` starts one managed PSPLink session, builds the project, and launches `tmp/psplayer.prx` on the PSP.
- `PSPLink: reload psplayer` rebuilds the project and sends `./psplayer.prx` into the existing `pspsh` session when you are ready to test your changes.
- `PSPLink: Debug psplayer` builds the project, starts PSPLink's GDB stub with `debug ./psplayer.prx`, and connects Dockerized `psp-gdb` to `localhost:10001`.

The Run button starts a persistent PSPLink session: it launches `usbhostfs_pc`, waits until its log says `Connected to device`, builds the project, opens a managed `pspsh`, waits for the `host0:/>` prompt, and runs `./psplayer.prx`. It does not auto-reload on save, so partial edits will not interrupt the PSP. When you are ready, run the `PSPLink: reload psplayer` task to rebuild and relaunch through the same `pspsh` session. Pressing Stop in Run and Debug triggers cleanup; you can also run the `PSPLink: stop` task to clear any leftover `pspsh` or `usbhostfs_pc` process.

## How to run

- You can either run it on an emulator like [`PPSSPP`](http://ppsspp.org/downloads.html)
- If your PSP is modded to run homebrew software (e.g. runs on Custom Firmware), you can copy paste the `release/EBOOT.PBP` file to your PSP memory card, following a path like: `PSP/GAME/<some-name-of-your-choice>/EBOOT.PBP`

End result should look similar to this:

![psp_example](./src/psp_example.jpg)

## PPSSPP on NixOS

Install PPSSPP and Xephyr in your NixOS config:

```nix
environment.systemPackages = with pkgs; [
  ppsspp
  xorg.xephyr
];
```

Apply it:

```shell
sudo nixos-rebuild switch
```

Then use the VS Code Run and Debug option `PPSSPP: Run psplayer`, or run:

```shell
./scripts/ppsspp-run.sh
```

The script builds incrementally through `./pspdev.sh make all`, starts a stable Xephyr wrapper window, and launches PPSSPP inside it. Xephyr is a nested X server, so Hyprland sees one normal fixed-size XWayland window while PPSSPP can be killed and relaunched inside it. The wrapper id defaults to `psplayer-ppsspp` and is written to `.ppsspp/window-id`.

The VS Code `PPSSPP: Run psplayer` launch uses a hold mode so VS Code can restart the app without destroying the wrapper window. If VS Code terminates that held runner, it stops the current PPSSPP process but leaves the Xephyr wrapper alive. Use the `PPSSPP: stop` task when you want to close both PPSSPP and the wrapper window. Running `./scripts/ppsspp-run.sh` manually starts or reloads PPSSPP and then returns control to your shell.

When the app exits back to PPSSPP's frontend, reload keeps the wrapper window alive and restarts PPSSPP inside it:

```shell
./scripts/ppsspp-reload.sh
```

Stop PPSSPP and the wrapper window with:

```shell
./scripts/ppsspp-stop.sh
```

Wrapper sizing can be tuned with environment variables:

```shell
PSPLAYER_PPSSPP_WINDOW_ID=psplayer-ppsspp
PSPLAYER_PPSSPP_DISPLAY=:99
PSPLAYER_PPSSPP_WIDTH=960
PSPLAYER_PPSSPP_HEIGHT=544
```

You can also pass extra PPSSPP flags with `PPSSPP_FLAGS`.

For Hyprland rules, match the wrapper id/title `psplayer-ppsspp`. That is the stable window to float, resize, move, or pin to a monitor; reload only replaces the PPSSPP process inside it.

## PSPLink on NixOS

PSPLink lets the PSP load the project directly from your PC over USB. Keep the PSP-side files on the Memory Stick and run the PC-side tools natively on NixOS so USB access is not hidden inside Docker.

### Build the PC tools

Clone PSPLinkUSB:

```shell
git clone https://github.com/pspdev/psplinkusb.git ~/gits/psplinkusb
cd ~/gits/psplinkusb
```

Build only the PC-side tools. Do not use `make all` or `make -f Makefile.tools all` unless you have a native PSP SDK installed, because those targets also build PSP-side PRX files.

```shell
nix-shell -p gcc gnumake pkg-config libusb1 readline ncurses --run 'make -C usbhostfs_pc clean all'
nix-shell -p gcc gnumake pkg-config libusb1 readline ncurses --run 'make -C pspsh clean all LIBS="-lreadline -lncurses"'
```

Install the host tools:

```shell
mkdir -p ~/.local/bin
cp usbhostfs_pc/usbhostfs_pc ~/.local/bin/
cp pspsh/pspsh ~/.local/bin/
```

Make sure `~/.local/bin` is on `PATH`:

```shell
command -v usbhostfs_pc
command -v pspsh
```

### Configure USB permissions

Add the PSPLink USB rule to your NixOS config:

```nix
services.udev.extraRules = ''
  SUBSYSTEM=="usb", ATTR{idVendor}=="054c", ATTR{idProduct}=="01c9", TAG+="uaccess", MODE="0666"
'';
```

Apply it:

```shell
sudo nixos-rebuild switch
```

Disconnect and reconnect the PSP after rebuilding the system.

### Copy PSPLink to the PSP

Copy the PSP-side PSPLink files into one folder on the Memory Stick. With Categories Lite, a development category works well:

```text
ms0:/PSP/GAME/CAT_Development/PSPLink/EBOOT.PBP
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink.ini
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/psplink_user.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbhostfs.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbgdb.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/usbkprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/scrkprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/siokprintf.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/remotejoy.prx
ms0:/PSP/GAME/CAT_Development/PSPLink/debugmenu.prx
```

Without Categories Lite, use:

```text
ms0:/PSP/GAME/PSPLink/
```

On a PSP Go internal storage setup, use `ef0:` instead of `ms0:`.

### Run through PSPLink

The easiest path is VS Code's Run and Debug panel:

1. Launch PSPLink on the PSP.
2. Connect USB, but do not enter normal USB storage mode.
3. Select `PSPLink: Run psplayer` and press Play.
4. When you want to test changes, run `Terminal: Run Task` -> `PSPLink: reload psplayer`.
5. Press Stop, or run `Terminal: Run Task` -> `PSPLink: stop`, to close `pspsh`, stop `usbhostfs_pc`, and remove this repo's PSPLink state files.

The managed session writes logs and pid files under `.psplink/`. If Play waits too long, check:

```shell
tail -f .psplink/usbhostfs_pc.log
tail -f .psplink/pspsh.log
```

For the manual two-terminal flow, build this project first:

```shell
cd /home/aaron/devel/aaron/psplayer
./pspdev.sh make clean all
```

In terminal 1:

```shell
cd /home/aaron/devel/aaron/psplayer/tmp
usbhostfs_pc
```

In terminal 2:

```shell
cd /home/aaron/devel/aaron/psplayer/tmp
pspsh
```

From the `pspsh` prompt:

```text
./psplayer.prx
```

The sample app prints to the PSP screen and exits when CROSS is pressed.

For GDB debugging, keep `usbhostfs_pc` and `pspsh` running, then start `psp-gdb` against the ELF with the Docker toolchain:

```shell
docker run --rm --network host \
  -v "$PWD:/src" \
  -w /src/tmp \
  pspdev/pspdev:latest \
  psp-gdb psplayer.elf
```

## Resources

- [hello world on psp-dev.org](https://psp-dev.org/doku.php?id=tutorial:hello_world)
- [psp dev forums c programming tutorials](http://forums.qj.net/psp-development-forum/158366-tut-beginner-c-programming-tutorials.html)
- [pspdev github page](https://github.com/pspdev)
