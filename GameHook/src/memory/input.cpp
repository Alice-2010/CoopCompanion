#include "memory/input.hpp"
#include "memory/version.hpp"

#include <windows.h>
#include <cstdint>

static uintptr_t GetCKInput()
{
    if (g_iBaseAddress <= 0)
        return 0;

    HMODULE module = GetModuleHandleW(nullptr);
    if (!module)
        return 0;

    // BaseAddress* values are RVAs to a static pointer (see Alice-cheat-menu).
    // Chain: [[module + RVA] + OFFSET_CKINPUT] -> CKInput*
    const uintptr_t staticPtrAddr =
        reinterpret_cast<uintptr_t>(module) + static_cast<uintptr_t>(g_iBaseAddress);
    const uintptr_t gameManager = *reinterpret_cast<uintptr_t*>(staticPtrAddr);
    if (!gameManager)
        return 0;

    return *reinterpret_cast<uintptr_t*>(gameManager + OFFSET_CKINPUT);
}

int GetInputDevicesInEdit()
{
    const uintptr_t input = GetCKInput();
    if (!input)
        return INPUT_DEVICE_EDIT_UNASSIGNED;
    return *reinterpret_cast<int*>(input + OFFSET_INPUT_DEVICE_IN_EDIT_COMBINED);
}

void SetInputDevicesInEdit(int combinedDevices)
{
    const uintptr_t input = GetCKInput();
    if (!input)
        return;
    *reinterpret_cast<int*>(input + OFFSET_INPUT_DEVICE_IN_EDIT_COMBINED) = combinedDevices;
}

int GetInputDeviceP1()
{
    const uintptr_t input = GetCKInput();
    if (!input)
        return INPUT_DEVICE_UNASSIGNED;
    return *reinterpret_cast<int*>(input + OFFSET_INPUT_DEVICE_P1);
}

int GetInputDeviceP2()
{
    const uintptr_t input = GetCKInput();
    if (!input)
        return INPUT_DEVICE_UNASSIGNED;
    return *reinterpret_cast<int*>(input + OFFSET_INPUT_DEVICE_P2);
}

WIN32_CKKeyboard GetKeyboardState()
{
    WIN32_CKKeyboard empty = {};
    const uintptr_t input = GetCKInput();
    if (!input)
        return empty;

    // CKInput+0xC is a pointer to CKKeyboard, not an embedded struct.
    const uintptr_t keyboard = *reinterpret_cast<uintptr_t*>(input + OFFSET_CKKEYBOARD);
    if (!keyboard)
        return empty;

    return *reinterpret_cast<WIN32_CKKeyboard*>(keyboard);
}
