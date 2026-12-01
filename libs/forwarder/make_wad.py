#!/usr/bin/env python3
"""
make_wad.py - builds the WiiMC+ channel (WAD) from the 2013 WiiMC channel.

Run it on your own computer (Mac, Windows or Linux), with Python 3.10 or
later and libWiiPy:

    pip install libWiiPy
    python3 make_wad.py vecchio-canale-wiimc.wad boot.dol WiiMC+.wad
    python3 make_wad.py vecchio-canale-wiimc.wad boot.dol WiiMC+.wad banner.bin
    python3 make_wad.py --extract-banner vecchio-canale-wiimc.wad banner-old.bin

What it does:
  1. loads the old channel (title 00010001-WIMC): content 0 is the banner,
     content 1 (boot index) the loader of the Wii Menu, content 2 the
     program that finds and starts apps/wiimc/boot.dol;
  2. prints what it finds, so a surprise is visible before anything else;
  3. replaces content 2 with the new channel program (libs/forwarder/boot.dol,
     see docs/FORWARDER.md), keeping banner and loader;
  4. gives the channel its own title ID, 00010001-WMCP, so it lives next to
     the old one instead of replacing it;
  5. writes the new WAD (fakesigned), to be put inside Tantric's installer
     with make_installer.py (or installed with a WAD manager).

Banner (picture, icon and name of the channel in the Wii Menu): it is
content 0, stored encrypted in the WAD. --extract-banner writes it out
decrypted (the file opening.bnr of the channel), so it can be edited;
the edited file, given as fourth argument, replaces content 0. Without
it the old banner is kept.
"""

import struct
import sys

try:
    import libWiiPy
except ImportError:
    sys.exit("libWiiPy is missing: pip install libWiiPy")

import os
# 00010001-WMCP ("WiiMC Plus"); the test channel (fix302) is 00010001-WMCT:
# WIIMC_TITLE_ID=00010001574D4354, so it lives next to the real one
NEW_TITLE_ID = os.environ.get("WIIMC_TITLE_ID", "00010001574D4350")
OLD_TITLE_ID = "0001000157494d43"   # 00010001-WIMC, the 2013 channel
PROGRAM_INDEX = 2                    # content with the program in the old channel
BANNER_INDEX = 0                     # content with the banner (opening.bnr)
INSTALLER_ROOM = 1832512             # size of the old WAD inside Tantric's installer


def dol_sections(data):
    """Returns (entry point, [(start, end)]) if data looks like a .dol, else None."""
    if len(data) < 0x100:
        return None
    pos = struct.unpack(">18I", data[0:72])
    addr = struct.unpack(">18I", data[72:144])
    size = struct.unpack(">18I", data[144:216])
    entry = struct.unpack(">I", data[0xE0:0xE4])[0]
    sections = []
    for i in range(18):
        if not size[i]:
            continue
        if not (0x80000000 <= addr[i] < 0x81800000) or pos[i] + size[i] > len(data):
            return None
        sections.append((addr[i], addr[i] + size[i]))
    if not sections or not (0x80000000 <= entry < 0x81800000):
        return None
    return entry, sections


def describe(name, data):
    info = dol_sections(data)
    if not info:
        print(f"  {name}: {len(data)} bytes, not a .dol")
        return
    entry, sections = info
    low = min(s for s, _ in sections)
    high = max(e for _, e in sections)
    print(f"  {name}: {len(data)} bytes, .dol from {low:08x} to {high:08x}, entry {entry:08x}")


def is_banner(data):
    """True if data looks like a channel's opening.bnr (IMET header at 0x80)."""
    return len(data) > 0x100 and data[0x80:0x84] == b"IMET"


def load_old_channel(path):
    title = libWiiPy.title.Title()
    title.load_wad(open(path, "rb").read())
    tid = title.tmd.title_id
    print(f"old channel: title {tid}, IOS {title.tmd.ios_tid}, "
          f"boot index {title.tmd.boot_index}, {title.tmd.num_contents} contents")
    if tid.lower() != OLD_TITLE_ID:
        sys.exit(f"this is not the 2013 WiiMC channel ({OLD_TITLE_ID}): stopped")
    return title


def extract_banner(old_wad, out):
    title = load_old_channel(old_wad)
    banner = title.get_content_by_index(BANNER_INDEX)
    if not is_banner(banner):
        sys.exit(f"content {BANNER_INDEX} is not a banner: stopped")
    open(out, "wb").write(banner)
    print(f"written {out}: banner, {len(banner)} bytes")


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--extract-banner":
        extract_banner(sys.argv[2], sys.argv[3])
        return
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    old_wad, new_dol, out_wad = sys.argv[1:4]
    new_banner = sys.argv[4] if len(sys.argv) == 5 else None

    title = load_old_channel(old_wad)

    for i in range(title.tmd.num_contents):
        describe(f"content {i}", title.get_content_by_index(i))

    program = open(new_dol, "rb").read()
    print("new program:")
    describe("boot.dol", program)
    if not dol_sections(program):
        sys.exit("the new program is not a .dol: stopped")
    if not dol_sections(title.get_content_by_index(PROGRAM_INDEX)):
        sys.exit(f"content {PROGRAM_INDEX} of the old channel is not a .dol: stopped")

    banner = None
    if new_banner:
        banner = open(new_banner, "rb").read()
        if not is_banner(banner):
            sys.exit(f"{new_banner} is not a banner (no IMET header): stopped")
        print(f"new banner: {len(banner)} bytes "
              f"(old {len(title.get_content_by_index(BANNER_INDEX))})")

    old_size = len(title.dump_wad())
    title.set_content(program, PROGRAM_INDEX)
    if banner:
        title.set_content(banner, BANNER_INDEX)
    title.set_title_id(NEW_TITLE_ID)
    title.fakesign()
    wad = title.dump_wad()
    open(out_wad, "wb").write(wad)
    replaced = f"contents {BANNER_INDEX} and {PROGRAM_INDEX}" if banner else f"content {PROGRAM_INDEX}"
    print(f"written {out_wad}: title {NEW_TITLE_ID[:8]}-{bytes.fromhex(NEW_TITLE_ID[8:]).decode()}, {replaced} replaced, "
          f"{len(wad)} bytes (old {old_size}, room in the installer {INSTALLER_ROOM})")
    if len(wad) > INSTALLER_ROOM:
        print("WARNING: larger than the old channel: it does not fit in Tantric's "
              "installer (make_installer.py will refuse it)")


if __name__ == "__main__":
    main()
