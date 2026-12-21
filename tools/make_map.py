#!/usr/bin/env python3
"""Adds map coordinates and analysis to Resources/Library/library.json.

    python3 tools/make_map.py Resources/Library/library.json features.json

features.json comes from the LibraryTool console app (the plug-in's own feature
extractor), so imported user samples are measured exactly the same way.
Layout: standardised + weighted features -> PCA(20) -> t-SNE 2D (fixed seed),
then a light relaxation so dots don't sit on top of each other, scaled to 0..1.
"""
import json
import sys

import numpy as np
from sklearn.decomposition import PCA
from sklearn.manifold import TSNE

lib_path, feat_path = sys.argv[1], sys.argv[2]
lib = json.load(open(lib_path))
feats = json.load(open(feat_path))
samples = [s for s in lib["samples"] if s["id"] in feats]
X = np.array([feats[s["id"]]["feat"] for s in samples], dtype=np.float64)
mean, std = X.mean(0), X.std(0) + 1e-6
# weights: 36 band values (3 segments x 12), 2 segment levels, centroid, flatness, zcr, decay20, decay40, attack, pitch
w = np.ones(X.shape[1])
w[0:12] = 0.55     # attack band shape
w[12:24] = 0.7     # body band shape
w[24:36] = 0.45    # tail band shape
w[36:38] = 1.2
w[38] = 2.2        # brightness
w[39] = 1.0
w[40] = 1.0
w[41:43] = 1.8     # decay
w[43] = 0.6
w[44] = 1.6        # low pitch
Z = (X - mean) / std * w
P = PCA(n_components=20, random_state=7).fit_transform(Z)
Y = TSNE(n_components=2, perplexity=18, init="pca", random_state=7, learning_rate="auto", max_iter=2000).fit_transform(P)
Y = (Y - Y.min(0)) / (Y.max(0) - Y.min(0))
# relaxation: push apart points closer than d0
d0 = 0.018
for _ in range(60):
    diff = Y[:, None, :] - Y[None, :, :]
    dist = np.sqrt((diff ** 2).sum(-1)) + np.eye(len(Y))
    push = np.clip(d0 - dist, 0, None) / dist
    Y += 0.5 * (diff * push[:, :, None]).sum(1)
Y = (Y - Y.min(0)) / (Y.max(0) - Y.min(0))
Y = 0.03 + 0.94 * Y
for s, (x, y) in zip(samples, Y):
    f = feats[s["id"]]
    s["x"], s["y"] = round(float(x), 4), round(float(y), 4)
    s["feat"] = [round(v, 4) for v in f["feat"]]
    s["freq"], s["len"], s["drum"] = round(f["freq"], 1), round(f["len"], 4), round(f["drum"], 4)
lib["samples"] = samples
lib["featMean"] = [round(float(v), 5) for v in mean]
lib["featStd"] = [round(float(v), 5) for v in std]
lib["featWeight"] = [round(float(v), 3) for v in w]
json.dump(lib, open(lib_path, "w"), separators=(",", ":"))
print("mapped", len(samples))
