#pragma once
inline const char* QualityName(float q) // q = 0..1 (= level/100)
{
    int lvl = (int)(q * 100.0f + 0.5f);
    if (lvl < 13) return "Прото класс";
    if (lvl < 30) return "Низкий класс";
    if (lvl < 50) return "Стандартный класс";
    if (lvl < 70) return "Высокий класс";
    if (lvl < 88) return "Специальный класс";
    return "Мастерский класс";
}