#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A small FAT32 disk image for tests/stick_test.c (no tools needed): an MBR, one FAT32 partition at sector 2048,
512-byte clusters (so ~140000 of them: FAT32), files in the top folder with long names; a file's clusters can be split (fragmented). Its WAVs are
16-bit ramps the test checks sample by sample.
  tests/mkfat32.py OUT.img"""
import struct, sys

SPC, RSV, NFAT, VOL = 1, 32, 2, 2048
TOTAL = VOL + 140000                                  # sectors (~70 MB: over 65525 clusters, so FAT32)
NCL = (TOTAL - VOL - RSV) // SPC                      # (a bound; the FAT is sized from it)
FATSZ = (NCL * 4 + 511) // 512 + 1
DATA = VOL + RSV + NFAT * FATSZ
img = bytearray(TOTAL * 512)
fat = [0x0FFFFFF8, 0x0FFFFFFF, 3, 4, 5, 0x0FFFFFFF]  # 0, 1, then 2-5 = the root folder (four clusters)
nxt = [6]


def alloc(n, gap_every=0):
    """n clusters; with gap_every, one cluster skipped after each gap_every (a fragmented file)"""
    out = []
    while len(out) < n:
        c = nxt[0]; nxt[0] += 1
        while len(fat) <= c: fat.append(0)
        out.append(c)
        if gap_every and len(out) % gap_every == 0: nxt[0] += 1
    for a, b in zip(out, out[1:] + [None]):
        while len(fat) <= a: fat.append(0)
        fat[a] = b if b else 0x0FFFFFFF
    return out


def put(clusters, data):
    for i, c in enumerate(clusters):
        chunk = data[i * SPC * 512:(i + 1) * SPC * 512]
        o = (DATA + (c - 2) * SPC) * 512
        img[o:o + len(chunk)] = chunk


def wav(n, ch, rate, seed):
    s = bytearray()
    for i in range(n):
        for c in range(ch):
            s += struct.pack('<h', ((i * 7 + seed + c * 1000) % 60000) - 30000)
    fmt = struct.pack('<HHIIHH', 1, ch, rate, rate * ch * 2, ch * 2, 16)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', 16) + fmt + b'LIST' + struct.pack('<I', 6) + b'abcdef' + \
        b'data' + struct.pack('<I', len(s)) + s
    return b'RIFF' + struct.pack('<I', len(body)) + body


entries = bytearray()


def lfn_sum(short):
    s = 0
    for b in short: s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
    return s


def add(long, short, data, gap_every=0, attr=0x20):
    global entries
    n = (len(data) + SPC * 512 - 1) // (SPC * 512)
    cl = alloc(max(n, 1), gap_every)
    put(cl, data)
    if long:
        u = [ord(c) for c in long] + [0]
        u += [0xFFFF] * (-len(u) % 13)
        parts = [u[i:i + 13] for i in range(0, len(u), 13)]
        for k in range(len(parts), 0, -1):
            p = parts[k - 1]
            e = bytearray(32)
            e[0] = k | (0x40 if k == len(parts) else 0)
            for j, at in enumerate([1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30]):
                struct.pack_into('<H', e, at, p[j])
            e[11] = 0x0F; e[13] = lfn_sum(short)
            entries += e
    e = bytearray(32)
    e[0:11] = short; e[11] = attr
    struct.pack_into('<HHI', e, 20, cl[0] >> 16, 0, 0)
    struct.pack_into('<H', e, 26, cl[0] & 0xFFFF)
    struct.pack_into('<I', e, 28, len(data))
    entries += e


add(None, b'README  TXT', b'not a wav')
add('Kick Long One.wav', b'KICKLO~1WAV', wav(200000, 1, 44100, 1))           # 4.5 s mono
add('snare stereo.wav', b'SNARES~1WAV', wav(30000, 2, 44100, 5))             # stereo
add(None, b'HAT22K  WAV', wav(9000, 1, 22050, 9))                             # 8.3 name only, 22 kHz
add('Frag Pad.wav', b'FRAGPA~1WAV', wav(60000, 1, 44100, 3), gap_every=12)   # every 12 clusters a gap: ~20 pieces
add('Very Frag.wav', b'VERYFR~1WAV', wav(120000, 1, 44100, 4), gap_every=1)  # 200+ pieces: refused
add('._Kick Long One.wav', b'_KICKL~1WAV', b'\0' * 4096)                     # macOS litter: skipped
e = bytearray(32); e[0] = 0xE5; e[11] = 0x20; entries += e                   # a deleted one
add('EightBit.wav', b'EIGHTB~1WAV', wav(100, 1, 44100, 0).replace(struct.pack('<HH', 2, 16), struct.pack('<HH', 2, 8), 1))
put([2, 3, 4, 5], bytes(entries))

# MBR, boot sector, FATs
struct.pack_into('<BBBBBBBBII', img, 446, 0, 0, 0, 0, 0x0C, 0, 0, 0, VOL, TOTAL - VOL)
img[510:512] = b'\x55\xaa'
b = bytearray(512)
b[0:3] = b'\xEB\x58\x90'; b[3:11] = b'MSWIN4.1'
struct.pack_into('<HBHBHHBHHHII', b, 11, 512, SPC, RSV, NFAT, 0, 0, 0xF8, 0, 63, 255, VOL, TOTAL - VOL)
struct.pack_into('<IHHI', b, 36, FATSZ, 0, 0, 2)
b[510:512] = b'\x55\xaa'
img[VOL * 512:VOL * 512 + 512] = b
f = b''.join(struct.pack('<I', v) for v in fat)
for k in range(NFAT):
    o = (VOL + RSV + k * FATSZ) * 512
    img[o:o + len(f)] = f
open(sys.argv[1], 'wb').write(img)
