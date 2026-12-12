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
#include <vector>
#include <string>
#include <cctype>
#include <cstdio>

static inline const hand& NullHand() { static hand h; return h; }
struct CharWeaponTrampoline : public Character
{
    static Item* callGenerate(Character* self, GameData* weapon, GameData* manufacturer)
    {
        Item* (Character:: * p)(GameData*, GameData*) = &CharWeaponTrampoline::generateWeapon;
        return (self->*p)(weapon, manufacturer);
    }
};

// Парсим числовой префикс из stringID вида "1059-gamedata.base"
static int ParseLeadingInt(const std::string& s)
{
    size_t i = 0;
    while (i < s.size() && isdigit((unsigned char)s[i])) ++i;
    if (i == 0) return -1;
    return atoi(s.substr(0, i).c_str());
}

// ============================================================
// Таблицы классов (уровни 1-100)
// ============================================================
struct GradeEntry { const char* name; int level; float priceMult; };
static const GradeEntry ARMOUR_GRADES[] = {
    {"Прото класс",        5, 0.40f},
    {"Низкий класс",      20, 0.60f},
    {"Стандартный класс", 40, 1.00f},
    {"Высокий класс",     60, 1.40f},
    {"Специальный класс", 80, 1.80f},
    {"Мастерский класс",  95, 2.50f},
};
static const int NUM_ARMOUR_GRADES = 6;

// Оружие: modelSID / makerSID — числовые префиксы stringID (из дампа игры)
struct WeaponGrade {
    const char* name;       // класс (отображаемый)
    int modelSID;
    int makerSID;
    int level;
    float modelMult;
    float makerMult;
    const char* makerName;  // производитель (отображаемый)
};
static const WeaponGrade WEAPON_GRADES[] = {
    {"Ржавый хлам",          913,  912,   5, 0.30f, 0.30f, "Неизвестно"},
    {"Ржавеющий клинок",     916,  912,  10, 0.30f, 0.30f, "Неизвестно"},
    {"Средненький лом",      918,  917,  15, 0.80f, 0.80f, "Древние"},
    {"Очень старый клинок",  925,  917,  20, 0.80f, 0.80f, "Древние"},
    {"Старый клинок",        926,  917,  25, 0.80f, 0.80f, "Древние"},
    {"Катун No. 1",         1058, 1057,  30, 1.20f, 1.20f, "Катунский Кулибин"},
    {"Катун No. 2",         1061, 1057,  35, 1.20f, 1.20f, "Катунский Кулибин"},
    {"Катун No. 3",         1060, 1057,  40, 1.20f, 1.20f, "Катунский Кулибин"},
    {"Mk I",                1059,  927,  50, 1.20f, 1.20f, "Скелеты-кузнецы"},
    {"Mk II",               1067,  927,  55, 1.20f, 1.20f, "Скелеты-кузнецы"},
    {"Mk III",               930,  927,  60, 1.20f, 1.20f, "Скелеты-кузнецы"},
    {"Лезвие тип 1",        1068, 1070,  70, 1.40f, 1.40f, "Идущие по Клинку"},
    {"Лезвие тип 2",        1071, 1070,  75, 1.40f, 1.40f, "Идущие по Клинку"},
    {"Лезвие тип 3",        1069, 1070,  80, 1.40f, 1.40f, "Идущие по Клинку"},
    {"Мейто",              52293, 52288, 100, 2.00f, 2.00f, "Крест"},
};
static const int NUM_WEAPON_GRADES = 15;

