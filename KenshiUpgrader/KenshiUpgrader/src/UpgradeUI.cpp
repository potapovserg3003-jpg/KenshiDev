#ifdef _MSC_VER
#define snprintf _snprintf
#endif

#include <Debug.h>
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Character.h>
#include <kenshi/Item.h>
#include <kenshi/GameData.h>
#include <kenshi/Inventory.h>
#include <mygui/MyGUI_Gui.h>
#include <mygui/MyGUI_Window.h>
#include <mygui/MyGUI_ListBox.h>
#include <mygui/MyGUI_EditBox.h>
#include <mygui/MyGUI_ImageBox.h>
#include <mygui/MyGUI_TextBox.h>
#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_Widget.h>
#include <mygui/MyGUI_Align.h>
#include <mygui/MyGUI_Delegate.h>
#include <core/Functions.h>
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include "UpgradeLogic.h"
#include "UpgradeUI.h"
#include "Quality.h"
#include <cstdio>
#include <string>

#define UPGRADE_UI_TIMER_ID 1001

static UpgradeUI* g_uiInstance = nullptr;

VOID CALLBACK UpgradeUITimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime)
{
    if (g_uiInstance)
    {
        g_uiInstance->OnFrame();
    }
}

UpgradeUI::UpgradeUI()
    : m_window(nullptr), m_sources(nullptr), m_targets(nullptr), m_filter(nullptr)
    , m_wheel(nullptr), m_chanceBtn(nullptr), m_result(nullptr), m_upgradeBtn(nullptr)
    , m_srcSel((size_t)-1), m_tgtSel((size_t)-1)
    , m_visible(false), m_spinning(false), m_wheelReady(false), m_showResultOnButton(false), m_spinT(0.0f)
    , m_seed(0), m_lastTick(0)
{
    m_spin.startDeg = 0; m_spin.endDeg = 0; m_spin.duration = 2.5f; m_spin.win = false;
    g_uiInstance = this;
}

