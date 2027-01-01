#!/usr/bin/env python3
"""Composes and renders all sound of VERTEX. Nothing is sampled from other music.

  make_audio.py <soundfont.sf2> <work dir> <assets dir> [boot|music]

Output: menu_music.ogg (seamless loop), boot_rise.ogg, boot_hit.ogg.
Needs numpy, scipy, fluidsynth and ffmpeg. The sound font for the acoustic
instruments is MuseScore_General_Full.sf2 (MIT); everything else is synthesised here.

The loop is rendered on a ring: note tails and reverb that run over the end are
added to the beginning, so the join is exact. The file ends with a copy of the
first FADE samples, which the player cross-fades over the codec's edges.
"""
import concurrent.futures
import functools
import pathlib
import struct
import subprocess
import sys
import warnings

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

SR = 48000
BEAT = 31300                # samples, 92 BPM; shell/src/audio.hpp uses the same value
BAR = 4 * BEAT
BARS = 64
LOOP = BARS * BAR
FADE = 4096
HIT = int(2.62 * SR)        # impact in the boot animation
rng = np.random.default_rng(27)
warnings.filterwarnings("ignore", category=wavfile.WavFileWarning)

# ---- score -------------------------------------------------------------
# name: bass note, right hand (MIDI, 60 = middle C)
CH = {
    "Fmaj9": (41, [57, 60, 64, 67]), "Em7b5": (40, [55, 58, 62, 64]), "A7b9": (45, [55, 58, 61, 65]),
    "Dm9": (38, [53, 57, 60, 64]), "Cm9": (36, [58, 62, 63, 67]), "F13": (41, [57, 62, 63, 67]),
    "Bbmaj9": (46, [57, 60, 62, 65]), "Eb9#11": (39, [55, 57, 61, 65]), "Am11": (45, [55, 60, 62, 64]),
    "D7b9": (38, [54, 57, 60, 63]), "Gm9": (43, [53, 57, 58, 62]), "C9sus": (36, [53, 58, 62, 67]),
    "Ebmaj9": (39, [55, 58, 62, 65]), "Dbmaj9": (37, [53, 56, 60, 63]), "Abmaj9": (44, [55, 58, 60, 63]),
    "Bbm9": (46, [56, 60, 61, 65]), "Eb13sus": (39, [56, 60, 61, 65]), "Gbmaj9": (42, [53, 56, 58, 61]),
}
A = ["Fmaj9", "Em7b5 A7b9", "Dm9", "Cm9 F13", "Bbmaj9", "Eb9#11", "Am11 D7b9", "Gm9 C9sus"]
B = ["Bbmaj9", "Am11", "Gm9", "Fmaj9", "Ebmaj9", "Dm9", "Gm9", "C9sus"]
C = ["Dbmaj9", "Abmaj9", "Bbm9", "Eb13sus", "Dbmaj9", "Abmaj9", "Gbmaj9", "C9sus"]
FORM = [A, A, B, A, C, A, B, A]
CHORDS = []                 # (beat, length, name)
for i, bar in enumerate(b for s in FORM for b in s):
    names = bar.split()
    for k, n in enumerate(names):
        CHORDS.append((4 * i + k * 4 / len(names), 4 / len(names), n))


def chord_at(beat):
    beat %= 4 * BARS
    return next(c for c in reversed(CHORDS) if c[0] <= beat + 1e-6)[2]


# (beat in section, length, pitch)
MEL_A = [(.5, .5, 72), (1, 1.4, 76), (2.5, .5, 74), (3, 1, 72), (4.5, .5, 74), (5, 1, 76), (6, 1, 73), (7, .5, 70), (7.5, .5, 67),
         (8, 2.6, 69), (11, .5, 65), (11.5, .5, 69), (12, 1.5, 74), (13.5, .5, 75), (14, 1, 74), (15, 1, 72),
         (16.5, .5, 74), (17, 1.4, 77), (18.5, .5, 76), (19, 1, 74), (20, 1.5, 77), (21.5, .5, 75), (22, 1, 73), (23, 1, 69),
         (24, 1.5, 72), (25.5, .5, 74), (26, 1, 75), (27, 1, 72), (28, 1.5, 70), (29.5, .5, 69), (30, 2, 67)]
