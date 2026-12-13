#pragma once
#include <vector>
#include <string>

class Item;
class Character;
class GameData;

struct SourceEntry { Item* item; Character* owner; };

struct TargetEntry
{
    GameData* def;
    float         price;
    float         quality;
    GameData* model;
    GameData* maker;
    std::string   gradeName;
    std::string   makerName;
    int           basePrice;
    Item* probe;
};

namespace GameBridge
{
    void CollectSources(std::vector<SourceEntry>& out);
    void CollectTargets(float priceMin, const char* nameFilter, std::vector<TargetEntry>& out);
    int  PriceOf(Item* item);
    bool PerformUpgrade(Character* owner, Item* item, GameData* def,
        GameData* model, GameData* maker, float targetQuality,
        Item* probe, bool win);
}