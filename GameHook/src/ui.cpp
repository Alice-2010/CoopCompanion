#include "ui.hpp"
#include "hooks.hpp"
#include "logging.hpp"
#include "socket.hpp"
#include "controller/controller.hpp"
#include "memory/input.hpp"

#include <Xinput.h>
#include <imgui.h>
#include <imgui_impl_dx9.h>
#include <imgui_impl_win32.h>
#include <sysinfoapi.h>
#include <winuser.h>
#include <cstring>

HWND g_gameWindow = nullptr;
WNDPROC g_originalWndProc = nullptr;
bool g_imguiInitialized = false;
bool g_menuOpen = true;
int g_overlayCursorShowCalls = 0;
char g_uiSessionID[17] = "";
char g_serverAddress[256] = "localhost:7243";
ULONGLONG g_lastHeartbeatTime = 0;
XINPUT_STATE lastInputState;

void InitImGui(IDirect3DDevice9* device)
{
    if (g_imguiInitialized)
        return;

    Log(LOG_LEVEL_DEBUG, "CoopCompanion: InitImGui start.\n");

    D3DDEVICE_CREATION_PARAMETERS params = {};
    if (SUCCEEDED(device->GetCreationParameters(&params)))
    {
        g_gameWindow = params.hFocusWindow;
    }
    else
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: GetCreationParameters failed.\n");
    }

    if (!g_gameWindow)
        g_gameWindow = GetForegroundWindow();

    if (!g_gameWindow)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: InitImGui no window handle.\n");
        MessageBoxA(nullptr, "CoopCompanion: InitImGui no window handle.\n", "Error", MB_OK | MB_ICONERROR);
        return;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();

    ImGui_ImplWin32_Init(g_gameWindow);
    ImGui_ImplDX9_Init(device);

    g_originalWndProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtr(g_gameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HookedWndProc))
    );

    g_imguiInitialized = true;
}

