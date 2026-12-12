"""Pack the exported Café Tin Heart environment (out/scene.json) into the Vita build's binary scene (assets/scene.tch).

What happens here:
  * identical materials are merged (the game makes a new PsxMaterial per prop), named ones stay separate
  * the building is split into world-space chunks per material on a 3 m grid, so the Vita can skip what's off screen
  * parts the game moves (shutters, fan, blinds, clock hands, the heart) stay separate in their own frame and are lit
    live; everything else gets its lighting baked per vertex as one weight per light, so the Vita only multiplies by
    each light's current colour (the game only ever changes intensities: flicker, hall lights, the power-out)
  * textures keep their pixels, rows flipped the way three uploads them (flipY)
Format: see src/gfx/scene.cpp (read side). Little-endian throughout."""
import json, base64, struct, os, sys, math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "out", "scene.json")
DST = os.path.join(HERE, "..", "..", "assets", "scene.tch")

MOVING = {"shutter_left", "shutter_right", "fan", "blinds", "clock_hour", "clock_min", "clock_sec", "fifth_heart"}
# per-vertex light channels: one scalar weight each; the café lights that never flicker share one baked RGB term
CHANNELS = ["bulb", "lamp", "screen", "hall_left", "hall_right", "cafe_1", "cafe_3", "cafe_6", "cafe_7"]
STEADY = ["cafe_0", "cafe_2", "cafe_4", "cafe_5"]
CELL = 3.0
VSTRIDE = 84  # pos 3f, normal 3f, uv 2f, colour 4ub, weights 12f

d = json.load(open(SRC))


def arr(a, dtype=np.float32):
    if a is None: return None
    v = np.frombuffer(base64.b64decode(a["data"]), dtype=dtype)
    return v.reshape(-1, a["size"])


def trs(n):
    x, y, z, w = n["quat"]
    R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    M = np.eye(4)
    M[:3, :3] = R * np.array(n["scale"])[None, :]
    M[:3, 3] = n["pos"]
    return M


nodes = d["nodes"]
world = [None] * len(nodes)
for i, n in enumerate(nodes):
    world[i] = trs(n) if n["parent"] < 0 else world[n["parent"]] @ trs(n)

# ---------- materials (merge identical unnamed ones) ----------
mats_in = d["materials"]
mat_out, mat_map, keyix = [], {}, {}
for i, m in enumerate(mats_in):
    key = None if m["vitaName"] else (m["kind"], tuple(round(c, 5) for c in m["color"]), tuple(round(c, 5) for c in m["emissive"]),
                                       m["opacity"], m["map"], m["alphaTest"], m["unlit"], m["affine"], m["twoSided"], m["side"],
                                       m["fog"], m["vertexColors"], m["transparent"], m["depthWrite"], m["depthTest"], m["decal"], m["blending"])
    if key is not None and key in keyix:
        mat_map[i] = keyix[key]; continue
    mat_map[i] = len(mat_out)
    if key is not None: keyix[key] = len(mat_out)
    mat_out.append(m)

# ---------- entities: static chunks, kept (named) parts, moving parts ----------
def root_of(i):
    """nearest ancestor-or-self that is kept or moving (that node's entity), else None (static building)"""
    j = i
    while j >= 0:
        if nodes[j]["keep"] or nodes[j]["name"] in MOVING: return j
        j = nodes[j]["parent"]
    return None


def visible_to(i, stop):
    j = i
    while j >= 0 and j != stop:
        if not nodes[j]["visible"]: return False
        j = nodes[j]["parent"]
    return True


lights = d["lights"]
lname = {l["name"]: l for l in lights}
ch_lights = [lname[n] for n in CHANNELS]
steady_lights = [lname[n] for n in STEADY]


def atten(dist, cutoff, decay):
    f = 1.0 / np.maximum(np.power(dist, decay), 0.01)
    if cutoff > 0: f = f * np.clip(1.0 - (dist / cutoff) ** 4, 0, 1) ** 2
    return f


def bake(P, N, two_sided):
    """per-vertex weights: 9 scalar channels + steady RGB (premultiplied colour * intensity)"""
    W = np.zeros((len(P), 12), np.float32)
    def term(l):
        lv = np.array(l["pos"])[None, :] - P
        dist = np.linalg.norm(lv, axis=1)
        ld = lv / np.maximum(dist, 1e-4)[:, None]
        nl = np.sum(N * ld, axis=1)
        nl = np.abs(nl) if two_sided else np.maximum(nl, 0)
        return nl * atten(dist, l["distance"], l["decay"])
    for k, l in enumerate(ch_lights): W[:, k] = term(l)
    for l in steady_lights: W[:, 9:12] += term(l)[:, None] * (np.array(l["color"]) * l["intensity"])[None, :]
    return W


