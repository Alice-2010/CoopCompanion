#include "hooks.hpp"
#include "logging.hpp"
#include "proxy.hpp"
#include "ui.hpp"
#include "libs/imgui/imgui_impl_dx9.h"

#include <cstdint>
#include <string.h>

LRESULT CALLBACK HookedWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (g_imguiInitialized && g_menuOpen)
    {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
            return true;
    }

    if (g_originalWndProc)
        return CallWindowProc(g_originalWndProc, hWnd, msg, wParam, lParam);

    return DefWindowProc(hWnd, msg, wParam, lParam);
}

HRESULT APIENTRY HookedEndScene(IDirect3DDevice9* device)
{
    if (!g_loggedEndScene)
    {
        Log(LOG_LEVEL_DEBUG, "CoopCompanion: EndScene hook hit.\n");
        g_loggedEndScene = true;
    }

    RenderOverlay(device, false);
    g_renderedThisFrame = true;

    return g_originalEndScene ? g_originalEndScene(device) : D3D_OK;
}

HRESULT APIENTRY HookedPresent(IDirect3DDevice9* device, const RECT* src, const RECT* dest, HWND window, const RGNDATA* dirtyRegion)
{
    if (!g_loggedPresent)
    {
        Log(LOG_LEVEL_DEBUG, "CoopCompanion: Present hook hit.\n");
        g_loggedPresent = true;
    }

    if (!g_renderedThisFrame)
    {
        RenderOverlay(device, true);
        g_renderedThisFrame = true;
    }

    g_renderedThisFrame = false;
    return g_originalPresent ? g_originalPresent(device, src, dest, window, dirtyRegion) : D3D_OK;
}

HRESULT APIENTRY HookedSwapChainPresent(IDirect3DSwapChain9* swapChain, const RECT* src, const RECT* dest, HWND window, const RGNDATA* dirtyRegion, DWORD flags)
{
    if (!g_loggedSwapPresent)
    {
        Log(LOG_LEVEL_DEBUG, "CoopCompanion: SwapChain Present hook hit.\n");
        g_loggedSwapPresent = true;
    }

    if (!g_renderedThisFrame && swapChain)
    {
        IDirect3DDevice9* device = nullptr;
        if (SUCCEEDED(swapChain->GetDevice(&device)) && device)
        {
            RenderOverlay(device, true);
            g_renderedThisFrame = true;
            device->Release();
        }
    }

    g_renderedThisFrame = false;
    return g_originalSwapChainPresent ? g_originalSwapChainPresent(swapChain, src, dest, window, dirtyRegion, flags) : D3D_OK;
}

HRESULT APIENTRY HookedReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* params)
{
    if (g_imguiInitialized)
        ImGui_ImplDX9_InvalidateDeviceObjects();

    HRESULT hr = g_originalReset(device, params);

    if (SUCCEEDED(hr) && g_imguiInitialized)
        ImGui_ImplDX9_CreateDeviceObjects();

    return hr;
}