void UpgradeUI::Create()
{
    if (m_window) return;
    MyGUI::Gui* g = MyGUI::Gui::getInstancePtr();
    if (!g) { DebugLog("KenshiUpgrader: MyGUI not ready"); return; }

    DebugLog("KenshiUpgrader: creating window");

    m_window = g->createWidgetReal<MyGUI::Window>(
        "Kenshi_WindowCX", 0.2f, 0.1f, 0.6f, 0.8f,
        MyGUI::Align::Default, "Window", "UpgradeWindow");
    m_window->setCaption("Upgrade Items");
    m_window->setVisible(false);

    MyGUI::Widget* client = m_window->getClientWidget();
    if (!client) { DebugLog("KenshiUpgrader: client NULL"); return; }

    // Заголовки списков
    client->createWidgetReal<MyGUI::TextBox>(
        "Kenshi_TextBox", 0.02f, 0.01f, 0.45f, 0.03f, MyGUI::Align::Default, "Overlapped"
    )->setCaption("1. Item to upgrade");
    client->createWidgetReal<MyGUI::TextBox>(
        "Kenshi_TextBox", 0.52f, 0.01f, 0.45f, 0.03f, MyGUI::Align::Default, "Overlapped"
    )->setCaption("2. Target item (pricier)");

    // Списки
    m_sources = client->createWidgetReal<MyGUI::ListBox>(
        "Kenshi_ListBox", 0.02f, 0.05f, 0.45f, 0.50f, MyGUI::Align::Default, "Overlapped");
    m_sources->eventListChangePosition += MyGUI::newDelegate(this, &UpgradeUI::OnSourceSel);

    m_filter = client->createWidgetReal<MyGUI::EditBox>(
        "Kenshi_EditBox", 0.52f, 0.05f, 0.45f, 0.03f, MyGUI::Align::Default, "Overlapped");
    m_filter->eventEditTextChange += MyGUI::newDelegate(this, &UpgradeUI::OnFilterChanged);

    m_targets = client->createWidgetReal<MyGUI::ListBox>(
        "Kenshi_ListBox", 0.52f, 0.09f, 0.45f, 0.46f, MyGUI::Align::Default, "Overlapped");
    m_targets->eventListChangePosition += MyGUI::newDelegate(this, &UpgradeUI::OnTargetSel);

    // ===== КОЛЕСО — АБСОЛЮТНЫЕ КООРДИНАТЫ (квадратное) =====
    int cw = client->getWidth();
    int ch = client->getHeight();
    int sz = 200;  // квадрат 200x200
    int wheelX = (cw - sz) / 2;
    int wheelY = (int)(ch * 0.62f);

    if (m_wheelTex.Init())
    {
        m_wheel = client->createWidget<MyGUI::ImageBox>(
            "ImageBox", wheelX, wheelY, sz, sz, MyGUI::Align::Default, "Overlapped");
        if (m_wheel)
        {
            m_wheel->setImageTexture("KenshiUpgraderWheel");
            m_wheelReady = true;
            m_wheelTex.Redraw(0.0f, 0.0f);
            DebugLog("KenshiUpgrader: wheel created (square)");
        }
    }

    // ===== КНОПКА-ШАНС — над кнопкой UPGRADE =====
    m_chanceBtn = client->createWidgetReal<MyGUI::Button>(
        "Kenshi_Button1", 0.35f, 0.86f, 0.30f, 0.05f, MyGUI::Align::Default, "Overlapped");
    m_chanceBtn->setCaption("Chance: --");
    m_chanceBtn->setEnabled(false);  // кнопка неактивна (только для отображения)
    DebugLog("KenshiUpgrader: chance button created");

    // Результат
    m_result = client->createWidgetReal<MyGUI::TextBox>(
        "Kenshi_TextBox", 0.02f, 0.92f, 0.96f, 0.04f, MyGUI::Align::Default, "Overlapped");

    // Кнопка UPGRADE
    m_upgradeBtn = client->createWidgetReal<MyGUI::Button>(
        "Kenshi_Button1", 0.40f, 0.95f, 0.20f, 0.04f, MyGUI::Align::Default, "Overlapped");
    m_upgradeBtn->setCaption("UPGRADE");
    m_upgradeBtn->eventMouseButtonClick += MyGUI::newDelegate(this, &UpgradeUI::OnUpgradeClick);

    // Кнопка закрытия
    MyGUI::Button* closeBtn = client->createWidgetReal<MyGUI::Button>(
        "Kenshi_Button1", 0.92f, 0.01f, 0.06f, 0.03f, MyGUI::Align::Default, "Overlapped");
    closeBtn->setCaption("X");
    closeBtn->eventMouseButtonClick += MyGUI::newDelegate(this, &UpgradeUI::OnCloseClick);

    SetTimer(NULL, UPGRADE_UI_TIMER_ID, 16, UpgradeUITimerProc);
    DebugLog("KenshiUpgrader: window fully created");
}

void UpgradeUI::OnTargetSel(MyGUI::ListBox*, size_t index)
{
    m_tgtSel = index;
    m_showResultOnButton = false;  // <-- НОВОЕ
    UpdateChanceLabel();
}

void UpgradeUI::SetVisible(bool v)
{
    m_visible = v;
    if (m_window) m_window->setVisible(v);
    if (v)
    {
        RefreshSources();
        RefreshTargets();
        if (m_result) m_result->setCaption("");
    }
    DebugLog("KenshiUpgrader: SetVisible(" + std::string(v ? "true" : "false") + ")");
}

void UpgradeUI::OnCloseClick(MyGUI::WidgetPtr sender)
{
    DebugLog("KenshiUpgrader: close button clicked");
    SetVisible(false);
}

