#include <Debug.h>
#include <kenshi/gui/TitleScreen.h>
#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/PlayerInterface.h>
#include <kenshi/Character.h>
#include <mygui/MyGUI_Gui.h>
#include <mygui/MyGUI_Window.h>
#include <mygui/MyGUI_Button.h>
#include <mygui/MyGUI_Delegate.h>
#include <core/Functions.h>
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include "UpgradeUI.h"

static UpgradeUI g_ui;
static bool g_uiCreated = false;

TitleScreen* (*TitleScreen_orig)(TitleScreen*) = NULL;
TitleScreen* TitleScreen_hook(TitleScreen* thisptr)
{
    TitleScreen* titleScreen = TitleScreen_orig(thisptr);

    if (!g_uiCreated)
    {
        g_ui.Create();
        g_uiCreated = true;
        DebugLog("KenshiUpgrader: UI created via TitleScreen hook");
    }
    return titleScreen;
}

__declspec(dllexport) void startPlugin()
{
    DebugLog("KenshiUpgrader: startPlugin called");
    if (KenshiLib::SUCCESS != KenshiLib::AddHook(
        KenshiLib::GetRealAddress(&TitleScreen::_CONSTRUCTOR),
        TitleScreen_hook, &TitleScreen_orig))
    {
        ErrorLog("KenshiUpgrader: Could not add hook!");
    }
    else
    {
        DebugLog("KenshiUpgrader: TitleScreen hook SUCCESS");
    }
}