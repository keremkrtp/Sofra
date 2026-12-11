# Gecici sesleri uretir (Saved/PlaceholderAudio). Sesci gercek dosyalari verene kadar yer tutar.
# Calistirma: python Scripts/make_placeholder_audio.py   (sonra Scripts\run_assets.bat ile iceri alinir)
import math
import os
import random
import struct
import wave

RATE = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "PlaceholderAudio")


def write(name, samples):
    os.makedirs(OUT, exist_ok=True)
    peak = max(abs(s) for s in samples) or 1.0
    data = b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s / peak * 0.85)) * 32767)) for s in samples)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(data)
    print("yazildi", name, round(len(samples) / RATE, 2), "sn")


def music_loop(seconds=16):
    # Butun frekanslar ve LFO'lar 16 saniyeye tam sigar: dongu ek yerinde tiklamaz.
    # Agirlik 220-660 Hz'de: laptop hoparloru 150 Hz altini vermez, eski surum (55-110 Hz) laptopta duyulmuyordu.
    partials = [(110.0, 0.5, 0.0625), (220.0, 1.0, 0.125), (329.625, 0.6, 0.1875), (440.0, 0.45, 0.25), (466.125, 0.18, 0.3125), (659.25, 0.2, 0.125), (880.0, 0.08, 0.1875)]
    out = []
    for i in range(RATE * seconds):
        t = i / RATE
        s = 0.0
        for freq, amp, lfo in partials:
            swell = 0.6 + 0.4 * math.sin(2 * math.pi * lfo * t + freq)
            s += amp * swell * math.sin(2 * math.pi * freq * t)
        out.append(s)
    return out


def bell(seconds=3.0):
    base = 640.0
    partials = [(0.56, 1.0, 1.1), (0.92, 0.7, 1.6), (1.19, 0.9, 2.0), (1.71, 0.5, 2.8), (2.0, 0.6, 3.2), (2.74, 0.35, 4.5), (3.76, 0.2, 6.0)]
    out = []
    for i in range(int(RATE * seconds)):
        t = i / RATE
        attack = min(1.0, t / 0.002)
        s = sum(amp * math.exp(-decay * t) * math.sin(2 * math.pi * base * ratio * t) for ratio, amp, decay in partials)
        out.append(attack * s)
    return out


def snuff(seconds=0.45):
    rnd = random.Random(7)
    out = []
    low = 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        low += 0.12 * (rnd.uniform(-1, 1) - low)
        env = min(1.0, t / 0.01) * math.exp(-11 * t)
        out.append(low * env)
    return out


def footstep(seconds=0.32):
    # Tas zeminde agir adim: tok vurus + govde + kisa tikirti.
    rnd = random.Random(3)
    out = []
    lp = 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        thud = math.sin(2 * math.pi * (70 + 110 * math.exp(-40 * t)) * t) * math.exp(-22 * t)
        body = 0.6 * math.sin(2 * math.pi * 240 * t) * math.exp(-45 * t)
        lp += 0.35 * (rnd.uniform(-1, 1) - lp)
        click = 0.5 * lp * math.exp(-90 * t)
        out.append(min(1.0, t / 0.002) * (thud + body + click))
    return out


def heartbeat(seconds=0.85):
    # Dongu: iki vurus, sonu sessiz. Ust harmonik laptop hoparlorunde duyulsun diye.
    out = []
    for i in range(int(RATE * seconds)):
        t = i / RATE
        s = 0.0
        for start, amp in ((0.0, 1.0), (0.26, 0.7)):
            u = t - start
            if u >= 0:
                f = 55 + 70 * math.exp(-30 * u)
                tone = math.sin(2 * math.pi * f * u) + 0.5 * math.sin(2 * math.pi * 3 * f * u) * math.exp(-20 * u)
                s += amp * tone * math.exp(-16 * u) * min(1.0, u / 0.004)
        out.append(s)
    return out


def wrong(seconds=1.1):
    # Hata: sert, akortsuz vurus. Birbirine surten iki ses + kisa gurultu patlamasi. Agirlik 300-900 Hz.
    rnd = random.Random(11)
    out = []
    lp = 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        env = min(1.0, t / 0.003) * math.exp(-4.2 * t)
        tone = 0.0
        for freq, amp in ((311.0, 1.0), (329.6, 0.9), (466.2, 0.6), (622.3, 0.45), (933.0, 0.25)):
            # Kare dalgaya yakin: sert tini.
            tone += amp * math.tanh(3.0 * math.sin(2 * math.pi * freq * (1.0 - 0.03 * t) * t))
        lp += 0.5 * (rnd.uniform(-1, 1) - lp)
        hit = 1.4 * lp * math.exp(-28 * t)
        out.append(env * tone * 0.4 + hit)
    return out


def right(seconds=1.6):
    # Dogru: yumusak, yukselen iki nota (la - mi). Sinus, yavas atak.
    out = []
    for i in range(int(RATE * seconds)):
        t = i / RATE
        s = 0.0
        for start, freq in ((0.0, 440.0), (0.22, 659.25)):
            u = t - start
            if u >= 0:
                env = min(1.0, u / 0.03) * math.exp(-3.2 * u)
                s += env * (math.sin(2 * math.pi * freq * u) + 0.25 * math.sin(2 * math.pi * 2 * freq * u))
        out.append(s)
    return out


def breath(seconds=5.0):
    # Ensede nefes: iki yavas, hirilti gibi nefes alis-veris. Bant 300-1500 Hz civari gurultu.
    rnd = random.Random(5)
    out = []
    lp = 0.0
    hp = 0.0
    prev = 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        cycle = (t % 2.5) / 2.5
        # Nefes al (kisa, ince) - ver (uzun, kalin).
        if cycle < 0.35:
            env = math.sin(math.pi * cycle / 0.35) ** 2 * 0.55
            cut = 0.22
        elif cycle < 0.45:
            env = 0.0
            cut = 0.15
        else:
            env = math.sin(math.pi * (cycle - 0.45) / 0.55) ** 1.5
            cut = 0.12
        white = rnd.uniform(-1, 1)
        lp += cut * (white - lp)
        hp = 0.96 * (hp + lp - prev)
        prev = lp
        rasp = 1.0 + 0.35 * math.sin(2 * math.pi * 31 * t)
        fade = min(1.0, t / 0.2) * min(1.0, (seconds - t) / 0.3)
        out.append(hp * env * rasp * fade)
    return out


def bite(seconds=0.16):
    # Lokma: kisa, yumusak, boguk bir "tok". Onay sesinden kisa ve alcak.
    rnd = random.Random(11)
    out = []
    low = 0.0
    for i in range(int(RATE * seconds)):
        t = i / RATE
        low += 0.2 * (rnd.uniform(-1, 1) - low)
        env = min(1.0, t / 0.004) * math.exp(-34 * t)
        out.append(env * (0.7 * math.sin(2 * math.pi * (300 - 500 * t) * t) + 0.5 * low))
    return out


write("S_Music_Loop", music_loop())
write("S_Footstep", footstep())
write("S_Heartbeat_Loop", heartbeat())
write("S_Bell", bell())
write("S_Snuff", snuff())
write("S_Wrong", wrong())
write("S_Right", right())
write("S_Breath", breath())
write("S_Bite", bite())
