#include "UpgradeUI.h"
#include "Quality.h"
#include <windows.h>
#include <MyGUI.h>
#include <MyGUI_InputManager.h>
#include <cstdio>
#include "UpgradeUI.h"
#include "Quality.h"
#include <windows.h>
#include <cstdio>

// Полные инклуды MyGUI (вместо forward declarations)
#include <MyGUI_StaticText.h>
#include <MyGUI_ListBox.h>
#include <MyGUI_EditBox.h>
#include <MyGUI_ImageBox.h>
#include <MyGUI_Button.h>
#include <MyGUI_Window.h>
#include <MyGUI_Gui.h>

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

UpgradeUI::UpgradeUI()
    : m_window(nullptr)
    , m_sources(nullptr)
    , m_targets(nullptr)
    , m_filter(nullptr)
    , m_wheel(nullptr)
    , m_chance(nullptr)
    , m_result(nullptr)
    , m_upgradeBtn(nullptr)
    , m_srcSel((size_t)-1)
    , m_tgtSel((size_t)-1)
    , m_visible(false)
    , m_spinning(false)
    , m_spinT(0.0f)
    , m_seed(0)
    , m_lastTick(0)
{
}
void UpgradeUI::Create()
{
    if (m_window) return;
    MyGUI::Gui* g = MyGUI::Gui::getInstancePtr();
    if (!g) return;

    // Используем стандартные, гарантированно существующие скины Kenshi (вместо WindowCX)
    m_window = g->createWidgetReal<MyGUI::Window>("Window", 0.2f, 0.1f, 0.6f, 0.8f, MyGUI::Align::Default, "Overlapped");
    m_window->setCaption("Улучшение предметов");
    m_window->setVisible(false);

    m_window->createWidget<MyGUI::StaticText>("StaticText", 16, 8, 380, 24, MyGUI::Align::Default)->setCaption("1. Предмет для улучшения");
    m_window->createWidget<MyGUI::StaticText>("StaticText", 420, 8, 400, 24, MyGUI::Align::Default)->setCaption("2. Желаемый предмет (дороже)");

    m_sources = m_window->createWidget<MyGUI::ListBox>("ListBox", 16, 36, 380, 380, MyGUI::Align::Default);
    m_sources->eventListChangePosition += MyGUI::newDelegate(this, &UpgradeUI::OnSourceSel);

    m_filter = m_window->createWidget<MyGUI::EditBox>("EditBox", 420, 36, 400, 26, MyGUI::Align::Default);
    m_filter->setCaption("поиск...");
    m_filter->eventEditTextChange += MyGUI::newDelegate(this, &UpgradeUI::OnFilterChanged);

    m_targets = m_window->createWidget<MyGUI::ListBox>("ListBox", 420, 70, 400, 346, MyGUI::Align::Default);

    if (m_wheelTex.Init())
    {
        m_wheel = m_window->createWidget<MyGUI::ImageBox>("ImageBox", 250, 250, 256, 256, MyGUI::Align::Default);
        m_wheel->setImageTexture("KenshiUpgraderWheel");
        m_wheelTex.Redraw(0.0f, 0.0f);
    }

    m_chance = m_window->createWidget<MyGUI::StaticText>("StaticText", 290, 512, 180, 22, MyGUI::Align::Default);
    m_chance->setCaption("Шанс: —");

    m_result = m_window->createWidget<MyGUI::StaticText>("StaticText", 420, 430, 400, 60, MyGUI::Align::Default);

    m_upgradeBtn = m_window->createWidget<MyGUI::Button>("Button", 290, 540, 180, 40, MyGUI::Align::Default);
    m_upgradeBtn->setCaption("УЛУЧШИТЬ");
    m_upgradeBtn->eventMouseButtonClick += MyGUI::newDelegate(this, &UpgradeUI::OnUpgradeClick);
}

void UpgradeUI::SetVisible(bool v)
{
    m_visible = v;
    if (m_window) m_window->setVisible(v);
    if (v) { 
        RefreshSources(); 
        RefreshTargets(); 
        m_result->setCaption(""); 
    }
}

