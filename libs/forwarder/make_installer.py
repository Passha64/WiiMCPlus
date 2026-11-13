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

The logo shown by the installer (152x32 PNG, 5134 bytes at 0x802b8ca0,
also followed by its size word) is replaced the same way with
installer/logo.png, found next to this script, if that file exists.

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
LOGO_FILE_OFFSET = 0x2B4DA0      # the old 152x32 logo (PNG)
OLD_LOGO_SIZE = 5134
LOGO_SIZE_WORD_OFFSET = 0x2B61AE # right after it (not aligned)
LOGO_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "installer", "logo.png")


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


def png_size(png):
    """Width and height of a PNG (from its IHDR chunk)."""
    if png[:8] != b"\x89PNG\r\n\x1a\n" or png[12:16] != b"IHDR":
        fail("installer/logo.png is not a PNG")
    return struct.unpack(">II", png[16:24])


def replace_logo(installer):
    """Write installer/logo.png over the old logo, if the file is there."""
    if not os.path.exists(LOGO_FILE):
        print("logo: installer/logo.png not found, old logo kept")
        return
    old = bytes(installer[LOGO_FILE_OFFSET:LOGO_FILE_OFFSET + OLD_LOGO_SIZE])
    word = struct.unpack(">I", installer[LOGO_SIZE_WORD_OFFSET:LOGO_SIZE_WORD_OFFSET + 4])[0]
    if png_size(old) != (152, 32) or not old.endswith(b"IEND\xaeB`\x82") or word != OLD_LOGO_SIZE:
        fail("the old logo is not where expected")
    logo = open(LOGO_FILE, "rb").read()
    if png_size(logo) != (152, 32):
        fail("installer/logo.png must be 152x32 pixels, like the old logo")
    if len(logo) > OLD_LOGO_SIZE:
        fail(f"installer/logo.png is {len(logo) - OLD_LOGO_SIZE} bytes too large")
    installer[LOGO_FILE_OFFSET:LOGO_FILE_OFFSET + OLD_LOGO_SIZE] = logo + bytes(OLD_LOGO_SIZE - len(logo))
    installer[LOGO_SIZE_WORD_OFFSET:LOGO_SIZE_WORD_OFFSET + 4] = struct.pack(">I", len(logo))
    print(f"logo: new logo inside ({len(logo)} bytes)")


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
    replace_logo(installer)
    open(out, "wb").write(installer)
    print(f"written {out}: new WAD inside, size word {len(wad)}")


if __name__ == "__main__":
    main()
