#include "UpgradeLogic.h"

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

static unsigned int NextRand(unsigned int* s)
{
    // xorshift32 — своё RNG, не зависит от CRT и состояния игры
    unsigned int x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return x;
}

static float Rand01(unsigned int* s)
{
    return (float)(NextRand(s) & 0xFFFFFF) / 16777216.0f;
}

SpinResult SimulateSpin(float chance, unsigned int* seedState)
{
    if (*seedState == 0) *seedState = 0x12345678u;

    SpinResult r;
    r.win = Rand01(seedState) < chance;
    r.startDeg = 0.0f;

    float sweep = 360.0f * (chance < 0.0f ? 0.0f : (chance > 0.75f ? 0.75f : chance));
    float target;
    if (r.win)
    {
        float lo = 1.0f, hi = sweep - 1.0f;
        target = (hi <= lo) ? sweep * 0.5f : lo + Rand01(seedState) * (hi - lo);
    }
    else
    {
        float lo = sweep + 1.0f, hi = 359.0f;
        target = (hi <= lo) ? sweep + (360.0f - sweep) * 0.5f : lo + Rand01(seedState) * (hi - lo);
    }

    r.endDeg = 360.0f * 5.0f + target; // 5 полных оборотов + доводка
    r.duration = 2.5f;
    return r;
}

float EaseOutCubic(float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}
