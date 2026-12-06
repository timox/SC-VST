#pragma once
// Diagnostic log of TimoxVasio SC FX, shared by the plug-in and its relays:
//   %LOCALAPPDATA%\TimoxVasio\SC FX\logs\scfx.log   (previous file kept as scfx.old.log past 2 MB)
// One line per event: local time, process id, component, instance, message. Appends are atomic per
// line (FILE_APPEND_DATA), so several plug-in instances and relays can write to the same file.
#include <windows.h>
#include <shlobj.h>
#include <cstdio>
#include <filesystem>
#include <string>

namespace timox::scfx {
inline std::filesystem::path logPath() {
    PWSTR known = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &known))) return {};
    std::filesystem::path dir(known);
    CoTaskMemFree(known);
    return dir / L"TimoxVasio" / L"SC FX" / L"logs" / L"scfx.log";
}

// `component`: "vst" or "relay"; `instance`: short instance id, may be empty.
inline void logEvent(const char* component, const std::string& instance, const std::string& message) {
    static const auto path = logPath();
    if (path.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (std::filesystem::file_size(path, ec) > 2u * 1024 * 1024 && !ec) {
        auto old = path; old.replace_filename(L"scfx.old.log");
        MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char head[96];
    std::snprintf(head, sizeof head, "%04u-%02u-%02u %02u:%02u:%02u.%03u pid %lu %s %s ",
        t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
        GetCurrentProcessId(), component, instance.empty() ? "-" : instance.substr(0, 8).c_str());
    std::string line = head + message;
    for (auto& c : line) if (c == '\r' || c == '\n') c = ' ';
    line += "\r\n";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}
}
