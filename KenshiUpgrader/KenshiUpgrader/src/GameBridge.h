#pragma once
#include <vector>
#include <string>
#include <map>

class Item;
class Character;
class GameData;

struct SourceEntry
{
    Item* item;
    Character* owner;
};

struct TargetEntry
{
    GameData* def;
    float price;
};

namespace GameBridge
{
    // Все предметы всех персонажей игрока
    void CollectSources(std::vector<SourceEntry>& out);

    // Все определения предметов игры (оружие/броня/прочее),
    // дороже priceMin, с фильтром по подстроке имени (UTF-8, может быть nullptr)
    void CollectTargets(float priceMin, const char* nameFilter, std::vector<TargetEntry>& out);

    // Точная цена инстанса предмета с учётом качества
    float PriceOf(Item* item);

    // Выполнить улучшение. win=true -> item заменяется на def того же качества,
    // win=false -> item уничтожается. Возвращает false при отказе (нет места).
    bool PerformUpgrade(Character* owner, Item* item, GameData* def, bool win);
}
