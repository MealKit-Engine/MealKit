# Makes the sample (sandbox) sounds: synthesizes sound effects/music in code and writes WAVs to assets/sounds/ (CC0, no external files).
#   python tools/make_sample_sounds.py                        everything the sandbox has, into samples/sandbox
#   python tools/make_sample_sounds.py <folder> <file.wav>... only these files, into another folder (the co-op sample's sounds)
# Mono 16-bit 22050 Hz. Sound effects are short (decoded into memory), music is a 16-second loop (streamed).
# Regenerating with the same script gives the same files (fixed random seed).
import math
import os
import random
import struct
import sys
import wave

RATE = 22050
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "samples", "sandbox", "assets", "sounds")
ONLY = sys.argv[2:]  # file names to write (empty: all but the co-op sample's own)
COOP_ONLY = ["announce.wav", "step_dirt_1.wav", "step_dirt_2.wav", "step_wood.wav"]
if len(sys.argv) > 1:
    if not ONLY:
        sys.exit("usage: make_sample_sounds.py [<folder> <file.wav>...]")
    ROOT = os.path.abspath(sys.argv[1])


def write(name, samples, peak=0.9):
    if name not in ONLY if ONLY else name in COOP_ONLY:
        return
    m = max(1e-9, max(abs(s) for s in samples))
    scale = peak / m
    os.makedirs(ROOT, exist_ok=True)
    path = os.path.join(ROOT, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s * scale)) * 32767)) for s in samples))
    print("wrote", os.path.relpath(path), f"{len(samples) / RATE:.2f}s")


def seconds(t):
    return int(t * RATE)


def env(i, n, attack=0.005, decay=None):
    t = i / RATE
    a = min(1.0, t / attack) if attack > 0 else 1.0
    if decay is None:
        return a
    return a * math.exp(-t / decay)


def lowpass(samples, cutoff):
    rc = 1.0 / (2 * math.pi * cutoff)
    alpha = (1.0 / RATE) / (rc + 1.0 / RATE)
    out, y = [], 0.0
    for s in samples:
        y += alpha * (s - y)
        out.append(y)
    return out


def highpass(samples, cutoff):
    low = lowpass(samples, cutoff)
    return [s - l for s, l in zip(samples, low)]


def sweep(f0, f1, length, shape=math.sin, curve=1.0):
    n = seconds(length)
    phase, out = 0.0, []
    for i in range(n):
        k = (i / n) ** curve
        f = f0 + (f1 - f0) * k
        phase += 2 * math.pi * f / RATE
        out.append(shape(phase))
    return out


def square(p):
    return 1.0 if math.sin(p) >= 0 else -1.0


def triangle(p):
    return 2.0 / math.pi * math.asin(math.sin(p))


rng = random.Random(7)


def noise(n):
    return [rng.uniform(-1, 1) for _ in range(n)]


# ---- Impact: low thud + short noise (three colors)
for k, (thump, color, length) in enumerate([(70, 1800, 0.18), (95, 2600, 0.15), (55, 1300, 0.22)], start=1):
    n = seconds(length)
    body = [math.sin(2 * math.pi * thump * (i / RATE) * (1.0 - 0.3 * i / n)) * env(i, n, 0.002, length * 0.25) for i in range(n)]
    click = lowpass(noise(n), color)
    click = [c * env(i, n, 0.001, 0.02) for i, c in enumerate(click)]
    write(f"hit_{k}.wav", [b + 0.6 * c for b, c in zip(body, click)])

# ---- Push: noise whoosh (band rises and falls)
n = seconds(0.42)
src = noise(n)
out, y = [], 0.0
for i, s in enumerate(src):
    t = i / n
    cutoff = 400 + 3200 * math.sin(math.pi * t)
    rc = 1.0 / (2 * math.pi * cutoff)
    a = (1.0 / RATE) / (rc + 1.0 / RATE)
    y += a * (s - y)
    out.append(y * math.sin(math.pi * t) ** 1.5)
write("push.wav", highpass(out, 150))

# ---- Jump: rising sine
n = seconds(0.2)
s = sweep(260, 760, 0.2, curve=0.6)
write("jump.wav", [v * env(i, n, 0.003, 0.09) for i, v in enumerate(s)])

# ---- Jump pad: wobbling spring
n = seconds(0.42)
phase, out = 0.0, []
for i in range(n):
    t = i / RATE
    f = 180 + 520 * (i / n) ** 0.5 + 40 * math.sin(2 * math.pi * 26 * t)
    phase += 2 * math.pi * f / RATE
    out.append(triangle(phase) * env(i, n, 0.004, 0.16))
write("bounce.wav", out)

