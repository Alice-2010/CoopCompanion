#include "socket.hpp"
#include "logging.hpp"
#include "memory/version.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <mutex>
#include <string>

static std::atomic<SOCKET> g_socket{ INVALID_SOCKET };
static std::mutex g_socketSendMutex;
static HANDLE g_socketRecvThread = nullptr;
static HANDLE g_socketHeartbeatThread = nullptr;
static HANDLE g_socketStopEvent = nullptr;

std::mutex g_sessionMutex;
std::string g_sessionID;

static void ReapSocketThreads()
{
    if (g_socketRecvThread)
    {
        WaitForSingleObject(g_socketRecvThread, INFINITE);
        CloseHandle(g_socketRecvThread);
        g_socketRecvThread = nullptr;
    }
    if (g_socketHeartbeatThread)
    {
        WaitForSingleObject(g_socketHeartbeatThread, INFINITE);
        CloseHandle(g_socketHeartbeatThread);
        g_socketHeartbeatThread = nullptr;
    }
    if (g_socketStopEvent)
    {
        CloseHandle(g_socketStopEvent);
        g_socketStopEvent = nullptr;
    }
}

static bool IsSocketStopping()
{
    return g_socketStopEvent &&
        WaitForSingleObject(g_socketStopEvent, 0) == WAIT_OBJECT_0;
}

static DWORD WINAPI SocketHeartbeatThread(LPVOID)
{
    for (;;)
    {
        const DWORD waitResult = WaitForSingleObject(g_socketStopEvent, 30000);
        if (waitResult == WAIT_OBJECT_0)
            return 0;
        if (waitResult == WAIT_FAILED)
        {
            LogF(LOG_LEVEL_ERROR, "Heartbeat wait failed: %lu\n", GetLastError());
            SocketClose();
            return 0;
        }
        if (!IsSocketConnected())
            return 0;

        SocketSend(BuildSocketData("heartbeat", nullptr));
    }
}

static DWORD WINAPI SocketRecvThread(LPVOID)
{
    while (IsSocketConnected())
    {
        if (IsSocketStopping())
            return 0;

        char buffer[1024];
        const int received = SocketRecv(buffer, sizeof(buffer));
        if (received < 0)
            return 0;
        if (received == 0)
            continue;

        const json event = json::parse(buffer, nullptr, false);
        if (event.is_discarded() || !event.is_object() ||
            !event.contains("type") || !event["type"].is_string())
        {
            Log(LOG_LEVEL_ERROR, "Received invalid event from server.\n");
            continue;
        }

        const std::string eventType = event["type"].get<std::string>();
        if (eventType == "join_accepted")
        {
            if (!event.contains("data") || !event["data"].is_object() ||
                !event["data"].contains("session_id") ||
                !event["data"]["session_id"].is_string())
            {
                Log(LOG_LEVEL_ERROR, "Received invalid join_accepted event.\n");
                continue;
            }

            std::string sessionID;
            {
                std::lock_guard<std::mutex> lock(g_sessionMutex);
                sessionID = event["data"]["session_id"].get<std::string>();
                g_sessionID = sessionID;
            }
            LogF(LOG_LEVEL_INFO, "Joined session %s.\n", sessionID.c_str());
        }
        else if (eventType == "join_declined")
        {
            std::string sessionID;
            std::string reason;
            if (event.contains("data") && event["data"].is_object())
            {
                if (event["data"].contains("session_id") && event["data"]["session_id"].is_string())
                    sessionID = event["data"]["session_id"].get<std::string>();
                if (event["data"].contains("reason") && event["data"]["reason"].is_string())
                    reason = event["data"]["reason"].get<std::string>();
            }
            {
                std::lock_guard<std::mutex> lock(g_sessionMutex);
                g_sessionID.clear();
            }
            LogF(LOG_LEVEL_INFO, "Join declined for session %s: %s\n", sessionID.c_str(), reason.c_str());
        }
        else if (eventType == "player_joined")
        {
            LogF(LOG_LEVEL_INFO, "Player joined.\n");
        }
        else if (eventType == "player_left")
        {
            LogF(LOG_LEVEL_INFO, "Player left.\n");
        }
        else if (eventType == "force_disconnect" || eventType == "force_disconnected")
        {
            std::string reason;
            if (event.contains("data") && event["data"].is_object() &&
                event["data"].contains("reason") && event["data"]["reason"].is_string())
                reason = event["data"]["reason"].get<std::string>();
            LogF(LOG_LEVEL_INFO, "Disconnected from server: %s\n", reason.c_str());
            SocketClose();
            return 0;
        }
        else
        {
            LogF(LOG_LEVEL_ERROR, "Received unknown event type: %s\n", eventType.c_str());
        }
    }
    return 0;
}

