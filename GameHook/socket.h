#pragma once

#include "libs/nlohmann/json.hpp"

#include <cstddef>
#include <mutex>
#include <string>

using json = nlohmann::json;

extern std::mutex g_sessionMutex;
extern std::string g_sessionID;

void SocketClose();
void SocketConnect(const char*);
int SocketRecv(char*, std::size_t);
void SocketSend(const std::string&);
bool IsSocketConnected();
std::string BuildSocketData(const char*, const json*);