# ---- Spawn: pop + two bell notes
n = seconds(0.45)
out = []
for i in range(n):
    t = i / RATE
    pop = math.sin(2 * math.pi * 440 * t * (1 + 2 * math.exp(-t / 0.01))) * math.exp(-t / 0.04)
    bell = (math.sin(2 * math.pi * 880 * t) + 0.6 * math.sin(2 * math.pi * 1320 * t)) * math.exp(-t / 0.18) * (t > 0.05)
    out.append(pop + 0.5 * bell)
write("spawn.wav", out)

# ---- Fall: descending whistle
n = seconds(0.9)
s = sweep(1300, 260, 0.9, curve=1.4)
write("fall.wav", [v * env(i, n, 0.02) * (1 - i / n) ** 0.6 for i, v in enumerate(s)], peak=0.7)

# ---- UI: press, confirm, back
n = seconds(0.05)
write("ui_click.wav", [math.sin(2 * math.pi * 1500 * i / RATE) * env(i, n, 0.001, 0.012) for i in range(n)], peak=0.6)
n = seconds(0.22)
out = []
for i in range(n):
    t = i / RATE
    f = 660 if t < 0.08 else 990
    out.append(square(2 * math.pi * f * t) * 0.5 * env(i, n, 0.002, 0.08))
write("ui_confirm.wav", lowpass(out, 4000), peak=0.6)
n = seconds(0.18)
out = []
for i in range(n):
    t = i / RATE
    f = 700 if t < 0.07 else 470
    out.append(square(2 * math.pi * f * t) * 0.5 * env(i, n, 0.002, 0.07))
write("ui_back.wav", lowpass(out, 3500), peak=0.6)

# ---- Music: 120 BPM, 8 bar (16 second) loop in three stems played together (sounds.events "music arena"): bass (triangle),
# drums (hi-hat noise), arpeggio (square). The game's tension parameter brings in drums, then the arpeggio
bpm = 120
beat = 60.0 / bpm
bars = 8
total = seconds(bars * 4 * beat)
stems = {"bass": [0.0] * total, "drums": [0.0] * total, "arp": [0.0] * total}
chords = [(57, 60, 64), (53, 57, 60), (48, 52, 55), (55, 59, 62)]  # Am F C G (MIDI)


