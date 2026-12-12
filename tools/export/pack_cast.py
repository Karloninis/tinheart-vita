"""Pack the exported animatronics (out/cast.json) into the Vita build's assets/cast.tcc.

Every vertex goes into its character's rest space, tied to up to 4 joints. A joint is a node plus the inverse of
its rest world matrix: VRM bones bring their own (skeleton boneInverses, with the bind matrix baked into the
positions); rigid parts (bolts, jaw, key, props) use their own node, so anything the code moves moves them.
Geometry is merged per material and cut into draws that use at most JMAX joints (the Vita's vertex shader gets
the joint matrices as a uniform array). Face meshes with morphs stay separate (the Vita blends them on the CPU).
Textures are deduplicated across the cast and capped at 256 px (most VRoid atlases are 512+, seen at 360x272).
Format: see src/cast.cpp (read side). Little-endian."""
import base64, hashlib, json, os, struct
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "out", "cast.json")
DST = os.path.join(HERE, "..", "..", "assets", "cast.tcc")
JMAX = 32
TEXMAX = 256
VSTRIDE = 40  # pos 3f, normal 3f, uv 2f, joints 4ub, weights 4ub

d = json.load(open(SRC))
MORPHS = d["morphs"]
BONES = sorted({b for c in d["cast"].values() for b in c["humanoid"]} | {b for c in d["cast"].values() for p in [c["def"]["pose"], *[v["pose"] for v in c["def"]["poses"].values()]] for b in p})


def arr(a, dt=np.float32):
    if a is None: return None
    return np.frombuffer(base64.b64decode(a["data"]), dt).reshape(-1, a["size"]).astype(np.float64)


def m4(a):  # three's column-major toArray() -> numpy row-major
    return np.array(a, np.float64).reshape(4, 4).T


def s(x):
    b = (x or "").encode()
    return struct.pack("<H", len(b)) + b


# ---------- textures: dedupe by content, cap the size ----------
tex_out, tex_map, tex_hash = [], {}, {}
used = set()
for c in d["cast"].values():
    for m in c["materials"]:
        for k in ("map", "shadeMap", "emissiveMap"):
            if m.get(k, -1) >= 0 and m.get("visible", True): used.add(m[k])
for i, t in enumerate(d["textures"]):
    if i not in used or not t["rgba"]: continue
    px = np.frombuffer(base64.b64decode(t["rgba"]), np.uint8).reshape(t["h"], t["w"], 4)
    if t["flipY"]: px = px[::-1]
    im = Image.fromarray(np.ascontiguousarray(px), "RGBA")
    if max(im.size) > TEXMAX:
        k = TEXMAX / max(im.size)
        im = im.resize((max(4, round(im.width * k)), max(4, round(im.height * k))), Image.BOX)
    raw = im.tobytes()
    wrap = lambda w: {1000: 0, 1001: 1, 1002: 2}.get(w, 1)
    key = hashlib.sha1(raw + bytes([wrap(t["wrapS"]), wrap(t["wrapT"])])).hexdigest()
    if key in tex_hash: tex_map[i] = tex_hash[key]; continue
    tex_hash[key] = tex_map[i] = len(tex_out)
    tex_out.append((t["name"], im.width, im.height, wrap(t["wrapS"]), wrap(t["wrapT"]), 0 if t["mag"] == 1003 else 1, raw))

out = bytearray(b"TCC1") + struct.pack("<I", 2)  # version 2: + each material's emission map, + named extras per character


def tex_px(i):
    t = d["textures"][i]
    return np.frombuffer(base64.b64decode(t["rgba"]), np.uint8).reshape(t["h"], t["w"], 4) if t["rgba"] else None


def emission(m):
    # MToon multiplies emissive by its emission map: "none" (no map), "map" (the colour map itself), "black" (VRoid's
    # 8x8 black maps: no glow at all, whatever the colour says), or "own" (a pattern of its own: the hair sheen)
    e = m.get("emissiveMap", -1)
    if e is None or e < 0: return "none"
    if e == m.get("map"): return "map"
    px = tex_px(e)
    if px is None or px[..., :3].max() == 0: return "black"
    return "own"
