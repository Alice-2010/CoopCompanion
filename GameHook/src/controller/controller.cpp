#include "controller/controller.hpp"

#include <cstdlib>

Controller* g_emulatedController = new Controller();


Controller::Controller() {
    this->m_client = vigem_alloc();
    if (this->m_client == nullptr)
    {
        MessageBoxA(nullptr, "Failed to allocate ViGEm client.", "Error", MB_OK | MB_ICONERROR);
        exit(1);
    }
    VIGEM_ERROR error = vigem_connect(this->m_client);
    if (!VIGEM_SUCCESS(error))
    {
        vigem_free(this->m_client);
        MessageBoxA(nullptr, "Failed to connect to ViGEm bus.", "Error", MB_OK | MB_ICONERROR);
        exit(1);
    }
    this->m_target = vigem_target_x360_alloc();
    error = vigem_target_add(this->m_client, this->m_target);
    if (!VIGEM_SUCCESS(error))
    {
        vigem_target_free(this->m_target);
        vigem_disconnect(this->m_client);
        vigem_free(this->m_client);
        MessageBoxA(nullptr, "Failed to add virtual controller to ViGEm bus.", "Error", MB_OK | MB_ICONERROR);
        exit(1);
    }
}

Controller::~Controller() {
    if (this->m_target != nullptr)
    {
        if (this->m_client != nullptr)
            vigem_target_remove(this->m_client, this->m_target);
        vigem_target_free(this->m_target);
    }
    if (this->m_client != nullptr)
    {
        vigem_disconnect(this->m_client);
        vigem_free(this->m_client);
    }
}

void Controller::Update(XINPUT_STATE state) {
    if (this->m_target == nullptr || this->m_client == nullptr)
        return;
    vigem_target_x360_update(this->m_client, this->m_target, *reinterpret_cast<XUSB_REPORT*>(&state.Gamepad));
}

XINPUT_STATE LocaliseGamepad(DWORD userIndex)
{
    XINPUT_STATE g_gamepadState;
    XInputGetState(userIndex, &g_gamepadState);
    return g_gamepadState;
}

XINPUT_STATE LocaliseKeyboard(WIN32_CKKeyboard keyboardState)
{
    // TODO: Implement game remappings
    // Controls below are the game defaults
    // TODO: Do we need a proper value for dwPacketNumber?
    XINPUT_STATE g_keyboardState;
    g_keyboardState.dwPacketNumber = 0;
    g_keyboardState.Gamepad.wButtons = 0;
    g_keyboardState.Gamepad.bLeftTrigger = 0;
    g_keyboardState.Gamepad.bRightTrigger = 0;
    g_keyboardState.Gamepad.sThumbLX = 0;
    g_keyboardState.Gamepad.sThumbLY = 0;
    g_keyboardState.Gamepad.sThumbRX = 0;
    g_keyboardState.Gamepad.sThumbRY = 0;

    if (keyboardState.m_w)
        g_keyboardState.Gamepad.sThumbLY = 0x7FFF;
    if (keyboardState.m_s)
        g_keyboardState.Gamepad.sThumbLY = -0x7FFF;
    if (keyboardState.m_d)
        g_keyboardState.Gamepad.sThumbLX = 0x7FFF;
    if (keyboardState.m_a)
        g_keyboardState.Gamepad.sThumbLX = -0x7FFF;
    if (keyboardState.m_u)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_A;
    if (keyboardState.m_k)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_B;
    if (keyboardState.m_h)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_X;
    if (keyboardState.m_j)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_Y;
    if (keyboardState.m_enter)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_START;
    if (keyboardState.m_lCtrl)
        g_keyboardState.Gamepad.bLeftTrigger = 0xFF;
    if (keyboardState.m_rShift)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_BACK;
    if (keyboardState.m_space)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (keyboardState.m_y)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (keyboardState.m_i)
        g_keyboardState.Gamepad.bRightTrigger = 0xFF;
    if (keyboardState.m_tab)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
    if (keyboardState.m_rightArrow)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (keyboardState.m_leftArrow)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (keyboardState.m_upArrow)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_DPAD_UP;
    if (keyboardState.m_downArrow)
        g_keyboardState.Gamepad.wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;

    return g_keyboardState;
}
