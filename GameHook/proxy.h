#pragma once

#include <windows.h>
#include <d3d9.h>

using Direct3DCreate9Fn = IDirect3D9*(WINAPI*)(UINT);
using Direct3DCreate9ExFn = HRESULT(WINAPI*)(UINT, IDirect3D9Ex**);

extern Direct3DCreate9Fn g_originalCreate9;
extern Direct3DCreate9ExFn g_originalCreate9Ex;

// Load System32\d3d9.dll and resolve forwarded exports. Safe to call more than once.
bool InitD3D9Proxy();
HMODULE GetRealD3D9Module();