void SocketClose()
{
    if (g_socketStopEvent)
        SetEvent(g_socketStopEvent);

    SOCKET socket = INVALID_SOCKET;
    {
        std::lock_guard<std::mutex> lock(g_socketSendMutex);
        socket = g_socket.exchange(INVALID_SOCKET);
        if (socket != INVALID_SOCKET)
        {
            shutdown(socket, SD_BOTH);
            closesocket(socket);
        }
    }
    if (socket != INVALID_SOCKET)
        WSACleanup();

    {
        std::lock_guard<std::mutex> lock(g_sessionMutex);
        g_sessionID.clear();
    }
    Log(LOG_LEVEL_INFO, "Disconnected from server.\n");
}

void SocketConnect(const char* serverAddress)
{
    if (IsSocketConnected())
        return;

    if (!serverAddress)
    {
        Log(LOG_LEVEL_ERROR, "Invalid server address. Use `host:port`.\n");
        return;
    }

    const std::string address(serverAddress);
    const size_t separator = address.find(':');
    if (separator == std::string::npos || separator == 0 ||
        separator == address.size() - 1 ||
        address.find(':', separator + 1) != std::string::npos)
    {
        Log(LOG_LEVEL_ERROR, "Invalid server address. Use `host:port`.\n");
        return;
    }

    const std::string host = address.substr(0, separator);
    const std::string port = address.substr(separator + 1);
    if (port.find_first_not_of("0123456789") != std::string::npos)
    {
        Log(LOG_LEVEL_ERROR, "Invalid server port. Use a numeric port from 1 to 65535.\n");
        return;
    }
    unsigned long portNumber = 0;
    for (const char digit : port)
    {
        const unsigned long value = static_cast<unsigned long>(digit - '0');
        if (portNumber > (65535 - value) / 10)
        {
            Log(LOG_LEVEL_ERROR, "Invalid server port. Use a numeric port from 1 to 65535.\n");
            return;
        }
        portNumber = portNumber * 10 + value;
    }
    if (portNumber == 0)
    {
        Log(LOG_LEVEL_ERROR, "Invalid server port. Use a numeric port from 1 to 65535.\n");
        return;
    }

    ReapSocketThreads();

    WSADATA wsaData;
    const int startupResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (startupResult != 0)
    {
        LogF(LOG_LEVEL_ERROR, "WSAStartup failed: %d\n", startupResult);
        return;
    }

    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    addrinfo* result = nullptr;
    const int addressResult = getaddrinfo(host.c_str(), port.c_str(), &hints, &result);
    if (addressResult != 0)
    {
        LogF(LOG_LEVEL_ERROR, "getaddrinfo failed: %d\n", addressResult);
        WSACleanup();
        return;
    }

    SOCKET clientSocket = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (clientSocket == INVALID_SOCKET)
    {
        LogF(LOG_LEVEL_ERROR, "Error at socket(): %ld\n", WSAGetLastError());
        freeaddrinfo(result);
        WSACleanup();
        return;
    }

    const int connectResult = connect(clientSocket, result->ai_addr, static_cast<int>(result->ai_addrlen));
    freeaddrinfo(result);
    if (connectResult == SOCKET_ERROR)
    {
        LogF(LOG_LEVEL_ERROR, "Error at connect(): %ld\n", WSAGetLastError());
        closesocket(clientSocket);
        WSACleanup();
        return;
    }

    const DWORD receiveTimeout = 1000;
    if (setsockopt(clientSocket, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&receiveTimeout), sizeof(receiveTimeout)) == SOCKET_ERROR)
    {
        LogF(LOG_LEVEL_ERROR, "Failed to set socket receive timeout: %ld\n", WSAGetLastError());
        closesocket(clientSocket);
        WSACleanup();
        return;
    }

    g_socketStopEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!g_socketStopEvent)
    {
        LogF(LOG_LEVEL_ERROR, "Failed to create socket stop event: %lu\n", GetLastError());
        closesocket(clientSocket);
        WSACleanup();
        return;
    }

    g_socket.store(clientSocket);
    g_socketRecvThread = CreateThread(nullptr, 0, SocketRecvThread, nullptr, 0, nullptr);
    if (!g_socketRecvThread)
    {
        LogF(LOG_LEVEL_ERROR, "Failed to create socket receive thread: %lu\n", GetLastError());
        SocketClose();
        ReapSocketThreads();
        return;
    }

    g_socketHeartbeatThread = CreateThread(nullptr, 0, SocketHeartbeatThread, nullptr, 0, nullptr);
    if (!g_socketHeartbeatThread)
    {
        LogF(LOG_LEVEL_ERROR, "Failed to create socket heartbeat thread: %lu\n", GetLastError());
        SocketClose();
        ReapSocketThreads();
        return;
    }

    Log(LOG_LEVEL_INFO, "Connected to server.\n");
}