void UpgradeUI::OnUpgradeClick(MyGUI::WidgetPtr sender)
{
    DebugLog("KenshiUpgrader: UPGRADE clicked");

    if (m_spinning)
    {
        DebugLog("KenshiUpgrader: already spinning");
        return;
    }

    // Сначала обновляем шанс (если не обновлён)
    UpdateChanceLabel();

    if (m_srcSel >= m_src.size())
    {
        DebugLog("KenshiUpgrader: no source selected");
        if (m_result) m_result->setCaption("Select item from left list!");
        return;
    }

    if (m_tgtSel >= m_tgt.size())
    {
        DebugLog("KenshiUpgrader: no target selected");
        if (m_result) m_result->setCaption("Select item from right list!");
        return;
    }

    // Вычисляем шанс ещё раз для спина
    float ch = ComputeChance(
        (float)GameBridge::PriceOf(m_src[m_srcSel].item),
        m_tgt[m_tgtSel].price
    );

    DebugLog("KenshiUpgrader: starting upgrade with chance=" + std::to_string((long long)(int)(ch * 100)) + "%");

    m_spin = SimulateSpin(ch, &m_seed);
    m_spinT = 0.0f;
    m_spinning = true;

    if (m_result) m_result->setCaption("Spinning...");

    DebugLog("KenshiUpgrader: spin started");
}

void UpgradeUI::OnFrame()
{
    static bool prevKey = false;
    bool key = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (key && !prevKey) SetVisible(!m_visible);
    prevKey = key;

    if (!m_visible) { m_lastTick = GetTickCount(); return; }
    unsigned long now = GetTickCount();
    float dt = (now - m_lastTick) / 1000.0f;
    m_lastTick = now;

    if (m_spinning)
    {
        m_spinT += dt / m_spin.duration;
        if (m_spinT >= 1.0f)
        {
            m_spinT = 1.0f;
            m_spinning = false;

            if (m_srcSel < m_src.size() && m_tgtSel < m_tgt.size())
            {
                // Для оружия: забираем зонд у строки
                Item* pr = NULL;
                bool isWpnOrArm = (m_tgt[m_tgtSel].def->type == WEAPON ||
                    m_tgt[m_tgtSel].def->type == ARMOUR);
                if (m_spin.win && isWpnOrArm)
                {
                    pr = m_tgt[m_tgtSel].probe;
                    m_tgt[m_tgtSel].probe = NULL;
                }
                if (m_spin.win && isWpnOrArm)
                {
                    pr = m_tgt[m_tgtSel].probe;
                    m_tgt[m_tgtSel].probe = NULL;
                }

                bool ok = GameBridge::PerformUpgrade(
                    m_src[m_srcSel].owner,
                    m_src[m_srcSel].item,
                    m_tgt[m_tgtSel].def,
                    m_tgt[m_tgtSel].model,
                    m_tgt[m_tgtSel].maker,
                    m_tgt[m_tgtSel].quality,
                    pr,
                    m_spin.win);

                if (m_result)
                    m_result->setCaption(m_spin.win ? (ok ? "SUCCESS!" : "No room!")
                        : "FAILED. Item destroyed.");

                if (m_chanceBtn)
                {
                    m_chanceBtn->setCaption(m_spin.win ? "SUCCESS!" : "FAILED");
                    m_chanceBtn->setTextColour(MyGUI::Colour(
                        m_spin.win ? 0.0f : 1.0f,
                        m_spin.win ? 1.0f : 0.0f,
                        0.0f, 1.0f));
                }
                m_showResultOnButton = true;
            }
            RefreshSources();
        }

        float rot = m_spin.startDeg + (m_spin.endDeg - m_spin.startDeg)
            * EaseOutCubic(m_spinT);
        if (m_wheelReady)
            m_wheelTex.Redraw(ComputeChance(
                (float)GameBridge::PriceOf(m_src[m_srcSel].item),
                m_tgt[m_tgtSel].price), rot);
    }
}

