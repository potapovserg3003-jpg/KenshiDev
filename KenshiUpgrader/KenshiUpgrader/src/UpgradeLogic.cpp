#include "UpgradeLogic.h"
#include <cmath>

float ComputeChance(float srcPrice, float tgtPrice)
{
    if (tgtPrice <= 0.0f) return 0.05f;
    float ratio = srcPrice / tgtPrice;
    float ch = 0.05f + 0.70f * ratio;
    if (ch > 0.75f) ch = 0.75f;
    if (ch < 0.05f) ch = 0.05f;
    return ch;
}

static inline float rand01(unsigned int* seed)
{
    *seed = (*seed) * 1103515245u + 12345u;
    return (float)((*seed >> 16) & 0x7fff) / 32767.0f;
}

SpinResult SimulateSpin(float chance, unsigned int* seed)
{
    SpinResult r;
    r.duration = 2.5f;
    float sweep = 360.0f * chance;
    bool win = (rand01(seed) < chance);
    r.win = win;

    float target;
    if (win)
        target = (360.0f - sweep) + rand01(seed) * (sweep - 1.0f);
    else
        target = sweep + rand01(seed) * (360.0f - sweep - 1.0f);

    target = fmodf(target, 360.0f);
    if (target < 0) target += 360.0f;

    r.startDeg = 0.0f;
    r.endDeg = 360.0f * 5.0f + target;
    return r;
}

float EaseOutCubic(float t)
{
    if (t < 0) t = 0; if (t > 1) t = 1;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

const char* QualityName(float q)
{
    if (q < 0.2f) return "Poor";
    if (q < 0.4f) return "Normal";
    if (q < 0.6f) return "Good";
    if (q < 0.8f) return "Excellent";
    return "Master";
}