bool PatchVTable(void** vtable, int index, void* hook, void** original)
{
    if (!vtable || !hook || !original)
        return false;

    if (vtable[index] == hook)
        return true;

    DWORD oldProtect = 0;
    if (!VirtualProtect(&vtable[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect))
        return false;

    if (!*original)
        *original = vtable[index];
    vtable[index] = hook;

    VirtualProtect(&vtable[index], sizeof(void*), oldProtect, &oldProtect);
    return true;
}

bool HookDeviceVTable(IDirect3DDevice9* device, bool replaceOriginals = false)
{
    if (!device)
        return false;

    void** vtable = *reinterpret_cast<void***>(device);
    for (size_t i = 0; i < _countof(kDeviceSignatureIndices); ++i)
    {
        if (!g_deviceSignature[i])
            g_deviceSignature[i] = vtable[kDeviceSignatureIndices[i]];
    }

    if (replaceOriginals)
    {
        // A late-attached game's device can use a distinct vtable from the
        // temporary device used during startup (notably when DxWnd is active).
        // Keep the originals paired with the device we actually render through.
        if (vtable[kEndSceneIndex] != reinterpret_cast<void*>(&HookedEndScene))
            g_originalEndScene = reinterpret_cast<EndSceneFn>(vtable[kEndSceneIndex]);
        if (vtable[kResetIndex] != reinterpret_cast<void*>(&HookedReset))
            g_originalReset = reinterpret_cast<ResetFn>(vtable[kResetIndex]);
        if (vtable[kPresentIndex] != reinterpret_cast<void*>(&HookedPresent))
            g_originalPresent = reinterpret_cast<PresentFn>(vtable[kPresentIndex]);
    }

    bool ok = PatchVTable(vtable, kEndSceneIndex, reinterpret_cast<void*>(&HookedEndScene), reinterpret_cast<void**>(&g_originalEndScene));
    ok = ok && PatchVTable(vtable, kResetIndex, reinterpret_cast<void*>(&HookedReset), reinterpret_cast<void**>(&g_originalReset));
    ok = ok && PatchVTable(vtable, kPresentIndex, reinterpret_cast<void*>(&HookedPresent), reinterpret_cast<void**>(&g_originalPresent));

    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: HookDeviceVTable success.\n" : "CoopCompanion: HookDeviceVTable failed.\n");
    return ok;
}

bool IsWritableMemory(const void* address, size_t size)
{
    MEMORY_BASIC_INFORMATION info = {};
    if (VirtualQuery(address, &info, sizeof(info)) != sizeof(info) || info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD))
        return false;

    const DWORD protect = info.Protect & 0xFF;
    if (protect != PAGE_READWRITE && protect != PAGE_WRITECOPY &&
        protect != PAGE_EXECUTE_READWRITE && protect != PAGE_EXECUTE_WRITECOPY)
        return false;

    const auto begin = reinterpret_cast<uintptr_t>(address);
    const auto end = begin + size;
    const auto regionEnd = reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    return end >= begin && end <= regionEnd;
}

bool IsExecutableAddress(const void* address)
{
    MEMORY_BASIC_INFORMATION info = {};
    if (VirtualQuery(address, &info, sizeof(info)) != sizeof(info) || info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD))
        return false;

    const DWORD protect = info.Protect & 0xFF;
    return protect == PAGE_EXECUTE || protect == PAGE_EXECUTE_READ ||
           protect == PAGE_EXECUTE_READWRITE || protect == PAGE_EXECUTE_WRITECOPY;
}

bool LooksLikeD3D9Device(IDirect3DDevice9* device)
{
    if (!device || !IsWritableMemory(device, sizeof(void*)))
        return false;

    void** vtable = nullptr;
    __try
    {
        vtable = *reinterpret_cast<void***>(device);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }

    if (!vtable)
        return false;

    constexpr int requiredIndices[] = { 0, 1, 2, kResetIndex, kPresentIndex, kEndSceneIndex };
    for (const int index : requiredIndices)
    {
        __try
        {
            if (!IsExecutableAddress(vtable[index]))
                return false;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    // The old scan only checked for executable addresses, which also matches
    // unrelated COM objects.  Require a fingerprint of device-only methods
    // captured from our known-good dummy device before invoking a candidate.
    for (size_t i = 0; i < _countof(kDeviceSignatureIndices); ++i)
    {
        if (!g_deviceSignature[i] || vtable[kDeviceSignatureIndices[i]] != g_deviceSignature[i])
            return false;
    }

    D3DDEVICE_CREATION_PARAMETERS params = {};
    __try
    {
        if (FAILED(device->GetCreationParameters(&params)) || !params.hFocusWindow || !IsWindow(params.hFocusWindow))
            return false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }

    DWORD windowProcessId = 0;
    GetWindowThreadProcessId(params.hFocusWindow, &windowProcessId);
    return windowProcessId == GetCurrentProcessId();
}

bool HookExistingD3D9Device()
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: searching for an existing D3D9 device.\n");

    SYSTEM_INFO systemInfo = {};
    GetSystemInfo(&systemInfo);

    BYTE* cursor = static_cast<BYTE*>(systemInfo.lpMinimumApplicationAddress);
    const BYTE* const maximumAddress = static_cast<BYTE*>(systemInfo.lpMaximumApplicationAddress);
    while (cursor < maximumAddress)
    {
        MEMORY_BASIC_INFORMATION info = {};
        if (VirtualQuery(cursor, &info, sizeof(info)) != sizeof(info))
            break;

        BYTE* const next = static_cast<BYTE*>(info.BaseAddress) + info.RegionSize;
        if (info.State == MEM_COMMIT && IsWritableMemory(info.BaseAddress, 1))
        {
            BYTE* const end = static_cast<BYTE*>(info.BaseAddress) + info.RegionSize;
            for (BYTE* address = static_cast<BYTE*>(info.BaseAddress); address + sizeof(void*) <= end; address += sizeof(void*))
            {
                IDirect3DDevice9* candidate = nullptr;
                __try
                {
                    candidate = *reinterpret_cast<IDirect3DDevice9**>(address);
                }
                __except (EXCEPTION_EXECUTE_HANDLER)
                {
                    continue;
                }

                if (!LooksLikeD3D9Device(candidate))
                    continue;

                if (HookDeviceVTable(candidate, true))
                {
                    LogF(LOG_LEVEL_INFO, "CoopCompanion: hooked existing D3D9 device at %p.\n", candidate);
                    return true;
                }
            }
        }

        if (next <= cursor)
            break;
        cursor = next;
    }

    Log(LOG_LEVEL_ERROR, "CoopCompanion: existing D3D9 device not found.\n");
    return false;
}

HRESULT APIENTRY HookedCreateDevice(
    IDirect3D9* d3d,
    UINT Adapter,
    D3DDEVTYPE DeviceType,
    HWND hFocusWindow,
    DWORD BehaviorFlags,
    D3DPRESENT_PARAMETERS* pPresentationParameters,
    IDirect3DDevice9** ppReturnedDeviceInterface)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: CreateDevice hook hit.\n");
    if (!g_originalCreateDevice)
        return D3DERR_INVALIDCALL;

    HRESULT hr = g_originalCreateDevice(d3d, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface)
        HookDeviceVTable(*ppReturnedDeviceInterface);

    return hr;
}

