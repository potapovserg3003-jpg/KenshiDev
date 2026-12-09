#pragma once

// Шанс улучшения из соотношения цен. Не выше 75%.
inline float ComputeChance(float priceFrom, float priceTo)
{
    if (priceTo <= 0.0f) return 0.0f;
    float c = priceFrom / priceTo;
    return c < 0.0f ? 0.0f : (c > 0.75f ? 0.75f : c);
}

struct SpinResult
{
    bool  win;
    float startDeg;   // угол стрелки на старте (0 = вверх, по часовой)
    float endDeg;     // угол на финише
    float duration;   // секунды
};

// Генерация спина: зелёная зона занимает [0 .. 360*chance] градусов от верха.
// win: цель внутри зоны, иначе — в красной части.
SpinResult SimulateSpin(float chance, unsigned int* seedState);

float EaseOutCubic(float t);
