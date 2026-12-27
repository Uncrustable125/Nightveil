"""Synthesises the sound effects and imports them with the voice lines from make_voices.ps1. Run inside the editor."""
import array
import glob
import math
import os
import random
import wave
import unreal

RATE = 22050
SAVED = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Sounds")
rng = random.Random(7)


def decay(t, rate):
    return math.exp(-t * rate)


def noise(seconds, low, high, shape):
    """Noise between two cutoffs (Hz, or functions of time), shaped by shape(t)."""
    a = b = 0.0
    out = []
    f = lambda c, t: c(t) if callable(c) else c
    for i in range(int(seconds * RATE)):
        t = i / RATE
        x = rng.uniform(-1, 1)
        a += (x - a) * min(1.0, 6.283 * f(high, t) / RATE)
        b += (a - b) * min(1.0, 6.283 * f(low, t) / RATE)
        out.append((a - b) * shape(t))
    return out


def tones(seconds, parts, shape):
    """parts: [(frequency or function of time, volume, own decay), ...]"""
    phase = [0.0] * len(parts)
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        s = 0.0
        for k, (freq, volume, rate) in enumerate(parts):
            phase[k] += 6.28318 * (freq(t) if callable(freq) else freq) / RATE
            s += math.sin(phase[k]) * volume * decay(t, rate)
        out.append(s * shape(t))
    return out


def mix(*layers):
    """Layers are sample lists or (start seconds, samples, volume)."""
    layers = [l if isinstance(l, tuple) else (0.0, l, 1.0) for l in layers]
    out = [0.0] * max(int(s * RATE) + len(d) for s, d, _ in layers)
    for start, data, volume in layers:
        offset = int(start * RATE)
        for i, x in enumerate(data):
            out[offset + i] += x * volume
    return out


