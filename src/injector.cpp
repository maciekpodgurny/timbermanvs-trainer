// Timberman VS launcher: locates the Steam install, starts the game through
// Steam, waits for the menu, then loads unlock.dll on Enter.
//
// Usage:
//   injector.exe         start the game, wait for the menu, press Enter here
//   injector.exe --now   start the game and inject without waiting for Enter

#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <cstdio>
#include <string>
#include <vector>

namespace cfg {
    constexpr const wchar_t* kExeName = L"TimbermanVS.exe";
    constexpr const wchar_t* kPayload = L"unlock.dll";
    constexpr const char*    kAppId   = "943380"; // Timberman VS
    constexpr const char*    kInstallDir = "TimbermanVS";
}

// ---------------------------------------------------------------- file utils

static bool read_file_bytes(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0 || size.QuadPart > (1 << 24)) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    bool ok = ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &got, nullptr) != FALSE;
    CloseHandle(h);
    if (!ok) return false;
    out.resize(got);
    return true;
}

// Returns the quoted token that follows the given key, or an empty string.
static std::string vdf_value(const std::string& text, const std::string& key) {
    size_t k = text.find('"' + key + '"');
    if (k == std::string::npos) return {};
    size_t q1 = text.find('"', k + key.size() + 2);
    if (q1 == std::string::npos) return {};
    size_t q2 = text.find('"', q1 + 1);
    if (q2 == std::string::npos) return {};
    return text.substr(q1 + 1, q2 - q1 - 1);
}

static std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

// ------------------------------------------------------------- steam layout

static std::wstring steam_root() {
    wchar_t buf[MAX_PATH]{};
    DWORD len = sizeof(buf);
    HKEY k{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"SteamPath", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(buf), &len) == ERROR_SUCCESS) {
            RegCloseKey(k);
            return buf;
        }
        RegCloseKey(k);
    }
    // Fallback for 64-bit installs that only expose SteamExe.
    len = sizeof(buf);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", 0,
                      KEY_READ, &k) == ERROR_SUCCESS) {
        if (RegQueryValueExW(k, L"InstallPath", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(buf), &len) == ERROR_SUCCESS) {
            RegCloseKey(k);
            return buf;
        }
        RegCloseKey(k);
    }
    return {};
}

// Every library root that may hold steamapps, including the Steam install.
static std::vector<std::wstring> library_roots(const std::wstring& steam) {
    std::vector<std::wstring> roots;
    if (steam.empty()) return roots;
    roots.push_back(steam);

    std::string vdf;
    if (!read_file_bytes(steam + L"\\steamapps\\libraryfolders.vdf", vdf))
        return roots;

    // Newer format: "path" "D:\\SteamLibrary"; older: "1" "D:\\SteamLibrary".
    size_t pos = 0;
    while ((pos = vdf.find("\"path\"", pos)) != std::string::npos) {
        size_t q1 = vdf.find('"', pos + 6);
        if (q1 == std::string::npos) break;
        size_t q2 = vdf.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::wstring p = widen(vdf.substr(q1 + 1, q2 - q1 - 1));
        // VDF escapes backslashes as "\\\\" in some writers; normalise.
        std::wstring fixed;
        fixed.reserve(p.size());
        for (wchar_t c : p) {
            if (c == L'\\' && !fixed.empty() && fixed.back() == L'\\') continue;
            fixed.push_back(c);
        }
        if (!fixed.empty()) roots.push_back(fixed);
        pos = q2 + 1;
    }
    return roots;
}

// Resolve the game executable from the AppID's manifest inside a library.
static std::wstring find_game_exe() {
    std::wstring steam = steam_root();
    if (steam.empty()) return {};

    for (const std::wstring& lib : library_roots(steam)) {
        std::wstring manifest = lib + L"\\steamapps\\appmanifest_" +
                                widen(cfg::kAppId) + L".acf";
        std::string acf;
        std::string installdir;
        if (read_file_bytes(manifest, acf))
            installdir = vdf_value(acf, "installdir");
        if (installdir.empty()) continue;

        std::wstring exe = lib + L"\\steamapps\\common\\" + widen(installdir) +
                           L"\\" + cfg::kExeName;
        if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES)
            return exe;
    }

    // Manifest missing (library moved by hand): probe the default leaf name.
    for (const std::wstring& lib : library_roots(steam)) {
        std::wstring exe = lib + L"\\steamapps\\common\\" +
                           widen(cfg::kInstallDir) + L"\\" + cfg::kExeName;
        if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES)
            return exe;
    }
    return {};
}

