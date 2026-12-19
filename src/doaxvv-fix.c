#include <windows.h>
#include <tlhelp32.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

// Process name, wide-character path-buffer capacity, and launcher/debugger timeouts.
#define GAME_NAME L"DOAX_VV.exe"
#define PATH_CAPACITY 32768
#define WAIT_FOR_GAME_MS (10ULL * 60 * 1000)
#define WAIT_FOR_ALLOCATION_MS (3ULL * 60 * 1000)

// Image-relative offsets for the supported game build. The signature starts before
// the allocation call; RETURN_OFFSET points to the instruction immediately after it.
#define SIGNATURE_OFFSET 0xf41fe
#define ALLOCATION_OFFSET 0xf4212
#define RETURN_OFFSET 0xf4218

// Expected VirtualAlloc arguments (RCX, RDX, R8, R9) before RCX is changed to NULL.
#define EXPECTED_ALLOCATION_ADDRESS 0x150000000ULL
#define EXPECTED_ALLOCATION_SIZE 0xd8400000ULL
#define EXPECTED_ALLOCATION_FLAGS (MEM_RESERVE | MEM_COMMIT)
#define EXPECTED_ALLOCATION_PROTECTION PAGE_READWRITE

// Indicates whether the temporary breakpoint is before or after the allocation call.
typedef enum {
    BREAKPOINT_NONE,
    WAITING_FOR_ALLOCATION,
    WAITING_FOR_ALLOCATION_RESULT
} BreakpointState;

// Exact bytes at SIGNATURE_OFFSET; used to reject unsupported game builds.
// Change this for future builds of the game as signature may change with updates.
static const unsigned char signature[] = {
    0x44,0x8d,0x4e,0x04,0x41,0xb8,0x00,0x30,0x00,0x00,
    0x48,0x8b,0x15,0xa1,0x35,0xa0,0x06,0x48,0x8b,0xcb,
    0xff,0x15,0x48,0x72,0x08,0x03,0x48,0x89,0x05,0x81,
    0x35,0xa0,0x06,0xff,0x15,0x33,0x6f,0x08,0x03
};

