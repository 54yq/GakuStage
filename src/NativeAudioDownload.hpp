#pragma once

#include "../include/GkJsonLite.hpp"
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <vector>
#include <future>
#include <map>
#include <memory>

#pragma comment(lib, "winhttp.lib")

namespace GakuStage {
class NativeAudioDownload {
    using HttpHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    std::map<std::filesystem::path, std::shared_future<bool>> jobs;

    static bool Verify(const std::vector<unsigned char>& data, std::string_view expected) {
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        if (expected.size() != 32 && expected.size() != 64) return false;
        const auto kind = expected.size() == 64 ? BCRYPT_SHA256_ALGORITHM : BCRYPT_MD5_ALGORITHM;
        if (BCryptOpenAlgorithmProvider(&algorithm, kind, nullptr, 0) < 0) return false;
        std::array<UCHAR, 32> digest{};
        const auto digestSize = static_cast<ULONG>(expected.size() / 2);
        const auto status = BCryptHash(algorithm, nullptr, 0, const_cast<PUCHAR>(data.data()),
                                      static_cast<ULONG>(data.size()), digest.data(),
                                      digestSize);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        if (status < 0) return false;
        constexpr char hex[] = "0123456789abcdef";
        for (size_t i = 0; i < digestSize; ++i)
            if (expected[2*i] != hex[digest[i] >> 4] || expected[2*i+1] != hex[digest[i] & 15]) return false;
        return true;
    }

    static bool Fetch(const std::filesystem::path& target, std::string object, unsigned size, std::string md5,
                      std::string sha256, const std::shared_ptr<std::atomic_uint>& bytes) {
        HttpHandle session(WinHttpOpen(L"GakuStage", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
        if (!session || !WinHttpSetTimeouts(session.get(), 4000, 5000, 5000, 5000)) return false;
        HttpHandle server(WinHttpConnect(session.get(), L"object.asset.game-gakuen-idolmaster.jp",
                                         INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
        if (!server) return false;
        const auto path = L"/" + std::wstring(object.begin(), object.end());
        HttpHandle request(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
        DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect)) ||
            !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr)) return false;
        DWORD status = 0, statusSize = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) ||
            status != 200) return false;

        std::vector<unsigned char> data(size);
        DWORD used = 0;
        const auto deadline = GetTickCount64() + 30000;
        while (used < size && GetTickCount64() < deadline) {
            DWORD read = 0;
            if (!WinHttpReadData(request.get(), data.data() + used, std::min<DWORD>(65536, size - used), &read) ||
                !read) return false;
            used += read;
            if (bytes) bytes->store(used, std::memory_order_relaxed);
        }
        unsigned char extra = 0;
        DWORD read = 0;
        if (used != size || !WinHttpReadData(request.get(), &extra, 1, &read) || read || !Verify(data, md5) ||
            (!sha256.empty() && !Verify(data, sha256)))
            return false;

        std::error_code error;
        std::filesystem::create_directories(target.parent_path(), error);
        if (error) return false;
        auto temporary = target;
        temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
                     std::to_wstring(GetTickCount64()) + L".part";
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(size));
        file.close();
        const bool installed = file && MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (!installed) std::filesystem::remove(temporary, error);
        return installed;
    }

public:
    using Ticket = std::shared_future<bool>;

    static bool Pending(const Ticket& request) {
        return request.valid() && request.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    }

    Ticket Start(const std::filesystem::path& folder, const GakuMotion::jsonlite::Value& recipe) {
        const auto* locations = recipe.Find("locations");
        if (!locations || !locations->IsArray() || locations->arrayItems.empty()) return {};
        const auto& entry = locations->arrayItems.front();
        return StartObject(folder, entry.StringPath("path", ""), entry.StringPath("object", ""),
                           entry.IntPath("size", 0));
    }

    Ticket StartObject(const std::filesystem::path& folder, const std::string& relative,
                       const std::string& object, int size,
                       std::shared_ptr<std::atomic_uint> bytes = {}, std::string sha256 = {}) {
        if (relative.empty() || relative.front() == '/' ||
            relative.find_first_not_of("0123456789abcdefABCDEF/") != std::string::npos) return {};
        const auto location = std::filesystem::path(relative);
        const auto md5 = location.filename().string();
        if (size <= 0 || size > 256 * 1024 * 1024 || md5.size() != 32 ||
            md5.find_first_not_of("0123456789abcdef") != std::string::npos || object.empty() || object.size() > 256 ||
            (!sha256.empty() && (sha256.size() != 64 || sha256.find_first_not_of("0123456789abcdef") != std::string::npos)) ||
            object.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-") != std::string::npos)
            return {};
        std::erase_if(jobs, [](const auto& job) { return !Pending(job.second); });
        const auto target = folder / location;
        if (const auto found = jobs.find(target); found != jobs.end()) return found->second;
        if (jobs.size() >= 8) return {};
        try {
            auto request = std::async(std::launch::async, [target, object, size, md5, sha256, bytes] {
                try { return Fetch(target, object, static_cast<unsigned>(size), md5, sha256, bytes); }
                catch (...) { return false; }
            }).share();
            jobs.emplace(target, request);
            return request;
        } catch (...) {
            return {};
        }
    }

    void Drain() {
        for (auto& [path, job] : jobs) job.wait();
        jobs.clear();
    }
};
}
