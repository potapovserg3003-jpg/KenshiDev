#pragma once

struct SpinResult {
    float startDeg;
    float endDeg;
    float duration;
    bool  win;
};

float       ComputeChance(float srcPrice, float tgtPrice);
SpinResult  SimulateSpin(float chance, unsigned int* seed);
float       EaseOutCubic(float t);
const char* QualityName(float q);  // только объявление!