#!/usr/bin/env python3
"""
make_installer.py - puts the WiiMC+ channel (WAD) inside Tantric's 2013
"WiiMC Channel Installer", in place of the old channel.

    python3 make_installer.py installer-boot.dol WiiMC+.wad new-boot.dol

The installer (HBC app, boot.dol of 3002336 bytes) carries the old WAD as
one block of data, right at the start of its data section (0x800c0fc0),
followed by a 32-bit word with its size (0x80280600, the usual layout of
a file built into a program). The code finds the WAD only through those
two places, and reads the title ID from the WAD itself (no "WIMC" in the
code). So the new WAD is written over the old one, the rest of the old
space is filled with zeros and the size word is updated. Nothing else
moves, which is why the new WAD must not be larger than the old one
(1832512 bytes); make_wad.py keeps the channel program small for this.

The pictures of the installer (background, buttons, message box, logo,
waiting wheel: PNGs each followed by its size word, list IMAGES) are
replaced the same way with the files of installer/ next to this script.

Only standard Python 3 is needed. Every check stops the script before
writing anything.
"""

import hashlib
import os
import struct
import sys

INSTALLER_SIZE = 3002336
DATA_FILE_OFFSET = 0xBD0C0       # file offset of data section 7
DATA_ADDRESS = 0x800C0FC0        # its address in memory = where the WAD starts
OLD_WAD_SIZE = 1832512           # 0x1BF640
SIZE_WORD_ADDRESS = 0x80280600   # right after the old WAD
OLD_TITLE_ID = bytes.fromhex("0001000157494d43")  # 00010001-WIMC
# The pictures of the installer (PNG, each followed by its size word), replaced
# by the files of installer/ with the same name if they are there ("Wii nera",
# 1.1.0: made by installer/make_images.py). The mouse pointers stay.
IMAGES = [  # file, file offset, old size, width, height
    ("background.png", 0x283960, 190163, 640, 480),
    ("button.png", 0x2B2040, 2061, 232, 44),
    ("button_over.png", 0x2B2860, 2112, 232, 44),
    ("box.png", 0x2B30C0, 7363, 556, 244),
    ("logo.png", 0x2B4DA0, 5134, 152, 32),
    ("throbber.png", 0x2B88A0, 3477, 48, 48),
]
IMAGE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "installer")


def fail(msg):
    sys.exit("stopped: " + msg)


def wad_title_id(wad):
    """Title ID from the TMD of a WAD (header, certificates, ticket, TMD)."""
    align = lambda x: (x + 63) & ~63
    hs, typ, ver, cs, crl, tks, tmds, ds, fs = struct.unpack(">IHHIIIIII", wad[:32])
    if hs != 32 or typ not in (0x4973, 0x6962):
        fail("not a WAD file")
    tmd = align(hs) + align(cs) + align(crl) + align(tks)
    return wad[tmd + 0x18C:tmd + 0x194]


def png_size(png, name):
    """Width and height of a PNG (from its IHDR chunk)."""
    if png[:8] != b"\x89PNG\r\n\x1a\n" or png[12:16] != b"IHDR":
        fail(f"{name} is not a PNG")
    return struct.unpack(">II", png[16:24])


def replace_images(installer):
    """Write the files of installer/ over the old pictures (same size in
    pixels, not more bytes; RGBA, the installer does not read palettes)."""
    for name, off, old_size, w, h in IMAGES:
        path = os.path.join(IMAGE_DIR, name)
        if not os.path.exists(path):
            print(f"{name}: not found, old picture kept")
            continue
        old = bytes(installer[off:off + old_size])
        word = struct.unpack(">I", installer[off + old_size:off + old_size + 4])[0]
        if png_size(old, "old " + name) != (w, h) or not old.endswith(b"IEND\xaeB`\x82") or word != old_size:
            fail(f"the old {name} is not where expected")
        new = open(path, "rb").read()
        if png_size(new, name) != (w, h):
            fail(f"installer/{name} must be {w}x{h} pixels, like the old picture")
        if new[25] != 6:
            fail(f"installer/{name} must be RGBA (colour type 6): the installer does not read palettes")
        if len(new) > old_size:
            fail(f"installer/{name} is {len(new) - old_size} bytes too large")
        installer[off:off + old_size] = new + bytes(old_size - len(new))
        installer[off + old_size:off + old_size + 4] = struct.pack(">I", len(new))
        print(f"{name}: new picture inside ({len(new)} of {old_size} bytes)")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    installer = bytearray(open(sys.argv[1], "rb").read())
    wad = open(sys.argv[2], "rb").read()
    out = sys.argv[3]

    # the installer must be exactly Tantric's 2013 one
    if len(installer) != INSTALLER_SIZE:
        fail(f"the installer is {len(installer)} bytes, expected {INSTALLER_SIZE}")
    data_start = struct.unpack(">I", installer[72 + 7 * 4:72 + 8 * 4])[0]
    data_pos = struct.unpack(">I", installer[7 * 4:8 * 4])[0]
    if data_start != DATA_ADDRESS or data_pos != DATA_FILE_OFFSET:
        fail("unexpected layout: not the 2013 WiiMC Channel Installer")
    size_off = DATA_FILE_OFFSET + (SIZE_WORD_ADDRESS - DATA_ADDRESS)
    if struct.unpack(">I", installer[size_off:size_off + 4])[0] != OLD_WAD_SIZE:
        fail("the size word is not where expected")
    old_wad = bytes(installer[DATA_FILE_OFFSET:DATA_FILE_OFFSET + OLD_WAD_SIZE])
    if wad_title_id(old_wad) != OLD_TITLE_ID:
        fail("the WAD inside the installer is not the old WiiMC channel")
    print(f"installer: OK (sha1 {hashlib.sha1(installer).hexdigest()})")

    # the new WAD
    tid = wad_title_id(wad)
    print(f"new WAD: {len(wad)} bytes, title {tid[:4].hex()}-{tid[4:].hex()} "
          f"({tid[4:].decode('latin-1')}), room {OLD_WAD_SIZE} bytes")
    if tid == OLD_TITLE_ID:
        fail("the new WAD still has the old title ID WIMC")
    if len(wad) > OLD_WAD_SIZE:
        fail(f"the new WAD is {len(wad) - OLD_WAD_SIZE} bytes too large")

    installer[DATA_FILE_OFFSET:DATA_FILE_OFFSET + OLD_WAD_SIZE] = wad + bytes(OLD_WAD_SIZE - len(wad))
    installer[size_off:size_off + 4] = struct.pack(">I", len(wad))
    replace_images(installer)
    open(out, "wb").write(installer)
    print(f"written {out}: new WAD inside, size word {len(wad)}")


if __name__ == "__main__":
    main()