HRESULT APIENTRY HookedCreateDeviceEx(
    IDirect3D9Ex* d3d,
    UINT Adapter,
    D3DDEVTYPE DeviceType,
    HWND hFocusWindow,
    DWORD BehaviorFlags,
    D3DPRESENT_PARAMETERS* pPresentationParameters,
    D3DDISPLAYMODEEX* pFullscreenDisplayMode,
    IDirect3DDevice9Ex** ppReturnedDeviceInterface)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: CreateDeviceEx hook hit.\n");
    if (!g_originalCreateDeviceEx)
        return D3DERR_INVALIDCALL;

    HRESULT hr = g_originalCreateDeviceEx(d3d, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, pFullscreenDisplayMode, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface)
        HookDeviceVTable(*ppReturnedDeviceInterface);

    return hr;
}

bool HookD3D9Interface(IDirect3D9* d3d)
{
    if (!d3d)
        return false;

    void** vtable = *reinterpret_cast<void***>(d3d);
    bool ok = PatchVTable(vtable, kCreateDeviceIndex, reinterpret_cast<void*>(&HookedCreateDevice), reinterpret_cast<void**>(&g_originalCreateDevice));
    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: HookD3D9Interface success.\n" : "CoopCompanion: HookD3D9Interface failed.\n");
    return ok;
}

bool HookD3D9ExInterface(IDirect3D9Ex* d3d)
{
    if (!d3d)
        return false;

    void** vtable = *reinterpret_cast<void***>(d3d);
    bool ok = PatchVTable(vtable, kCreateDeviceExIndex, reinterpret_cast<void*>(&HookedCreateDeviceEx), reinterpret_cast<void**>(&g_originalCreateDeviceEx));
    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: HookD3D9ExInterface success.\n" : "CoopCompanion: HookD3D9ExInterface failed.\n");
    return ok;
}

HWND CreateDummyWindow(HINSTANCE instance)
{
    const wchar_t* className = L"CoopCompanionDummyWindow";
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = instance;
    wc.lpszClassName = className;
    wc.style = CS_CLASSDC;

    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return nullptr;

    return CreateWindowExW(
        0,
        className,
        L"CoopCompanion",
        WS_OVERLAPPEDWINDOW,
        0,
        0,
        100,
        100,
        nullptr,
        nullptr,
        instance,
        nullptr
    );
}

void DestroyDummyWindow(HINSTANCE instance, HWND hwnd)
{
    if (hwnd)
        DestroyWindow(hwnd);

    UnregisterClassW(L"CoopCompanionDummyWindow", instance);
}

