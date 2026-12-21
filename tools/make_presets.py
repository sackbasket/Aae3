#!/usr/bin/env python3
"""Writes Resources/presets.json: Aae3's factory beat presets (original beats).

    python3 tools/make_presets.py Resources

Lanes: 1 Kick, 2 Snare, 3 Clap, 4 Hat, 5 Open hat, 6 Perc, 7 Perc/Tom, 8 Cymbal/FX.
Step letters: '.' off, 'g' ghost, 'o' soft, 'x' normal, 'X' accent, '2'/'3'/'4' roll.
Each preset picks its kit from the library by type and preferred sources (seeded
by the preset name, so the build is repeatable).
"""
import json
import random
import sys

LANE_TYPES = [["kick"], ["snare"], ["clap"], ["hat"], ["openhat"], ["perc"], ["perc", "tom"], ["cymbal", "fx"]]

STYLES = {
    "808": ["808emu", "aae3"],
    "acoustic": ["rockkit", "sonicpi"],
    "electro": ["lmms", "aae3", "sonicpi"],
    "house": ["sonicpi", "lmms", "aae3"],
    "synth": ["aae3"],
    "mixed": ["sonicpi", "lmms", "aae3", "808emu", "rockkit"],
}

# name, style, bpm, groove, amount, accent[4], lanes {i: (A, B)}, extra params
P = []


def add(name, style, bpm, groove, amt, acc, lanes, params=None, lane7=None, lane8=None):
    P.append(dict(name=name, style=style, bpm=bpm, groove=groove, grooveAmount=amt, accent=acc,
                  lanes=lanes, params=params or {}, lane7=lane7, lane8=lane8))


E = "................"