draws = []  # (entity key, material out index, P, N, UV, COL(uint8 Nx4), W, I(tri indices into this vertex block))
ent_info = {}
geoms = d["geoms"]
for i, n in enumerate(nodes):
    if n["type"] != "mesh": continue
    r = root_of(i)
    if r is None:
        if not visible_to(i, -1): continue  # hidden and nothing ever shows it
        ekey, frame = "static", np.eye(4)
    else:
        if not visible_to(i, r): continue
        name = nodes[r]["name"]
        moving = name in MOVING
        ekey = name
        frame = world[r] if moving else np.eye(4)
        if ekey not in ent_info:
            pr = nodes[r]["parent"]
            ent_info[ekey] = {"kind": 2 if moving else 1, "visible": nodes[r]["visible"],
                              "parentWorld": world[pr] if (moving and pr >= 0) else np.eye(4),
                              "trs": nodes[r] if moving else None}
    g = geoms[n["geo"]]
    P0 = arr(g["position"]); N0 = arr(g["normal"]); UV0 = arr(g["uv"]); C0 = arr(g["color"])
    M = np.linalg.inv(frame) @ world[i]
    Pw = (np.c_[P0, np.ones(len(P0))] @ M.T)[:, :3]
    Nm = np.linalg.inv(M[:3, :3]).T
    Nw = (N0 @ Nm.T) if N0 is not None else np.zeros_like(P0)
    Nw = Nw / np.maximum(np.linalg.norm(Nw, axis=1), 1e-8)[:, None]
    # world-space versions for baking (kept parts are already in world space)
    Wworld_P = (np.c_[P0, np.ones(len(P0))] @ world[i].T)[:, :3]
    Nm_w = np.linalg.inv(world[i][:3, :3]).T
    Wworld_N = (N0 @ Nm_w.T) if N0 is not None else np.zeros_like(P0)
    Wworld_N = Wworld_N / np.maximum(np.linalg.norm(Wworld_N, axis=1), 1e-8)[:, None]
    UV = UV0 if UV0 is not None else np.zeros((len(P0), 2), np.float32)
    idx = np.frombuffer(base64.b64decode(g["index"]), np.uint32) if g["index"] else np.arange(len(P0), dtype=np.uint32)
    det = np.linalg.det(M[:3, :3])
    mlist = n["mat"] if isinstance(n["mat"], list) else None
    parts = [(s, c, mi) for s, c, mi in g["groups"]] if mlist else [(0, len(idx), None)]
    for s, c, mi in parts:
        src_m = mlist[mi] if mlist else n["mat"]
        m = mats_in[src_m]
        if not m["visible"]: continue
        tri = idx[s:s + c].reshape(-1, 3).copy()
        if det < 0: tri = tri[:, [0, 2, 1]]  # mirrored transform: keep the winding front-facing
        used = np.unique(tri)
        remap = np.zeros(len(P0), np.int64); remap[used] = np.arange(len(used))
        if m["vertexColors"] and C0 is not None:
            col = np.clip(C0[used, :3], 0, 1)
            if C0.shape[1] > 3: col = np.c_[col, np.clip(C0[used, 3], 0, 1)]
            else: col = np.c_[col, np.ones(len(used))]
        else:
            col = np.ones((len(used), 4))
        col8 = np.round(col * 255).astype(np.uint8)
        moving = ekey in MOVING
        if m["unlit"] or moving: W = np.zeros((len(used), 12), np.float32)
        else: W = bake(Wworld_P[used], Wworld_N[used], m["twoSided"])
        draws.append((ekey, mat_map[src_m], Pw[used].astype(np.float32), Nw[used].astype(np.float32), UV[used].astype(np.float32), col8, W, remap[tri]))

# ---------- merge per (entity, material[, cell]) and split to 16-bit meshes ----------
groups = {}
for ekey, mo, P, N, UV, COL, W, T in draws:
    if ekey == "static":
        cen = P[T].mean(axis=1)
        cells = np.floor(cen[:, [0, 2]] / CELL).astype(np.int64)
        for cell in np.unique(cells, axis=0):
            sel = np.all(cells == cell, axis=1)
            groups.setdefault((ekey, mo, tuple(cell)), []).append((P, N, UV, COL, W, T[sel]))
    else:
        groups.setdefault((ekey, mo, None), []).append((P, N, UV, COL, W, T))

meshes = []   # (verts bytes, idx uint16, bmin, bmax)
ent_draws = {}
for (ekey, mo, cell), lst in groups.items():
    # compact each part to the vertices its triangles use, then concatenate
    Ps, Ns, UVs, Cs, Ws, Ts, base = [], [], [], [], [], [], 0
    for P, N, UV, COL, W, T in lst:
        used = np.unique(T)
        rm = np.zeros(len(P), np.int64); rm[used] = np.arange(len(used))
        Ps.append(P[used]); Ns.append(N[used]); UVs.append(UV[used]); Cs.append(COL[used]); Ws.append(W[used])
        Ts.append(rm[T] + base); base += len(used)
    P = np.concatenate(Ps); N = np.concatenate(Ns); UV = np.concatenate(UVs); COL = np.concatenate(Cs); W = np.concatenate(Ws)
    T = np.concatenate(Ts)
    # split into <=65535-vertex pieces along the triangle list
    start = 0
    while start < len(T):
        end, seen = start, {}
        while end < len(T):
            new = [v for v in T[end] if v not in seen]
            if len(seen) + len(new) > 65535: break
            for v in new: seen[v] = len(seen)
            end += 1
        tri = T[start:end]
        used = np.array(list(seen.keys()), np.int64)
        rm = {int(v): k for k, v in enumerate(used)}
        I = np.array([[rm[int(a)], rm[int(b)], rm[int(c)]] for a, b, c in tri], np.uint16).reshape(-1)
        vb = bytearray()
        rec = np.zeros(len(used), dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("c", "u1", 4), ("w", "<f4", 12)])
        rec["p"] = P[used]; rec["n"] = N[used]; rec["uv"] = UV[used]; rec["c"] = COL[used]; rec["w"] = W[used]
        assert rec.dtype.itemsize == VSTRIDE
        meshes.append((rec.tobytes(), I, P[used].min(axis=0), P[used].max(axis=0)))
        ent_draws.setdefault(ekey, []).append((len(meshes) - 1, mo))
        start = end

