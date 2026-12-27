#include "memory/version.hpp"
#include "logging.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <cstring>
#include <fstream>
#include <vector>

const char* GetGameHash() {
    static constexpr size_t HashStringLength = 64;
    thread_local char hashString[HashStringLength + 1];
    hashString[0] = '\0';

    std::vector<wchar_t> pathBuffer(MAX_PATH);
    DWORD pathLength = 0;
    for (;;) {
        pathLength = GetModuleFileNameW(nullptr, pathBuffer.data(),
                                        static_cast<DWORD>(pathBuffer.size()));
        if (pathLength == 0) {
            LogF(LOG_LEVEL_ERROR, "GetGameHash: GetModuleFileNameW failed (%lu).\n", GetLastError());
            return nullptr;
        }

        // Grow the buffer if the returned path may have been truncated.
        if (pathLength < pathBuffer.size() - 1) {
            break;
        }
        pathBuffer.resize(pathBuffer.size() * 2);
    }
    pathBuffer[pathLength] = L'\0';

    std::ifstream executable(pathBuffer.data(), std::ios::binary);
    if (!executable) {
        Log(LOG_LEVEL_ERROR, "GetGameHash: failed to open the host executable.\n");
        return nullptr;
    }

    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<unsigned char> hashObject;
    std::vector<unsigned char> digest;

    NTSTATUS status = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (!BCRYPT_SUCCESS(status)) {
        LogF(LOG_LEVEL_ERROR, "GetGameHash: BCryptOpenAlgorithmProvider failed (0x%08lX).\n", static_cast<unsigned long>(status));
        return nullptr;
    }

    DWORD objectLength = 0;
    DWORD digestLength = 0;
    DWORD propertyLength = 0;
    status = BCryptGetProperty(
        algorithm,
        BCRYPT_OBJECT_LENGTH,
        reinterpret_cast<PUCHAR>(&objectLength),
        sizeof(objectLength),
        &propertyLength,
        0
    );
    if (BCRYPT_SUCCESS(status)) {
        status = BCryptGetProperty(
            algorithm,
            BCRYPT_HASH_LENGTH,
            reinterpret_cast<PUCHAR>(&digestLength),
            sizeof(digestLength),
            &propertyLength,
            0
        );
    }
    if (BCRYPT_SUCCESS(status)) {
        hashObject.resize(objectLength);
        digest.resize(digestLength);
        status = BCryptCreateHash(algorithm, &hash, hashObject.data(), objectLength, nullptr, 0, 0);
    }
    if (!BCRYPT_SUCCESS(status)) {
        LogF(LOG_LEVEL_ERROR, "GetGameHash: failed to initialize SHA-256 (0x%08lX).\n", static_cast<unsigned long>(status));
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return nullptr;
    }

    std::vector<unsigned char> buffer(1024 * 1024);
    while (executable) {
        executable.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize bytesRead = executable.gcount();
        if (bytesRead > 0) {
            status = BCryptHashData(hash, buffer.data(), static_cast<ULONG>(bytesRead), 0);
            if (!BCRYPT_SUCCESS(status)) {
                LogF(LOG_LEVEL_ERROR, "GetGameHash: BCryptHashData failed (0x%08lX).\n", static_cast<unsigned long>(status));
                BCryptDestroyHash(hash);
                BCryptCloseAlgorithmProvider(algorithm, 0);
                return nullptr;
            }
        }
    }
    if (!executable.eof()) {
        LogF(LOG_LEVEL_ERROR, "GetGameHash: failed while reading the host executable.\n");
        BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return nullptr;
    }

    status = BCryptFinishHash(hash, digest.data(), digestLength, 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!BCRYPT_SUCCESS(status) || digestLength * 2 != HashStringLength) {
        LogF(LOG_LEVEL_ERROR, "GetGameHash: BCryptFinishHash failed (0x%08lX).\n", static_cast<unsigned long>(status));
        return nullptr;
    }

    static constexpr char hex[] = "0123456789ABCDEF";
    for (DWORD i = 0; i < digestLength; ++i) {
        hashString[i * 2] = hex[digest[i] >> 4];
        hashString[i * 2 + 1] = hex[digest[i] & 0x0F];
    }
    hashString[HashStringLength] = '\0';
    return hashString;
}

int GetBaseAddress(const char* gameHash) {
    if (!gameHash) {
        return -1;
    }
    if (strcmp(gameHash, GameHashSteam) == 0) {
        return BaseAddressSteam;
    }
    else if (strcmp(gameHash, GameHashPlRom) == 0) {
        return BaseAddressPlRom;
    }
    return -1;
}
