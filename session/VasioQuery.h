#pragma once
// Windows side of the TimoxVasio checks: GET /api/v1/state on 127.0.0.1:52525, and locating the
// TimoxVasio application to open its window. Used by the bridge and by the editor's TimoxVasio tab.
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <string>

namespace timox::scfx {
// True when a 200 response was read; `body` holds it. Short timeouts: the API is local.
inline bool fetchVasioState(std::string& body) {
    body.clear();
    bool reachable = false;
    HINTERNET session = WinHttpOpen(L"TimoxVasio SC FX", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session) WinHttpSetTimeouts(session, 1000, 1000, 1000, 2000);
    HINTERNET connection = session ? WinHttpConnect(session, L"127.0.0.1", 52525, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", L"/api/v1/state", nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : nullptr;
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        reachable = status == 200;
        char chunk[8192];
        while (reachable) {
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk, sizeof(chunk), &read) || body.size() + read > 4194304) { reachable = false; break; }
            if (!read) break;
            body.append(chunk, read);
        }
    }
    for (HINTERNET h : {request, connection, session}) if (h) WinHttpCloseHandle(h);
    return reachable;
}

// TimoxVasio.exe from its uninstall entry (DisplayIcon, then InstallLocation), then the usual
// electron-builder folders. Empty when not found.
inline std::filesystem::path vasioApplication() {
    namespace fs = std::filesystem;
    const wchar_t* key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    const struct { HKEY root; REGSAM view; } places[] = {{HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY}, {HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY}, {HKEY_CURRENT_USER, 0}};
    auto value = [](HKEY h, const wchar_t* name) {
        wchar_t data[1024]{}; DWORD size = sizeof(data) - sizeof(wchar_t), type = 0;
        if (RegQueryValueExW(h, name, nullptr, &type, reinterpret_cast<BYTE*>(data), &size) != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ)) return std::wstring{};
        return std::wstring(data);
    };
    for (const auto& place : places) {
        HKEY list = nullptr;
        if (RegOpenKeyExW(place.root, key, 0, KEY_READ | place.view, &list) != ERROR_SUCCESS) continue;
        wchar_t sub[256];
        for (DWORD i = 0, n = 256; RegEnumKeyExW(list, i, sub, &n, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; ++i, n = 256) {
            HKEY entry = nullptr;
            if (RegOpenKeyExW(list, sub, 0, KEY_READ | place.view, &entry) != ERROR_SUCCESS) continue;
            auto name = value(entry, L"DisplayName");
            for (auto& c : name) c = static_cast<wchar_t>(towlower(c));
            if (name.find(L"timoxvasio") != std::wstring::npos && name.find(L"sc fx") == std::wstring::npos) {
                auto icon = value(entry, L"DisplayIcon");
                if (auto comma = icon.rfind(L','); comma != std::wstring::npos && comma > 2) icon.resize(comma);
                if (!icon.empty() && icon.front() == L'"') icon = icon.substr(1, icon.find(L'"', 1) - 1);
                std::error_code ec;
                if (!icon.empty() && fs::path(icon).extension() == L".exe" && fs::is_regular_file(icon, ec)) {
                    RegCloseKey(entry); RegCloseKey(list); return icon;
                }
                const auto dir = value(entry, L"InstallLocation");
                if (!dir.empty() && fs::is_regular_file(fs::path(dir) / L"TimoxVasio.exe", ec)) {
                    RegCloseKey(entry); RegCloseKey(list); return fs::path(dir) / L"TimoxVasio.exe";
                }
            }
            RegCloseKey(entry);
        }
        RegCloseKey(list);
    }
    for (auto folder : {FOLDERID_ProgramFiles, FOLDERID_UserProgramFiles}) {
        PWSTR known = nullptr;
        if (FAILED(SHGetKnownFolderPath(folder, 0, nullptr, &known))) continue;
        const auto exe = fs::path(known) / L"TimoxVasio" / L"TimoxVasio.exe";
        CoTaskMemFree(known);
        std::error_code ec;
        if (fs::is_regular_file(exe, ec)) return exe;
    }
    return {};
}

// Opens the TimoxVasio window; an already running instance is expected to come to the front.
inline std::string openVasioApplication(bool french=true) {
    auto tr=[&](std::string_view value){return uiText(value,french);};
    const auto exe = vasioApplication();
    if (exe.empty()) return tr("TimoxVasio.exe introuvable : application non installée ou installée ailleurs.");
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, exe.parent_path().c_str(), SW_SHOWNORMAL));
    return result > 32 ? tr("Ouverture de ") + exe.filename().string() + tr(" demandée.") : tr("TimoxVasio n'a pas pu être lancé (") + std::to_string(result) + ").";
}
}