def midi(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def add_note(music, start, length, freq, shape, volume, decay):
    s0 = seconds(start)
    n = seconds(length)
    for i in range(n):
        if s0 + i >= total:
            break
        t = i / RATE
        music[s0 + i] += shape(2 * math.pi * freq * t) * volume * env(i, n, 0.004, decay) * (1 - i / n) ** 0.3


for bar in range(bars):
    chord = chords[bar % 4]
    t0 = bar * 4 * beat
    for b in range(4):  # bass: root on every beat, an octave up on beats 2 and 4
        root = chord[0] - 24 + (12 if b % 2 else 0)
        add_note(stems["bass"], t0 + b * beat, beat * 0.9, midi(root), triangle, 0.5, beat * 0.6)
    for step in range(16):  # arpeggio: sixteenth notes
        note = chord[step % 3] + (12 if (step // 3) % 2 else 0)
        add_note(stems["arp"], t0 + step * beat / 4, beat / 4 * 0.8, midi(note), square, 0.12, beat * 0.12)
    for step in range(8):  # hi-hat: eighth notes
        s0 = seconds(t0 + step * beat / 2)
        n = seconds(0.04)
        hat = highpass(noise(n), 6000)
        for i in range(n):
            if s0 + i < total:
                stems["drums"][s0 + i] += hat[i] * 0.15 * math.exp(-i / RATE / 0.012)
# Loop seam: blends the last 10 ms with the start. Stems keep their mix levels (one shared peak scale)
fade = seconds(0.01)
for music in stems.values():
    for i in range(fade):
        a = i / fade
        music[total - fade + i] = music[total - fade + i] * (1 - a) + music[i] * a
mixed = [b + d + a for b, d, a in zip(stems["bass"], stems["drums"], stems["arp"])]
scale = 0.8 / max(max(abs(v) for v in mixed), 1e-9)
for name, music in stems.items():
    filtered = lowpass(music, 7000)
    write(f"music_{name}.wav", [v * scale for v in filtered], peak=max(abs(v) * scale for v in filtered))

# ---- Stinger: rising A major arpeggio with a held top note (round end, played on the next bar)
n = seconds(1.6)
out = [0.0] * n
for k, note in enumerate((69, 73, 76, 81)):
    s0 = seconds(k * beat / 4)
    for i in range(n - s0):
        t = i / RATE
        out[s0 + i] += (square(2 * math.pi * midi(note) * t) * 0.3 + math.sin(2 * math.pi * midi(note) * t)) * math.exp(-t / (0.9 if k == 3 else 0.25))
write("stinger.wav", lowpass(out, 5000), peak=0.8)

# ---- Splash: a slap of noise that darkens as it dies, over a low plunge (last: its noise must not shift the sounds above)
n = seconds(0.6)
spray = highpass(lowpass(noise(n), 3500), 300)
tail = lowpass(noise(n), 900)
out = [spray[i] * env(i, n, 0.004, 0.09) + 0.8 * tail[i] * env(i, n, 0.03, 0.18) for i in range(n)]
plunge = sweep(190, 70, 0.6)
write("splash.wav", [v + 0.35 * plunge[i] * env(i, n, 0.002, 0.07) for i, v in enumerate(out)], peak=0.8)

# ---- Under water: a low wash with a few bubbles, looping (the end crossfades into the start)
n, fade = seconds(5.0), seconds(0.5)
wash = lowpass(lowpass(noise(n + fade), 260), 260)
out = [4.0 * wash[i] * (0.8 + 0.2 * math.sin(2 * math.pi * 2 * i / n)) for i in range(n + fade)]
for _ in range(14):
    at, length, f0 = rng.randrange(0, n - seconds(0.2)), seconds(rng.uniform(0.04, 0.12)), rng.uniform(220, 520)
    phase = 0.0
    for i in range(length):
        phase += 2 * math.pi * f0 * (1.0 + 1.2 * i / length) / RATE
        out[at + i] += 0.16 * math.sin(phase) * math.sin(math.pi * i / length)
for i in range(fade):
    k = i / fade
    out[i] = out[i] * k + out[n + i] * (1.0 - k)
write("underwater.wav", out[:n], peak=0.6)

# ---- Announcement (co-op sample): three bells going up, the last one held. A dialogue line, so its length is how long the subtitle shows
n = seconds(2.0)
out = [0.0] * n
for k, note in enumerate((67, 72, 76)):
    s0 = seconds(k * 0.22)
    for i in range(n - s0):
        t = i / RATE
        bell = math.sin(2 * math.pi * midi(note) * t) + 0.5 * math.sin(2 * math.pi * midi(note) * 2.76 * t) * math.exp(-t / 0.12)
        out[s0 + i] += bell * math.exp(-t / (0.7 if k == 2 else 0.35)) * min(1.0, t / 0.003)
fade = seconds(0.2)
for i in range(fade):
    out[n - 1 - i] *= i / fade
write("announce.wav", out, peak=0.7)

# ---- Footsteps (co-op sample): two soft ones on dirt (a dull thud and a little grit), a harder one on wood (a knock with two short tones)
for k, (thump, grit) in enumerate([(92, 1500), (80, 1200)], start=1):
    n = seconds(0.12)
    crunch = highpass(lowpass(noise(n), grit), 200)
    thud = sweep(thump * 1.4, thump * 0.7, 0.12)
    write(f"step_dirt_{k}.wav", [0.8 * thud[i] * env(i, n, 0.003, 0.03) + crunch[i] * env(i, n, 0.004, 0.028) for i in range(n)], peak=0.5)
n = seconds(0.14)
tap = lowpass(noise(n), 3200)
out = []
for i in range(n):
    t = i / RATE
    knock = math.sin(2 * math.pi * 235 * t) * math.exp(-t / 0.03) + 0.5 * math.sin(2 * math.pi * 610 * t) * math.exp(-t / 0.014)
    out.append((knock * min(1.0, t / 0.001) + 0.9 * tap[i] * env(i, n, 0.001, 0.006)) * (1 - i / n))
write("step_wood.wav", out, peak=0.55)

# ---- Engine: the firing of a small motor, one second that loops exactly (whole periods). The game raises its pitch with the speed
n = seconds(1.0)
out = []
for i in range(n):
    t = i / n
    fire = (t * 48) % 1.0  # 48 firings, every second one a little weaker
    strong = 1.0 if int(t * 48) % 2 == 0 else 0.75
    out.append(strong * math.exp(-5.0 * fire) * math.sin(2 * math.pi * 3 * fire) + 0.25 * math.sin(2 * math.pi * 24 * t))
write("engine.wav", lowpass(out, 1800), peak=0.7)

# ---- Breaking (sandbox): a crack, then bits knocking on each other, fewer and quieter. Its own random numbers, so the sounds above stay as they are
rng = random.Random(11)
n = seconds(0.9)
crack = highpass(lowpass(noise(n), 3800), 160)
out = [1.3 * crack[i] * env(i, n, 0.001, 0.05) for i in range(n)]
for _ in range(26):
    at, f0, loud = seconds(0.02 + 0.6 * rng.random() ** 1.6), rng.uniform(180, 900), rng.uniform(0.15, 0.5)
    fall = 1 - at / n
    for i in range(min(seconds(0.07), n - at)):
        t = i / RATE
        out[at + i] += loud * fall * (math.sin(2 * math.pi * f0 * t) + 0.5 * math.sin(2 * math.pi * f0 * 2.3 * t)) * math.exp(-t / 0.012)
for i in range(seconds(0.1)):
    out[n - 1 - i] *= i / seconds(0.1)
write("break.wav", out, peak=0.85)