void RenderImGui()
{
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (g_menuOpen)
    {
        ImGui::Begin("Alice Coop Companion", &g_menuOpen, ImGuiWindowFlags_NoCollapse);
        if (ImGui::BeginTabBar("CompanionGroups"))
        {
            if (ImGui::BeginTabItem("Main"))
            {
                if (IsSocketConnected())
                {
                    std::string sessionID;
                    std::string sessionMessage;
                    {
                        std::lock_guard<std::mutex> lock(g_sessionMutex);
                        sessionID = g_sessionID;
                        sessionMessage = g_sessionMessage;
                    }
                    if (sessionID.empty())
                    {
                        ImGui::Text("Session ID");
                        ImGui::InputText(
                            "##sessionIDInput",
                            g_uiSessionID,
                            sizeof(g_uiSessionID),
                            ImGuiInputTextFlags_CharsNoBlank
                        );
                        if (ImGui::Button("Join Session"))
                        {
                            if (g_uiSessionID[0] == '\0')
                            {
                                std::lock_guard<std::mutex> lock(g_sessionMutex);
                                g_sessionMessage = "Enter a session ID first.";
                            }
                            else
                            {
                                {
                                    std::lock_guard<std::mutex> lock(g_sessionMutex);
                                    g_sessionMessage = "Joining session...";
                                }
                                json eventData = {{"session_id", g_uiSessionID}};
                                SocketSend(BuildSocketData("join", &eventData));
                            }
                        }
                        if (!sessionMessage.empty())
                            ImGui::TextWrapped("%s", sessionMessage.c_str());
                        if (ImGui::Button("Host Session")) SocketSend(BuildSocketData("host", NULL));
                    }
                    else
                    {
                        std::string sessionIDBuffer = sessionID;
                        ImGui::Text("Connected to session:");
                        ImGui::SameLine();
                        ImGui::InputText(
                            "##sessionID",
                            sessionIDBuffer.data(),
                            sessionIDBuffer.size() + 1,
                            ImGuiInputTextFlags_ReadOnly
                        );
                        if (ImGui::Button("Leave Session"))
                        {
                            json eventData = {{"session_id", sessionID}};
                            SocketSend(BuildSocketData("leave", &eventData));
                            std::lock_guard<std::mutex> lock(g_sessionMutex);
                            g_sessionID.clear();
                            playerType = ' ';
                            g_lastHeartbeatTime = 0;
                        }
                    }
                    ImGui::Separator();
                    if (ImGui::Button("Disconnect from Server"))
                    {
                        if (!sessionID.empty())
                        {
                            json eventData = {{"session_id", sessionID}};
                            SocketSend(BuildSocketData("leave", &eventData));
                            std::lock_guard<std::mutex> lock(g_sessionMutex);
                            g_sessionID.clear();
                        }
                        playerType = ' ';
                        g_lastHeartbeatTime = 0;
                        SocketClose();
                    }
                    ImGui::Separator();
                }
                else
                {
                    ImGui::Text("Server Address");
                    ImGui::InputText(
                        "##serverAddr",
                        g_serverAddress,
                        sizeof(g_serverAddress),
                        ImGuiInputTextFlags_CharsNoBlank
                    );
                    if (ImGui::Button("Connect")) SocketConnect(g_serverAddress);
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Logs"))
            {
                char* logBuffer = GetLogBuffer();
                ImGui::InputTextMultiline(
                    "##Logs",
                    logBuffer,
                    std::strlen(logBuffer) + 1,
                    ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 16),
                    ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_WordWrap
                );
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();
    }

    ImGui::EndFrame();
    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());

    if (IsSocketConnected() && playerType != ' ')
    {
        // Send heartbeat before input flood so it is less likely to be dropped.
        const ULONGLONG currentTime = GetTickCount64();
        if (g_lastHeartbeatTime == 0 || currentTime - g_lastHeartbeatTime >= 10000)
        {
            SocketSend(BuildSocketData("heartbeat", nullptr));
            g_lastHeartbeatTime = currentTime;
        }

        int inputDevices = GetInputDevicesInEdit();
        XINPUT_STATE gamepadState = {};
        bool hasGamepadState = false;
        if (
            inputDevices == INPUT_DEVICE_EDIT_P1_KBM ||
            inputDevices == INPUT_DEVICE_EDIT_P1_KBM_P2_PAD1 ||
            inputDevices == INPUT_DEVICE_EDIT_P1_KBM_P2_PAD2
        )
        {
            WIN32_CKKeyboard keyboardState = GetKeyboardState();
            gamepadState = LocaliseKeyboard(keyboardState);
            hasGamepadState = true;
        }
        else if (inputDevices != INPUT_DEVICE_EDIT_UNASSIGNED)
        {
            gamepadState = LocaliseGamepad(0);
            hasGamepadState = true;
        }

        if (hasGamepadState && std::memcmp(&lastInputState, &gamepadState, sizeof(gamepadState)) != 0)
        {
            json eventData = {
                {"dwPacketNumber", gamepadState.dwPacketNumber},
                {"gamepad", {
                    {"wButtons", gamepadState.Gamepad.wButtons},
                    {"bLeftTrigger", gamepadState.Gamepad.bLeftTrigger},
                    {"bRightTrigger", gamepadState.Gamepad.bRightTrigger},
                    {"sThumbLX", gamepadState.Gamepad.sThumbLX},
                    {"sThumbLY", gamepadState.Gamepad.sThumbLY},
                    {"sThumbRX", gamepadState.Gamepad.sThumbRX},
                    {"sThumbRY", gamepadState.Gamepad.sThumbRY},
                }}
            };
            SocketSend(BuildSocketData("input_state_send", &eventData));
            lastInputState = gamepadState;
        }
    }
}

void SetOverlayCursorVisible(bool visible)
{
    if (visible)
    {
        if (g_overlayCursorShowCalls)
            return;

        // ShowCursor uses a process-wide display counter. Track our own
        // increments so closing the menu restores the game's prior state.
        do
        {
            ++g_overlayCursorShowCalls;
        } while (ShowCursor(TRUE) < 0);
        return;
    }

    while (g_overlayCursorShowCalls > 0)
    {
        ShowCursor(FALSE);
        --g_overlayCursorShowCalls;
    }
}

void RenderOverlay(IDirect3DDevice9* device, bool wrapBeginScene)
{
    if (!g_imguiInitialized)
        InitImGui(device);

    if (!g_imguiInitialized)
        return;

    if (GetAsyncKeyState(VK_INSERT) & 1)
    {
        g_menuOpen = !g_menuOpen;
    }

    // If player hits backspace, and player is in control setup menu
    // then configure the emulated controller
    if (GetAsyncKeyState(VK_BACK) & 1)
    {
        if (playerType == ' ')
        {
            // TODO: Notify user they need to be connected to a session
        }
        else
        {
            int p1Device = GetInputDeviceP1();
            if (p1Device == INPUT_DEVICE_EDITING)
            {
                int combinedDevices = GetInputDevicesInEdit();
                if (combinedDevices == INPUT_DEVICE_EDIT_UNASSIGNED)
                {
                    SetInputDevicesInEdit(INPUT_DEVICE_EDIT_P1_KBM);
                    combinedDevices = INPUT_DEVICE_EDIT_P1_KBM;
                }

                int device = -1;
                if (playerType == 'h')
                {
                    if (combinedDevices == INPUT_DEVICE_EDIT_P1_KBM || combinedDevices == INPUT_DEVICE_EDIT_P1_KBM_P2_PAD2)
                        device = INPUT_DEVICE_EDIT_P1_KBM_P2_PAD1;
                    else if (combinedDevices == INPUT_DEVICE_EDIT_P1_PAD1 || combinedDevices == INPUT_DEVICE_EDIT_P1_PAD1_P2_KBM)
                        device = INPUT_DEVICE_EDIT_P1_PAD1_P2_PAD2;
                    else if (combinedDevices == INPUT_DEVICE_EDIT_P1_PAD2 || combinedDevices == INPUT_DEVICE_EDIT_P1_PAD2_P2_KBM)
                        device = INPUT_DEVICE_EDIT_P1_PAD2_P2_PAD1;
                }
                else if (playerType == 'c')
                {
                    if (combinedDevices == INPUT_DEVICE_EDIT_P1_KBM || combinedDevices == INPUT_DEVICE_EDIT_P1_KBM_P2_PAD1)
                        device = INPUT_DEVICE_EDIT_P1_PAD1_P2_KBM;
                    else if (combinedDevices == INPUT_DEVICE_EDIT_P1_PAD1 || combinedDevices == INPUT_DEVICE_EDIT_P1_PAD1_P2_KBM)
                        device = INPUT_DEVICE_EDIT_P1_PAD1_P2_PAD2;
                    else if (combinedDevices == INPUT_DEVICE_EDIT_P1_PAD2 || combinedDevices == INPUT_DEVICE_EDIT_P1_PAD2_P2_KBM)
                        device = INPUT_DEVICE_EDIT_P1_PAD1_P2_PAD2;
                }
                if (device != -1)
                    SetInputDevicesInEdit(device);
            }
            else
            {
                // TODO: Notify user they need to be in edit control menu?
            }
        }
    }

    SetOverlayCursorVisible(g_menuOpen);

    if (wrapBeginScene && SUCCEEDED(device->BeginScene()))
    {
        RenderImGui();
        device->EndScene();
    }
    else
    {
        RenderImGui();
    }

    // The window close button can update g_menuOpen during RenderImGui.
    SetOverlayCursorVisible(g_menuOpen);
}
