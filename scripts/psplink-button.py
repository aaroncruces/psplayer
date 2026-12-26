#!/usr/bin/env python3
"""Send one button tap to the PSPlayer USB test build or to RemoteJoy."""

import argparse
import os
import socket
import struct
import time


BUTTONS = {
    "select": 0x0001, "start": 0x0008, "up": 0x0010, "right": 0x0020,
    "down": 0x0040, "left": 0x0080, "l": 0x0100, "r": 0x0200,
    "triangle": 0x1000, "circle": 0x2000, "cross": 0x4000, "square": 0x8000,
}

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("button", choices=BUTTONS)
parser.add_argument("--usb", action="store_true", help="Use PSPlayer's test PRX on channel 5")
args = parser.parse_args()

mask = BUTTONS[args.button]
base_port = int(os.getenv("PSPLINK_SHELL_PORT", "10000"))
if args.usb:
    # The low four bits identify the PSP button. The high four distinguish
    # the request (A) from the response (B), so an echo cannot pass.
    index = mask.bit_length() - 1
    try:
        with socket.create_connection(("127.0.0.1", base_port + 5), timeout=2) as client:
            client.sendall(bytes([0xA0 | index]))
            if client.recv(1) != bytes([0xB0 | index]):
                parser.exit(1, "Missing or unexpected PSPlayer button receipt.\n")
    except OSError as error:
        parser.exit(1, f"USB tap unconfirmed ({error}). Start 'PSPLink: Run with USB input'.\n")
    print(f"PSPlayer acknowledged {args.button} in a controller sample.")
    parser.exit()

# PSPLinkUSB tools/remotejoy/remotejoy.h defines a little-endian JoyEvent
# with three fields. The button remains held until the release event arrives.
down = struct.pack("<III", 0x909ACCEF, 1, mask)
up = struct.pack("<III", 0x909ACCEF, 2, mask)
try:
    with socket.create_connection(("127.0.0.1", base_port + 4), timeout=2) as client:
        client.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        try:
            client.sendall(down)
            time.sleep(0.12)
        finally:
            client.sendall(up)
except OSError as error:
    parser.exit(1, f"RemoteJoy: {error}. Start 'PSPLink: Run with RemoteJoy' first.\n")
print(f"Sent {args.button} to the local PSPLink bridge. Check the PSP for the result.")
