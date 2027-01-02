#!/usr/bin/env python3
"""StockSynth — writes the four presets (guide §5 "Presets") into presets/, as sessions of the app without samples.

Usage: scripts/make-presets.py
A box is given as (x 0..1, pitch in semitones); its height comes from the preset's Pitch Range. It prints how loud each one can
get with a sound at full scale in every box and all of them in phase, wherever the microphone goes: under 0 dBFS, limiter or not.
The plugin tests check that StockSynth writes each file back unchanged.
SPDX-License-Identifier: GPL-3.0-or-later
"""
import json, math, pathlib
OUT = pathlib.Path(__file__).resolve().parent.parent / "presets"
FIELD_H = 600.0
harm = lambda n: 12 * math.log2(n)   # semitones over the lowest pitch of the range

def worst(boxes, reach, mic, auto):
    top = 0.0
    for aspect in (1.07, 1.5, 1.9):   # the default window, a wide one, full screen
        W = FIELD_H * aspect
        spots = [(i / 60, j / 60) for i in range(61) for j in range(61)] if auto else [mic]
        for mx, my in spots:
            l = r = 0.0
            for b in boxes:
                g = 0.0 if b["mute"] else max(0.0, 1 - math.hypot((b["x"] - mx) * W, (b["y"] - my) * FIELD_H) / reach)
                l += g * math.cos(b["x"] * math.pi / 2); r += g * math.sin(b["x"] * math.pi / 2)
            top = max(top, l, r)
    return 20 * math.log10(top)

def preset(name, boxes, mic=(.5, .5), auto=False, mode="loop", rng=128, pitch=(-12, 12), grid="scale", scale="minpenta",
           vol=0.0, background="#ffffff", guides=True, muted=()):
    lo, hi = pitch
    assert len(boxes) == 16
    bx = [{"x": round(x, 4), "y": round((st - lo) / (hi - lo), 4), "mute": i in muted} for i, (x, st) in enumerate(boxes)]
    assert all(0 <= b["x"] <= 1 and 0 <= b["y"] <= 1 for b in bx), name
    d = {"app": "StockSynth", "version": 1, "savedAt": "2026-12-26T20:00:00.000Z",
         "settings": {"masterVolumeDb": vol, "range": rng, "mode": mode, "pitchMin": lo, "pitchMax": hi, "pitchGrid": grid, "scale": scale,
                      "pitchOn": True, "panOn": True, "panFromMic": False, "randomStart": False, "limiter": True, "background": background, "guides": guides, "tooltip": True},
         "boxes": bx, "selected": [], "order": list(range(16)), "mic": {"x": mic[0], "y": mic[1], "autoMove": auto}}
    OUT.mkdir(exist_ok=True)
    (OUT / f"{name}.json").write_text(json.dumps(d, indent=2) + "\n")
    print(f"{name}: at most {worst(bx, rng, mic, auto) + vol:+.1f} dBFS")

# 1: slow, low notes far apart; the microphone wanders and hears one or two at a time, sometimes none. Nine boxes wait, muted
preset("1 Calm", [(.14, -21), (.40, -14), (.70, -19), (.88, -12), (.22, -7), (.56, -2), (.82, 0),
                  (.08, -24), (.28, -24), (.50, -24), (.72, -24), (.92, -24), (.10, 0), (.32, 0), (.50, 0), (.66, 0)],
       mic=(.40, .42), auto=True, rng=190, pitch=(-27, 3), vol=-1.0, background="#eef3f6", muted=range(7, 16))

# 2: the harmonic grid makes the loops 2, 3, 4, 5 and 6 times as fast as the lowest pitch: they beat against each other
# and meet again every now and then.
# Those in the circle play; the ones at the sides wait for the microphone
P = lambda n: -12 + harm(n)
preset("2 Rhythm", [(.50, P(2)), (.42, P(3)), (.58, P(4)), (.60, P(5)), (.40, P(6)),
                    (.05, P(2)), (.05, P(3)), (.05, P(4)), (.05, P(5)), (.05, P(6)), (.95, P(2)), (.95, P(3)), (.95, P(4)), (.95, P(5)), (.95, P(6)),
                    (.50, P(7))],
       mic=(.50, .50), rng=254, pitch=(-12, 24), grid="harmonic", vol=-4.5, background="#f7f3ea")

# 3: every note of the scale over two octaves, low on the left and high on the right with leaps; the microphone wanders along them
preset("3 Melody", [(.08, -12), (.17, -5), (.13, 3), (.27, -10), (.33, 0), (.24, 7), (.43, -9), (.50, -4), (.40, 8),
                    (.58, 2), (.62, -12), (.67, 7), (.74, -5), (.83, 3), (.78, 12), (.92, 0)],
       mic=(.33, .5), auto=True, rng=130, pitch=(-14, 14), scale="hirajoshi", vol=-2.5)

# 4: the machine gun of the original: 16 boxes restarting 15 times a second over six octaves, and the widest circle, wandering
preset("4 Extreme", [(.06 + .88 * ((i * 7) % 16) / 15, -34 + 68 * i / 15) for i in range(16)],
       mic=(.5, .5), auto=True, mode="stutter", rng=254, pitch=(-36, 36), grid="off", vol=-8.5, background="#1e293b", guides=False)
