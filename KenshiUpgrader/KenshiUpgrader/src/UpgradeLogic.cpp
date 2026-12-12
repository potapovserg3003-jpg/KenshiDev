#include "UpgradeLogic.h"
#include <cmath>

float ComputeChance(float srcPrice, float tgtPrice)
{
    //121 147
    //if (tgtPrice <= 0.0f) return 0.05f;
    float ratio = srcPrice / tgtPrice;
    float ch = ratio;
    if (ch > 0.75f) ch = 0.75f;
    //if (ch < 0.05f) ch = 0.05f;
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

    // Определяем результат
    bool win = (rand01(seed) < chance);
    r.win = win;

    // Защита от граничных случаев (1 градус запаса)
    const float epsilon = 1.5f;

    float target;
    if (win)
    {
        // Зелёная зона: указатель должен остановиться в [360-sweep+eps, 360-eps]
        // rel = (360 - target) mod 360, должно быть <= sweep
        target = (360.0f - sweep + epsilon) + rand01(seed) * (sweep - 2.0f * epsilon);
    }
    else
    {
        // Белая зона: указатель должен остановиться в [eps, 360-sweep-eps]
        // rel = (360 - target) mod 360, должно быть > sweep
        target = epsilon + rand01(seed) * (360.0f - sweep - 2.0f * epsilon);
    }

    // Нормализация
    target = fmodf(target, 360.0f);
    if (target < 0) target += 360.0f;

    r.startDeg = 0.0f;
    r.endDeg = 360.0f * 5.0f + target;  // 5 полных оборотов + остановка

    return r;
}

float EaseOutCubic(float t)
{
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}