static void log_message(FILE *stream, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

static void log_message(FILE *stream, const char *format, ...)
{
    SYSTEMTIME now;
    GetSystemTime(&now);
    fprintf(stream, "[%04u-%02u-%02uT%02u:%02u:%02uZ] ",
            (unsigned)now.wYear, (unsigned)now.wMonth, (unsigned)now.wDay,
            (unsigned)now.wHour, (unsigned)now.wMinute, (unsigned)now.wSecond);
    va_list args;
    va_start(args, format);
    vfprintf(stream, format, args);
    va_end(args);
    fflush(stream);
}

static int game_in_directory(const wchar_t *directory, wchar_t *game)
{
    if (!directory[0] ||
        !((iswalpha(directory[0]) && directory[1] == L':' &&
           (directory[2] == L'\\' || directory[2] == L'/')) ||
          ((directory[0] == L'\\' || directory[0] == L'/') &&
           (directory[1] == L'\\' || directory[1] == L'/')))) return 0;
    wchar_t candidate[PATH_CAPACITY];
    int count = swprintf(candidate, PATH_CAPACITY, L"%ls\\%ls", directory, GAME_NAME);
    if (count < 0 || count >= PATH_CAPACITY) return 0;
    DWORD length = GetFullPathNameW(candidate, PATH_CAPACITY, game, NULL);
    if (!length || length >= PATH_CAPACITY) return 0;
    DWORD attributes = GetFileAttributesW(game);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static int read_config_directory(const wchar_t *path, wchar_t *directory)
{
    FILE *file = _wfopen(path, L"r, ccs=UTF-8");
    if (!file) {
        DWORD attributes = GetFileAttributesW(path);
        if (attributes == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND) return 0;
        log_message(stderr, "Cannot read config.ini.\n");
        return -1;
    }
    wchar_t line[PATH_CAPACITY + 32];
    int found = 0, invalid = 0;
    while (fgetws(line, sizeof(line) / sizeof(line[0]), file)) {
        wchar_t *p = line;
        while (iswspace(*p)) p++;
        if (wcsncmp(p, L"address", 7) != 0) continue;
        p += 7;
        while (iswspace(*p)) p++;
        if (*p != L'=') continue;
        p++;
        while (iswspace(*p)) p++;
        wchar_t *end = p + wcslen(p);
        while (end > p && iswspace(end[-1])) *--end = L'\0';
        if (*p == L'"') {
            if (end <= p + 1 || end[-1] != L'"') { invalid = 1; break; }
            *--end = L'\0';
            p++;
        }
        if (found || !*p || wcslen(p) >= PATH_CAPACITY) { invalid = 1; break; }
        wcscpy(directory, p);
        found = 1;
    }
    if (ferror(file)) invalid = 1;
    fclose(file);
    if (invalid || !found) {
        log_message(stderr, "config.ini must contain one valid address entry.\n");
        return -1;
    }
    return 1;
}

static int resolve_game(wchar_t *game)
{
    wchar_t directory[PATH_CAPACITY], config[PATH_CAPACITY];
    DWORD length = GetModuleFileNameW(NULL, directory, PATH_CAPACITY);
    if (!length || length >= PATH_CAPACITY) {
        log_message(stderr, "Cannot find the fix executable's directory: %lu\n", GetLastError());
        return 0;
    }
    wchar_t *slash = wcsrchr(directory, L'\\');
    if (!slash) {
        log_message(stderr, "Cannot find the fix executable's directory.\n");
        return 0;
    }
    if (slash == directory + 2 && directory[1] == L':') slash[1] = L'\0';
    else *slash = L'\0';
    if (game_in_directory(directory, game)) {
        log_message(stdout, "Using the game beside the fix.\n");
        return 1;
    }
    int config_length = swprintf(config, PATH_CAPACITY, L"%ls\\config.ini", directory);
    if (config_length < 0 || config_length >= PATH_CAPACITY) {
        log_message(stderr, "Cannot construct the config.ini path.\n");
        return 0;
    }
    DWORD size = sizeof(directory);
    LONG status = RegGetValueW(HKEY_CURRENT_USER, L"Software\\KT\\DOAX_VV_GLOBAL_JOHREN\\Install",
                               L"InstallInfo", RRF_RT_REG_SZ,
                               NULL, directory, &size);
    if (status == ERROR_SUCCESS && game_in_directory(directory, game)) {
        log_message(stdout, "Using the game location from the registry.\n");
        return 1;
    }
    if (status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
        if (status == ERROR_SUCCESS)
            log_message(stderr, "Registry game location is invalid; checking config.ini.\n");
        else
            log_message(stderr, "Cannot read the registry game location (error %ld); checking config.ini.\n", status);
    }
    int result = read_config_directory(config, directory);
    if (result == 1 && game_in_directory(directory, game)) {
        log_message(stdout, "Using the game location from config.ini.\n");
        return 1;
    }
    if (result == 1) log_message(stderr, "The config.ini game location is invalid.\n");
    if (result == 0) log_message(stderr, "No game location found; add address=\"C:/path/to/game\" to config.ini beside the fix.\n");
    return 0;
}

static int matches_game_process(HANDLE process, const wchar_t *game)
{
    wchar_t path[PATH_CAPACITY], full[PATH_CAPACITY];
    DWORD length = PATH_CAPACITY;
    if (!QueryFullProcessImageNameW(process, 0, path, &length)) {
        log_message(stderr, "Cannot inspect a game process path: %lu\n", GetLastError());
        return -1;
    }
    length = GetFullPathNameW(path, PATH_CAPACITY, full, NULL);
    if (!length || length >= PATH_CAPACITY) {
        log_message(stderr, "Cannot normalize a game process path: %lu\n", GetLastError());
        return -1;
    }
    if (_wcsicmp(full, game) == 0) return 1;

    HANDLE expected = CreateFileW(game, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE |
                                  FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (expected == INVALID_HANDLE_VALUE) {
        log_message(stderr, "Cannot inspect the selected game file: %lu\n", GetLastError());
        return -1;
    }
    HANDLE actual = CreateFileW(full, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE |
                                FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (actual == INVALID_HANDLE_VALUE) {
        log_message(stderr, "Cannot inspect a running game file: %lu\n", GetLastError());
        CloseHandle(expected);
        return -1;
    }
    BY_HANDLE_FILE_INFORMATION a, b;
    int ok = GetFileInformationByHandle(expected, &a) && GetFileInformationByHandle(actual, &b);
    if (!ok) log_message(stderr, "Cannot compare game file identities: %lu\n", GetLastError());
    CloseHandle(actual);
    CloseHandle(expected);
    if (!ok) return -1;
    if ((!a.nFileIndexHigh && !a.nFileIndexLow) || (!b.nFileIndexHigh && !b.nFileIndexLow)) {
        log_message(stderr, "Cannot verify game file identities.\n");
        return -1;
    }
    return a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
           a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
}

static int find_game(DWORD *pid, const wchar_t *game)
{
    PROCESSENTRY32W entry = { .dwSize = sizeof(entry) };
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        log_message(stderr, "Cannot enumerate processes: %lu\n", GetLastError());
        return -1;
    }
    if (!Process32FirstW(snapshot, &entry)) {
        log_message(stderr, "Cannot read process list: %lu\n", GetLastError());
        CloseHandle(snapshot);
        return -1;
    }
    int count = 0;
    do {
        if (_wcsicmp(entry.szExeFile, GAME_NAME) == 0) {
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
            if (!process) {
                log_message(stderr, "Cannot inspect a game process: %lu\n", GetLastError());
                CloseHandle(snapshot);
                return -1;
            }
            int matches = matches_game_process(process, game);
            CloseHandle(process);
            if (matches < 0) {
                CloseHandle(snapshot);
                return -1;
            }
            if (matches) {
                *pid = entry.th32ProcessID;
                count++;
            }
        }
    } while (Process32NextW(snapshot, &entry));
    DWORD error = GetLastError();
    CloseHandle(snapshot);
    if (error != ERROR_NO_MORE_FILES) {
        log_message(stderr, "Process enumeration failed: %lu\n", error);
        return -1;
    }
    return count;
}

static int setup_audio(void)
{
    static const wchar_t path[] = L"Software\\Wine\\AppDefaults\\DOAX_VV.exe\\DllOverrides";
    HKEY key;
    LONG status = RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0,
                                  KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &key, NULL);
    if (status != ERROR_SUCCESS) {
        log_message(stderr, "Cannot open the game audio override: %ld\n", status);
        return 0;
    }
    wchar_t current[256];
    DWORD size = sizeof(current);
    status = RegGetValueW(key, NULL, L"mfplat", RRF_RT_REG_SZ, NULL, current, &size);
    if (status != ERROR_FILE_NOT_FOUND) {
        log_message(stderr, "A game-specific mfplat setting already exists (status %ld); not changing it.\n", status);
        RegCloseKey(key);
        return 0;
    }
    size = sizeof(current);
    status = RegGetValueW(key, NULL, L"*mfplat", RRF_RT_REG_SZ, NULL, current, &size);
    if (status == ERROR_SUCCESS) {
        int compatible = _wcsicmp(current, L"builtin") == 0 || _wcsicmp(current, L"b") == 0;
        if (!compatible) log_message(stderr, "A different game-specific *mfplat setting exists; not changing it.\n");
        RegCloseKey(key);
        return compatible;
    }
    if (status != ERROR_FILE_NOT_FOUND) {
        log_message(stderr, "Cannot check the game audio override: %ld\n", status);
        RegCloseKey(key);
        return 0;
    }
    static const wchar_t builtin[] = L"builtin";
    status = RegSetValueExW(key, L"*mfplat", 0, REG_SZ, (const BYTE *)builtin, sizeof(builtin));
    if (status == ERROR_SUCCESS) {
        size = sizeof(current);
        status = RegGetValueW(key, NULL, L"*mfplat", RRF_RT_REG_SZ, NULL, current, &size);
        if (status == ERROR_SUCCESS && _wcsicmp(current, builtin) != 0) status = ERROR_INVALID_DATA;
    }
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) {
        log_message(stderr, "Cannot set or verify the game audio override: %ld\n", status);
        return 0;
    }
    return 1;
}

static int launch_johren(void)
{
    wchar_t local[MAX_PATH], executable[MAX_PATH], command[MAX_PATH + 128];
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!length || length >= MAX_PATH ||
        swprintf(executable, MAX_PATH, L"%ls\\Programs\\johren-launcher\\Johren Launcher.exe", local) < 0 ||
        swprintf(command, MAX_PATH + 128, L"\"%ls\" \"johren-launcher://mygame?titleId=doaxvv\"", executable) < 0) {
        log_message(stderr, "Cannot construct the Johren launcher path.\n");
        return 0;
    }
    STARTUPINFOW startup = { .cb = sizeof(startup) };
    PROCESS_INFORMATION process;
    if (!CreateProcessW(executable, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) {
        log_message(stderr, "Cannot start the installed Johren launcher: %lu\n", GetLastError());
        return 0;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 1;
}

static int check_audio_file(HANDLE process)
{
    wchar_t path[32768];
    DWORD length = sizeof(path) / sizeof(path[0]);
    if (!QueryFullProcessImageNameW(process, 0, path, &length)) {
        log_message(stderr, "Cannot find the game executable path: %lu\n", GetLastError());
        return 0;
    }
    wchar_t *slash = wcsrchr(path, L'\\');
    if (!slash || (size_t)(slash - path) + 1 + wcslen(L"mfplat.dll") >= sizeof(path) / sizeof(path[0])) {
        log_message(stderr, "Cannot construct the game audio DLL path.\n");
        return 0;
    }
    wcscpy(slash + 1, L"mfplat.dll");
    DWORD attributes = GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        log_message(stderr, "Cannot access mfplat.dll beside the game: %lu\n", GetLastError());
        return 0;
    }
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        log_message(stderr, "mfplat.dll beside the game is a directory.\n");
        return 0;
    }
    return 1;
}