void UpgradeUI::OnFrame()
{
    // 1. Дебаунс клавиши F1 (защита от множественных срабатываний за один кадр)
    static bool prevF1 = false;
    bool f1 = (GetAsyncKeyState(VK_F1) & 0x8000) != 0;
    
    if (f1 && !prevF1) {
        SetVisible(!m_visible);
    }
    prevF1 = f1;

    // 2. Если окно скрыто, просто обновляем таймер и выходим
    if (!m_visible) { 
        m_lastTick = GetTickCount(); 
        return; 
    }

    // 3. Анимация рулетки
    unsigned long now = GetTickCount();
    float dt = (now - m_lastTick) / 1000.0f;
    m_lastTick = now; // Сбрасываем таймер каждый кадр, чтобы dt был корректным

    if (m_spinning)
    {
        m_spinT += dt / m_spin.duration;
        if (m_spinT >= 1.0f)
        {
            m_spinT = 1.0f;
            m_spinning = false;
            
            if (m_srcSel < m_src.size() && m_tgtSel < m_tgt.size())
            {
                bool ok = GameBridge::PerformUpgrade(m_src[m_srcSel].owner, m_src[m_srcSel].item,
                                                     m_tgt[m_tgtSel].def, m_spin.win);
                m_result->setCaption(m_spin.win
                    ? (ok ? "УСПЕХ! Предмет улучшен." : "Ошибка: нет места или сбой.")
                    : "Неудача. Предмет уничтожен.");
            }
            RefreshSources(); // Обновляем списки после изменения инвентаря
        }
        
        float ang = m_spin.startDeg + (m_spin.endDeg - m_spin.startDeg) * EaseOutCubic(m_spinT);
        float ch = (m_srcSel < m_src.size() && m_tgtSel < m_tgt.size())
                 ? ComputeChance(GameBridge::PriceOf(m_src[m_srcSel].item), m_tgt[m_tgtSel].price) : 0.0f;
        m_wheelTex.Redraw(ch, ang);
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
        float p = GameBridge::PriceOf(m_src[i].item);
        snprintf(buf, sizeof(buf), "%s [%s] — %d",
                 m_src[i].item->getName().c_str(),
                 QualityName(m_src[i].item->quality), (int)p);
        m_sources->addItem(buf);
    }
    RefreshTargets();
    UpdateChanceLabel();
    m_wheelTex.Redraw(0.0f, 0.0f);
}

void UpgradeUI::RefreshTargets()
{
    if (!m_targets) return;
    m_targets->removeAllItems();
    m_tgtSel = (size_t)-1;
    float minPrice = 0.0f;
    if (m_srcSel < m_src.size()) minPrice = GameBridge::PriceOf(m_src[m_srcSel].item);
    const char* f = m_filter ? m_filter->getCaption().asUTF8_c_str() : "";
    GameBridge::CollectTargets(minPrice, f, m_tgt);
    char buf[512];
    for (size_t i = 0; i < m_tgt.size() && i < 3000; ++i)
    {
        snprintf(buf, sizeof(buf), "%s — %d", m_tgt[i].def->name.c_str(), (int)m_tgt[i].price);
        m_targets->addItem(buf);
    }
}

void UpgradeUI::OnSourceSel(MyGUI::ListBox*, size_t index)
{
    m_srcSel = index;
    RefreshTargets();
    UpdateChanceLabel();
}

void UpgradeUI::OnFilterChanged(MyGUI::EditBox*) 
{ 
    RefreshTargets(); 
}

void UpgradeUI::UpdateChanceLabel()
{
    if (!m_chance) return;
    size_t ti = m_targets ? m_targets->getIndexSelected() : (size_t)-1;
    m_tgtSel = ti;
    if (m_srcSel < m_src.size() && ti < m_tgt.size())
    {
        float ch = ComputeChance(GameBridge::PriceOf(m_src[m_srcSel].item), m_tgt[ti].price);
        char buf[64]; 
        snprintf(buf, sizeof(buf), "Шанс: %d%%", (int)(ch * 100.0f + 0.5f));
        m_chance->setCaption(buf);
        m_wheelTex.Redraw(ch, 0.0f);
    }
    else 
    {
        m_chance->setCaption("Шанс: —");
    }
}

void UpgradeUI::OnUpgradeClick(MyGUI::Button*)
{
    if (m_spinning) return;
    UpdateChanceLabel();
    if (m_srcSel >= m_src.size() || m_tgtSel >= m_tgt.size()) return;
    
    float ch = ComputeChance(GameBridge::PriceOf(m_src[m_srcSel].item), m_tgt[m_tgtSel].price);
    m_spin = SimulateSpin(ch, &m_seed);
    m_spinT = 0.0f;
    m_spinning = true;
    m_result->setCaption("");
}