# ---------- write ----------
def s(x):
    b = (x or "").encode()
    return struct.pack("<H", len(b)) + b

out = bytearray(b"TCH1") + struct.pack("<I", 1)
tex = d["textures"]
out += struct.pack("<I", len(tex))
for t in tex:
    px = np.frombuffer(base64.b64decode(t["rgba"]), np.uint8).reshape(t["h"], t["w"], 4)
    if t["flipY"]: px = px[::-1]
    wrap = lambda w: {1000: 0, 1001: 1, 1002: 2}.get(w, 1)
    out += s(t["vitaName"] or t["name"]) + struct.pack("<HHBBBB", t["w"], t["h"], wrap(t["wrapS"]), wrap(t["wrapT"]), 0 if t["mag"] == 1003 else 1, 0)
    out += px.tobytes()

FLAG = dict(unlit=1, affine=2, twoSided=4, fog=8, vertexColors=16, transparent=32, depthWrite=64, depthTest=128, decal=256)
out += struct.pack("<I", len(mat_out))
for m in mat_out:
    f = sum(v for k, v in FLAG.items() if m[k])
    if m["blending"] == 2: f |= 512  # additive
    side = {0: 0, 1: 1, 2: 2}[m["side"]]
    out += s(m["vitaName"] or m["name"]) + struct.pack("<IB", f, side) + struct.pack("<3f3fffi", *m["color"], *m["emissive"], m["opacity"], m["alphaTest"], m["map"])

out += struct.pack("<I", len(meshes))
for vb, I, bmin, bmax in meshes:
    out += struct.pack("<II3f3f", len(vb) // VSTRIDE, len(I), *bmin, *bmax) + vb + I.tobytes()
    if len(I) % 2: out += b"\0\0"

ents = [("static", {"kind": 0, "visible": True, "parentWorld": np.eye(4), "trs": None})] + [(k, v) for k, v in ent_info.items() if k in ent_draws]
out += struct.pack("<I", len(ents))
for k, e in ents:
    n = e["trs"]
    pos, quat, scale = (n["pos"], n["quat"], n["scale"]) if n else ([0, 0, 0], [0, 0, 0, 1], [1, 1, 1])
    out += s(k) + struct.pack("<BB", e["kind"], 1 if e["visible"] else 0) + struct.pack("<16f", *np.asarray(e["parentWorld"], np.float32).T.reshape(-1))
    out += struct.pack("<3f4f3f", *pos, *quat, *scale)
    dl = ent_draws.get(k, [])
    out += struct.pack("<I", len(dl)) + b"".join(struct.pack("<II", mi, mo) for mi, mo in dl)

KIND = {"AmbientLight": 0, "PointLight": 1, "SpotLight": 2, "HemisphereLight": 3, "DirectionalLight": 4}
out += struct.pack("<I", len(lights))
for l in lights:
    ch = CHANNELS.index(l["name"]) if l["name"] in CHANNELS else (-2 if l["name"] in STEADY else -1)
    out += s(l["name"]) + struct.pack("<Bb", KIND[l["kind"]], ch) + struct.pack("<3ffff3f", *l["color"], l["intensity"], l["distance"], l["decay"], *l["pos"])
fog = d["fog"]
out += struct.pack("<3fff", *fog["color"], fog["near"], fog["far"])
out += struct.pack("<I", len(d["posters"])) + b"".join(struct.pack("<i", i) for i in d["posters"])
out += struct.pack("<I", len(d["cams"]))
for c in d["cams"]:
    out += s(c["name"]) + s(c["room"]) + struct.pack("<3f3f", *c["pos"], *c["look"])

os.makedirs(os.path.dirname(DST), exist_ok=True)
open(DST, "wb").write(out)
nv = sum(len(vb) // VSTRIDE for vb, *_ in meshes)
print(f"wrote {os.path.relpath(DST)}: {len(out) / 1e6:.2f} MB  textures {len(tex)}  materials {len(mat_out)} (from {len(mats_in)})  "
      f"meshes {len(meshes)} ({nv} verts)  entities {len(ents)}  lights {len(lights)}")
for k, e in ents: print(f"  {k}: kind {e['kind']} draws {len(ent_draws.get(k, []))}")