static int write_byte(HANDLE process, void *address, unsigned char byte)
{
    DWORD old_protection, ignored;
    SIZE_T written;
    if (!VirtualProtectEx(process, address, 1, PAGE_EXECUTE_READWRITE, &old_protection)) {
        log_message(stderr, "Cannot unlock game code: %lu\n", GetLastError());
        return 0;
    }
    int ok = WriteProcessMemory(process, address, &byte, 1, &written) && written == 1;
    if (!ok) log_message(stderr, "Cannot update debugger breakpoint: %lu\n", GetLastError());
    if (ok && !FlushInstructionCache(process, address, 1)) {
        log_message(stderr, "Cannot flush instruction cache: %lu\n", GetLastError());
        ok = 0;
    }
    if (!VirtualProtectEx(process, address, 1, old_protection, &ignored)) {
        log_message(stderr, "Cannot restore game code protection: %lu\n", GetLastError());
        ok = 0;
    }
    return ok;
}

static int set_context_for_breakpoint(DWORD thread_id, ULONG_PTR instruction_address,
                                      BOOL change_allocation_address,
                                      BOOL *allocation_succeeded)
{
    HANDLE thread = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_QUERY_INFORMATION,
                               FALSE, thread_id);
    if (!thread) {
        log_message(stderr, "Cannot open the stopped game thread: %lu\n", GetLastError());
        return 0;
    }
    CONTEXT context = { .ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER };
    if (!GetThreadContext(thread, &context)) {
        log_message(stderr, "Cannot read the game thread context: %lu\n", GetLastError());
        CloseHandle(thread);
        return 0;
    }
    BOOL context_matches = context.Rip == instruction_address ||
                           context.Rip == instruction_address + 1;
    if (change_allocation_address &&
        (context.Rcx != EXPECTED_ALLOCATION_ADDRESS ||
         context.Rbx != context.Rcx ||
         context.Rdx != EXPECTED_ALLOCATION_SIZE ||
         context.R8 != EXPECTED_ALLOCATION_FLAGS ||
         context.R9 != EXPECTED_ALLOCATION_PROTECTION)) {
        context_matches = 0;
    }
    if (!context_matches) {
        log_message(stderr, "The stopped game context does not match the supported allocation.\n");
    }
    if (allocation_succeeded) {
        *allocation_succeeded = context.Rax != 0 ? TRUE : FALSE;
    }
    context.Rip = instruction_address;
    if (context_matches && change_allocation_address) {
        context.Rcx = 0;
    }
    if (!SetThreadContext(thread, &context)) {
        log_message(stderr, "Cannot restore the game thread context: %lu\n", GetLastError());
        context_matches = 0;
    }
    CloseHandle(thread);
    return context_matches;
}