add("Floor Filler", "house", 124, "Swing 16", 0.25, [0.2, 0, 0, 0.3], {
    0: ("X...X...X...X...", "X...X...X...X.o."),
    2: ("....X.......X...", "....X.......X..g"),
    3: ("x.g.x.g.x.g.x.g.", "x.g.x.g.x.gxx.g."),
    4: ("..x...x...x...x.", "..x...x...x...x."),
    5: ("...o......o..o..", "...o..o...o..o.."),
    6: ("......g.......g.", "......g...g...g."),
    7: (E, "X..............."),
})
add("Deep Shuffle", "house", 120, "Shuffle", 0.45, [0, 0.3, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    1: ("....g.......g...", "....g.......g.g."),
    2: ("....X.......X...", "....X.......X..."),
    3: ("g.x.g.x.g.x.g.x.", "gxx.g.x.gxx.g.x."),
    4: ("..o.......o.....", "..o.......o...o."),
    5: ("o..o..o.......o.", "o..o..o...o...o."),
    7: (E, E),
}, lane8=["fx"])
add("Trap Lord", "808", 140, "Straight", 0.0, [0, 0, 0, 0.2], {
    0: ("X......x..X.....", "X......x..X..x.."),
    1: ("........X.......", "........X......."),
    2: ("........X.......", "........X......."),
    3: ("x.x.x.x.x.x.3.x.", "x.x.x.4.x.x.x.3."),
    4: (E, "..............o."),
    5: ("...........o....", "...o.......o...."),
    6: (E, "............x.x."),
    7: ("X...............", E),
}, params={"s1_decay": 1600, "s1_pitch": -2})
add("Night Drill", "808", 142, "Straight", 0.0, [0, 0, 0, 0], {
    0: ("X.....x...X..x..", "X.....x.....X..."),
    1: ("......X.......X.", "......X....g..X."),
    3: ("x..x..x.x..x..x.", "x..x..x.x..3..x."),
    4: (E, E),
    5: ("..o.......o.....", "..o....o..o....."),
    6: ("........x.......", "........x...x..."),
    7: (E, "X..............."),
})
add("Boom Bap Classic", "acoustic", 90, "Swing 16", 0.55, [0.2, 0.1, 0, 0], {
    0: ("X......x..X.....", "X......x..X..x.."),
    1: ("....X.......X...", "....X.......X..g"),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.xx"),
    4: (E, "..............o."),
    5: ("..........g.....", "......g...g....."),
    7: (E, E),
}, lane8=["cymbal"])
add("Dusty Loop", "mixed", 86, "Lazy", 0.7, [0, 0.2, 0, -0.1], {
    0: ("X.....x...x.....", "X.....x...x...x."),
    1: ("....X.......X...", "....X..g....X..."),
    3: ("x.xgx.xgx.xgx.xg", "x.xgx.xgx.xgx.x."),
    5: ("...g.......g....", "...g...g...g...."),
    6: (E, ".............o.."),
    7: (E, E),
}, params={"crunch": 18, "crunch_type": 1, "lp": 9000})
add("Lazy Sunday", "acoustic", 82, "Swing 8", 0.5, [0, 0, 0, 0], {
    0: ("X.......x.X.....", "X.......x.X...x."),
    1: ("....X.......X...", "....X.......X.g."),
    3: ("x.o.x.o.x.o.x.o.", "x.o.x.o.x.o.xxo."),
    4: (E, E),
    5: ("..g.......g.....", "..g...g...g....."),
    7: (E, E),
})
add("Rock Steady", "acoustic", 110, "Human", 0.6, [0.3, 0, 0, 0], {
    0: ("X.....X.X.......", "X.....X.X.....x."),
    1: ("....X.......X...", "....X.......X.XX"),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x....."),
    4: (E, E),
    6: (E, "............xxxx"),
    7: ("X...............", "X..............."),
}, lane7=["tom"], lane8=["cymbal"])
add("Breakneck", "acoustic", 174, "Straight", 0.0, [0, 0.2, 0, 0], {
    0: ("X.........X.....", "X.........X..x.."),
    1: ("....X.......X...", "....X..g.g..X..."),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.xx.x"),
    4: (E, ".............o.."),
    5: ("......g.........", "......g....g...."),
    7: ("X...............", E),
}, lane8=["cymbal"])
add("Liquid Steps", "electro", 172, "Swing 16", 0.2, [0, 0, 0, 0.2], {
    0: ("X.........X.....", "X.........X....."),
    1: ("....X.......X...", "....X.......X..g"),
    3: ("x.xgx.x.x.xgx.x.", "x.xgx.x.x.xgx.xx"),
    5: ("..o.......o..o..", "..o...o...o..o.."),
    6: (E, "...........g...."),
    7: (E, E),
}, lane8=["fx"])
add("Garage Skip", "house", 132, "Swing 16", 0.6, [0, 0, 0, 0.2], {
    0: ("X.....x...x.....", "X.....x.....x..."),
    1: ("....X.......X...", "....X.......X..."),
    2: ("....x.......x...", "....x.......x..x"),
    3: ("x.xxx.x.x.xxx.x.", "x.xxx.x.x.xxx.xx"),
    4: ("..o.......o.....", "..o.......o....."),
    5: ("...g...g....g...", "...g...g....g..."),
    7: (E, E),
})
add("Electro Funk", "808", 118, "Swing 16", 0.3, [0, 0, 0.2, 0], {
    0: ("X......X..X.....", "X......X..X..X.."),
    1: ("....X.......X...", "....X.......X..."),
    2: ("....X.......X...", "....X.......X..X"),
    3: ("xxxxxxxxxxxxxxxx", "xxxxxxxxxxxxxxxx"),
    4: (E, "..............x."),
    5: ("...x..x....x....", "...x..x....x..x."),
    6: ("..........x.....", "..x.......x....."),
    7: (E, E),
}, params={"s4_velsens": 60})
add("Techno Tunnel", "synth", 130, "Straight", 0.0, [0.3, 0, 0, 0.4], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    2: (E, "....x.......x..."),
    3: ("x.x.x.x.x.x.x.x.", "xxxxxxxxxxxxxxxx"),
    4: ("..x...x...x...x.", "..x...x...x...x."),
    5: ("..g..g..g..g..g.", "..g..g..g..g..g."),
    6: ("....o.......o...", ".......o.......o"),
    7: (E, "X..............."),
}, params={"fxa_type": 3, "s6_senda": 40, "s7_senda": 30}, lane8=["fx"])
add("Warehouse Pulse", "electro", 128, "Straight", 0.0, [0, 0, 0, 0.5], {
    0: ("X...X...X...X...", "X...X...X...X.x."),
    1: ("....g.......g...", "....g.......g..."),
    2: ("....X.......X...", "....X.......X..."),
    3: ("g.x.g.x.g.x.g.x.", "g.x.g.x.g.x.gxx."),
    4: ("..x...x...x...x.", "..x...x...x...x."),
    5: ("x..x..x..x..x...", "x..x..x..x..x..x"),
    7: (E, E),
}, params={"crunch": 25, "crunch_type": 2})
add("Minimal Click", "synth", 125, "Swing 16", 0.35, [0, 0.3, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    2: ("....o.......o...", "....o.......o..o"),
    3: ("..g...g...g...g.", "..g...g...g.g.g."),
    5: ("g..g..g..g..g...", "g..g..g..g..g.g."),
    6: ("...........o....", "...o.......o...."),
    7: (E, E),
}, lane8=["fx"])
add("Disco Glide", "acoustic", 116, "Human", 0.5, [0.2, 0, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    1: ("....X.......X...", "....X.......X..."),
    3: ("x.o.x.o.x.o.x.o.", "x.o.x.o.x.o.x.o."),
    4: ("..x...x...x...x.", "..x...x...x...x."),
    5: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x."),
    7: (E, "X..............."),
}, lane8=["cymbal"])
add("Afro Roll", "mixed", 108, "Swing 16", 0.4, [0, 0.4, 0.2, 0], {
    0: ("X..x....X..x....", "X..x....X..x..x."),
    1: ("......X.......X.", "......X....g..X."),
    3: ("x.xxx.xxx.xxx.xx", "x.xxx.xxx.xxx.xx"),
    5: ("..o..o.o..o..o.o", "..o..o.o..o..o.o"),
    6: ("o.....o...o.....", "o.....o...o...o."),
    7: (E, E),
}, lane7=["tom"])
add("Reggaeton Bounce", "electro", 96, "Straight", 0.0, [0, 0, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    1: ("...X..X....X..X.", "...X..X....X..X."),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x."),
    5: ("...o..o....o..o.", "...o..o....o..o."),
    7: (E, E),
})
add("Half Time Heavy", "acoustic", 150, "Half Swing", 0.3, [0.3, 0, 0, 0], {
    0: ("X.....X...X.....", "X.....X.....X.x."),
    1: ("........X.......", "........X......."),
    3: ("x...x...x...x...", "x.x.x.x.x.x.x.x."),
    4: (E, E),
    6: (E, "............xxxx"),
    7: ("X...............", "X..............."),
}, lane7=["tom"], lane8=["cymbal"], params={"fxa_type": 4, "s2_senda": 35})
add("Lo-Fi Haze", "mixed", 78, "Lazy", 0.8, [0, 0, 0, -0.2], {
    0: ("X......x..X.....", "X......x..X....."),
    1: ("....X.......X...", "....X.......X..."),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x."),
    5: ("..........g.....", "..g.......g....."),
    7: (E, E),
}, params={"crunch": 30, "crunch_type": 5, "lp": 6500, "s2_senda": 25})
add("Jersey Club", "808", 140, "Straight", 0.0, [0, 0, 0, 0], {
    0: ("X..X..X...X.X.X.", "X..X..X...X.X.X."),
    2: ("....X.......X...", "....X..X....X..."),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x."),
    5: ("..x.......x.....", "..x...x...x....."),
    7: (E, E),
}, lane8=["fx"])
add("Footwork Pocket", "808", 160, "Straight", 0.0, [0, 0, 0, 0.2], {
    0: ("X..X..X..X..X...", "X..X..X..X..X.X."),
    2: ("....x.......x...", "....x.......x..."),
    3: ("x.x.x.x.x.x.x.x.", "x.xxx.x.x.xxx.x."),
    5: ("..o..o..o..o..o.", "..o..o..o..o..o."),
    7: (E, E),
})
add("Dub Weight", "mixed", 76, "Swing 16", 0.4, [0, 0, 0, 0], {
    0: ("X.......X.......", "X.......X......."),
    1: ("........X.......", "........X......."),
    3: ("..x...x...x...x.", "..x...x...x...xx"),
    5: ("....g.......g...", "....g..g....g..."),
    7: (E, E),
}, params={"fxb_type": 13, "s2_sendb": 45, "s6_sendb": 40, "fxb_len": 65})
add("Synthwave Drive", "synth", 100, "Straight", 0.0, [0.3, 0, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    1: ("....X.......X...", "....X.......X..."),
    3: ("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x."),
    6: (E, "............xxxx"),
    7: ("X...............", "X..............."),
}, lane7=["tom"], lane8=["cymbal"], params={"fxa_type": 6, "s2_senda": 50, "fxa_level": 60})
add("UK Funky", "house", 128, "Swing 16", 0.45, [0, 0.2, 0, 0], {
    0: ("X...X...X...X...", "X...X...X...X..."),
    1: ("......x.......x.", "......x....x..x."),
    2: ("....x.......x...", "....x.......x..."),
    3: ("x.xxx.xxx.xxx.xx", "x.xxx.xxx.xxx.xx"),
    5: ("...o.o.....o.o..", "...o.o.....o.o.o"),
    6: ("o.......o.......", "o.....o.o......."),
    7: (E, E),
}, lane7=["tom"])
add("Bossa Brush", "acoustic", 92, "Human", 0.7, [0, 0, 0.3, 0], {
    0: ("X..x....X..x....", "X..x....X..x...."),
    1: ("..g..g..g..g..g.", "..g..g..g..g..g."),
    3: ("o.x.o.x.o.x.o.x.", "o.x.o.x.o.x.o.x."),
    5: ("x..x..x...x..x..", "..x..x..x..x..x."),
    7: (E, E),
}, params={"s2_tone": -40})
add("Glitch Garden", "synth", 105, "Wonky", 0.6, [0.4, -0.3, 0.5, 0.2], {
    0: ("X..x.x....X..x..", "X....x..X.x..x.."),
    1: ("....X..g....X.3.", "....X.......4..."),
    3: ("x.xgx.x3x.xgx.xg", "x4xgx.x.x.xgx3xg"),
    5: ("g.og..o.g.o..og.", "g.o..g.o.og..o.g"),
    6: ("..x.......x.x...", "......x.x.....x."),
    7: ("...........o....", "...o......o....."),
}, lane8=["fx"], params={"s8_pitch": 5, "s6_pitch": -3})
add("Stomp Clap", "acoustic", 100, "Straight", 0.0, [0, 0, 0, 0], {
    0: ("X.......X.......", "X.......X.....x."),
    2: ("....X.......X...", "....X.......X..."),
    5: ("x.......x.......", "x.......x...x..."),
    7: (E, E),
}, params={"fxa_type": 1, "s3_senda": 40})
add("Empty Canvas", "mixed", 120, "Straight", 0.0, [0, 0, 0, 0], {0: (E, E)})


