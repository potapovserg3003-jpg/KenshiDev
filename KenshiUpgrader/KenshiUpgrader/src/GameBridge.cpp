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
#include <algorithm>

static inline const hand& NullHand() { static hand h; return h; }

// Трамплин для вызова protected Character::generateWeapon
struct CharWeaponTrampoline : public Character
{
    static Item* callGenerate(Character* self, GameData* weapon, GameData* manufacturer)
    {
        Item* (Character:: * p)(GameData*, GameData*) = &CharWeaponTrampoline::generateWeapon;
        return (self->*p)(weapon, manufacturer);
    }
};

// ============================================================
// Таблицы классов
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

struct WeaponGrade {
    const char* name;
    int modelSID;
    int makerSID;
    int level;
    float modelMult;
    float makerMult;
    const char* makerName;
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

// Арбалеты используют те же грейды что и броня
struct CrossbowGrade {
    const char* name;
    int gradeIndex;  // 0-5
    float priceMult;
};
static const CrossbowGrade CROSSBOW_GRADES[] = {
    {"Прототип",     0, 0.30f},
    {"Низкий",       1, 0.60f},
    {"Стандартный",  2, 1.00f},
    {"Высокий",      3, 1.40f},
    {"Специальный",  4, 1.80f},
    {"Мастерский",   5, 2.50f},
};
static const int NUM_CROSSBOW_GRADES = 6;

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
// Парсинг SID
// ============================================================
static int ParseLeadingInt(const std::string& s)
{
    size_t i = 0;
    while (i < s.size() && isdigit((unsigned char)s[i])) ++i;
    if (i == 0) return -1;
    return atoi(s.substr(0, i).c_str());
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

// ============================================================
// Создание зондов
// ============================================================

// Зонд оружия (WEAPON)
static Item* CreateWeaponProbe(GameData* def, GameData* model, GameData* maker, float targetQuality)
{
    if (!def || !ou || !ou->player) return NULL;
    const lektor<Character*>& chars = ou->player->getAllPlayerCharacters();
    if (chars.size() == 0) return NULL;
    Character* gen = chars[0];

    try
    {
        Item* probe = CharWeaponTrampoline::callGenerate(gen, def, maker);
        if (!probe) return NULL;
        if (maker) probe->manufacturerData = maker;
        if (model) probe->materialData = model;
        probe->quality = targetQuality;
        return probe;
    }
    catch (...) { return NULL; }
}

// Зонд арбалета (CROSSBOW) — модель НЕ подменяем, чтобы не ломать тип/меш
static Item* CreateCrossbowProbe(GameData* def, GameData* maker, float targetQuality)
{
    if (!def || !ou || !ou->player) return NULL;
    const lektor<Character*>& chars = ou->player->getAllPlayerCharacters();
    if (chars.size() == 0) return NULL;
    Character* gen = chars[0];

    try
    {
        Item* probe = CharWeaponTrampoline::callGenerate(gen, def, maker);
        if (!probe) return NULL;
        if (maker) probe->manufacturerData = maker;
        probe->quality = targetQuality;
        return probe;
    }
    catch (...) { return NULL; }
}

// Зонд брони
static Item* CreateArmourProbe(GameData* def, int level)
{
    if (!def || !ou || !ou->theFactory) return NULL;
    Item* probe = NULL;

    // Попытка 1: NULL материал — игра сама подберёт из определения брони
    probe = ou->theFactory->createItem(def, NullHand(), NULL, NULL, level, NULL);

    // Попытка 2: материал из определения брони
    if (!probe)
    {
        const char* keys[] = { "Materials", "material", "materials", "Material specs", "material specs" };
        const itemType types[] = { MATERIAL_SPECS_CLOTHING, ITEM };
        for (int k = 0; k < 5 && !probe; ++k)
        {
            for (int t = 0; t < 2 && !probe; ++t)
            {
                GameData* mat = NULL;
                try { mat = def->getFromListAsData(keys[k], 0, &ou->gamedata, types[t]); }
                catch (...) {}
                if (mat)
                {
                    probe = ou->theFactory->createItem(def, NullHand(), NULL, mat, level, NULL);
                }
            }
        }
    }

    // Попытка 3: первый материал из MATERIAL_SPECS_CLOTHING
    if (!probe)
    {
        lektor<GameData*> mats;
        ou->gamedata.getDataOfType(mats, MATERIAL_SPECS_CLOTHING);
        if (mats.size() > 0 && mats[0] && mats[0]->isValid())
        {
            probe = ou->theFactory->createItem(def, NullHand(), NULL, mats[0], level, NULL);
        }
    }

    if (probe) probe->quality = (float)level / 100.0f;
    return probe;
}

// ============================================================
// Источники (включая экипированные предметы)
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

            // 1. Обычные предметы из инвентаря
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

            // 2. Экипированное оружие
            lektor<Item*> weapons;
            c->inventory->getEquippedWeapons(weapons);
            for (uint32_t j = 0; j < weapons.size(); ++j)
            {
                if (weapons[j])
                {
                    bool exists = false;
                    for (size_t k = 0; k < out.size(); ++k)
                    {
                        if (out[k].item == weapons[j]) { exists = true; break; }
                    }
                    if (!exists)
                    {
                        SourceEntry e;
                        e.item = weapons[j];
                        e.owner = c;
                        out.push_back(e);
                    }
                }
            }

            // 3. Экипированная броня
            lektor<Item*> armour;
            c->inventory->getEquippedArmour(armour);
            for (uint32_t j = 0; j < armour.size(); ++j)
            {
                if (armour[j])
                {
                    bool exists = false;
                    for (size_t k = 0; k < out.size(); ++k)
                    {
                        if (out[k].item == armour[j]) { exists = true; break; }
                    }
                    if (!exists)
                    {
                        SourceEntry e;
                        e.item = armour[j];
                        e.owner = c;
                        out.push_back(e);
                    }
                }
            }
        }
    }
    catch (...) { DebugLog("KU: CollectSources EXCEPTION"); }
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
            GameData* model = ResolveWeaponModel(1058);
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
    // Освобождаем зонды от предыдущей сборки списка
    for (size_t i = 0; i < out.size(); ++i)
    {
        if (out[i].probe && ou)
            ou->destroy(out[i].probe, false, "KU");
    }
    out.clear();
    if (!ou) return;

    // Если ничего не выбрано — список пуст
    if (priceMin <= 0.0f) return;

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

                if (d->type == WEAPON)
                {
                    // Оружие ближнего боя — зонд через generateWeapon
                    for (int g = 0; g < NUM_WEAPON_GRADES; ++g)
                    {
                        GameData* model = ResolveWeaponModel(WEAPON_GRADES[g].modelSID);
                        GameData* maker = ResolveWeaponMaker(WEAPON_GRADES[g].makerSID);
                        float q = (float)WEAPON_GRADES[g].level / 100.0f;

                        Item* probe = CreateWeaponProbe(d, model, maker, q);
                        int wp = probe ? probe->getValueSingle(true) : -1;
                        float sp = (wp > 0) ? (float)wp : (float)basePrice;

                        if (sp <= 0.0f || sp < priceMin)
                        {
                            if (probe) ou->destroy(probe, false, "KU");
                            continue;
                        }

                        TargetEntry e;
                        e.def = d;
                        e.price = sp;
                        e.quality = q;
                        e.model = model;
                        e.maker = maker;
                        e.gradeName = WEAPON_GRADES[g].name;
                        e.makerName = WEAPON_GRADES[g].makerName;
                        e.basePrice = basePrice;
                        e.probe = probe;
                        out.push_back(e);
                    }
                }
                else if (d->type == CROSSBOW)
                {
                    for (int g = 0; g < NUM_CROSSBOW_GRADES; ++g)
                    {
                        int gradeIndex = CROSSBOW_GRADES[g].gradeIndex;  // 0-5
                        int level = gradeIndex * 20;  // 0, 20, 40, 60, 80, 100

                        // Создаём зонд арбалета с нужным уровнем
                        Item* probe = NULL;
                        try
                        {
                            probe = ou->theFactory->createItem(d, NullHand(), NULL, NULL, level, NULL);
                            if (probe)
                            {
                                // Устанавливаем грейд арбалета (0-5)
                                probe->quality = (float)gradeIndex / 5.0f;
                                try { probe->resetAfterCopy(); }
                                catch (...) {}
                            }
                        }
                        catch (...) { probe = NULL; }

                        // Берём цену из зонда
                        int wp = probe ? probe->getValueSingle(true) : -1;
                        float sp = (wp > 0) ? (float)wp : (float)basePrice * CROSSBOW_GRADES[g].priceMult;

                        if (sp <= 0.0f || sp < priceMin)
                        {
                            if (probe) ou->destroy(probe, false, "KU");
                            continue;
                        }

                        TargetEntry e;
                        e.def = d;
                        e.price = sp;
                        e.quality = (float)gradeIndex / 5.0f;
                        e.model = NULL;
                        e.maker = NULL;
                        e.gradeName = CROSSBOW_GRADES[g].name;
                        e.makerName = "";
                        e.basePrice = basePrice;
                        e.probe = probe;  // <-- зонд для переиспользования
                        out.push_back(e);
                    }
                }
                else if (d->type == ARMOUR)
                {
                    // Броня — зонд через createItem
                    for (int g = 0; g < NUM_ARMOUR_GRADES; ++g)
                    {
                        int lvl = ARMOUR_GRADES[g].level;
                        Item* probe = CreateArmourProbe(d, lvl);
                        int wp = probe ? probe->getValueSingle(true) : -1;
                        float sp = (wp > 0) ? (float)wp : (float)basePrice * ARMOUR_GRADES[g].priceMult;

                        if (sp <= 0.0f || sp < priceMin)
                        {
                            if (probe) ou->destroy(probe, false, "KU");
                            continue;
                        }

                        TargetEntry e;
                        e.def = d;
                        e.price = sp;
                        e.quality = (float)lvl / 100.0f;
                        e.model = NULL;
                        e.maker = NULL;
                        e.gradeName = ARMOUR_GRADES[g].name;
                        e.makerName = "";
                        e.basePrice = basePrice;
                        e.probe = probe;
                        out.push_back(e);
                    }
                }
                else
                {
                    // Обычные предметы
                    float sp = (float)basePrice;
                    if (sp <= 0.0f || sp < priceMin) continue;

                    TargetEntry e;
                    e.def = d;
                    e.price = sp;
                    e.quality = 0.5f;
                    e.model = NULL;
                    e.maker = NULL;
                    e.gradeName = "-";
                    e.makerName = "";
                    e.basePrice = basePrice;
                    e.probe = NULL;
                    out.push_back(e);
                }
            }
        }

        // Сортировка по цене
        for (size_t i = 0; i + 1 < out.size(); ++i)
        {
            for (size_t j = i + 1; j < out.size(); ++j)
            {
                if (out[j].price < out[i].price)
                {
                    TargetEntry tmp = out[i];
                    out[i] = out[j];
                    out[j] = tmp;
                }
            }
        }
    }
    catch (...)
    {
        DebugLog("KU: CollectTargets EXCEPTION");
    }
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
bool GameBridge::PerformUpgrade(Character* owner, Item* item, GameData* def,
    GameData* model, GameData* maker, float targetQuality,
    Item* probe, bool win)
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

        // Снимаем с экипировки, если предмет надет
        if (item->isEquipped)
        {
            std::string sect = item->inventorySection;
            if (sect.empty()) sect = "main";
            try
            {
                owner->unequipItem(sect, item);
                snprintf(buf, sizeof(buf), "KU: unequipped from '%s'", sect.c_str());
                DebugLog(buf);
            }
            catch (...)
            {
                DebugLog("KU: unequip failed");
            }
        }

        if (!win)
        {
            try
            {
                owner->inventory->removeItemAutoDestroy(item, qty);
                DebugLog("KU: LOSS - destroyed");
            }
            catch (...) { DebugLog("KU: LOSS remove exception"); }
            return true;
        }
        if (!ou || !ou->theFactory) { DebugLog("KU: no factory"); return false; }

        Item* result = NULL;
        bool modifiedInplace = false;

        if (def->type == WEAPON)
        {
            // Оружие ближнего боя — через зонд
            if (probe)
            {
                try
                {
                    result = probe;
                    result->setProperOwner(NullHand());
                    result->isEquipped = false;
                    result->isInInventory = false;
                    result->inventorySection = "";
                    result->slotType = ATTACH_NONE;
                    snprintf(buf, sizeof(buf), "KU: [weapon reuse probe] lvl=%d q=%.2f",
                        result->getLevel(), result->quality);
                    DebugLog(buf);
                }
                catch (...) { DebugLog("KU: weapon probe setup exception"); result = NULL; }
            }
            else
            {
                try
                {
                    result = CharWeaponTrampoline::callGenerate(owner, def, maker);
                    if (result)
                    {
                        if (model) result->materialData = model;
                        if (maker) result->manufacturerData = maker;
                        result->quality = targetQuality;
                    }
                    DebugLog("KU: [weapon fallback generateWeapon]");
                }
                catch (...) { DebugLog("KU: weapon generateWeapon exception"); result = NULL; }
            }
        }
        else if (def->type == CROSSBOW)
        {
            // Арбалет: создаём новый через фабрику и заменяем старый
            try
            {
                // Вычисляем уровень качества (0-5 -> 0.0-1.0)
                int gradeIndex = (int)(targetQuality * 5.0f + 0.5f);
                if (gradeIndex < 0) gradeIndex = 0;
                if (gradeIndex > 5) gradeIndex = 5;
                float normalizedQuality = (float)gradeIndex / 5.0f;

                // Создаём новый арбалет через фабрику
                // def - это определение целевого арбалета (например, рессоробой)
                // level передаём как normalizedQuality (0.0-1.0)
                result = ou->theFactory->createItem(def, NullHand(), NULL, NULL, (int)(normalizedQuality * 100), NULL);

                if (result)
                {
                    // Устанавливаем грейд арбалета (0-5)
                    // В структуре Crossbow грейд хранится как целое число
                    // Попробуем записать в поле quality (нормализованное 0.0-1.0)
                    result->quality = normalizedQuality;

                    result->setProperOwner(NullHand());
                    result->isEquipped = false;
                    result->isInInventory = false;
                    result->inventorySection = "";
                    result->slotType = ATTACH_NONE;

                    // Пересчёт статов
                    try { result->resetAfterCopy(); }
                    catch (...) {}

                    snprintf(buf, sizeof(buf), "KU: [crossbow createItem] grade=%d q=%.2f def='%s'",
                        gradeIndex, result->quality, def->name.c_str());
                    DebugLog(buf);
                }
                else
                {
                    DebugLog("KU: [crossbow createItem] -> NULL");
                }
            }
            catch (...)
            {
                DebugLog("KU: crossbow createItem exception");
                result = NULL;
            }
        }
        else if (def->type == ARMOUR)
        {
            // Броня — через зонд
            if (probe)
            {
                try
                {
                    result = probe;
                    result->setProperOwner(NullHand());
                    result->isEquipped = false;
                    result->isInInventory = false;
                    result->inventorySection = "";
                    result->slotType = ATTACH_NONE;
                    snprintf(buf, sizeof(buf), "KU: [armour reuse probe] lvl=%d q=%.2f",
                        result->getLevel(), result->quality);
                    DebugLog(buf);
                }
                catch (...) { DebugLog("KU: armour probe setup exception"); result = NULL; }
            }
            else
            {
                try
                {
                    result = CreateArmourProbe(def, level);
                    snprintf(buf, sizeof(buf), "KU: [armour fallback probe] -> %s", result ? "OK" : "NULL");
                    DebugLog(buf);
                }
                catch (...) { DebugLog("KU: armour probe exception"); result = NULL; }
            }
        }
        else
        {
            // Обычные предметы
            try
            {
                result = ou->theFactory->createItem(def, NullHand(), NULL, item->materialData, qty, NULL);
            }
            catch (...) { DebugLog("KU: item createItem exception"); result = NULL; }
        }

        if (!result) { DebugLog("KU: result NULL - aborting"); return false; }

        // Для inplace-модификации (арбалеты) НЕ удаляем и НЕ добавляем
        if (!modifiedInplace)
        {
            try
            {
                owner->inventory->removeItemAutoDestroy(item, qty);
                snprintf(buf, sizeof(buf), "KU: after remove inv=%u",
                    (unsigned int)owner->inventory->getAllItems().size());
                DebugLog(buf);
            }
            catch (...) { DebugLog("KU: remove exception"); }

            try
            {
                owner->giveItem(result, true, false);
                size_t invAfter = owner->inventory->getAllItems().size();
                snprintf(buf, sizeof(buf), "KU: after giveItem inv=%u (before=%u)",
                    (unsigned int)invAfter, (unsigned int)invBefore);
                DebugLog(buf);
            }
            catch (...) { DebugLog("KU: giveItem exception"); }
        }
        else
        {
            // Для inplace-модификации (арбалеты) обновляем UI
            snprintf(buf, sizeof(buf), "KU: [inplace done] inv=%u",
                (unsigned int)owner->inventory->getAllItems().size());
            DebugLog(buf);

            // Принудительное обновление инвентаря
            try
            {
                if (owner->inventory)
                {
                    owner->inventory->notifyModified();
                    DebugLog("KU: inventory notified");
                }
            }
            catch (...) { DebugLog("KU: notifyModified exception"); }
        }

        DebugLog("KU: done");
        return true;
    }
    catch (...) { DebugLog("KU: PerformUpgrade EXCEPTION"); return false; }
}