MEL_A2 = [(0, .5, 79), (.5, .5, 76), (1, 1.5, 72), (3, .5, 74), (3.5, .5, 76), (4, 1.5, 79), (5.5, .5, 77), (6, 1, 76), (7, 1, 73),
          (8, .5, 74), (8.5, .5, 77), (9, 2, 76), (11.5, .5, 72), (12, 1, 74), (13, .5, 75), (13.5, .5, 79), (14, 1.5, 77), (15.5, .5, 75),
          (16, 2.5, 74), (19, .5, 72), (19.5, .5, 74), (20, 1, 77), (21, .5, 75), (21.5, .5, 73), (22, 2, 69),
          (24.5, .5, 67), (25, .5, 72), (25.5, .5, 76), (26, 1, 75), (27, .5, 72), (27.5, .5, 69), (28, 1.5, 70), (29.5, .5, 74), (30, 2, 72)]
MEL_B = [(0, 1, 74), (1, .5, 72), (1.5, 1.4, 74), (3, 1, 77), (4, 1.5, 76), (5.5, .5, 72), (6, 2, 69),
         (8, 1, 70), (9, .5, 69), (9.5, 1.4, 70), (11, 1, 74), (12, 1.5, 72), (13.5, .5, 69), (14, 2, 67),
         (16, 1, 67), (17, .5, 70), (17.5, 1.4, 74), (19, 1, 77), (20, 1.5, 76), (21.5, .5, 74), (22, 2, 69),
         (24, .5, 70), (24.5, .5, 72), (25, .5, 74), (25.5, 1.5, 77), (27, 1, 74), (28, 1.5, 79), (29.5, .5, 77), (30, 2, 74)]
MEL_C = [(0, 3, 75), (3, 1, 77), (4, 3, 72), (7, 1, 70), (8, 2, 73), (10, 1, 72), (11, 1, 68), (12, 3.6, 70),
         (16, 3, 75), (19, 1, 77), (20, 3, 79), (23, 1, 75), (24, 2, 77), (26, 1, 73), (27, 1, 70), (28, 3, 72)]


def hz(m):
    return 440 * 2 ** ((m - 69) / 12)


# ---- sampled instruments -----------------------------------------------
def midi(path, program, notes, drums=False):
    """notes: (beat, length, pitch, velocity); one beat = 480 ticks = BEAT samples"""
    ch, ev = (9 if drums else 0), []
    for b, l, p, v in notes:
        t = max(0, round(b * 480))
        ev += [(t, 1, bytes([0x90 | ch, p, max(1, min(127, round(v)))])), (max(t + 10, round((b + l) * 480)), 0, bytes([0x80 | ch, p, 0]))]
    ev.sort(key=lambda e: e[:2])

    def var(n):
        out = [n & 127]
        while n := n >> 7:
            out.insert(0, n & 127 | 128)
        return bytes(out)
    data = b"\0\xff\x51\x03" + round(BEAT / SR * 1e6).to_bytes(3, "big") + bytes([0, 0xC0 | ch, program])
    last = 0
    for t, _, m in ev:
        data += var(t - last) + m
        last = t
    data += var(480 * 12) + b"\xff\x2f\0"
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(data)) + data)


def play(name, program, notes, n, drums=False, ring=True):
    m, w = WORK / f"{name}.mid", WORK / f"{name}.wav"
    midi(m, program, notes, drums)
    subprocess.run(["fluidsynth", "-ni", "-R", "0", "-C", "0", "-r", str(SR), "-g", "0.6", "-O", "float", "-T", "wav", "-F", str(w), FONT, str(m)], check=True, capture_output=True)
    x = wavfile.read(w)[1].astype(np.float64)
    return fold(x, n) if ring else np.pad(x, ((0, max(0, n - len(x))), (0, 0)))[:n]


