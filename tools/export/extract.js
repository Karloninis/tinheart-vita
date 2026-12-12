// Runs inside Café Tin Heart's page (Playwright evaluate) and returns the environment (office, café, lore props) as
// plain data for pack.py: nodes, meshes, PsxMaterial settings, textures (RGBA pixels), lights and fog.
// The parts the game moves, recolours or shows/hides get names here, so the Vita build can find them.
() => {
  const C = window.closingTime, THREE = C.THREE, O = C.office, F = C.cafe, L = C.lore;
  const keep = (o, name) => { if (!o) return; o.name = name; o.userData.vitaKeep = true; };
  const nameMat = (m, name) => { if (m) m.userData.vitaName = name; };
  const nameTex = (t, name) => { if (t) t.userData.vitaName = name; };

  // a fresh night: doors open, blinds up, no face at the window
  O.reset();
  for (const s of ["left", "right"]) {
    keep(O.shutters[s].group, "shutter_" + s);
    keep(O.buttons[s].door, "btn_door_" + s); nameMat(O.buttons[s].door.material, "btn_door_" + s);
    keep(O.buttons[s].light, "btn_light_" + s); nameMat(O.buttons[s].light.material, "btn_light_" + s);
    nameMat(O.hallFixtureMat[s], "hallfix_" + s);
  }
  keep(O.fan, "fan"); keep(O.blinds, "blinds");
  keep(O.hourHand, "clock_hour"); keep(O.minuteHand, "clock_min"); keep(O.secondHand, "clock_sec");
  keep(O.windowFace, "window_face"); keep(O.poster, "poster"); nameMat(O.poster.material, "poster");
  keep(O.blindsButton, "btn_blinds"); nameMat(O.blindsButton.material, "btn_blinds");
  keep(O.resetButton, "btn_reset"); nameMat(O.resetButton.material, "btn_reset");
  nameMat(O.bulbMat, "bulb"); nameMat(O.ledMat, "led_phone");
  ["cams", "lights", "doors"].forEach((f, i) => nameMat(O.leds[i], "led_" + f));
  O.screens.forEach((s, i) => { nameTex(s.tex, "screen_" + i); });
  F.flicks.forEach((f, i) => { if (f.mat) nameMat(f.mat, "cafefix_" + i); });
  const LO = O.lights;
  LO.ambient.name = "ambient"; LO.bulb.name = "bulb"; LO.lamp.name = "lamp"; LO.screen.name = "screen";
  LO.hall.left.name = "hall_left"; LO.hall.right.name = "hall_right";
  F.lights.forEach((l, i) => { l.name = "cafe_" + i; });
  L.clips.forEach((m, i) => keep(m, "clip_" + i));
  keep(L.heart, "fifth_heart"); keep(L.mirror, "lore_mirror"); keep(L.stay, "lore_stay"); keep(L.flyer, "lore_flyer");
  L.hat.forEach((m, i) => keep(m, "hat_" + i));

  // everything that isn't the building: the cast and Walter are exported separately later
  const skip = new Set(Object.values(C.chars).map((a) => a.root));
  if (C.walter) skip.add(C.walter.root);

  const b64 = (ta) => {
    const u8 = new Uint8Array(ta.buffer, ta.byteOffset, ta.byteLength);
    let s = "";
    for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
    return btoa(s);
  };
  const attr = (a) => {
    if (!a) return null;
    const n = a.count, k = a.itemSize, out = new Float32Array(n * k);
    const get = [a.getX, a.getY, a.getZ, a.getW];
    for (let i = 0; i < n; i++) for (let c = 0; c < k; c++) out[i * k + c] = get[c].call(a, i);
    return { size: k, data: b64(out) };
  };

  const textures = [], texIx = new Map();
  const tex = (t) => {
    if (!t) return -1;
    if (texIx.has(t.uuid)) return texIx.get(t.uuid);
    const img = t.image;
    let w = 0, h = 0, px = null;
    if (img && img.data && img.width) {
      w = img.width; h = img.height;
      px = img.data instanceof Uint8Array || img.data instanceof Uint8ClampedArray ? new Uint8Array(img.data) : null;
    } else if (img) {
      w = img.width; h = img.height;
      const cv = document.createElement("canvas"); cv.width = w; cv.height = h;
      const cx = cv.getContext("2d"); cx.drawImage(img, 0, 0);
      px = new Uint8Array(cx.getImageData(0, 0, w, h).data.buffer);
    }
    textures.push({
      name: t.name || "", vitaName: t.userData.vitaName || null, w, h, rgba: px ? b64(px) : null,
      wrapS: t.wrapS, wrapT: t.wrapT, mag: t.magFilter, min: t.minFilter, flipY: t.flipY,
      srgb: t.colorSpace === THREE.SRGBColorSpace,
    });
    texIx.set(t.uuid, textures.length - 1);
    return textures.length - 1;
  };

  const materials = [], matIx = new Map(), otherKinds = {};
  const mat = (m) => {
    if (matIx.has(m.uuid)) return matIx.get(m.uuid);
    let d;
    if (m.isPsxMaterial) {
      const u = m.uniforms;
      d = {
        kind: "psx", name: m.name, vitaName: m.userData.vitaName || null,
        color: u.diffuse.value.toArray(), emissive: u.emissive.value.toArray(), opacity: u.opacity.value,
        map: tex(u.map.value), alphaTest: u.psxAlphaTest.value,
        unlit: "PSX_UNLIT" in m.defines, affine: !("PSX_NO_AFFINE" in m.defines), twoSided: "PSX_TWO_SIDED" in m.defines,
        side: m.side, fog: m.fog, vertexColors: m.vertexColors, transparent: m.transparent,
        depthWrite: m.depthWrite, depthTest: m.depthTest, decal: m.polygonOffset, blending: m.blending, visible: m.visible,
      };
    } else {
      otherKinds[m.type] = (otherKinds[m.type] || 0) + 1;
      d = {
        kind: m.type, name: m.name, vitaName: m.userData.vitaName || null,
        color: m.color ? m.color.toArray() : [1, 1, 1], emissive: m.emissive ? m.emissive.toArray() : [0, 0, 0],
        opacity: m.opacity ?? 1, map: tex(m.map), alphaTest: m.alphaTest ?? 0, unlit: m.type === "MeshBasicMaterial",
        affine: true, twoSided: m.side === THREE.DoubleSide, side: m.side, fog: m.fog ?? true, vertexColors: m.vertexColors,
        transparent: m.transparent, depthWrite: m.depthWrite, depthTest: m.depthTest, decal: m.polygonOffset,
        blending: m.blending, visible: m.visible,
      };
    }
    materials.push(d);
    matIx.set(m.uuid, materials.length - 1);
    return materials.length - 1;
  };

  const geoms = [], geoIx = new Map();
  const geo = (g) => {
    if (geoIx.has(g.uuid)) return geoIx.get(g.uuid);
    const a = g.attributes;
    geoms.push({
      position: attr(a.position), normal: attr(a.normal), uv: attr(a.uv), color: attr(a.color),
      index: g.index ? b64(Uint32Array.from(g.index.array)) : null, indexCount: g.index ? g.index.count : 0,
      groups: g.groups.map((x) => [x.start, x.count, x.materialIndex]),
    });
    geoIx.set(g.uuid, geoms.length - 1);
    return geoms.length - 1;
  };

  const nodes = [], lights = [];
  const v = new THREE.Vector3();
  const walk = (o, parent) => {
    if (skip.has(o) || o.isCamera) return;
    const n = {
      name: o.name || "", parent, type: o.isMesh ? "mesh" : o.isLight ? "light" : "group",
      pos: o.position.toArray(), quat: o.quaternion.toArray(), scale: o.scale.toArray(),
      visible: o.visible, keep: !!o.userData.vitaKeep, renderOrder: o.renderOrder,
    };
    if (o.isMesh) {
      if (o.isInstancedMesh || o.isSkinnedMesh) n.warn = o.type;
      n.geo = geo(o.geometry);
      n.mat = Array.isArray(o.material) ? o.material.map(mat) : mat(o.material);
    }
    if (o.isLight) {
      o.getWorldPosition(v);
      lights.push({
        name: o.name, kind: o.type, color: o.color.toArray(), intensity: o.intensity, distance: o.distance ?? 0,
        decay: o.decay ?? 2, pos: v.toArray(), angle: o.angle ?? 0, penumbra: o.penumbra ?? 0,
        ground: o.groundColor ? o.groundColor.toArray() : null, node: nodes.length,
      });
    }
    const me = nodes.length;
    nodes.push(n);
    for (const c of o.children) walk(c, me);
  };
  walk(C.scene, -1);

  const posters = O.posters.map((t, i) => { nameTex(t, "poster_" + (i + 1)); return tex(t); });
  const fog = C.scene.fog ? { color: C.scene.fog.color.toArray(), near: C.scene.fog.near, far: C.scene.fog.far } : null;
  const cams = C.cams.defs.map((d) => ({ id: d.id, room: d.room, name: d.name, pos: d.pos, look: d.look }));
  return { nodes, geoms, materials, textures, lights, fog, posters, cams, otherKinds };
}
