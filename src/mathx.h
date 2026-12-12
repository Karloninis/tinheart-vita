// Small vector/matrix kit. Matrices are column-major like GL and three.js (m[col*4+row]).
#pragma once
#include <cmath>
#include <cstring>
#include <cstdlib>

struct V3 {
  float x = 0, y = 0, z = 0;
  V3() {}
  V3(float a, float b, float c) : x(a), y(b), z(c) {}
  V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(float s) const { return {x * s, y * s, z * s}; }
  V3 mul(const V3& o) const { return {x * o.x, y * o.y, z * o.z}; }
};
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 normalize(const V3& a) { float l = length(a); return l > 1e-8f ? a * (1.0f / l) : V3(0, 0, 0); }

struct Quat { float x = 0, y = 0, z = 0, w = 1; };

struct M4 {
  float m[16];
  M4() { identity(); }
  struct NoInit {};
  explicit M4(NoInit) {}  // for code that writes all 16 entries itself
  void identity() { std::memset(m, 0, sizeof m); m[0] = m[5] = m[10] = m[15] = 1; }
  float& operator()(int r, int c) { return m[c * 4 + r]; }
  float operator()(int r, int c) const { return m[c * 4 + r]; }
  M4 operator*(const M4& b) const {
    M4 o;
    for (int c = 0; c < 4; c++)
      for (int r = 0; r < 4; r++) {
        float s = 0;
        for (int k = 0; k < 4; k++) s += (*this)(r, k) * b(k, c);
        o(r, c) = s;
      }
    return o;
  }
  V3 point(const V3& p) const {
    return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
  }
  static M4 trs(const V3& t, const Quat& q, const V3& s) {
    M4 o;
    float x = q.x, y = q.y, z = q.z, w = q.w;
    o(0, 0) = (1 - 2 * (y * y + z * z)) * s.x; o(0, 1) = 2 * (x * y - z * w) * s.y;       o(0, 2) = 2 * (x * z + y * w) * s.z;
    o(1, 0) = 2 * (x * y + z * w) * s.x;       o(1, 1) = (1 - 2 * (x * x + z * z)) * s.y; o(1, 2) = 2 * (y * z - x * w) * s.z;
    o(2, 0) = 2 * (x * z - y * w) * s.x;       o(2, 1) = 2 * (y * z + x * w) * s.y;       o(2, 2) = (1 - 2 * (x * x + y * y)) * s.z;
    o(0, 3) = t.x; o(1, 3) = t.y; o(2, 3) = t.z;
    return o;
  }
  static M4 perspective(float fovyDeg, float aspect, float n, float f) {
    M4 o; std::memset(o.m, 0, sizeof o.m);
    float t = 1.0f / std::tan(fovyDeg * 3.14159265f / 360.0f);
    o(0, 0) = t / aspect; o(1, 1) = t; o(2, 2) = -(f + n) / (f - n); o(2, 3) = -2 * f * n / (f - n); o(3, 2) = -1;
    return o;
  }
  // rigid inverse (rotation + translation only, as cameras are)
  M4 rigidInverse() const {
    M4 o;
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o(r, c) = (*this)(c, r);
    V3 t(m[12], m[13], m[14]);
    o(0, 3) = -(o(0, 0) * t.x + o(0, 1) * t.y + o(0, 2) * t.z);
    o(1, 3) = -(o(1, 0) * t.x + o(1, 1) * t.y + o(1, 2) * t.z);
    o(2, 3) = -(o(2, 0) * t.x + o(2, 1) * t.y + o(2, 2) * t.z);
    return o;
  }
};