def fold(x, n):
    out = np.zeros((n, 2))
    for i in range(0, len(x), n):
        out[:len(x[i:i + n])] += x[i:i + n]
    return out


# ---- synthesis ---------------------------------------------------------
def add(buf, at, x, ring=True):
    if x.ndim == 1:
        x = np.stack([x, x], 1)
    if ring:
        idx = (int(at) + np.arange(len(x))) % len(buf)
        buf[idx] += x
    else:
        at = int(at)
        x = x[:max(0, len(buf) - at)]
        buf[at:at + len(x)] += x


def env(n, a, r):
    a, r = int(a * SR), int(r * SR)
    e = np.ones(n)
    e[:a] = np.sin(np.linspace(0, np.pi / 2, a)) ** 2
    e[-r:] *= np.cos(np.linspace(0, np.pi / 2, r)) ** 2
    return e


@functools.lru_cache(maxsize=256)
def pad_note(m, secs, bright=1.0, attack=.7, release=1.4):
    """Warm detuned pad, additive so that it cannot alias."""
    n = int((secs + release) * SR)
    t = np.arange(n) / SR
    out = np.zeros((n, 2))
    for det, pan in ((-.055, .15), (.0, .5), (.06, .85)):
        f = hz(m + det)
        v = np.zeros(n)
        for h in range(1, 13):
            if f * h > 9000:
                break
            v += np.sin(2 * np.pi * f * h * t + rng.uniform(0, 6.28)) / h ** 1.1 * np.exp(-f * h / (900 * bright))
        v *= 1 + .12 * np.sin(2 * np.pi * (.17 + .05 * pan) * t + 6 * pan)
        out += np.stack([v * np.cos(pan * np.pi / 2), v * np.sin(pan * np.pi / 2)], 1)
    return out * env(n, attack, release)[:, None]


def bell(m, secs=1.6, index=1.4, ratio=3.0):
    t = np.arange(int(secs * SR)) / SR
    f = hz(m)
    d = np.exp(-t * 4.2 / secs)
    x = np.sin(2 * np.pi * f * t + index * np.exp(-t * 9 / secs) * np.sin(2 * np.pi * f * ratio * t)) * d
    x[:96] *= np.linspace(0, 1, 96)
    x[-480:] *= np.linspace(1, 0, 480)
    return x


def shake(g):
    n = int(.13 * SR)
    t = np.arange(n) / SR
    x = filt_lin(rng.standard_normal((n, 2)) * .5 + rng.standard_normal((n, 1)), "bandpass", (3500, 8500), 1)
    return x * (np.clip(t / .018, 0, 1) ** 2 * np.exp(-np.maximum(t - .018, 0) / .024))[:, None] * g


def lead_note(m, secs, prev=None):
    n = int((secs + .5) * SR)
    t = np.arange(n) / SR
    p = np.full(n, float(m))
    if prev:
        p += (prev - m) * np.exp(-t / .035)
    p += .10 * np.sin(2 * np.pi * 4.8 * t) * np.clip((t - .35) / .6, 0, 1)
    ph = np.cumsum(hz(p)) / SR * 2 * np.pi
    return (np.sin(ph) + .22 * np.sin(2 * ph) + .07 * np.sin(3 * ph)) * env(n, .07, .5)


def filt(x, kind, f, order=2):
    """Filter on the ring: one extra lap settles the state."""
    sos = butter(order, f, kind, fs=SR, output="sos")
    k = min(len(x), SR * 2)
    return sosfilt(sos, np.concatenate([x[-k:], x]), axis=0)[k:]


def filt_lin(x, kind, f, order=2):
    return sosfilt(butter(order, f, kind, fs=SR, output="sos"), x, axis=0)


def shelf(x, f, db):
    """Lifts everything above f, on the ring."""
    return x + filt(x, "highpass", f, 1) * (10 ** (db / 20) - 1)


