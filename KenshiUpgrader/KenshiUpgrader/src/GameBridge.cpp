#ifdef _MSC_VER
#define snprintf _snprintf
#endif

#include "GameBridge.h"
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Character.h>
#include <kenshi/Inventory.h>
#include <kenshi/Item.h>
#include <kenshi/GameData.h>
#include <kenshi/RootObjectFactory.h>
#include <kenshi/util/hand.h>
#include <kenshi/util/lektor.h>
#include <Debug.h>
#include <map>
#include <cctype>

static inline const hand& NullHand()
{
    static hand h;
    return h;
}

void GameBridge::CollectSources(std::vector<SourceEntry>& out)
{
    out.clear();
    if (!ou || !ou->player) return;

    try
    {
        const lektor<Character*>& chars = ou->player->getAllPlayerCharacters();
        for (uint32_t i = 0; i < chars.size(); ++i)
        {
            Character* c = chars[i];
            if (!c || !c->inventory) continue;

            const lektor<Item*>& items = c->inventory->getAllItems();
            for (uint32_t j = 0; j < items.size(); ++j)
            {
                if (items[j])
                {
                    SourceEntry e;
                    e.item = items[j];
                    e.owner = c;
                    out.push_back(e);
                }
            }
        }
    }
    catch (...)
    {
        DebugLog("KenshiUpgrader: CollectSources EXCEPTION");
    }
}

static std::map<std::string, int> g_priceCache;

static int ProbePrice(GameData* def)
{
    if (!def) return -1;

    std::map<std::string, int>::iterator it = g_priceCache.find(def->stringID);
    if (it != g_priceCache.end()) return it->second;

    if (!ou || !ou->theFactory) return -1;

    try
    {
        Item* probe = ou->theFactory->createItem(def, NullHand(), NULL, NULL, 1, NULL);
        if (!probe)
        {
            g_priceCache[def->stringID] = -1;
            return -1;
        }

        int p = probe->getValueSingle(true);

        if (probe->getInventory())
            probe->getInventory()->removeItemAutoDestroy(probe, 1);
        else
            ou->destroy(probe, false, "KenshiUpgrader");

        g_priceCache[def->stringID] = p;
        return p;
    }
    catch (...)
    {
        g_priceCache[def->stringID] = -1;
        return -1;
    }
}

static bool NameMatches(GameData* def, const char* filter)
{
    if (!filter || !filter[0]) return true;
    std::string n = def->name, f(filter);
    for (size_t i = 0; i < n.size(); ++i) n[i] = (char)tolower((unsigned char)n[i]);
    for (size_t i = 0; i < f.size(); ++i) f[i] = (char)tolower((unsigned char)f[i]);
    return n.find(f) != std::string::npos;
}

void GameBridge::CollectTargets(float priceMin, const char* nameFilter, std::vector<TargetEntry>& out)
{
    out.clear();
    if (!ou) return;

    try
    {
        const itemType types[] = { WEAPON, ARMOUR, ITEM };
        for (int t = 0; t < 3; ++t)
        {
            lektor<GameData*> defs;
            ou->gamedata.getDataOfType(defs, types[t]);
            for (uint32_t i = 0; i < defs.size(); ++i)
            {
                GameData* d = defs[i];
                if (!d || !d->isValid()) continue;
                if (!NameMatches(d, nameFilter)) continue;
                int p = ProbePrice(d);
                if (p < (int)priceMin) continue;
                TargetEntry e;
                e.def = d;
                e.price = (float)p;
                out.push_back(e);
            }
        }

        for (size_t i = 0; i + 1 < out.size(); ++i)
            for (size_t j = i + 1; j < out.size(); ++j)
                if (out[j].price < out[i].price)
                {
                    TargetEntry tmp = out[i];
                    out[i] = out[j];
                    out[j] = tmp;
                }
    }
    catch (...)
    {
        DebugLog("KenshiUpgrader: CollectTargets EXCEPTION");
    }
}

int GameBridge::PriceOf(Item* item)
{
    if (!item) return 0;
    try { return item->getValueSingle(true); }
    catch (...) { return 0; }
}

bool GameBridge::PerformUpgrade(Character* owner, Item* item, GameData* def, bool win)
{
    DebugLog("KenshiUpgrader: PerformUpgrade START");

    if (!owner || !owner->inventory || !item || !def)
    {
        DebugLog("KenshiUpgrader: PerformUpgrade - null pointer");
        return false;
    }

    try
    {
        float q = item->quality;
        int qty = item->quantity > 0 ? item->quantity : 1;

        DebugLog("KenshiUpgrader: quality=" + std::to_string((long long)(int)(q * 100)) +
            ", qty=" + std::to_string((long long)qty));

        if (!win)
        {
            DebugLog("KenshiUpgrader: LOSS - destroying item");
            owner->inventory->removeItemAutoDestroy(item, qty);
            DebugLog("KenshiUpgrader: LOSS - done");
            return true;
        }

        if (!ou || !ou->theFactory)
        {
            DebugLog("KenshiUpgrader: no factory");
            return false;
        }

        // Удаляем старый предмет
        DebugLog("KenshiUpgrader: removing old item");
        owner->inventory->removeItemAutoDestroy(item, qty);
        DebugLog("KenshiUpgrader: old item removed");

        // Создаём новый предмет
        DebugLog("KenshiUpgrader: creating new item");
        Item* result = ou->theFactory->createItem(def, NullHand(), NULL, NULL, qty, NULL);
        if (!result)
        {
            DebugLog("KenshiUpgrader: createItem returned NULL");
            return false;
        }
        DebugLog("KenshiUpgrader: new item created");

        result->quality = q;
        DebugLog("KenshiUpgrader: quality set");

        // Даём предмет через giveItem
        DebugLog("KenshiUpgrader: calling giveItem");
        owner->giveItem(result, true, false);
        DebugLog("KenshiUpgrader: giveItem done");

        DebugLog("KenshiUpgrader: PerformUpgrade SUCCESS");
        return true;
    }
    catch (...)
    {
        DebugLog("KenshiUpgrader: PerformUpgrade EXCEPTION");
        return false;
    }
}