int SocketRecv(char* buffer, std::size_t bufferSize)
{
    if (!buffer || bufferSize < 2)
        return -1;

    const SOCKET socket = g_socket.load();
    if (socket == INVALID_SOCKET)
        return -1;

    const int result = recv(socket, buffer, static_cast<int>(bufferSize - 1), 0);
    if (result == SOCKET_ERROR)
    {
        const int error = WSAGetLastError();
        if (g_socket.load() != socket || IsSocketStopping())
            return -1;
        if (error == WSAETIMEDOUT || error == WSAEWOULDBLOCK)
            return 0;

        LogF(LOG_LEVEL_ERROR, "recv failed: %d\n", error);
        SocketClose();
        return -1;
    }

    buffer[result] = '\0';
    return result;
}

void SocketSend(const std::string& sendbuf)
{
    if (sendbuf.empty())
    {
        Log(LOG_LEVEL_ERROR, "Refusing to send an empty socket event.\n");
        return;
    }

    int result = 0;
    int error = 0;
    {
        std::lock_guard<std::mutex> lock(g_socketSendMutex);
        const SOCKET socket = g_socket.load();
        if (socket == INVALID_SOCKET)
            return;

        result = send(socket, sendbuf.data(), static_cast<int>(sendbuf.size()), 0);
        if (result == SOCKET_ERROR)
            error = WSAGetLastError();
    }

    if (result == SOCKET_ERROR)
    {
        LogF(LOG_LEVEL_ERROR, "send failed: %d\n", error);
        SocketClose();
    }
}

bool IsSocketConnected()
{
    return g_socket.load() != INVALID_SOCKET;
}

std::string BuildSocketData(const char* eventType, const json* eventData)
{
    if (!eventType)
    {
        Log(LOG_LEVEL_ERROR, "Cannot build a socket event without a type.\n");
        return {};
    }

    const char* gameHash = GetGameHash();
    if (!gameHash)
    {
        Log(LOG_LEVEL_ERROR, "Cannot build a socket event without the game version hash.\n");
        return {};
    }

    json event = {
        {"type", eventType},
        {"version", gameHash}
    };
    if (eventData)
        event["data"] = *eventData;
    return event.dump();
}