def room(secs, bright):
    n = int(secs * 1.3 * SR)
    t = np.arange(n) / SR
    ir = np.zeros((n, 2))
    for lo, hi, dec, g in ((150, 600, 1.0, 1.0), (600, 2400, .85, .8), (2400, 7000, .5, .55 * bright), (7000, 14000, .28, .3 * bright)):
        ir += filt_lin(rng.standard_normal((n, 2)), "bandpass", (lo, hi)) * (np.exp(-6.9 * t / (secs * dec)) * g)[:, None]
    ir *= np.clip(t / .03, 0, 1)[:, None]
    ir = np.concatenate([np.zeros((int(.022 * SR), 2)), ir])
    return ir / np.sqrt((ir ** 2).sum(0).mean())


def reverb(x, ir, ring=True):
    n = len(x) if ring else len(x) + len(ir)
    h = np.zeros((n, 2))
    h[:len(ir)] = ir
    return np.fft.irfft(np.fft.rfft(x, n, 0) * np.fft.rfft(h, n, 0), n, 0)[:len(x)]


def echo(x, beats, fb, ring=True):
    """Ping-pong delay."""
    out, tap, d = np.zeros_like(x), x.copy(), int(beats * BEAT)
    for _ in range(6):
        tap = np.roll(tap[:, ::-1], d, 0) * fb
        if not ring:
            tap[:d] = 0
        out += tap
    return out


def rms(x):
    e = np.sqrt(np.convolve((x ** 2).mean(1), np.ones(4800) / 4800, "same")[::480])
    return np.sqrt((e[e > e.max() * .1] ** 2).mean())


def level(x, db):
    return x * 10 ** (db / 20) / rms(x)


def pan(x, p):
    return x * np.array([np.cos(p * np.pi / 2), np.sin(p * np.pi / 2)]) * np.sqrt(2)


# ---- menu music --------------------------------------------------------
def human(t, amount=.012):
    return t + abs(rng.normal(0, amount))


