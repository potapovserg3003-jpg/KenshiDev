#pragma once
#include "WheelTexture.h"
#include "UpgradeLogic.h"
#include "GameBridge.h"
#include <vector>

namespace MyGUI { class Window; class ListBox; class EditBox; class ImageBox; class StaticText; class Button; }

class UpgradeUI
{
public:
    UpgradeUI();  // Добавлен конструктор
    void Create();
    void OnFrame();
    void SetVisible(bool v);
    bool IsVisible() const { return m_visible; }

private:
    void RefreshSources();
    void RefreshTargets();
    void OnSourceSel(MyGUI::ListBox* sender, size_t index);
    void OnFilterChanged(MyGUI::EditBox* sender);
    void OnUpgradeClick(MyGUI::Button* sender);
    void UpdateChanceLabel();

    MyGUI::Window*     m_window;
    MyGUI::ListBox*    m_sources;
    MyGUI::ListBox*    m_targets;
    MyGUI::EditBox*    m_filter;
    MyGUI::ImageBox*   m_wheel;
    MyGUI::StaticText* m_chance;
    MyGUI::StaticText* m_result;
    MyGUI::Button*     m_upgradeBtn;

    std::vector<SourceEntry> m_src;
    std::vector<TargetEntry> m_tgt;
    size_t m_srcSel;
    size_t m_tgtSel;

    WheelTexture m_wheelTex;
    bool  m_visible;
    bool  m_spinning;
    float m_spinT;
    SpinResult m_spin;
    unsigned int m_seed;
    unsigned long m_lastTick;
};
