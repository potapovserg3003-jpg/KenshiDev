#include "GameBridge.h"
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/GameData.h>
#include <kenshi/RootObjectFactory.h>
#include <kenshi/util/lektor.h>
#include <map>
#include <string>

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

void GameBridge::CollectSources(std::vector<SourceEntry>& out)
{
    out.clear();
    if (!ou || !ou->player) return;

    lektor<Character*> chars;
    ou->player->getAllPlayerCharacters(chars);
    for (size_t i = 0; i < chars.size(); ++i)
    {
        Character* c = chars[i];
        if (!c || !c->inventory) continue;
        lektor<Item*> items;
        c->inventory->getAllItems(items);
        for (size_t j = 0; j < items.size(); ++j)
        {
            if (items[j])
            {
                SourceEntry entry;
                entry.item = items[j];
                entry.owner = c;
                out.push_back(entry);
            }
        }
    }
}

static std::map<std::string, float> g_priceCache;

static float ProbePrice(GameData* def)
{
    std::map<std::string, float>::iterator it = g_priceCache.find(def->stringID);
    if (it != g_priceCache.end()) return it->second;
    if (!ou || !ou->theFactory) return -1.0f;

    Item* probe = ou->theFactory->createItem(def, hand::NULL_HAND, NULL, NULL, 1, NULL);
    if (!probe) { 
        g_priceCache[def->stringID] = -1.0f; 
        return -1.0f; 
    }

    float p = probe->getValueSingle(true);

    if (probe->getInventory()) {
        probe->getInventory()->removeItem(probe, 1);
    } else {
        ou->theFactory->destroyItem(probe);
    }

    g_priceCache[def->stringID] = p;
    return p;
}

static bool NameMatches(GameData* def, const char* filter)
{
    if (!filter || !filter[0]) return true;
    std::string n = def->name;
    std::string f(filter);
    for (size_t i = 0; i < n.size(); ++i) n[i] = (char)tolower((unsigned char)n[i]);
    for (size_t i = 0; i < f.size(); ++i) f[i] = (char)tolower((unsigned char)f[i]);
    return n.find(f) != std::string::npos;
}

void GameBridge::CollectTargets(float priceMin, const char* nameFilter, std::vector<TargetEntry>& out)
{
    out.clear();
    if (!ou) return;

    const itemType types[] = { WEAPON, ARMOUR, ITEM };
    for (int t = 0; t < 3; ++t)
    {
        lektor<GameData*> defs;
        ou->gamedata.getDataOfType(defs, types[t]);
        for (size_t i = 0; i < defs.size(); ++i)
        {
            GameData* d = defs[i];
            if (!d || !d->isValid()) continue;
            if (!NameMatches(d, nameFilter)) continue;
            float p = ProbePrice(d);
            if (p < priceMin) continue;
            TargetEntry entry;
            entry.def = d;
            entry.price = p;
            out.push_back(entry);
        }
    }
    for (size_t i = 0; i + 1 < out.size(); ++i)
        for (size_t j = i + 1; j < out.size(); ++j)
            if (out[j].price < out[i].price) { TargetEntry tmp = out[i]; out[i] = out[j]; out[j] = tmp; }
}

float GameBridge::PriceOf(Item* item)
{
    return item ? item->getValueSingle(true) : 0.0f;
}

bool GameBridge::PerformUpgrade(Character* owner, Item* item, GameData* def, bool win)
{
    if (!owner || !owner->inventory || !item || !def) return false;

    float q = item->quality;
    int qty = item->quantity > 0 ? item->quantity : 1;

    if (!win)
    {
        owner->inventory->removeItem(item, qty);
        return true;
    }

    if (!ou || !ou->theFactory) return false;

    owner->inventory->removeItem(item, qty);

    Item* result = ou->theFactory->createItem(def, hand::NULL_HAND, NULL, NULL, qty, NULL);
    if (result)
    {
        result->quality = q;
        owner->inventory->addItem(result);
        return true;
    }

    return false;
}