def music():
    on = lambda sec, *which: sec in which
    ep, bass, vib, gtr, drums = [], [], [], [], []
    shaker = np.zeros((LOOP, 2))
    for bar in range(BARS):
        s, b0 = bar // 8, bar * 4
        calm = s in (0, 7) or s == 4
        # electric piano: two-bar bossa comping, the last eighth anticipates the next bar
        hits = [(0, 1.4, 1), (1.5, 1.3, .8), (3.5, 1.2, .86)] if bar % 2 == 0 else [(1, .9, .8), (2, 1.3, .9), (3.5, 1.2, .84)]
        if calm:
            hits = [(0, 2.4, .92), (2.5, 1.3, .74)]
        half = len([c for c in CHORDS if b0 <= c[0] < b0 + 4]) == 2
        if half:
            hits = [(0, 1.4, .95), (1.5, .45, .7), (2, 1.7, .88)]
        if bar % 8 == 7:
            hits = hits[:2] + [(2, 1.9, .8)]
        for t, l, v in hits:
            name = chord_at(b0 + t + (.5 if t == 3.5 else 0))
            roll = .03 if t == 0 and calm else .006
            for k, p in enumerate(CH[name][1]):
                ep.append((human(b0 + t) + k * roll, l, p, 62 * v + rng.normal(0, 3) + (5 if k == 3 else 0)))
        # bass
        r = CH[chord_at(b0)][0]
        r2 = CH[chord_at(b0 + 2)][0]
        fifth = r + 7 if r < 43 else r - 5
        nxt = CH[chord_at(b0 + 4)][0]
        if on(s, 0) and bar < 4:
            line = [(0, 3.2, r, 74)]
        elif half:
            line = [(0, 1.4, r, 80), (1.5, .45, r, 62), (2, 1.4, r2, 78), (3.5, .45, nxt, 62)]
        elif calm:
            line = [(0, 1.9, r, 78), (2, 1.8, fifth, 66)]
        else:
            line = [(0, 1.4, r, 82), (1.5, .45, fifth, 64), (2, 1.4, fifth, 76), (3.5, .45, nxt, 64)]
        bass += [(human(b0 + t, .006), l, p, v) for t, l, p, v in line]
        # percussion: shaker, rim clave, soft kick, pedal hi-hat
        if s > 0 or bar >= 4:
            for i in range(8):
                add(shaker, human(b0 + i / 2 - .03, .008) * BEAT, shake((1, .5, .75, .55)[i % 4] * (.75 if calm else 1) * rng.uniform(.9, 1.1)))
        if not calm:
            for t in ((0, 1.5, 3) if bar % 2 == 0 else (1, 2.5)):
                drums.append((human(b0 + t, .006), .2, 37, 40 + rng.normal(0, 3)))
            for t, v in ((0, 52), (1.5, 32), (2, 46), (3.5, 32)):
                drums.append((b0 + t, .3, 36, v))
            for t in (1, 3):
                drums.append((human(b0 + t, .006), .2, 44, 38))
        if bar % 16 == 15 and s != 7:
            drums += [(b0 + 3, .2, 40, 30), (b0 + 3.5, .2, 40, 38)]
        if bar % 16 == 0 and bar:
            drums.append((b0, 3, 51, 40))
    mel = {1: (vib, MEL_A), 2: (gtr, MEL_B), 3: (vib, MEL_A2), 5: (vib, MEL_A), 6: (gtr, MEL_B)}
    for s, (dst, m) in mel.items():
        for t, l, p in m:
            dst.append((human(s * 32 + t, .014), l, p, 74 + 10 * (p - 72) / 12 + rng.normal(0, 4)))
    for t, l, p in MEL_A:                       # fifth section: the guitar answers
        if 6 <= t % 16 < 8 or 14 <= t % 16:
            gtr.append((human(5 * 32 + t + .25), l, p - 5 if (p - 5) % 12 in (0, 2, 5, 7, 9) else p - 12, 52))

    parts = {"ep": (4, ep), "bass": (32, bass), "vib": (11, vib), "gtr": (24, gtr), "drums": (40, drums)}
    with concurrent.futures.ThreadPoolExecutor() as pool:
        st = dict(zip(parts, pool.map(lambda k: play(k, parts[k][0], parts[k][1], LOOP, drums=k == "drums"), parts)))
    pads, arp, lead = np.zeros((LOOP, 2)), np.zeros((LOOP, 2)), np.zeros((LOOP, 2))
    for beat, l, name in CHORDS:
        root, v = CH[name]
        for p in [root + 12] + v:
            add(pads, beat * BEAT, pad_note(p, l * BEAT / SR, 1.25 if beat // 32 == 4 else .9))
    for s in (4, 6, 7):
        for i in range(128):
            b = s * 32 + i / 4
            if i % 8 in (1, 4):                 # holes keep it light
                continue
            v = CH[chord_at(b)][1]
            p = v[(i * 3) % 4] + 12 + (12 if i % 8 == 6 else 0)
            add(arp, b * BEAT, pan(np.stack([bell(p, 1.1, 1.0, 2.0)] * 2, 1), .5 + .28 * np.sin(i * .7)) * (.6 + .4 * np.sin(np.pi * i / 128)) * (.55 if i % 4 else .8))
    glass = np.zeros((LOOP, 2))                 # quiet synthetic octave above the vibraphone
    for t, l, p, v in vib:
        add(glass, t * BEAT, bell(p + 12, 1.3, 1.1, 2.0) * v / 90)
    prev = None
    for t, l, p in MEL_C:
        add(lead, (4 * 32 + t) * BEAT, lead_note(p, l * BEAT / SR * .97, prev))
        prev = p

    t = np.arange(LOOP) / SR
    trem = .5 + .22 * np.sin(2 * np.pi * round(3.4 * LOOP / SR) / (LOOP / SR) * t)
    st["ep"] = st["ep"].mean(1)[:, None] * np.stack([np.sqrt(trem), np.sqrt(1 - trem)], 1)
    bus = {  # gain dB, pan, reverb send, low cut, high cut, lift above 1.2 kHz in dB
        "ep": (-28.5, .5, .30, 190, 11000, 11), "bass": (-26, .5, .04, 38, 3500, 6), "vib": (-29.5, .54, .42, 300, 13000, 7), "gtr": (-27.5, .45, .34, 180, 12000, 4),
        "drums": (-31, .51, .16, 45, 9000, 0), "shaker": (-38, .53, .12, 1500, 12000, 0), "pads": (-34, .5, .45, 260, 8000, 8), "arp": (-33, .5, .6, 500, 12000, 4), "lead": (-33, .49, .55, 280, 9000, 8),
        "glass": (-36, .5, .6, 600, 14000, 3),
    }
    st |= {"pads": pads, "shaker": shaker, "glass": glass, "arp": arp + echo(arp, .75, .45), "lead": lead + .5 * echo(lead, 1.5, .35)}
    dry, send = np.zeros((LOOP, 2)), np.zeros((LOOP, 2))
    for k, (g, p, rv, lo, hi, up) in bus.items():
        x = pan(level(shelf(filt(filt(st[k], "highpass", lo), "lowpass", hi), 1200, up), g), p)
        dry += x
        send += x * rv
    mix = dry + filt(reverb(send, room(2.3, .7)), "highpass", 180)
    return master(mix, -20)


def loudness(x):
    wavfile.write(WORK / "lufs.wav", SR, x.astype(np.float32))
    o = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(WORK / "lufs.wav"), "-af", "ebur128", "-f", "null", "-"], capture_output=True, text=True).stderr
    return float(o.rsplit("I:", 1)[1].split()[0])