def effects():
    """{name: (peak volume, samples)}"""
    soft = lambda length: lambda t: min(1.0, t * 200) * max(0.0, 1 - t / length)
    hump = lambda length: lambda t: math.sin(math.pi * min(1.0, t / length)) ** 2
    s = {}
    s["Swing"] = (0.5, noise(0.28, 500, lambda t: 1200 + 9000 * t, hump(0.28)))
    s["Hit"] = (0.8, mix(noise(0.25, 80, 900, lambda t: decay(t, 18)), tones(0.25, [(lambda t: 130 - 200 * t, 0.8, 14)], soft(0.25))))
    s["Clash"] = (0.7, mix(tones(0.9, [(2130, 0.5, 7), (3370, 0.4, 9), (4890, 0.3, 12), (1270, 0.3, 8)], soft(0.9)),
                           noise(0.06, 2000, 9000, soft(0.06))))
    s["Step"] = (0.35, noise(0.11, 90, 700, lambda t: decay(t, 40)))
    s["Crossbow"] = (0.7, mix(noise(0.09, 400, 5000, lambda t: decay(t, 45)), tones(0.35, [(lambda t: 210 - 120 * t, 0.7, 13), (430, 0.3, 20)], soft(0.35))))
    s["Blink"] = (0.6, mix(noise(0.55, lambda t: 200 + 1500 * t, lambda t: 900 + 7000 * t, hump(0.55)),
                           tones(0.6, [(lambda t: 220 + 700 * t, 0.35, 3), (lambda t: 333 + 1000 * t, 0.2, 4)], hump(0.6))))
    s["Sight"] = (0.5, tones(1.2, [(110, 0.6, 1), (164.8, 0.4, 1.5), (lambda t: 660 + 12 * math.sin(t * 30), 0.15, 2)], hump(1.2)))
    s["Gun"] = (1.0, mix(noise(1.3, 40, lambda t: 300 + 8000 * decay(t, 9), lambda t: decay(t, 5.5)), tones(0.3, [(lambda t: 95 - 120 * t, 1.0, 9)], soft(0.3))))
    s["Wind"] = (0.9, noise(1.1, lambda t: 120 + 500 * t, lambda t: 700 + 2600 * math.sin(math.pi * t / 1.1), hump(1.1)))
    s["Drink"] = (0.5, mix(*[(k * 0.24, tones(0.12, [(lambda t: 240 + 900 * t, 0.8, 10)], hump(0.12)), 1.0) for k in range(3)]))
    s["Thud"] = (0.8, mix(tones(0.35, [(lambda t: 75 - 70 * t, 1.0, 10)], soft(0.35)), noise(0.2, 60, 500, lambda t: decay(t, 22))))
    s["Pickup"] = (0.4, mix(tones(0.35, [(1560, 0.4, 14), (2350, 0.3, 18)], soft(0.35)), (0.06, tones(0.3, [(1980, 0.4, 14)], soft(0.3)), 0.8)))
    s["Locked"] = (0.5, mix(*[(k * 0.11, noise(0.07, 500, 3500, lambda t: decay(t, 60)), 1.0) for k in range(3)]))
    creak = [x * (0.5 + 0.5 * math.sin(i * 0.011 + 6 * math.sin(i * 0.0004))) for i, x in enumerate(noise(0.7, 350, 1600, hump(0.7)))]
    s["Door"] = (0.45, mix(creak, (0.55, noise(0.15, 60, 900, lambda t: decay(t, 25)), 1.2)))
    glass = [(rng.uniform(0, 1.1), tones(0.5, [(rng.uniform(2200, 6500), 0.35, rng.uniform(8, 20))], soft(0.5)), rng.uniform(0.3, 1)) for _ in range(40)]
    s["Crash"] = (1.0, mix(noise(1.8, 50, 5000, lambda t: decay(t, 4)), tones(0.6, [(lambda t: 70 - 30 * t, 1.2, 6)], soft(0.6)), *glass))
    s["Page"] = (0.35, noise(0.3, 1500, 7000, lambda t: hump(0.3)(t) * (0.6 + 0.4 * math.sin(t * 90))))
    s["Click"] = (0.3, noise(0.03, 900, 5000, lambda t: decay(t, 120)))
    s["Done"] = (0.45, mix(*[(k * 0.13, tones(1.2, [(f, 0.5, 3.5), (f * 2, 0.15, 6)], soft(1.2)), 1.0) for k, f in enumerate((293.7, 440, 587.3))]))
    s["Objective"] = (0.4, mix(*[(k * 0.16, tones(1.0, [(f, 0.5, 4), (f * 2.01, 0.12, 7)], soft(1.0)), 1.0) for k, f in enumerate((349.2, 293.7))]))

    # Night air: wind and slow surf over a low drone. Crossfaded so it loops without a seam.
    length, fade = 12.0, 2.0
    air = noise(length + fade, 60, 420, lambda t: 0.55 + 0.45 * math.sin(6.28318 * t / length * 2))
    drone = tones(length + fade, [(55, 0.05, 0), (82.5, 0.03, 0)], lambda t: 1.0)
    whole = [a + d for a, d in zip(air, drone)]
    n, f = int(length * RATE), int(fade * RATE)
    s["Ambience"] = (0.35, [whole[i] * (i / f) + whole[n + i] * (1 - i / f) if i < f else whole[i] for i in range(n)])
    return s


def write(name, peak, samples):
    top = max(abs(x) for x in samples) or 1.0
    data = array.array("h", (int(x / top * peak * 32000) for x in samples))
    path = os.path.join(SAVED, "SFX_%s.wav" % name)
    with wave.open(path, "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(data.tobytes())
    return path


def load(files, folder):
    target = "/Game/Nightveil/Audio/" + folder
    tasks = []
    for path in files:
        task = unreal.AssetImportTask()
        for key, value in (("filename", path), ("destination_path", target), ("automated", True), ("replace_existing", True), ("save", True)):
            task.set_editor_property(key, value)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    names = [os.path.splitext(os.path.basename(p))[0] for p in files]
    missing = [n for n in names if not unreal.EditorAssetLibrary.does_asset_exist("%s/%s" % (target, n))]
    if missing:
        raise RuntimeError("Not imported: %s" % missing[:5])
    unreal.log("NIGHTVEIL audio %s: %d sounds" % (folder, len(files)))


def main():
    os.makedirs(SAVED, exist_ok=True)
    load([write(name, peak, samples) for name, (peak, samples) in effects().items()], "SFX")
    ambience = unreal.load_asset("/Game/Nightveil/Audio/SFX/SFX_Ambience")
    ambience.set_editor_property("looping", True)
    unreal.EditorAssetLibrary.save_loaded_asset(ambience, False)
    voices = sorted(glob.glob(os.path.join(os.path.dirname(SAVED), "Voices", "VO_*.wav")))
    if not voices:
        raise RuntimeError("No voice lines. Run Tools/make_voices.ps1 first.")
    load(voices, "Voice")


if __name__ == "__main__":
    main()
