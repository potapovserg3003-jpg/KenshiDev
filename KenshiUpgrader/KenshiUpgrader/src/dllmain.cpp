#include <windows.h>
#include <KenshiLib.h>
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include "UpgradeUI.h"

#ifdef _MSC_VER
#define snprintf _snprintf
#endif

void(__thiscall* PlayerInterface_update_orig)(PlayerInterface*) = nullptr;
static UpgradeUI g_ui;
static bool g_uiInitialized = false;

void __thiscall PlayerInterface_update_hook(PlayerInterface* self)
{
    // 1. Выполняем оригинальную логику игры
    PlayerInterface_update_orig(self);
    
    // 2. Ленивая инициализация UI, когда MyGUI точно готов (безопаснее, чем хук TitleScreen)
    if (!g_uiInitialized && MyGUI::Gui::getInstancePtr())
    {
        g_ui.Create();
        g_uiInitialized = true;
    }
    
    // 3. Обновляем наш интерфейс (обработка F1 и анимация)
    g_ui.OnFrame();
}

__declspec(dllexport) void startPlugin()
{
    // Хукаем обновление игрового интерфейса
    KenshiLib::AddHook(KenshiLib::GetRealAddress(&PlayerInterface::update),
                       PlayerInterface_update_hook, &PlayerInterface_update_orig);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID)
{
    return reason == DLL_PROCESS_ATTACH || reason == DLL_THREAD_ATTACH
        || reason == DLL_THREAD_DETACH || reason == DLL_PROCESS_DETACH;
}