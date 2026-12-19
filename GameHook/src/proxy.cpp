#include "proxy.hpp"
#include "hooks.hpp"
#include "logging.hpp"

static HMODULE g_realD3D9 = nullptr;

Direct3DCreate9Fn g_originalCreate9 = nullptr;
Direct3DCreate9ExFn g_originalCreate9Ex = nullptr;

bool InitD3D9Proxy()
{
    if (g_realD3D9)
        return g_originalCreate9 != nullptr;

    wchar_t path[MAX_PATH] = {};
    const UINT len = GetSystemDirectoryW(path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: GetSystemDirectoryW failed for d3d9 proxy.\n");
        return false;
    }

    if (wcscat_s(path, L"\\d3d9.dll") != 0)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: system d3d9 path too long.\n");
        return false;
    }

    g_realD3D9 = LoadLibraryW(path);
    if (!g_realD3D9)
    {
        LogF(LOG_LEVEL_ERROR, "CoopCompanion: failed to load %ls (err=%lu).\n", path, GetLastError());
        return false;
    }

    g_originalCreate9 = reinterpret_cast<Direct3DCreate9Fn>(GetProcAddress(g_realD3D9, "Direct3DCreate9"));
    g_originalCreate9Ex = reinterpret_cast<Direct3DCreate9ExFn>(GetProcAddress(g_realD3D9, "Direct3DCreate9Ex"));

    if (!g_originalCreate9)
    {
        Log(LOG_LEVEL_ERROR, "CoopCompanion: system d3d9.dll is missing Direct3DCreate9.\n");
        return false;
    }

    LogF(LOG_LEVEL_INFO, "CoopCompanion: d3d9 proxy ready (%ls).\n", path);
    return true;
}

HMODULE GetRealD3D9Module()
{
    return g_realD3D9;
}

extern "C" IDirect3D9* WINAPI Direct3DCreate9(UINT sdkVersion)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: Direct3DCreate9 proxy hit.\n");

    if (!g_originalCreate9 && !InitD3D9Proxy())
        return nullptr;
    if (!g_originalCreate9)
        return nullptr;

    IDirect3D9* d3d = g_originalCreate9(sdkVersion);
    if (d3d)
        HookD3D9Interface(d3d);
    return d3d;
}

extern "C" HRESULT WINAPI Direct3DCreate9Ex(UINT sdkVersion, IDirect3D9Ex** out)
{
    Log(LOG_LEVEL_DEBUG, "CoopCompanion: Direct3DCreate9Ex proxy hit.\n");

    if (!g_originalCreate9Ex && !InitD3D9Proxy())
        return D3DERR_NOTAVAILABLE;
    if (!g_originalCreate9Ex)
        return D3DERR_NOTAVAILABLE;

    HRESULT hr = g_originalCreate9Ex(sdkVersion, out);
    if (SUCCEEDED(hr) && out && *out)
        HookD3D9ExInterface(*out);
    return hr;
}
