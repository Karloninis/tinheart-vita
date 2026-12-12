// Runs inside Café Tin Heart's page (Playwright evaluate): the four animatronics, fully built (repainted VRMs with
// their bolts, jaw, key, props and eye glows), in their rest pose, as plain data for pack_cast.py. Then Walter, the
// secret (characters/ghost.ts: restyled Base_Male, hat, glasses, cane), the same way: his poses go out as variants,
// and "extras" name the nodes and materials his code drives (head, cane parts, eye and glow materials).
// Per character: nodes (rest TRS), meshes (skinned: bone node indices + inverses + bind matrix; rigid: their node),
// the face morphs the game uses, MToon / PSX / sprite materials, the humanoid rig's normalised->raw rotations,
// spring bones and colliders, and the CastDef data (poses, variants, faces) plus the nodes the code animates.
async () => {
  const C = window.closingTime, THREE = C.THREE;
  const ghost = await C.walterReady();
  const b64 = (ta) => {
    const u8 = new Uint8Array(ta.buffer, ta.byteOffset, ta.byteLength);
    let s = "";
    for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
    return btoa(s);
  };
  const attr = (a, size) => {
    if (!a) return null;
    const n = a.count, k = size ?? a.itemSize, out = new Float32Array(n * k);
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
    if (img && img.data && img.width) { w = img.width; h = img.height; px = new Uint8Array(img.data.buffer.slice(0)); }
    else if (img) {
      w = img.width; h = img.height;
      const cv = document.createElement("canvas"); cv.width = w; cv.height = h;
      const cx = cv.getContext("2d"); cx.drawImage(img, 0, 0);
      px = new Uint8Array(cx.getImageData(0, 0, w, h).data.buffer);
    }
    textures.push({ name: t.name || "", w, h, rgba: px ? b64(px) : null, wrapS: t.wrapS, wrapT: t.wrapT, mag: t.magFilter, flipY: t.flipY, srgb: t.colorSpace === THREE.SRGBColorSpace });
    texIx.set(t.uuid, textures.length - 1);
    return textures.length - 1;
  };
  const MORPHS = new Set(["EYE_Close_R", "EYE_Close_L"]);
  for (const a of Object.values(C.chars)) for (const k of [...Object.keys(a.def.expr), ...Object.keys(a.def.scream)]) MORPHS.add(k);
  const GHOST_MORPHS = ["EYE_Close", "EYE_Sorrow", "BRW_Sorrow", "MTH_Down", "MTH_Sorrow", "EYE_Surprised", "BRW_Surprised", "MTH_O"];
  for (const k of GHOST_MORPHS) MORPHS.add(k);

  // Walter as an entry like the animatronics': his rest pose, his four poses (ghost.ts STAND / TABLE / WAIT, and WAIT
  // with LIFTED fully in), and the nodes his code moves
  const g = ghost;
  const poseOf = (name, shown) => { g.pose = name; g.shown = shown; g.lookYaw = 0; g.lookPitch = 0; return JSON.parse(JSON.stringify(g.currentPose())); };
  const ghostDef = {
    pose: {}, poses: { stand: { pose: poseOf("stand", 0) }, table: { pose: poseOf("table", 0) }, wait: { pose: poseOf("wait", 0) }, lifted: { pose: poseOf("wait", 1) } },
    expr: {}, scream: {}, twitchBones: [], lift: 0, eye: "#ffe6ff", name: "Walter",
  };
  g.pose = "stand"; g.shown = 0;
  g.shaft.scale.set(1, 1, 1); g.shaft.position.set(0, 0, 0); g.shaft.quaternion.identity();
  const crook = g.cane.getObjectByName("crook"); crook.position.set(0, 0, 0); crook.quaternion.identity();
  const actors = Object.entries(C.chars).map(([id, a]) => ({ id, a, root: a.root, vrm: a.vrm, faces: a.faces, keyOf: a.keyOf, ghost: false }));
  actors.push({ id: "walter", a: g, root: g.root, vrm: g.vrm, faces: g.faces, keyOf: g.keyOf, ghost: true });

  const out = {};
  for (const { id, a, ghost: isGhost } of actors) {
    // rest pose: normalised bones identity, springs back home, no bob, jaw shut, key unturned, at the origin
    if (!isGhost) { a.setVariant(""); a.scream = 0; }
    a.vrm.humanoid.resetNormalizedPose(); a.vrm.humanoid.update();
    a.vrm.springBoneManager?.reset();
    a.vrm.scene.position.set(0, 0, 0);
    if (!isGhost) { a.jaw.rotation.x = 0; a.key.userData.spin.rotation.z = 0; }  // (the game only ever sets these two angles)
    a.root.position.set(0, 0, 0); a.root.rotation.set(0, 0, 0); a.root.visible = true;
    a.root.updateMatrixWorld(true);
    for (const h of a.hangers ?? []) { const p = h.anchor.getWorldPosition(new THREE.Vector3()); h.obj.position.copy(p); h.obj.rotation.set(0, 0, 0); }
    a.root.updateMatrixWorld(true);

    const nodes = [], nodeIx = new Map(), meshes = [], materials = [], matIx = new Map();
    a.root.traverse((o) => { nodeIx.set(o, nodes.length); nodes.push(o); });
    const N = nodes.map((o) => ({
      name: o.name || "", parent: o.parent && nodeIx.has(o.parent) ? nodeIx.get(o.parent) : -1,
      pos: o.position.toArray(), quat: o.quaternion.toArray(), scale: o.scale.toArray(), visible: o.visible,
      kind: o.isBone ? "bone" : o.isSkinnedMesh ? "skin" : o.isMesh ? "mesh" : o.isSprite ? "sprite" : "node",
      world: o.matrixWorld.toArray(),
    }));
    const mat = (m) => {
      if (matIx.has(m.uuid)) return matIx.get(m.uuid);
      const u = m.uniforms || {};
      const d = {
        name: m.name || "", visible: m.visible, side: m.side, transparent: m.transparent, depthWrite: m.depthWrite,
        alphaTest: m.isPsxMaterial ? (u.psxAlphaTest?.value ?? 0) : (m.alphaTest ?? 0), fog: m.fog !== false,
      };
      if (m.isMToonMaterial) Object.assign(d, {
        kind: "mtoon", color: m.color.toArray(), shade: m.shadeColorFactor.toArray(), shift: m.shadingShiftFactor, toony: m.shadingToonyFactor,
        emissive: m.emissive.toArray(), emissiveIntensity: m.emissiveIntensity ?? 1, map: tex(m.map), shadeMap: tex(m.shadeMultiplyTexture),
        emissiveMap: tex(m.emissiveMap), v0compat: !!m.v0CompatShade, opacity: m.opacity, cutoff: m.alphaTest ?? 0,
      });
      else if (m.isPsxMaterial) Object.assign(d, {
        kind: "psx", color: u.diffuse.value.toArray(), emissive: u.emissive.value.toArray(), opacity: u.opacity.value, map: tex(u.map.value),
        unlit: "PSX_UNLIT" in m.defines, affine: !("PSX_NO_AFFINE" in m.defines), twoSided: "PSX_TWO_SIDED" in m.defines,
        vertexColors: m.vertexColors, decal: m.polygonOffset,
      });
      else if (m.isSpriteMaterial) Object.assign(d, { kind: "sprite", color: m.color.toArray(), opacity: m.opacity, map: tex(m.map), additive: m.blending === THREE.AdditiveBlending });
      else Object.assign(d, { kind: m.type, color: m.color ? m.color.toArray() : [1, 1, 1], map: tex(m.map) });
      materials.push(d); matIx.set(m.uuid, materials.length - 1);
      return materials.length - 1;
    };
    for (const o of nodes) {
      if (o.isSprite) { meshes.push({ node: nodeIx.get(o), sprite: true, mat: mat(o.material) }); continue; }
      if (!o.isMesh) continue;
      const g = o.geometry, at = g.attributes;
      const mats = Array.isArray(o.material) ? o.material : [o.material];
      const groups = Array.isArray(o.material) && g.groups.length ? g.groups.map((x) => [x.start, x.count, mat(mats[x.materialIndex])]) : [[0, g.index ? g.index.count : at.position.count, mat(mats[0])]];
      const md = { node: nodeIx.get(o), skinned: !!o.isSkinnedMesh, position: attr(at.position), normal: attr(at.normal), uv: attr(at.uv),
        index: g.index ? b64(Uint32Array.from(g.index.array)) : null, groups, morphs: {} };
      if (o.isSkinnedMesh) {
        md.skinIndex = attr(at.skinIndex, 4); md.skinWeight = attr(at.skinWeight, 4);
        md.bones = o.skeleton.bones.map((b) => nodeIx.get(b) ?? -1);
        md.boneInverses = b64(Float32Array.from(o.skeleton.boneInverses.flatMap((m) => m.toArray())));
        md.bindMatrix = o.bindMatrix.toArray();
      }
      if (g.morphAttributes.position && a.faces.includes(o)) {  // (Ghost and Animatronic both keep faces + keyOf)
        for (const [k, i] of Object.entries(a.keyOf)) if (MORPHS.has(k) && g.morphAttributes.position[i]) md.morphs[k] = attr(g.morphAttributes.position[i], 3);
      }
      meshes.push(md);
    }
    // humanoid: raw node + the rig's rotations (raw.q = inv(PW) * normalised.q * PW * boneRot)
    const rig = a.vrm.humanoid._normalizedHumanBones;
    const humanoid = {};
    for (const name of Object.keys(a.vrm.humanoid.humanBones)) {
      const raw = a.vrm.humanoid.getRawBoneNode(name);
      if (!raw || !nodeIx.has(raw) || !rig._parentWorldRotations[name]) continue;
      humanoid[name] = { node: nodeIx.get(raw), pw: rig._parentWorldRotations[name].toArray(), br: rig._boneRotations[name].toArray() };
    }
    // spring bones
    const sb = a.vrm.springBoneManager, joints = [], colliders = [], colIx = new Map();
    if (sb) {
      for (const c of sb.colliders) {
        colIx.set(c, colliders.length);
        const s = c.shape;
        colliders.push({ node: nodeIx.get(c) ?? -1, type: s.type, offset: s.offset.toArray(), radius: s.radius, tail: s.tail ? s.tail.toArray() : null, inside: !!s.inside });
      }
      for (const j of sb.joints) joints.push({
        bone: nodeIx.get(j.bone) ?? -1, child: j.child ? nodeIx.get(j.child) ?? -1 : -1, center: j.center ? nodeIx.get(j.center) ?? -1 : -1,
        hitRadius: j.settings.hitRadius, stiffness: j.settings.stiffness, gravityPower: j.settings.gravityPower, gravityDir: j.settings.gravityDir.toArray(),
        dragForce: j.settings.dragForce, colliders: j.colliderGroups.flatMap((cg) => cg.colliders.map((c) => colIx.get(c) ?? -1)),
        childPos: j._initialLocalChildPosition.toArray(), axis: j._boneAxis.toArray(),
      });
    }
    if (isGhost) {
      const hd = nodeIx.get(a.head);
      out[id] = {
        nodes: N, meshes, materials, humanoid, joints, colliders,
        vrm0: a.vrm.meta?.metaVersion === "0",
        def: ghostDef,
        lm: { eyeL: [0, 0, 0], eyeR: [0, 0, 0] },
        refs: { jaw: 0, key: 0, headC: hd, headF: hd, headE: hd, glows: [], hangers: [], vrmScene: nodeIx.get(a.vrm.scene), jawEuler: [0, 0, 0], keyEuler: [0, 0, 0] },
        extras: [
          { name: "ghost.head", index: hd }, { name: "ghost.cane", index: nodeIx.get(a.cane) }, { name: "ghost.shaft", index: nodeIx.get(a.shaft) },
          { name: "ghost.crook", index: nodeIx.get(crook) },
          ...a.eyeMats.map((m) => ({ name: "ghost.eye", index: matIx.get(m.uuid) ?? -1 })).filter((e) => e.index >= 0),
          ...a.glowMats.map((m) => ({ name: "ghost.glow", index: matIx.get(m.uuid) ?? -1 })).filter((e) => e.index >= 0),
        ],
      };
      continue;
    }
    const d = a.def;
    out[id] = {
      nodes: N, meshes, materials, humanoid, joints, colliders,
      vrm0: a.vrm.meta?.metaVersion === "0",
      def: { pose: d.pose, poses: d.poses ?? {}, expr: d.expr, scream: d.scream, twitchBones: d.twitchBones, lift: d.lift ?? 0, eye: d.eye, name: d.name },
      lm: { eyeL: a.lm.eyeL.toArray(), eyeR: a.lm.eyeR.toArray() },
      refs: {
        jaw: nodeIx.get(a.jaw), key: nodeIx.get(a.key.userData.spin), headC: nodeIx.get(a.headC), headF: nodeIx.get(a.headF), headE: nodeIx.get(a.headE),
        glows: a.glows.map((g) => nodeIx.get(g)), hangers: a.hangers.map((h) => ({ obj: nodeIx.get(h.obj), anchor: nodeIx.get(h.anchor), level: h.level })),
        vrmScene: nodeIx.get(a.vrm.scene),
        jawEuler: [a.jaw.rotation.x, a.jaw.rotation.y, a.jaw.rotation.z], keyEuler: [a.key.userData.spin.rotation.x, a.key.userData.spin.rotation.y, a.key.userData.spin.rotation.z],
      },
    };
  }
  return { cast: out, textures, morphs: [...MORPHS] };
}