// three.js Euler -> quaternion
inline Quat quatEuler(float x, float y, float z, const char* order) {
  float c1 = std::cos(x / 2), c2 = std::cos(y / 2), c3 = std::cos(z / 2), s1 = std::sin(x / 2), s2 = std::sin(y / 2), s3 = std::sin(z / 2);
  Quat q;
  if (order[0] == 'Y') {  // YXZ
    q.x = s1 * c2 * c3 + c1 * s2 * s3; q.y = c1 * s2 * c3 - s1 * c2 * s3; q.z = c1 * c2 * s3 - s1 * s2 * c3; q.w = c1 * c2 * c3 + s1 * s2 * s3;
  } else {  // XYZ
    q.x = s1 * c2 * c3 + c1 * s2 * s3; q.y = c1 * s2 * c3 - s1 * c2 * s3; q.z = c1 * c2 * s3 + s1 * s2 * c3; q.w = c1 * c2 * c3 - s1 * s2 * s3;
  }
  return q;
}
inline Quat quatMul(const Quat& a, const Quat& b) {
  return {a.x * b.w + a.w * b.x + a.y * b.z - a.z * b.y, a.y * b.w + a.w * b.y + a.z * b.x - a.x * b.z,
          a.z * b.w + a.w * b.z + a.x * b.y - a.y * b.x, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat quatConj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat quatNorm(const Quat& q) {
  float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return l > 0 ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat();
}
inline V3 quatRotate(const Quat& q, const V3& v) {
  V3 u(q.x, q.y, q.z);
  V3 t = cross(u, v) * 2.0f;
  return v + t * q.w + cross(u, t);
}
// three's Quaternion.setFromUnitVectors
inline Quat quatFromUnitVectors(const V3& a, const V3& b) {
  float r = dot(a, b) + 1;
  Quat q;
  if (r < 1e-6f) {
    r = 0;
    if (std::fabs(a.x) > std::fabs(a.z)) { q.x = -a.y; q.y = a.x; q.z = 0; q.w = r; }
    else { q.x = 0; q.y = -a.z; q.z = a.y; q.w = r; }
  } else {
    V3 c = cross(a, b);
    q.x = c.x; q.y = c.y; q.z = c.z; q.w = r;
  }
  return quatNorm(q);
}
// general 4x4 inverse (column-major)
inline M4 inverse(const M4& a) {
  const float* m = a.m;
  float inv[16];
  inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
  inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
  inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
  inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
  inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
  inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
  inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
  inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
  inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
  inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
  inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
  inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
  inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
  inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
  inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
  inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
  float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
  M4 o;
  if (std::fabs(det) < 1e-20f) return o;
  det = 1.0f / det;
  for (int i = 0; i < 16; i++) o.m[i] = inv[i] * det;
  return o;
}
// a * b for affine matrices (bottom row 0 0 0 1, as every node's TRS is): operator* without the terms that are
// always 0 (written so the compiler vectorises it, like operator*)
inline M4 affineMul(const M4& a, const M4& b) {
  M4 o{M4::NoInit{}};
  for (int c = 0; c < 4; c++)
    for (int r = 0; r < 4; r++) o.m[c * 4 + r] = a.m[r] * b.m[c * 4] + a.m[4 + r] * b.m[c * 4 + 1] + a.m[8 + r] * b.m[c * 4 + 2];
  for (int r = 0; r < 4; r++) o.m[12 + r] += a.m[12 + r];
  return o;
}
// inverse of an affine matrix: the 3x3 part by cofactors, then the translation (a fraction of inverse()'s work)
inline M4 affineInverse(const M4& m4) {
  const float* m = m4.m;
  float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
  float c0 = e * i - f * h, c1 = f * g - d * i, c2 = d * h - e * g;
  float det = a * c0 + b * c1 + c * c2;
  M4 o;
  if (std::fabs(det) < 1e-20f) return o;
  float id = 1.0f / det;
  float* r = o.m;
  r[0] = c0 * id; r[4] = (c * h - b * i) * id; r[8] = (b * f - c * e) * id;
  r[1] = c1 * id; r[5] = (a * i - c * g) * id; r[9] = (c * d - a * f) * id;
  r[2] = c2 * id; r[6] = (b * g - a * h) * id; r[10] = (a * e - b * d) * id;
  float tx = m[12], ty = m[13], tz = m[14];
  r[12] = -(r[0] * tx + r[4] * ty + r[8] * tz);
  r[13] = -(r[1] * tx + r[5] * ty + r[9] * tz);
  r[14] = -(r[2] * tx + r[6] * ty + r[10] * tz);
  r[3] = r[7] = r[11] = 0; r[15] = 1;
  return o;
}
inline V3 dirTransform(const M4& m, const V3& v) {  // three's transformDirection (normalised)
  return normalize(V3(m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z, m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z, m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z));
}
// rotation part of a matrix as a quaternion (columns normalised first, like three's decompose)
inline Quat quatOfMatrix(const M4& a) {
  V3 c0(a.m[0], a.m[1], a.m[2]), c1(a.m[4], a.m[5], a.m[6]), c2(a.m[8], a.m[9], a.m[10]);
  c0 = normalize(c0); c1 = normalize(c1); c2 = normalize(c2);
  float m00 = c0.x, m10 = c0.y, m20 = c0.z, m01 = c1.x, m11 = c1.y, m21 = c1.z, m02 = c2.x, m12 = c2.y, m22 = c2.z;
  Quat q;
  float tr = m00 + m11 + m22;
  if (tr > 0) { float s = 0.5f / std::sqrt(tr + 1.0f); q.w = 0.25f / s; q.x = (m21 - m12) * s; q.y = (m02 - m20) * s; q.z = (m10 - m01) * s; }
  else if (m00 > m11 && m00 > m22) { float s = 2.0f * std::sqrt(1.0f + m00 - m11 - m22); q.w = (m21 - m12) / s; q.x = 0.25f * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s; }
  else if (m11 > m22) { float s = 2.0f * std::sqrt(1.0f + m11 - m00 - m22); q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25f * s; q.z = (m12 + m21) / s; }
  else { float s = 2.0f * std::sqrt(1.0f + m22 - m00 - m11); q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25f * s; }
  return q;
}
inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
// a camera's world matrix looking from eye at target (three's Object3D.lookAt for cameras: -z faces the target)
inline M4 cameraLookAt(const V3& eye, const V3& target) {
  V3 z = normalize(eye - target), x = normalize(cross(V3(0, 1, 0), z)), y = cross(z, x);
  M4 o;
  o(0, 0) = x.x; o(1, 0) = x.y; o(2, 0) = x.z;
  o(0, 1) = y.x; o(1, 1) = y.y; o(2, 1) = y.z;
  o(0, 2) = z.x; o(1, 2) = z.y; o(2, 2) = z.z;
  o(0, 3) = eye.x; o(1, 3) = eye.y; o(2, 3) = eye.z;
  return o;
}
inline float frand() { return (float)std::rand() / (float)RAND_MAX; }
