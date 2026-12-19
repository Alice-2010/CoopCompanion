#include "hooks.hpp"
#include "logging.hpp"
#include "proxy.hpp"
#include "ui.hpp"
#include "socket.hpp"
#include "libs/imgui/imgui.h"
#include "libs/imgui/imgui_impl_dx9.h"
#include "libs/imgui/imgui_impl_win32.h"

DWORD WINAPI InitThread(LPVOID)
{
    LogF(LOG_LEVEL_INFO, "CoopCompanion: InitThread start.\n");
    if (!InstallHooks())
        LogF(LOG_LEVEL_ERROR, "CoopCompanion: failed to install D3D9 hooks.\n");

    return 0;
}

void Shutdown()
{
    SetOverlayCursorVisible(false);

    if (g_gameWindow && g_originalWndProc)
        SetWindowLongPtrA(g_gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_originalWndProc));

    if (g_imguiInitialized)
    {
        ImGui_ImplDX9_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        g_imguiInitialized = false;
    }
    if (IsSocketConnected()) SocketClose();
}

BOOL WINAPI DllMain(HMODULE hModule, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        LogF(LOG_LEVEL_INFO, "CoopCompanion: DllMain attach.\n");
        DisableThreadLibraryCalls(hModule);
        // Resolve System32\d3d9.dll before the game can call our proxied exports.
        if (!InitD3D9Proxy())
            LogF(LOG_LEVEL_ERROR, "CoopCompanion: d3d9 proxy init failed.\n");
        CreateThread(nullptr, 0, InitThread, hModule, 0, nullptr);
    }
    else if (reason == DLL_PROCESS_DETACH)
    {
        if (IsSocketConnected())
        {
            SocketSend(BuildSocketData("leave", NULL));
            SocketClose();
        }
        LogF(LOG_LEVEL_INFO, "CoopCompanion: DllMain detach.\n");
        // DllMain runs under the loader lock.  ImGui/D3D cleanup and window
        // subclass restoration can re-enter the loader or wait on the render
        // thread, which can leave the game process alive after its window has
        // closed.  On process termination Windows releases all DLL resources.
        // An explicit FreeLibrary unload must use a coordinated shutdown path
        // before unloading this DLL; it cannot be made safe from DllMain.
        if (!reserved)
            LogF(LOG_LEVEL_ERROR, "CoopCompanion: explicit unload requested without coordinated shutdown.\n");
    }

    return TRUE;
}