def main():
    out = sys.argv[1]
    lib = json.load(open(f"{out}/Library/library.json"))["samples"]
    presets = []
    for p in P:
        rnd = random.Random(p["name"])
        kit = []
        used = set()
        for lane in range(8):
            types = LANE_TYPES[lane]
            if lane == 6 and p["lane7"]:
                types = p["lane7"]
            if lane == 7 and p["lane8"]:
                types = p["lane8"]
            pick = None
            for src in STYLES[p["style"]]:
                cands = [s["id"] for s in lib if s["type"] in types and s["source"] == src and s["id"] not in used]
                if cands and rnd.random() < 0.8:
                    pick = rnd.choice(cands)
                    break
            if pick is None:
                cands = [s["id"] for s in lib if s["type"] in types and s["source"] in STYLES[p["style"]] and s["id"] not in used]
                cands = cands or [s["id"] for s in lib if s["type"] in types]
                pick = rnd.choice(cands)
            used.add(pick)
            kit.append(pick)
        lanes = []
        for lane in range(8):
            a, b = p["lanes"].get(lane, (E, E))
            assert len(a) == 16 and len(b) == 16, (p["name"], lane)
            lanes.append({"A": a, "B": b})
        presets.append({"name": p["name"], "bpm": p["bpm"], "groove": p["groove"], "grooveAmount": p["grooveAmount"],
                        "accent": p["accent"], "kit": kit, "lanes": lanes, "params": p["params"]})
    json.dump({"presets": presets}, open(f"{out}/presets.json", "w"), indent=1)
    print(len(presets), "presets")


if __name__ == "__main__":
    main()