out += struct.pack("<B", len(MORPHS)) + b"".join(s(n) for n in MORPHS)
out += struct.pack("<B", len(BONES)) + b"".join(s(n) for n in BONES)
out += struct.pack("<I", len(tex_out))
for name, w, h, ws, wt, f, raw in tex_out:
    out += s(name) + struct.pack("<HHBBBB", w, h, ws, wt, f, 0) + raw

out += struct.pack("<B", len(d["cast"]))
stats = []
for cid, c in d["cast"].items():
    nodes = c["nodes"]
    world = [m4(n["world"]) for n in nodes]
    # ---------- joints ----------
    joints, jkey = [], {}
    def joint(node, inv):
        k = (node, tuple(np.round(inv.reshape(-1), 5)))
        if k not in jkey: jkey[k] = len(joints); joints.append((node, inv))
        return jkey[k]
    # ---------- materials ----------
    mats = c["materials"]
    # ---------- geometry -> per-material bins ----------
    bins, morph_draws, sprites = {}, [], []
    for md in c["meshes"]:
        if md.get("sprite"):
            n = nodes[md["node"]]
            if mats[md["mat"]]["visible"]: sprites.append((md["node"], md["mat"], n["scale"][0]))
            continue
        P = arr(md["position"]); N = arr(md["normal"]); UV = arr(md["uv"])
        if N is None: N = np.zeros_like(P)
        if UV is None: UV = np.zeros((len(P), 2))
        idx = np.frombuffer(base64.b64decode(md["index"]), np.uint32).astype(np.int64) if md["index"] else np.arange(len(P))
        if md["skinned"]:
            B = m4(md["bindMatrix"])
            inv = np.frombuffer(base64.b64decode(md["boneInverses"]), np.float32).astype(np.float64).reshape(-1, 16)
            jl = [joint(bn, inv[k].reshape(4, 4).T) for k, bn in enumerate(md["bones"])]
            SI = arr(md["skinIndex"]).astype(np.int64); SW = arr(md["skinWeight"])
            J = np.array(jl, np.int64)[SI]
            W = SW / np.maximum(SW.sum(axis=1, keepdims=True), 1e-8)
            M = B
            morphs = {k: arr(v) for k, v in md["morphs"].items()}
        else:
            M = world[md["node"]]
            jt = joint(md["node"], np.linalg.inv(M))
            J = np.full((len(P), 4), jt, np.int64); W = np.zeros((len(P), 4)); W[:, 0] = 1
            morphs = {}
        Pw = (np.c_[P, np.ones(len(P))] @ M.T)[:, :3]
        Nm = np.linalg.inv(M[:3, :3]).T
        Nw = N @ Nm.T
        Nw /= np.maximum(np.linalg.norm(Nw, axis=1, keepdims=True), 1e-8)
        # morph deltas live in the mesh's own space: carry them through the bind matrix (linear part)
        morphs = {k: v @ M[:3, :3].T for k, v in morphs.items()}
        det = np.linalg.det(M[:3, :3])
        for start, count, mi in md["groups"]:
            if not mats[mi]["visible"]: continue
            tri = idx[start:start + count].reshape(-1, 3)
            if det < 0: tri = tri[:, [0, 2, 1]]
            u = np.unique(tri)
            rm = np.zeros(len(P), np.int64); rm[u] = np.arange(len(u))
            part = (Pw[u], Nw[u], UV[u], J[u], W[u], rm[tri], {k: v[u] for k, v in morphs.items()})
            if morphs: morph_draws.append((mi, part))
            else: bins.setdefault(mi, []).append(part)

    def emit_draw(mi, P, N, UV, J, W, T, morphs):
        """split by joint budget and 16-bit indices; returns list of draws"""
        res = []
        # coherent order: sort triangles by their heaviest joint
        prim = J[T[:, 0], np.argmax(W[T[:, 0]], axis=1)]
        T = T[np.argsort(prim, kind="stable")]
        start = 0
        while start < len(T):
            js, vs, end = set(), set(), start
            while end < len(T):
                tj = set(int(x) for v in T[end] for x, w in zip(J[v], W[v]) if w > 0)
                nv = set(int(v) for v in T[end]) - vs
                if len(js | tj) > JMAX or len(vs) + len(nv) > 65535: break
                js |= tj; vs |= nv; end += 1
            tri = T[start:end]
            u = np.unique(tri)
            rm = np.zeros(len(P), np.int64); rm[u] = np.arange(len(u))
            jl = sorted(js)
            jloc = {g: k for k, g in enumerate(jl)}
            Jl = np.array([[jloc.get(int(x), 0) for x in row] for row in J[u]], np.uint8)
            Wq = np.round(W[u] * 255).astype(np.int64)
            Wq[:, 0] += 255 - Wq.sum(axis=1)  # weights add up to exactly 255
            Wq = np.clip(Wq, 0, 255).astype(np.uint8)
            rec = np.zeros(len(u), dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("uv", "<f4", 2), ("j", "u1", 4), ("w", "u1", 4)])
            rec["p"] = P[u]; rec["n"] = N[u]; rec["uv"] = UV[u]; rec["j"] = Jl; rec["w"] = Wq
            assert rec.dtype.itemsize == VSTRIDE
            res.append((mi, jl, rec.tobytes(), rm[tri].astype(np.uint16).reshape(-1), {k: v[u].astype(np.float32) for k, v in morphs.items()}, P[u].min(axis=0), P[u].max(axis=0)))
            start = end
        return res

    draws = []
    for mi, parts in bins.items():
        Ps, Ns, UVs, Js, Ws, Ts, base = [], [], [], [], [], [], 0
        for P, N, UV, J, W, T, _ in parts:
            Ps.append(P); Ns.append(N); UVs.append(UV); Js.append(J); Ws.append(W); Ts.append(T + base); base += len(P)
        draws += emit_draw(mi, np.concatenate(Ps), np.concatenate(Ns), np.concatenate(UVs), np.concatenate(Js), np.concatenate(Ws), np.concatenate(Ts), {})
    for mi, (P, N, UV, J, W, T, morphs) in morph_draws:
        draws += emit_draw(mi, P, N, UV, J, W, T, morphs)

    # ---------- write the character ----------
    df = c["def"]
    bo = bytearray()
    bo += s(cid) + struct.pack("<B", 1 if c["vrm0"] else 0) + struct.pack("<f3f", df["lift"], *[int(df["eye"][i:i + 2], 16) / 255 for i in (1, 3, 5)])
    bo += struct.pack("<H", len(nodes))
    for n in nodes:
        bo += struct.pack("<h3f4f3fB", n["parent"], *n["pos"], *n["quat"], *n["scale"], 1 if n["visible"] else 0)
    bo += struct.pack("<H", len(joints))
    for node, inv in joints:
        bo += struct.pack("<H16f", node, *inv.T.reshape(-1))
    KIND = {"mtoon": 0, "psx": 1, "sprite": 2}
    bo += struct.pack("<H", len(mats))
    for m in mats:
        k = KIND.get(m["kind"], 1)
        flags = (1 if m.get("unlit") else 0) | (2 if m.get("transparent") else 0) | (4 if m.get("depthWrite", True) else 0) | (8 if m.get("fog", True) else 0) \
            | (16 if m.get("additive") else 0) | (32 if m.get("emissiveMap", -1) >= 0 and m.get("emissiveMap") == m.get("map") else 0) | (64 if m.get("decal") else 0) | (128 if m.get("vertexColors") else 0)
        col = m.get("color", [1, 1, 1]); sh = m.get("shade", [0, 0, 0]); em = m.get("emissive", [0, 0, 0])
        tx = tex_map.get(m.get("map", -1), -1) if m.get("map", -1) >= 0 else -1
        ek = emission(m)
        if ek == "black": em = [0, 0, 0]
        etx = tex_map.get(m["emissiveMap"], -1) if ek == "own" else -1
        cutoff = m.get("cutoff", m.get("alphaTest", 0)) or 0
        bo += struct.pack("<BBB", k, m["side"], flags) + struct.pack("<3f3f3fffffffi", *col, *sh, *em, m.get("emissiveIntensity", 1), m.get("shift", 0), m.get("toony", 0),
                                                                    m.get("opacity", 1), cutoff, 0.0, tx) + struct.pack("<i", etx)
    bo += struct.pack("<H", len(draws))
    for mi, jl, vb, I, morphs, bmin, bmax in draws:
        bo += struct.pack("<HB", mi, len(morphs)) + struct.pack("<H", len(jl)) + b"".join(struct.pack("<H", j) for j in jl)
        bo += struct.pack("<II3f3f", len(vb) // VSTRIDE, len(I), *bmin, *bmax) + vb + I.tobytes() + (b"\0\0" if len(I) % 2 else b"")
        for k, v in morphs.items():
            bo += struct.pack("<B", MORPHS.index(k)) + v.tobytes()
    bo += struct.pack("<B", len(sprites))
    for node, mi, size in sprites: bo += struct.pack("<HHf", node, mi, size)
    hum = c["humanoid"]
    bo += struct.pack("<B", len(hum))
    for name, h in hum.items(): bo += struct.pack("<BH4f4f", BONES.index(name), h["node"], *h["pw"], *h["br"])
    r = c["refs"]
    bo += struct.pack("<HHHHHH", r["jaw"], r["key"], r["headC"], r["headF"], r["headE"], r["vrmScene"]) + struct.pack("<3f3f", *r["jawEuler"], *r["keyEuler"])
    bo += struct.pack("<B", len(r["glows"])) + b"".join(struct.pack("<H", g) for g in r["glows"])
    bo += struct.pack("<B", len(r["hangers"])) + b"".join(struct.pack("<HHB", h["obj"], h["anchor"], 1 if h["level"] else 0) for h in r["hangers"])
    bo += struct.pack("<3f3f", *c["lm"]["eyeL"], *c["lm"]["eyeR"])
    def pose(p):
        items = [(BONES.index(b), v) for b, v in p.items() if v is not None and b in BONES]
        return struct.pack("<B", len(items)) + b"".join(struct.pack("<B3f", i, *v) for i, v in items)
    bo += pose(df["pose"])
    bo += struct.pack("<B", len(df["poses"]))
    for name, v in df["poses"].items():
        ry = v.get("rootY")
        bo += s(name) + struct.pack("<Bf", 1 if ry is not None else 0, ry or 0) + pose(v["pose"])
    for faces in (df["expr"], df["scream"]):
        bo += struct.pack("<B", len(faces)) + b"".join(struct.pack("<Bf", MORPHS.index(k), w) for k, w in faces.items())
    bo += struct.pack("<B", len(df["twitchBones"])) + b"".join(struct.pack("<B", BONES.index(b)) for b in df["twitchBones"] if b in BONES)
    bo += struct.pack("<H", len(c["colliders"]))
    TYPE = {"sphere": 0, "capsule": 1, "plane": 2}
    for co in c["colliders"]:
        bo += struct.pack("<HBB", co["node"], TYPE.get(co["type"], 0), 1 if co["inside"] else 0) + struct.pack("<3ff3f", *co["offset"], co["radius"], *(co["tail"] or [0, 0, 0]))
    bo += struct.pack("<H", len(c["joints"]))
    for j in c["joints"]:
        bo += struct.pack("<Hhh", j["bone"], j["child"], j["center"]) + struct.pack("<fff3ff3f3f", j["hitRadius"], j["stiffness"], j["gravityPower"], *j["gravityDir"], j["dragForce"], *j["childPos"], *j["axis"])
        bo += struct.pack("<B", len(j["colliders"])) + b"".join(struct.pack("<H", x) for x in j["colliders"])
    # named nodes / materials the game's code drives (Walter: ghost.head, ghost.cane, ghost.shaft, ghost.crook, ghost.eye, ghost.glow)
    # (a glow material whose emission map is black can't glow: the browser game's MToon multiplies it away too)
    ex = [e for e in c.get("extras", []) if not (e["name"] == "ghost.glow" and emission(mats[e["index"]]) == "black")]
    bo += struct.pack("<H", len(ex)) + b"".join(s(e["name"]) + struct.pack("<H", e["index"]) for e in ex)
    out += bo
    nv = sum(len(x[2]) // VSTRIDE for x in draws)
    stats.append(f"{cid}: {len(nodes)} nodes, {len(joints)} joints, {len(draws)} draws ({sum(1 for x in draws if x[4])} morphing), {nv} verts, {len(sprites)} glows")

os.makedirs(os.path.dirname(DST), exist_ok=True)
open(DST, "wb").write(out)
print(f"wrote {os.path.relpath(DST)}: {len(out) / 1e6:.2f} MB, {len(tex_out)} textures ({sum(len(t[6]) for t in tex_out) / 1e6:.1f} MB), {len(MORPHS)} morphs, {len(BONES)} humanoid bones")
for x in stats: print("  " + x)