static int debug_game(DWORD pid, const wchar_t *game)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ |
                                 PROCESS_VM_WRITE | PROCESS_VM_OPERATION, FALSE, pid);
    if (!process) {
        log_message(stderr, "Cannot open the game process: %lu\n", GetLastError());
        return 0;
    }
    int matches = matches_game_process(process, game);
    if (matches <= 0) {
        if (matches == 0) log_message(stderr, "The selected game process changed before attachment.\n");
        CloseHandle(process);
        return 0;
    }
    if (!check_audio_file(process)) {
        log_message(stderr, "WARNING: Audio may not work; continuing the memory workaround.\n");
    }
    if (!DebugActiveProcess(pid)) {
        log_message(stderr, "Cannot attach to the game (is another debugger attached?): %lu\n", GetLastError());
        CloseHandle(process);
        return 0;
    }
    if (!DebugSetProcessKillOnExit(FALSE)) {
        log_message(stderr, "Cannot configure debugger safety: %lu\n", GetLastError());
        DebugActiveProcessStop(pid);
        CloseHandle(process);
        return 0;
    }

    /* Redirect the allocation at the first breakpoint, then check its result at the second. */
    ULONG_PTR allocation_instruction = 0;
    ULONG_PTR allocation_return_instruction = 0;
    ULONG_PTR active_breakpoint_address = 0;
    unsigned char original_instruction_byte = 0;
    BreakpointState breakpoint_state = BREAKPOINT_NONE;
    int startup_breakpoint_count = 0;
    int debugger_failed = 0;
    int workaround_succeeded = 0;
    int debugger_stopping = 0;
    ULONGLONG deadline = GetTickCount64() + WAIT_FOR_ALLOCATION_MS;
    for (;;) {
        DEBUG_EVENT event;
        if (!WaitForDebugEvent(&event, 1000)) {
            DWORD error = GetLastError();
            if (error != ERROR_SEM_TIMEOUT) {
                log_message(stderr, "Debugger event failed: %lu\n", error);
                debugger_failed = 1;
                break;
            }
            if (!debugger_stopping && GetTickCount64() >= deadline) {
                log_message(stderr, "Timed out waiting for the allocation; stopping the debugger.\n");
                debugger_failed = 1;
                debugger_stopping = 1;
                if (!DebugBreakProcess(process)) {
                    log_message(stderr, "Cannot pause the game to remove the breakpoint: %lu\n", GetLastError());
                    break;
                }
            }
            continue;
        }
        DWORD continuation = DBG_CONTINUE;
        if (event.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) {
            ULONG_PTR image_base = (ULONG_PTR)event.u.CreateProcessInfo.lpBaseOfImage;
            unsigned char actual[sizeof(signature)];
            SIZE_T read = 0;
            if (!ReadProcessMemory(process, (void *)(image_base + SIGNATURE_OFFSET),
                                   actual, sizeof(actual), &read) ||
                read != sizeof(actual) || memcmp(actual, signature, sizeof(signature)) != 0) {
                log_message(stderr, "Unsupported game version: allocation signature differs. No workaround applied.\n");
                debugger_failed = 1;
            } else {
                allocation_instruction = image_base + ALLOCATION_OFFSET;
                allocation_return_instruction = image_base + RETURN_OFFSET;
                original_instruction_byte = signature[ALLOCATION_OFFSET - SIGNATURE_OFFSET];
                active_breakpoint_address = allocation_instruction;
                breakpoint_state = WAITING_FOR_ALLOCATION;
                if (!write_byte(process, (void *)active_breakpoint_address, 0xcc)) {
                    debugger_failed = 1;
                }
            }
            if (event.u.CreateProcessInfo.hFile) CloseHandle(event.u.CreateProcessInfo.hFile);
            if (event.u.CreateProcessInfo.hThread) CloseHandle(event.u.CreateProcessInfo.hThread);
            if (event.u.CreateProcessInfo.hProcess) CloseHandle(event.u.CreateProcessInfo.hProcess);
        } else if (event.dwDebugEventCode == CREATE_THREAD_DEBUG_EVENT) {
            if (event.u.CreateThread.hThread) CloseHandle(event.u.CreateThread.hThread);
        } else if (event.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) {
            if (event.u.LoadDll.hFile) CloseHandle(event.u.LoadDll.hFile);
        } else if (event.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) {
            log_message(stderr, "The game exited before the workaround completed.\n");
            ContinueDebugEvent(event.dwProcessId, event.dwThreadId, DBG_CONTINUE);
            CloseHandle(process);
            return 0;
        } else if (event.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
            DWORD exception_code = event.u.Exception.ExceptionRecord.ExceptionCode;
            ULONG_PTR exception_address =
                (ULONG_PTR)event.u.Exception.ExceptionRecord.ExceptionAddress;
            if (exception_code == EXCEPTION_BREAKPOINT &&
                breakpoint_state != BREAKPOINT_NONE &&
                exception_address == active_breakpoint_address) {
                if (!write_byte(process, (void *)active_breakpoint_address,
                                original_instruction_byte)) {
                    debugger_failed = 1;
                } else {
                    breakpoint_state = BREAKPOINT_NONE;
                }
                if (active_breakpoint_address == allocation_instruction &&
                    !debugger_stopping &&
                    !debugger_failed) {
                    if (!set_context_for_breakpoint(event.dwThreadId,
                                                    allocation_instruction,
                                                    TRUE, NULL)) {
                        debugger_failed = 1;
                    }
                    if (!debugger_failed) {
                        active_breakpoint_address = allocation_return_instruction;
                        original_instruction_byte = signature[RETURN_OFFSET - SIGNATURE_OFFSET];
                        breakpoint_state = WAITING_FOR_ALLOCATION_RESULT;
                        if (!write_byte(process, (void *)active_breakpoint_address, 0xcc)) {
                            debugger_failed = 1;
                        }
                    }
                } else {
                    BOOL allocation_succeeded = FALSE;
                    if (!set_context_for_breakpoint(event.dwThreadId,
                                                    exception_address, FALSE,
                                                    &allocation_succeeded)) {
                        debugger_failed = 1;
                    }
                    if (!debugger_stopping &&
                        exception_address == allocation_return_instruction &&
                        allocation_succeeded &&
                        !debugger_failed) {
                        workaround_succeeded = 1;
                    } else if (!debugger_stopping &&
                               exception_address == allocation_return_instruction &&
                               !allocation_succeeded) {
                        log_message(stderr, "Wine could not allocate the requested memory.\n");
                        debugger_failed = 1;
                    }
                }
            } else if (exception_code == EXCEPTION_BREAKPOINT &&
                       (debugger_stopping ||
                        (breakpoint_state == WAITING_FOR_ALLOCATION &&
                         startup_breakpoint_count < 2))) {
                startup_breakpoint_count++;
            } else {
                continuation = DBG_EXCEPTION_NOT_HANDLED;
            }
        }

        if ((debugger_failed || debugger_stopping) &&
            breakpoint_state != BREAKPOINT_NONE) {
            if (!write_byte(process, (void *)active_breakpoint_address,
                            original_instruction_byte)) {
                log_message(stderr, "WARNING: Could not remove the temporary breakpoint.\n");
            }
            breakpoint_state = BREAKPOINT_NONE;
        }
        if (!ContinueDebugEvent(event.dwProcessId, event.dwThreadId, continuation)) {
            log_message(stderr, "Cannot resume the game: %lu\n", GetLastError());
            debugger_failed = 1;
            break;
        }
        if (debugger_failed || debugger_stopping || workaround_succeeded) {
            break;
        }
    }
    if (breakpoint_state != BREAKPOINT_NONE &&
        !write_byte(process, (void *)active_breakpoint_address,
                    original_instruction_byte)) {
        log_message(stderr, "WARNING: Could not remove the temporary breakpoint.\n");
    }
    if (!DebugActiveProcessStop(pid)) {
        log_message(stderr, "Cannot detach the debugger: %lu\n", GetLastError());
        workaround_succeeded = 0;
    }
    CloseHandle(process);
    if (workaround_succeeded) {
        log_message(stdout, "Memory workaround applied successfully. The game is running.\n");
    }
    return workaround_succeeded && !debugger_failed;
}

int wmain(void)
{
    wchar_t game[PATH_CAPACITY];
    if (!resolve_game(game)) return 1;
    DWORD pid = 0;
    int matches = find_game(&pid, game);
    if (matches < 0) return 1;
    if (matches) {
        log_message(stderr, "Close DOAX_VV before starting the fix.\n");
        return 1;
    }
    if (!setup_audio() || !launch_johren()) return 1;
    log_message(stdout, "Johren started. Launch the game normally; waiting up to 10 minutes.\n");
    ULONGLONG deadline = GetTickCount64() + WAIT_FOR_GAME_MS;
    do {
        matches = find_game(&pid, game);
        if (matches < 0) return 1;
        if (matches > 1) {
            log_message(stderr, "More than one game process found; refusing to attach.\n");
            return 1;
        }
        if (matches == 1) return debug_game(pid, game) ? 0 : 1;
        Sleep(10);
    } while (GetTickCount64() < deadline);
    log_message(stderr, "Timed out waiting for DOAX_VV.exe.\n");
    return 1;
}