// ============================================================
// UTF-8 поиск
// ============================================================
static void ToLowerUTF8(std::string& s)
{
    for (size_t i = 0; i + 1 < s.size(); ++i)
    {
        unsigned char c0 = (unsigned char)s[i];
        unsigned char c1 = (unsigned char)s[i + 1];
        if (c0 == 0xD0 && c1 >= 0x90 && c1 <= 0xAF)
        {
            if (c1 <= 0x9F) s[i + 1] = (char)(c1 + 0x20);
            else { s[i] = (char)0xD1; s[i + 1] = (char)(c1 - 0x20); }
            ++i;
        }
        else if (c0 == 0xD0 && c1 == 0x81) { s[i] = (char)0xD1; s[i + 1] = (char)0x91; ++i; }
    }
}
static bool NameMatches(GameData* def, const char* filter)
{
    if (!filter || !filter[0]) return true;
    std::string n = def->name, f(filter);
    ToLowerUTF8(n); ToLowerUTF8(f);
    return n.find(f) != std::string::npos;
}

// ============================================================
// Источники
// ============================================================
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
                if (items[j]) { SourceEntry e; e.item = items[j]; e.owner = c; out.push_back(e); }
        }
    }
    catch (...) { DebugLog("KU: CollectSources EXCEPTION"); }
}

// ============================================================
// Разрешение моделей/производителей по числовому stringID
// ============================================================
static std::map<int, GameData*> g_modelCache;
static std::map<int, GameData*> g_makerCache;

static GameData* ResolveBySID(int sid, const itemType* types, int nTypes, const char* tag)
{
    if (sid <= 0 || !ou) return NULL;
    for (int t = 0; t < nTypes; ++t)
    {
        lektor<GameData*> defs;
        ou->gamedata.getDataOfType(defs, types[t]);
        for (uint32_t i = 0; i < defs.size(); ++i)
        {
            GameData* d = defs[i];
            if (d && d->isValid() && ParseLeadingInt(d->stringID) == sid)
            {
                char buf[256];
                snprintf(buf, sizeof(buf), "KU: [RESOLVE %s] SID=%d -> '%s' (type %d)",
                    tag, sid, d->name.c_str(), (int)types[t]);
                DebugLog(buf);
                return d;
            }
        }
    }
    char buf[256];
    snprintf(buf, sizeof(buf), "KU: [RESOLVE %s] SID=%d NOT FOUND", tag, sid);
    DebugLog(buf);
    return NULL;
}

static GameData* ResolveWeaponModel(int modelSID)
{
    std::map<int, GameData*>::iterator it = g_modelCache.find(modelSID);
    if (it != g_modelCache.end()) return it->second;
    const itemType types[] = { MATERIAL_SPECS_WEAPON, ITEM };
    GameData* d = ResolveBySID(modelSID, types, 2, "MODEL");
    g_modelCache[modelSID] = d;
    return d;
}
static GameData* ResolveWeaponMaker(int makerSID)
{
    std::map<int, GameData*>::iterator it = g_makerCache.find(makerSID);
    if (it != g_makerCache.end()) return it->second;
    const itemType types[] = { WEAPON_MANUFACTURER };
    GameData* d = ResolveBySID(makerSID, types, 1, "MAKER");
    g_makerCache[makerSID] = d;
    return d;
}
// Точная цена оружия = как у предмета, созданного тем же generateWeapon, что и при апгрейде
static std::map<std::string, int> g_weaponPriceCache;

static int ProbeWeaponPrice(GameData* def, GameData* model, GameData* maker, float targetQuality)
{
    if (!def) return -1;
    char key[256];
    snprintf(key, sizeof(key), "%s|%s|%s|%d",
        def->stringID.c_str(),
        model ? model->stringID.c_str() : "",
        maker ? maker->stringID.c_str() : "",
        (int)(targetQuality * 100.0f));

    std::map<std::string, int>::iterator it = g_weaponPriceCache.find(key);
    if (it != g_weaponPriceCache.end()) return it->second;

    if (!ou || !ou->player) return -1;
    const lektor<Character*>& chars = ou->player->getAllPlayerCharacters();
    if (chars.size() == 0) return -1;
    Character* gen = chars[0];

    int p = -1;
    int actualLevel = 0;
    float actualQuality = 0.0f;
    try
    {
        // Создаём зонд через generateWeapon с нужным производителем
        Item* probe = CharWeaponTrampoline::callGenerate(gen, def, maker);
        if (probe)
        {
            // Подменяем модель и качество
            if (model) probe->materialData = model;
            probe->quality = targetQuality;

            // Пробуем пересчитать через resetAfterCopy
            try { probe->resetAfterCopy(); }
            catch (...) {}

            actualLevel = probe->getLevel();
            actualQuality = probe->quality;
            p = probe->getValueSingle(true);
            ou->destroy(probe, false, "KU");
        }
    }
    catch (...) { p = -1; }

    char buf[256];
    snprintf(buf, sizeof(buf), "KU:[WPRICE] %s q=%d al=%d aQ=%.2f -> %d",
        def->name.c_str(), (int)(targetQuality * 100), actualLevel, actualQuality, p);
    DebugLog(buf);

    g_weaponPriceCache[key] = p;
    return p;
}

