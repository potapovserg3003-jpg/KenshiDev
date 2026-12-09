#pragma once

// Отображаемое название качества по float item->quality (0..1).
// TODO: сверить пороги с игрой — поправь здесь, если названия не совпадают.
inline const char* QualityName(float q)
{
    if (q < 0.10f) return "Прототип";
    if (q < 0.35f) return "Ветхий";
    if (q < 0.65f) return "Обычный";
    if (q < 0.85f) return "Высококач.";
    if (q < 0.95f) return "Специалист";
    return "Шедевр";
}
