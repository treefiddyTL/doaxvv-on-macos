#define wmain launcher_wmain
#include "../src/doaxvv-fix.c"
#undef wmain

#define CHECK(condition) do { \
    if (!(condition)) { fprintf(stderr, "Check failed at line %d\n", __LINE__); goto cleanup; } \
} while (0)

static int write_config(const wchar_t *path, const wchar_t *directory)
{
    FILE *file = _wfopen(path, L"w, ccs=UTF-8");
    if (!file) return 0;
    int ok = fwprintf(file, L"address=\"%ls\"\n", directory) > 0;
    return fclose(file) == 0 && ok;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc == 2 && wcscmp(argv[1], L"--child") == 0) {
        Sleep(60000);
        return 0;
    }

    int result = 1, overridden = 0, created = 0;
    HKEY root = NULL, key = NULL;
    PROCESS_INFORMATION process = { 0 };
    wchar_t module[PATH_CAPACITY], base[PATH_CAPACITY], registry_dir[PATH_CAPACITY];
    wchar_t config_dir[PATH_CAPACITY], alias_dir[PATH_CAPACITY], local_game[PATH_CAPACITY];
    wchar_t registry_game[PATH_CAPACITY], config_game[PATH_CAPACITY], alias_game[PATH_CAPACITY];
    wchar_t config[PATH_CAPACITY], resolved[PATH_CAPACITY];
    DWORD length = GetModuleFileNameW(NULL, module, PATH_CAPACITY);
    CHECK(length > 0 && length < PATH_CAPACITY);
    wcscpy(base, module);
    wchar_t *slash = wcsrchr(base, L'\\');
    CHECK(slash != NULL);
    *slash = L'\0';
    CHECK(swprintf(registry_dir, PATH_CAPACITY, L"%ls\\registry", base) > 0);
    CHECK(swprintf(config_dir, PATH_CAPACITY, L"%ls\\config space-\u00e9", base) > 0);
    CHECK(swprintf(alias_dir, PATH_CAPACITY, L"%ls\\alias", base) > 0);
    CHECK(swprintf(local_game, PATH_CAPACITY, L"%ls\\%ls", base, GAME_NAME) > 0);
    CHECK(swprintf(registry_game, PATH_CAPACITY, L"%ls\\%ls", registry_dir, GAME_NAME) > 0);
    CHECK(swprintf(config_game, PATH_CAPACITY, L"%ls\\%ls", config_dir, GAME_NAME) > 0);
    CHECK(swprintf(alias_game, PATH_CAPACITY, L"%ls\\%ls", alias_dir, GAME_NAME) > 0);
    CHECK(swprintf(config, PATH_CAPACITY, L"%ls\\config.ini", base) > 0);
    CHECK(CreateDirectoryW(registry_dir, NULL));
    CHECK(CreateDirectoryW(config_dir, NULL));
    CHECK(CreateDirectoryW(alias_dir, NULL));
    CHECK(CopyFileW(module, local_game, TRUE));
    CHECK(CopyFileW(module, registry_game, TRUE));
    CHECK(CopyFileW(module, config_game, TRUE));
    CHECK(CreateHardLinkW(alias_game, registry_game, NULL));
    CHECK(write_config(config, config_dir));

    DWORD disposition = 0;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\DOAXVVFixPathTest", 0, NULL,
                          REG_OPTION_VOLATILE, KEY_ALL_ACCESS, NULL, &root, &disposition) == ERROR_SUCCESS);
    CHECK(disposition == REG_CREATED_NEW_KEY);
    created = 1;
    CHECK(RegOverridePredefKey(HKEY_CURRENT_USER, root) == ERROR_SUCCESS);
    overridden = 1;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\KT\\DOAX_VV_GLOBAL_JOHREN\\Install", 0,
                          NULL, REG_OPTION_VOLATILE, KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS);
    CHECK(RegSetValueExW(key, L"InstallInfo", 0, REG_SZ, (const BYTE *)registry_dir,
                         (DWORD)((wcslen(registry_dir) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
    CHECK(resolve_game(resolved) && _wcsicmp(resolved, local_game) == 0);
    CHECK(DeleteFileW(local_game));
    CHECK(resolve_game(resolved) && _wcsicmp(resolved, registry_game) == 0);

    wchar_t command[PATH_CAPACITY + 16];
    CHECK(swprintf(command, PATH_CAPACITY + 16, L"\"%ls\" --child", registry_game) > 0);
    STARTUPINFOW startup = { .cb = sizeof(startup) };
    CHECK(CreateProcessW(registry_game, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process));
    DWORD pid = 0;
    int matches = 0;
    for (int i = 0; i < 100 && matches == 0; i++) {
        matches = find_game(&pid, registry_game);
        if (matches == 0) Sleep(50);
    }
    CHECK(matches == 1 && pid == process.dwProcessId);
    CHECK(find_game(&pid, config_game) == 0);
    CHECK(find_game(&pid, alias_game) == 1 && pid == process.dwProcessId);
    CHECK(TerminateProcess(process.hProcess, 0));
    CHECK(WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    process.hThread = process.hProcess = NULL;

    static const wchar_t missing[] = L"C:\\missing-game";
    CHECK(RegSetValueExW(key, L"InstallInfo", 0, REG_SZ, (const BYTE *)missing,
                         sizeof(missing)) == ERROR_SUCCESS);
    CHECK(resolve_game(resolved) && _wcsicmp(resolved, config_game) == 0);
    CHECK(RegDeleteValueW(key, L"InstallInfo") == ERROR_SUCCESS);
    CHECK(resolve_game(resolved) && _wcsicmp(resolved, config_game) == 0);
    FILE *invalid = _wfopen(config, L"w, ccs=UTF-8");
    CHECK(invalid != NULL);
    CHECK(fwprintf(invalid, L"address=\"unterminated\n") > 0);
    CHECK(fclose(invalid) == 0);
    CHECK(!resolve_game(resolved));
    CHECK(write_config(config, L"C:\\missing-game"));
    CHECK(!resolve_game(resolved));
    CHECK(DeleteFileW(config));
    CHECK(!resolve_game(resolved));
    FILE *blank = _wfopen(config, L"w, ccs=UTF-8");
    CHECK(blank != NULL);
    CHECK(fwprintf(blank, L"address=\n") > 0);
    CHECK(fclose(blank) == 0);
    CHECK(read_config_directory(config, config_dir) == 0);
    CHECK(!resolve_game(resolved));
    CHECK(DeleteFileW(config));
    result = 0;
    puts("Game path priority, fallback, and process matching checks passed.");

cleanup:
    if (process.hProcess) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 10000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    if (key) RegCloseKey(key);
    if (overridden) RegOverridePredefKey(HKEY_CURRENT_USER, NULL);
    if (root) RegCloseKey(root);
    if (created) RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\DOAXVVFixPathTest");
    return result;
}