// ============================================================
// Цена
// ============================================================
static std::map<std::string, int> g_priceCache;
static int ReadValueFromGameData(GameData* def)
{
    const char* keys[] = { "value", "base_value", "price" };
    for (int k = 0; k < 3; ++k)
    {
        const std::string& key = keys[k];
        if (def->fdata.count(key) > 0) { float v = def->fdata[key]; if (v > 0.0f) return (int)v; }
        if (def->idata.count(key) > 0) { int v = def->idata[key]; if (v > 0) return v; }
    }
    return -1;
}
static int ProbePrice(GameData* def)
{
    if (!def) return -1;
    std::map<std::string, int>::iterator it = g_priceCache.find(def->stringID);
    if (it != g_priceCache.end()) return it->second;
    if (!ou || !ou->theFactory) { int v = ReadValueFromGameData(def); g_priceCache[def->stringID] = v; return v; }
    try
    {
        Item* probe = ou->theFactory->createItem(def, NullHand(), NULL, NULL, 40, NULL);
        if (!probe && (def->type == WEAPON || def->type == CROSSBOW))
        {
            GameData* model = ResolveWeaponModel(1058); // Catun No.1 как зонд
            if (model) probe = ou->theFactory->createItem(def, NullHand(), def, model, 40, NULL);
            if (!probe && model) probe = ou->theFactory->createItem(def, NullHand(), NULL, model, 40, NULL);
        }
        if (probe)
        {
            int p = probe->getValueSingle(true);
            if (probe->getInventory()) probe->getInventory()->removeItemAutoDestroy(probe, 1);
            else ou->destroy(probe, false, "KU");
            if (p > 0) { g_priceCache[def->stringID] = p; return p; }
        }
        int v = ReadValueFromGameData(def);
        g_priceCache[def->stringID] = v;
        return v;
    }
    catch (...) { int v = ReadValueFromGameData(def); g_priceCache[def->stringID] = v; return v; }
}