// ---------------------------------------------------------------- process io

static DWORD find_process(const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (!_wcsicmp(pe.szExeFile, name)) { pid = pe.th32ProcessID; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static bool module_loaded(DWORD pid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    bool found = false;
    if (Module32FirstW(snap, &me)) {
        do {
            if (!_wcsicmp(me.szModule, L"mono.dll") ||
                !_wcsicmp(me.szModule, L"mono-2.0-bdwgc.dll")) {
                found = true; break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

static bool inject(DWORD pid, const std::wstring& dll) {
    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                              PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                              FALSE, pid);
    if (!proc) return false;

    SIZE_T len = (dll.size() + 1) * sizeof(wchar_t);
    LPVOID remote = VirtualAllocEx(proc, nullptr, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) { CloseHandle(proc); return false; }
    if (!WriteProcessMemory(proc, remote, dll.c_str(), len, nullptr)) {
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        return false;
    }

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    LPTHREAD_START_ROUTINE load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        GetProcAddress(k32, "LoadLibraryW"));
    HANDLE th = CreateRemoteThread(proc, nullptr, 0, load, remote, 0, nullptr);
    if (!th) {
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        return false;
    }
    WaitForSingleObject(th, 10000);
    CloseHandle(th);
    VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    CloseHandle(proc);
    return true;
}

static std::wstring exe_dir() {
    wchar_t buf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash);
}

// ---------------------------------------------------------------------- main

int wmain(int argc, wchar_t** argv) {
    bool now = false;
    for (int i = 1; i < argc; ++i)
        if (!_wcsicmp(argv[i], L"--now")) now = true;

    DWORD pid = find_process(cfg::kExeName);

    if (!pid) {
        // Launch through Steam so the client is attached (Steam API, cloud,
        // overlay all expect to own the process).
        std::wstring exe = find_game_exe();
        std::wstring url = L"steam://rungameid/" + widen(cfg::kAppId);
        wprintf(L"[*] starting the game via Steam (%ls)\n",
                exe.empty() ? L"path not found, using protocol" : exe.c_str());
        HINSTANCE r = ShellExecuteW(nullptr, L"open", url.c_str(),
                                    nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(r) <= 32) {
            if (!exe.empty()) {
                wprintf(L"[!] Steam protocol failed, launching the executable\n");
                ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else {
                wprintf(L"[!] could not start the game\n");
                return 1;
            }
        }
    } else {
        wprintf(L"[*] game already running (pid %lu)\n", pid);
    }

    // Steam may relaunch through its wrapper; wait for a pid that stays alive.
    wprintf(L"[*] waiting for a stable process");
    DWORD stable = pid, stableHits = 0;
    for (int i = 0; i < 240; ++i) {
        Sleep(500);
        DWORD cur = find_process(cfg::kExeName);
        if (cur && cur == stable) {
            if (++stableHits >= 6) break; // ~3s alive
        } else {
            stable = cur;
            stableHits = 0;
        }
        wprintf(L".");
    }
    wprintf(L"\n");
    if (!stable) {
        wprintf(L"[!] the game is not running\n");
        return 1;
    }
    pid = stable;

    std::wstring dll = exe_dir() + L"\\" + cfg::kPayload;
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(L"[!] missing file: %ls\n", dll.c_str());
        return 1;
    }

    wprintf(L"[*] waiting for mono.dll");
    for (int i = 0; i < 240 && !module_loaded(pid); ++i) {
        Sleep(500);
        wprintf(L".");
    }
    wprintf(L"\n");
    if (!module_loaded(pid)) {
        wprintf(L"[!] mono.dll not loaded in pid %lu\n", pid);
        return 1;
    }
    wprintf(L"[*] game runtime ready (pid %lu)\n", pid);

    if (!now) {
        wprintf(L"[?] Wait until the game reaches the main menu,\n");
        wprintf(L"    then press ENTER here to inject unlock.dll... ");
        fflush(stdout);

        int ch;
        while ((ch = getchar()) != EOF && ch != '\n') {}
    }

    if (!find_process(cfg::kExeName)) {
        wprintf(L"[!] the game was closed\n");
        return 1;
    }

    wprintf(L"[*] injecting %ls -> pid %lu\n", cfg::kPayload, pid);
    if (!inject(pid, dll)) {
        wprintf(L"[!] inject failed: %lu\n", GetLastError());
        return 1;
    }

    wprintf(L"[+] done. Level, scores and all skins are set.\n");
    return 0;
}