def master(x, lufs):
    x = x * 10 ** ((lufs + 1 - loudness(x)) / 20)
    x = np.tanh(x * 1.15) / 1.15                # gentle glue, no pumping
    return x * 10 ** ((lufs - loudness(x)) / 20)


# ---- boot sound --------------------------------------------------------
def noise_sweep(secs, f0, f1, shape):
    """Band of noise gliding from f0 to f1, built from short overlapping grains."""
    n, g = int(secs * SR), 2048
    out, w = np.zeros(n + g), np.hanning(g)
    for i in range(0, n, g // 4):
        u = i / n
        f = f0 * (f1 / f0) ** u
        X = np.fft.rfft(rng.standard_normal(g) * w)
        fr = np.fft.rfftfreq(g, 1 / SR)
        X *= np.exp(-(np.log2(np.maximum(fr, 20) / f) ** 2) / .5) / np.sqrt(f / 1000)
        out[i:i + g] += np.fft.irfft(X) * w * shape(u)
    return out[:n]


def boot():
    n_rise = HIT + int(.5 * SR)
    n_hit = int(9.5 * SR)
    rise, hit = np.zeros((n_rise, 2)), np.zeros((n_hit, 2))
    t = np.arange(HIT) / SR
    # two lights fly in from the sides and cross
    for side, start, lo, hi in ((0, .18, 380, 2600), (1, .42, 520, 3400)):
        secs = 1.5
        w = noise_sweep(secs, lo, hi, lambda u: np.sin(np.pi * u ** 1.7) ** 2)
        u = np.linspace(0, 1, len(w))
        p = np.abs(side - (.08 + .8 * u))
        tone = np.sin(2 * np.pi * np.cumsum(hz(60 + 7 * side + 12 * u ** 2)) / SR) * np.sin(np.pi * u) ** 2 * .05
        x = w / np.abs(w).max() * .17 + tone
        add(rise, start * SR, np.stack([x * np.cos(p * np.pi / 2), x * np.sin(p * np.pi / 2)], 1), False)
    # letters ignite one after the other: V E R T E X
    for i, p in enumerate((72, 77, 79, 82, 84, 86)):
        add(rise, (1.44 + .165 * i) * SR, pan(np.stack([bell(p + 12, .9, 2.0, 3.5)] * 2, 1), .2 + .12 * i) * (.035 + .009 * i), False)
    # swell into the impact
    u = t / t[-1]
    sw = np.zeros((HIT, 2))
    for p in (36, 48, 53, 58, 62, 67):
        x = pad_note(p, HIT / SR, 2.2, 1.6, .02)[:HIT]
        sw += x * (u ** 3)[:, None]
    sw *= .18 / np.abs(sw).max()
    nz = noise_sweep(1.3, 700, 7000, lambda q: q ** 3)
    sw[-len(nz):] += (nz / np.abs(nz).max() * .14)[:, None]
    sw[-400:] *= np.linspace(1, 0, 400)[:, None]
    add(rise, 0, sw, False)
    tail = rise + .55 * filt_lin(reverb(rise, room(1.8, 1.0), False), "highpass", 200)
    tail[-int(.45 * SR):] *= np.linspace(1, 0, int(.45 * SR))[:, None] ** 1.5

    # impact: sub drop, body, air, then the chord C9sus that the music resolves to F
    t = np.arange(n_hit) / SR
    f = 65.4 + 75 * np.exp(-t / .045)
    sub = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / .62)
    sub += .35 * np.tanh(2.5 * np.sin(2 * np.pi * np.cumsum(f * 2) / SR)) * np.exp(-t / .16)
    sub[:72] *= np.linspace(0, 1, 72)
    add(hit, 0, .42 * sub, False)
    click = filt_lin(rng.standard_normal((n_hit, 2)), "bandpass", (900, 6000)) * np.exp(-t / .018)[:, None]
    air = filt_lin(rng.standard_normal((n_hit, 2)), "bandpass", (2500, 9000)) * np.exp(-t / .5)[:, None]
    hit += .10 * click + .022 * air
    chord = np.zeros((n_hit, 2))
    for p, g in ((48, 1), (55, .7), (58, .8), (62, .9), (65, .8), (67, .9), (74, .5)):
        add(chord, 0, pad_note(p, 2.4, 2.6, .012, 3.2) * g, False)
    chord *= (.35 + .65 * np.exp(-t / .7))[:, None]
    hit += chord * .30 / np.abs(chord).max()
    # the VERTEX motif, then a pick-up that lands on the first bar of the music
    for b, p, g in ((0, 79, .20), (.25, 84, .16), (.5, 86, .18), (1.0, 91, .12)):
        add(hit, b * BEAT, pan(np.stack([bell(p, 2.6, 1.7, 3.0)] * 2, 1), .5 + .2 * np.sin(b * 7)) * g, False)
    pick = [(2.0, .5, 67, 54), (2.5, .5, 70, 58), (3.0, .5, 74, 62), (3.5, .5, 77, 66), (4.0, 1.6, 76, 62)]
    vib = play("pickup", 11, pick, n_hit, ring=False)
    hit += vib * .11 / np.abs(vib).max()
    hit += .5 * filt_lin(reverb(filt_lin(hit, "highpass", 160), room(3.4, 1.1), False), "highpass", 160)
    end = int(2.5 * SR)
    hit[-end:] *= np.cos(np.linspace(0, np.pi / 2, end))[:, None] ** 2

    whole = np.zeros((HIT + n_hit, 2))
    whole[:n_rise] += tail
    whole[HIT:] += hit
    g = .62 / np.abs(whole).max()
    return tail * g, hit * g


def save(name, x):
    peak = np.abs(x).max()
    assert peak < .98, (name, peak)
    w = WORK / f"{name}.wav"
    dither = (rng.random(x.shape) - rng.random(x.shape)) / 32768
    wavfile.write(w, SR, np.round((x + dither) * 32767).astype(np.int16))
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", str(w), "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", "4", str(OUT / f"{name}.ogg")], check=True)
    print(f"{name}: {len(x) / SR:.2f} s, peak {20 * np.log10(peak):.1f} dB, {loudness(x):.1f} LUFS, {(OUT / (name + '.ogg')).stat().st_size / 1e6:.2f} MB")


if __name__ == "__main__":
    FONT, WORK = sys.argv[1], pathlib.Path(sys.argv[2])
    OUT = pathlib.Path(sys.argv[3])
    WORK.mkdir(parents=True, exist_ok=True)
    if "music" not in sys.argv[4:]:
        r, h = boot()
        save("boot_rise", r)
        save("boot_hit", h)
    if "boot" not in sys.argv[4:]:
        rng = np.random.default_rng(92)
        m = music()
        save("menu_music", np.concatenate([m, m[:FADE]]))