bool InstallD3D9Hooks(HWND hwnd)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: InstallD3D9Hooks start.\n");
    if (!g_originalCreate9 && !InitD3D9Proxy())
    {
        Log(LOG_LEVEL_DEBUG, "CoopCompanion: Direct3DCreate9 unavailable.\n");
        return false;
    }

    // Call the system export directly so dummy-device setup does not re-enter our proxy.
    IDirect3D9* d3d = g_originalCreate9(D3D_SDK_VERSION);
    if (!d3d)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: Direct3DCreate9 failed.\n");
        return false;
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hwnd;
    pp.BackBufferFormat = D3DFMT_UNKNOWN;

    IDirect3DDevice9* device = nullptr;
    HRESULT hr = d3d->CreateDevice(
        D3DADAPTER_DEFAULT,
        D3DDEVTYPE_HAL,
        hwnd,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING,
        &pp,
        &device
    );
    if (FAILED(hr) || !device)
    {
        LogF(LOG_LEVEL_ERROR, "CoopCompanion: D3D9 CreateDevice failed (hr=0x%08X).\n", static_cast<unsigned int>(hr));
        d3d->Release();
        return false;
    }
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: D3D9 CreateDevice ok.\n");

    bool ok = HookDeviceVTable(device);

    device->Release();
    d3d->Release();

    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: InstallD3D9Hooks success.\n" : "CoopCompanion: InstallD3D9Hooks failed.\n");
    return ok;
}

bool InstallD3D9ExHooks(HWND hwnd)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: InstallD3D9ExHooks start.\n");
    if (!g_originalCreate9Ex && !InitD3D9Proxy())
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: system d3d9.dll not loaded.\n");
        return false;
    }

    if (!g_originalCreate9Ex)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: Direct3DCreate9Ex not found.\n");
        return false;
    }

    IDirect3D9Ex* d3d = nullptr;
    if (FAILED(g_originalCreate9Ex(D3D_SDK_VERSION, &d3d)) || !d3d)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: Direct3DCreate9Ex failed.\n");
        return false;
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = hwnd;
    pp.BackBufferFormat = D3DFMT_UNKNOWN;

    IDirect3DDevice9Ex* device = nullptr;
    HRESULT hr = d3d->CreateDeviceEx(
        D3DADAPTER_DEFAULT,
        D3DDEVTYPE_HAL,
        hwnd,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING,
        &pp,
        nullptr,
        &device
    );

    if (FAILED(hr) || !device)
    {
        LogF(LOG_LEVEL_ERROR, "CoopCompanion: D3D9Ex CreateDeviceEx failed (hr=0x%08X).\n", static_cast<unsigned int>(hr));
        d3d->Release();
        return false;
    }
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: D3D9Ex CreateDeviceEx ok.\n");

    void** vtable = *reinterpret_cast<void***>(device);
    bool ok = PatchVTable(vtable, kEndSceneIndex, reinterpret_cast<void*>(&HookedEndScene), reinterpret_cast<void**>(&g_originalEndScene));
    ok = ok && PatchVTable(vtable, kResetIndex, reinterpret_cast<void*>(&HookedReset), reinterpret_cast<void**>(&g_originalReset));
    ok = ok && PatchVTable(vtable, kPresentIndex, reinterpret_cast<void*>(&HookedPresent), reinterpret_cast<void**>(&g_originalPresent));

    IDirect3DSwapChain9* swapChain = nullptr;
    if (SUCCEEDED(device->GetSwapChain(0, &swapChain)) && swapChain)
    {
        void** scVtable = *reinterpret_cast<void***>(swapChain);
        ok = ok && PatchVTable(scVtable, kSwapChainPresentIndex, reinterpret_cast<void*>(&HookedSwapChainPresent), reinterpret_cast<void**>(&g_originalSwapChainPresent));
        swapChain->Release();
    }

    device->Release();
    d3d->Release();

    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: InstallD3D9ExHooks success.\n" : "CoopCompanion: InstallD3D9ExHooks failed.\n");
    return ok;
}

bool InstallHooks()
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: InstallHooks start.\n");
    HINSTANCE instance = GetModuleHandleW(nullptr);
    HWND hwnd = CreateDummyWindow(instance);
    if (!hwnd)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: CreateDummyWindow failed.\n");
        return false;
    }

    bool ok = InstallD3D9Hooks(hwnd);
    ok = InstallD3D9ExHooks(hwnd) || ok;

    DestroyDummyWindow(instance, hwnd);
    const bool foundExistingDevice = HookExistingD3D9Device();
    if (!foundExistingDevice)
        Log(LOG_LEVEL_WARNING, "CoopCompanion: late D3D9 hook unavailable; waiting for a new device.\n");
    Log(LOG_LEVEL_DEBUG, ok ? "CoopCompanion: InstallHooks success.\n" : "CoopCompanion: InstallHooks failed.\n");
    return ok;
}