// ============================================================
// Цели
// ============================================================
void GameBridge::CollectTargets(float priceMin, const char* nameFilter, std::vector<TargetEntry>& out)
{
    out.clear();
    if (!ou) return;
    try
    {
        const itemType types[] = { WEAPON, CROSSBOW, ARMOUR, ITEM };
        int numTypes = (int)(sizeof(types) / sizeof(types[0]));
        for (int t = 0; t < numTypes; ++t)
        {
            lektor<GameData*> defs;
            ou->gamedata.getDataOfType(defs, types[t]);
            for (uint32_t i = 0; i < defs.size(); ++i)
            {
                GameData* d = defs[i];
                if (!d || !d->isValid()) continue;
                if (!NameMatches(d, nameFilter)) continue;
                int basePrice = ProbePrice(d);
                if (basePrice <= 0) continue;

                if (d->type == WEAPON || d->type == CROSSBOW)
                {
                    for (int g = 0; g < NUM_WEAPON_GRADES; ++g)
                    {
                        GameData* model = ResolveWeaponModel(WEAPON_GRADES[g].modelSID);
                        GameData* maker = ResolveWeaponMaker(WEAPON_GRADES[g].makerSID);
                        float q = (float)WEAPON_GRADES[g].level / 100.0f;

                        // Точная цена из реального зонда; fallback на формулу, если зонд не создался
                        int wp = ProbeWeaponPrice(d, model, maker, q);
                        float sp = (wp > 0) ? (float)wp
                            : (float)basePrice * WEAPON_GRADES[g].modelMult * WEAPON_GRADES[g].makerMult;

                        if (sp < priceMin) continue;
                        TargetEntry e;
                        e.def = d;
                        e.price = sp;
                        e.quality = q;
                        e.model = model;
                        e.maker = maker;
                        e.gradeName = WEAPON_GRADES[g].name;
                        e.makerName = WEAPON_GRADES[g].makerName;
                        out.push_back(e);
                    }
                }
                else if (d->type == ARMOUR)
                {
                    for (int g = 0; g < NUM_ARMOUR_GRADES; ++g)
                    {
                        float sp = (float)basePrice * ARMOUR_GRADES[g].priceMult;
                        if (sp < priceMin) continue;
                        TargetEntry e;
                        e.def = d; e.price = sp;
                        e.quality = (float)ARMOUR_GRADES[g].level / 100.0f;
                        e.model = NULL; e.maker = NULL; e.gradeName = ARMOUR_GRADES[g].name; e.makerName = "";
                        out.push_back(e);
                    }
                }
                else
                {
                    if ((float)basePrice < priceMin) continue;
                    TargetEntry e;
                    e.def = d; e.price = (float)basePrice; e.quality = 0.5f;
                    e.model = NULL; e.maker = NULL; e.gradeName = "-"; e.makerName = "";
                    out.push_back(e);
                }
            }
        }
        for (size_t i = 0; i + 1 < out.size(); ++i)
            for (size_t j = i + 1; j < out.size(); ++j)
                if (out[j].price < out[i].price)
                {
                    TargetEntry tmp = out[i]; out[i] = out[j]; out[j] = tmp;
                }
    }
    catch (...) { DebugLog("KU: CollectTargets EXCEPTION"); }
}

int GameBridge::PriceOf(Item* item)
{
    if (!item) return 0;
    try { return item->getValueSingle(true); }
    catch (...) { return 0; }
}

// ============================================================
// Улучшение
// ============================================================
// Трамплин для вызова protected Character::generateWeapon