void UpgradeUI::RefreshSources()
{
    if (!m_sources) return;
    m_sources->removeAllItems();
    m_srcSel = (size_t)-1;
    GameBridge::CollectSources(m_src);
    char buf[512];
    for (size_t i = 0; i < m_src.size() && i < 4000; ++i)
    {
        GameData* gd = m_src[i].item->getGameData();
        std::string nm = gd ? gd->name : std::string("?");
        itemType t = gd ? gd->type : ITEM;
        const char* qualStr = "-";
        if (t == ARMOUR || t == CROSSBOW) qualStr = QualityName(m_src[i].item->quality);
        snprintf(buf, sizeof(buf), "%s [%s] - %d", nm.c_str(), qualStr, GameBridge::PriceOf(m_src[i].item));
        m_sources->addItem(buf);
    }
    RefreshTargets();
    UpdateChanceLabel();
}

void UpgradeUI::RefreshTargets()
{
    if (!m_targets) return;
    m_targets->removeAllItems();
    m_tgtSel = (size_t)-1;
    float minPrice = 0.0f;
    if (m_srcSel < m_src.size()) minPrice = (float)GameBridge::PriceOf(m_src[m_srcSel].item);
    const char* f = m_filter ? m_filter->getCaption().asUTF8_c_str() : "";
    GameBridge::CollectTargets(minPrice, f, m_tgt);
    char buf[512];
    for (size_t i = 0; i < m_tgt.size() && i < 3000; ++i)
    {
        if (m_tgt[i].makerName.empty())
        {
            snprintf(buf, sizeof(buf), "%s [%s] - %d",
                m_tgt[i].def->name.c_str(),
                m_tgt[i].gradeName.c_str(),
                (int)m_tgt[i].price);
        }
        else
        {
            snprintf(buf, sizeof(buf), "%s [%s] [%s] - %d",
                m_tgt[i].def->name.c_str(),
                m_tgt[i].gradeName.c_str(),
                m_tgt[i].makerName.c_str(),
                (int)m_tgt[i].price);
        }
        m_targets->addItem(buf);
    }
}

void UpgradeUI::OnSourceSel(MyGUI::ListBox*, size_t index)
{
    m_srcSel = index;
    m_showResultOnButton = false;  // <-- НОВОЕ
    RefreshTargets();
    UpdateChanceLabel();
}

void UpgradeUI::OnFilterChanged(MyGUI::EditBox*) { RefreshTargets(); }

void UpgradeUI::UpdateChanceLabel()
{
    if (!m_chanceBtn) return;

    // Если только что показали результат — не перезаписываем
    if (m_showResultOnButton)
    {
        m_showResultOnButton = false;  // сбрасываем для следующего раза
        return;
    }

    size_t ti = (size_t)-1;
    if (m_targets)
    {
        try { ti = m_targets->getIndexSelected(); }
        catch (...) { ti = (size_t)-1; }
    }
    m_tgtSel = ti;

    if (m_srcSel < m_src.size() && ti < m_tgt.size())
    {
        float ch = ComputeChance(
            (float)GameBridge::PriceOf(m_src[m_srcSel].item),
            m_tgt[ti].price
        );
        char buf[64];
        snprintf(buf, sizeof(buf), "Chance: %d%%", (int)(ch * 100.0f + 0.5f));
        m_chanceBtn->setCaption(buf);
        m_chanceBtn->setTextColour(MyGUI::Colour(1.0f, 0.9f, 0.0f, 1.0f));  // жёлтый

        if (m_wheelReady)
            m_wheelTex.Redraw(ch, 0.0f);

        DebugLog("KenshiUpgrader: chance updated to " + std::string(buf));
    }
    else
    {
        m_chanceBtn->setCaption("Chance: --");
        m_chanceBtn->setTextColour(MyGUI::Colour(0.7f, 0.7f, 0.7f, 1.0f));  // серый
        if (m_wheelReady)
            m_wheelTex.Redraw(0.0f, 0.0f);
    }
}