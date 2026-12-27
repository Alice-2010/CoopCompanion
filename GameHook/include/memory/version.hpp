#pragma once

#define BaseAddressSteam 0x44B8A8
#define BaseAddressPlRom 0xAA3948

#define GameHashSteam "73B5DC089D2A9678A2BD519647986F23E5C705ADDDA4981029774CA179625B68"
#define GameHashPlRom "2578F6BCEC330CC3B4C055FCFEEA52258FB6D3D216787B1C547C4BB56CD628F6"

const char* GetGameHash();
int GetBaseAddress(const char*);

static const char* g_sGameHash = GetGameHash();
static int g_iBaseAddress = GetBaseAddress(g_sGameHash);
