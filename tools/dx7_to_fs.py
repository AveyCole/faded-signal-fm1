#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Faded Signal for FM-1: approximate a DX7 32-voice cartridge (.syx) as Faded Signal FM presets.
   python3 tools/dx7_to_fs.py CART.syx

Faded Signal's FM is two operators per oscillator, the DX7's six: each voice is reduced to its main pair, the
loudest carrier (by the algorithm) and the operator above it as the modulator. RATIO is the modulator's frequency
over the carrier's (snapped to Faded Signal's 0.5 .. 9), FM AMT the modulator's level, ATK / DECAY / SUS / REL the
carrier's envelope, DETUNE the operators' detune. The rest (filter open, a little chorus, tape) is Faded Signal's
own taste. Prints C lines for faded.c's PRESET table."""
import sys

# DX7 algorithms: the carriers (operator numbers 1..6)
CARRIERS = {1: [1, 3], 2: [1, 3], 3: [1, 4], 4: [1, 4], 5: [1, 3, 5], 6: [1, 3, 5], 7: [1, 3], 8: [1, 3], 9: [1, 3],
            10: [1, 4], 11: [1, 4], 12: [1, 3], 13: [1, 3], 14: [1, 3], 15: [1, 3], 16: [1], 17: [1], 18: [1],
            19: [1, 4, 5], 20: [1, 2, 4], 21: [1, 2, 4, 5], 22: [1, 3, 4, 5], 23: [1, 2, 4, 5], 24: [1, 2, 3, 4, 5],
            25: [1, 2, 3, 4, 5], 26: [1, 2, 4], 27: [1, 2, 4], 28: [1, 3, 6], 29: [1, 2, 3, 5], 30: [1, 2, 3, 6],
            31: [1, 2, 3, 4, 5], 32: [1, 2, 3, 4, 5, 6]}
RATIOS = [0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 5, 6, 7, 9]   # fs_dsp.h FS_FM_RATIO


def voices(data):
    i = data.find(b"\xf0\x43")
    if i < 0 or data[i + 3] != 0x09:
        raise SystemExit("not a DX7 32-voice bulk dump")
    body = data[i + 6:i + 6 + 4096]
    for v in range(32):
        p = body[v * 128:(v + 1) * 128]
        ops = {}
        for k in range(6):                           # packed: operator 6 first
            o = p[k * 17:(k + 1) * 17]
            ops[6 - k] = dict(rates=list(o[0:4]), levels=list(o[4:8]), det=(o[12] >> 3) & 15, ol=o[14],
                              fixed=o[15] & 1, coarse=(o[15] >> 1) & 31, fine=o[16])
        yield dict(name=p[118:128].decode("ascii", "replace").strip(), algo=(p[110] & 31) + 1,
                   fb=p[111] & 7, ops=ops)


def freq(op):
    return 1.0 if op["fixed"] else (op["coarse"] or 0.5) * (1 + op["fine"] / 100.0)


def rate_to_time(r):                                 # 0..99 (99 fastest) -> Faded Signal's 0..127 (0 fastest)
    return max(0, min(127, round((99 - r) * 1.28)))


def convert(v):
    ops = v["ops"]
    cars = CARRIERS[v["algo"]]
    c = max(cars, key=lambda n: ops[n]["ol"])
    m = c + 1 if c + 1 <= 6 and c + 1 not in cars else max((n for n in ops if n not in cars), key=lambda n: ops[n]["ol"], default=None)
    car = ops[c]
    if m is None:
        ratio, amt = 1.0, 0
    else:
        ratio = freq(ops[m]) / freq(car)
        amt = round(ops[m]["ol"] ** 2 / 99 ** 2 * 127)   # the level is a log scale: louder high up
    amt = min(127, amt + v["fb"] * 4)
    ri = min(range(len(RATIOS)), key=lambda i: abs(RATIOS[i] - ratio))
    wave = round((ri + 0.5) * 128 / 12)
    r1, r2, r3, r4 = car["rates"]
    l1, l2, l3, l4 = car["levels"]
    atk = rate_to_time(r1)
    dec = max(10, rate_to_time(min(r2, r3)))
    sus = round(l3 * 127 / 99)
    rel = rate_to_time(r4)
    det = min(127, 20 + abs(car["det"] - 7) * 12 + (abs(ops[m]["det"] - 7) * 6 if m else 0))
    # wave det cut reso fm att rel wob age spc sub chor sus dec
    p = [wave, det, 118, 4, amt, atk, rel, 45, 40, 60, 0, 70, sus, dec]
    return v["name"], p, ratio


if __name__ == "__main__":
    for v in voices(open(sys.argv[1], "rb").read()):
        name, p, ratio = convert(v)
        print(f'    {{"{name.upper()}", {{{", ".join(str(x) for x in p)}}}, 84, 1}},   /* algo {v["algo"]}, ratio {ratio:.2f} */')