bool GameBridge::PerformUpgrade(Character* owner, Item* item, GameData* def,
    GameData* model, GameData* maker, float targetQuality, bool win)
{
    DebugLog("KU: PerformUpgrade START");
    if (!owner || !owner->inventory || !item || !def) { DebugLog("KU: null pointer"); return false; }

    try
    {
        int qty = item->quantity > 0 ? item->quantity : 1;
        int level = (int)(targetQuality * 100.0f + 0.5f);
        char buf[256];

        size_t invBefore = owner->inventory->getAllItems().size();
        snprintf(buf, sizeof(buf), "KU: qty=%d, level=%d, model=%d, maker=%d, type=%d, invBefore=%u",
            qty, level, model ? 1 : 0, maker ? 1 : 0, (int)def->type, (unsigned int)invBefore);
        DebugLog(buf);

        if (!win)
        {
            owner->inventory->removeItemAutoDestroy(item, qty);
            DebugLog("KU: LOSS - destroyed");
            return true;
        }
        if (!ou || !ou->theFactory) { DebugLog("KU: no factory"); return false; }

        Item* result = NULL;

        if (def->type == WEAPON || def->type == CROSSBOW)
        {
            // Реальные handle (раньше был только NullHand!)
            hand ownerHand(owner);
            const hand& invHand = owner->getInventory()->getHandle();

            // Меш: из определения оружия, иначе — модель исходного предмета
            GameData* mesh = NULL;
            try { mesh = def->getFromListAsData("Meshes", 0, &ou->gamedata, ITEM); }
            catch (...) {}
            GameData* srcModel = item->materialData;
            GameData* wm = mesh ? mesh : srcModel;

            // ПУТЬ A: createItem с РЕАЛЬНЫМ handle
            result = ou->theFactory->createItem(def, ownerHand, wm, model, level, NULL);
            snprintf(buf, sizeof(buf), "KU: [A ownerHand wm+model] -> %s", result ? "OK" : "NULL");
            DebugLog(buf);
            if (!result) result = ou->theFactory->createItem(def, invHand, wm, model, level, NULL);
            snprintf(buf, sizeof(buf), "KU: [A invHand wm+model] -> %s", result ? "OK" : "NULL");
            DebugLog(buf);
            if (!result) result = ou->theFactory->createItem(def, ownerHand, NULL, model, level, NULL);
            snprintf(buf, sizeof(buf), "KU: [A ownerHand model] -> %s", result ? "OK" : "NULL");
            DebugLog(buf);

            if (result)
            {
                if (maker) result->manufacturerData = maker;
                if (model) result->materialData = model;
                result->quality = targetQuality;
            }

            // ПУТЬ B: нативный генератор оружия игры (если A не сработал)
            if (!result)
            {
                result = CharWeaponTrampoline::callGenerate(owner, def, maker);
                snprintf(buf, sizeof(buf), "KU: [B generateWeapon] -> %s", result ? "OK" : "NULL");
                DebugLog(buf);
                if (result)
                {
                    if (model) result->materialData = model;
                    result->quality = targetQuality;
                }
            }

            // ПУТЬ C: copyItem как последний resort
            if (!result)
            {
                result = ou->theFactory->copyItem(item);
                snprintf(buf, sizeof(buf), "KU: [C copyItem] -> %s", result ? "OK" : "NULL");
                DebugLog(buf);
                if (result)
                {
                    result->setProperOwner(NullHand());
                    result->isEquipped = false;
                    result->isInInventory = false;
                    result->inventorySection = "";
                    result->slotType = ATTACH_NONE;
                    if (maker) result->manufacturerData = maker;
                    if (model) result->materialData = model;
                    result->quality = targetQuality;
                }
            }
        }
        else if (def->type == ARMOUR)
        {
            GameData* mat = item->materialData;
            if (!mat)
            {
                lektor<GameData*> mats;
                ou->gamedata.getDataOfType(mats, MATERIAL_SPECS_CLOTHING);
                if (mats.size() > 0) mat = mats[0];
            }
            result = ou->theFactory->createItem(def, NullHand(), NULL, mat, level, NULL);
            if (result) result->quality = targetQuality;
        }
        else
        {
            result = ou->theFactory->createItem(def, NullHand(), NULL, item->materialData, qty, NULL);
        }

        if (!result) { DebugLog("KU: result NULL - aborting"); return false; }

        // Удаляем старый предмет
        owner->inventory->removeItemAutoDestroy(item, qty);
        snprintf(buf, sizeof(buf), "KU: after remove inv=%u",
            (unsigned int)owner->inventory->getAllItems().size());
        DebugLog(buf);

        // Добавляем новый
        owner->giveItem(result, true, false);
        size_t invAfter = owner->inventory->getAllItems().size();
        snprintf(buf, sizeof(buf), "KU: after giveItem inv=%u (before=%u)",
            (unsigned int)invAfter, (unsigned int)invBefore);
        DebugLog(buf);

        // Логируем позицию предмета в инвентаре
        if (result)
        {
            snprintf(buf, sizeof(buf), "KU: [result] section='%s' pos=(%d,%d)",
                result->inventorySection.c_str(),
                result->inventoryPos.x, result->inventoryPos.y);
            DebugLog(buf);
        }

        DebugLog("KU: done");
        return true;
    }
    catch (...) { DebugLog("KU: PerformUpgrade EXCEPTION"); return false; }
}