#include <windows.h>
#include <core/Functions.h>      // KenshiLib::AddHook, GetRealAddress
#include <mygui/MyGUI_Gui.h>     // MyGUI::Gui::getInstancePtr()
#include <kenshi/Globals.h>      // ou
#include <kenshi/PlayerInterface.h>
#include "UpgradeUI.h"

// PlayerInterface::update НЕ виртуальный (RVA = 0x8003C0), хук через GetRealAddress работает
typedef void (__thiscall *PI_update_t)(PlayerInterface*);
static PI_update_t g_orig_update = nullptr;
static UpgradeUI g_ui;
static bool g_uiCreated = false;

static void __thiscall PI_update_hook(PlayerInterface* self)
{
    if (g_orig_update) g_orig_update(self);

    // Ленивая инициализация UI, когда MyGUI готова
    if (!g_uiCreated && MyGUI::Gui::getInstancePtr())
    {
        g_ui.Create();
        g_uiCreated = true;
    }
    g_ui.OnFrame();
}

__declspec(dllexport) void startPlugin()
{
    intptr_t addr = KenshiLib::GetRealAddress(&PlayerInterface::update);
    if (addr)
        KenshiLib::AddHook((void*)addr, (void*)PI_update_hook, (void**)&g_orig_update);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) { return TRUE; }