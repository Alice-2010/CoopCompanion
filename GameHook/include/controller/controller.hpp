#pragma once

#include "memory/input.hpp"

#include <windows.h>
#include <ViGEm/Client.h>
#include <Xinput.h>


class Controller {
    private:
        PVIGEM_CLIENT m_client;
        PVIGEM_TARGET m_target;

    public:
        Controller();
        ~Controller();
        void Update(XINPUT_STATE);
};

XINPUT_STATE LocaliseGamepad(DWORD userIndex);
XINPUT_STATE LocaliseKeyboard(WIN32_CKKeyboard keyboardState);

extern Controller* g_emulatedController;
