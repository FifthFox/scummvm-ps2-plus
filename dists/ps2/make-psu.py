#!/usr/bin/env python3
# ScummVM-PS2+ - make-psu.py
#
# Packages a SCUMM-<device>.elf as an OPL style app folder and writes it as
# a .psu (EMS memory card export) file, to paste into APPS/ on the device
# with uLaunchELF:
#
#   SCUMMVM-<DEVICE>/
#     icon.sys      BIOS browser title + icon (same icon as mc0:ScummVM/)
#     scummvm.icn   3D icon, decoded from backends/platform/ps2/icon.cpp
#     title.cfg     OPL app entry (title=, boot=)
#     SCUMM-<DEVICE>.elf
#     ScummVM.ini   empty: gives this device its own game list and settings
#
# usage: make-psu.py <elf> <device-label> <out.psu>
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 3 of the License, or (at your option)
# any later version. See COPYING.

import datetime
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ICON_CPP = os.path.join(HERE, '..', '..', 'backends', 'platform', 'ps2', 'icon.cpp')


def icn_data():
    """Decode the RLE icon in icon.cpp exactly like PS2Icon::decompressData."""
    src = open(ICON_CPP).read()
    body = src[src.index('_rleIcoData'):]
    body = body[body.index('{') + 1:body.index('};')]
    raw = bytes(int(b, 16) for b in re.findall(r'0x([0-9A-Fa-f]{2})', body))
    rle = struct.unpack('<%dH' % (len(raw) // 2), raw)
    size, pos, out = rle[0], 1, []
    while len(out) < size:
        n = rle[pos]; pos += 1
        out += [0x7FFF] * n
        n = rle[pos]; pos += 1
        out += rle[pos:pos + n]; pos += n
    assert len(out) == size
    return struct.pack('<%dH' % size, *out)


def sjis(text):
    """ASCII -> full-width Shift-JIS, as the BIOS browser title expects."""
    special = {' ': 0x8140, '.': 0x8144, ',': 0x8143, ':': 0x8146, '-': 0x817C,
               '+': 0x817B, '(': 0x8169, ')': 0x816A, '/': 0x815E, '!': 0x8149,
               '&': 0x8195, "'": 0x8166}
    out = b''
    for c in text:
        if 'A' <= c <= 'Z':
            v = 0x8260 + ord(c) - ord('A')
        elif 'a' <= c <= 'z':
            v = 0x8281 + ord(c) - ord('a')
        elif '0' <= c <= '9':
            v = 0x824F + ord(c) - ord('0')
        else:
            v = special[c]
        out += struct.pack('>H', v)
    return out


def icon_sys(line1, line2, icn_name):
    """964-byte icon.sys, same colours and lights as PS2Icon::setup."""
    t1, t2 = sjis(line1), sjis(line2)
    title = (t1 + t2).ljust(68, b'\0')
    assert len(t1 + t2) < 68
    d = b'PS2D' + struct.pack('<HHI', 0, len(t1), 0) + struct.pack('<I', 0x10)
    for c in ((68, 23, 116, 0), (255, 255, 255, 0), (255, 255, 255, 0), (68, 23, 116, 0)):
        d += struct.pack('<4i', *c)
    for v in ((0.5, 0.5, 0.5, 0.0), (0.0, -0.4, -0.1, 0.0), (-0.5, -0.5, 0.5, 0.0)):
        d += struct.pack('<4f', *v)
    for v in ((0.3, 0.3, 0.3, 0.0), (0.4, 0.4, 0.4, 0.0), (0.5, 0.5, 0.5, 0.0)):
        d += struct.pack('<4f', *v)
    d += struct.pack('<4f', 0.5, 0.5, 0.5, 0.0)
    d += title
    for _ in range(3):
        d += icn_name.encode().ljust(64, b'\0')
    d += b'\0' * 512
    assert len(d) == 964
    return d


def mc_time():
    # memory card timestamps are Japan time (UTC+9)
    t = datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(hours=9)
    return struct.pack('<BBBBBBH', 0, t.second, t.minute, t.hour, t.day, t.month, t.year)


def entry(mode, length, name):
    ts = mc_time()
    h = struct.pack('<HHI', mode, 0, length) + ts + struct.pack('<II', 0, 0) + ts
    h += struct.pack('<I', 0) + b'\0' * 28
    h += name.encode().ljust(32, b'\0')
    h += b'\0' * 416
    assert len(h) == 512
    return h


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__ or 'usage: make-psu.py <elf> <device-label> <out.psu>')
    elf, label, out = sys.argv[1:]
    elf_name = os.path.basename(elf)
    folder = 'SCUMMVM-' + label.upper()
    files = [
        ('icon.sys', icon_sys('ScummVM-PS2+', label, 'scummvm.icn')),
        ('scummvm.icn', icn_data()),
        ('title.cfg', ('title=ScummVM-PS2+ (%s)\nboot=%s\n' % (label, elf_name)).encode()),
        (elf_name, open(elf, 'rb').read()),
        ('ScummVM.ini', b''),
    ]
    for name, _ in files:
        assert len(name) < 32
    psu = entry(0x8427, len(files) + 2, folder)
    psu += entry(0x8427, 0, '.') + entry(0xA426, 0, '..')
    for name, data in files:
        psu += entry(0x8497, len(data), name)
        psu += data + b'\0' * (-len(data) % 1024)
    open(out, 'wb').write(psu)
    print('%s: %s, %d files, %d bytes' % (out, folder, len(files), len(psu)))


if __name__ == '__main__':
    main()
