#pragma once
#include "raylib.h"
#include "raymath.h"
#include <cmath>
#include <cstdlib>

inline float Frand(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
inline float Len(Vector2 v) { return sqrtf(v.x * v.x + v.y * v.y); }
inline float Dist(Vector2 a, Vector2 b) { return Len(Vector2{a.x - b.x, a.y - b.y}); }
inline float Dot(Vector2 a, Vector2 b) { return a.x * b.x + a.y * b.y; }
inline float Cross(Vector2 a, Vector2 b) { return a.x * b.y - a.y * b.x; }
inline float Sgn(float v) { return v < 0.0f ? -1.0f : 1.0f; }
inline Vector2 Perp(Vector2 v) { return Vector2{-v.y, v.x}; }

inline Vector2 Norm(Vector2 v, Vector2 fallback = Vector2{0, 0})
{
    float l = Len(v);
    return l > 1e-5f ? Vector2{v.x / l, v.y / l} : fallback;
}

inline float AngleBetween(Vector2 a, Vector2 b)
{
    a = Norm(a);
    b = Norm(b);
    return acosf(Clamp(Dot(a, b), -1.0f, 1.0f));
}

// Smoothly rotate a unit direction towards another one.
inline Vector2 TurnTowards(Vector2 cur, Vector2 target, float t)
{
    return Norm(Vector2Lerp(cur, target, Clamp(t, 0.0f, 1.0f)), target);
}
