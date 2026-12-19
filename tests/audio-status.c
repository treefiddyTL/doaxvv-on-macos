#define wmain launcher_wmain
#include "../src/doaxvv-fix.c"
#undef wmain

int wmain(void)
{
    wchar_t dll[32768];
    DWORD length = GetModuleFileNameW(NULL, dll, sizeof(dll) / sizeof(dll[0]));
    if (!length || length >= sizeof(dll) / sizeof(dll[0])) {
        fprintf(stderr, "Cannot find test executable: %lu\n", GetLastError());
        return 1;
    }
    wchar_t *slash = wcsrchr(dll, L'\\');
    if (!slash || (size_t)(slash - dll) + 1 + wcslen(L"mfplat.dll") >=
                  sizeof(dll) / sizeof(dll[0])) {
        fprintf(stderr, "Invalid test path.\n");
        return 1;
    }
    wcscpy(slash + 1, L"mfplat.dll");
    if (GetFileAttributesW(dll) != INVALID_FILE_ATTRIBUTES) {
        fprintf(stderr, "Test directory contains an existing audio DLL; refusing to alter it.\n");
        return 1;
    }
    if (check_audio_file(GetCurrentProcess()) != 0) {
        fprintf(stderr, "Missing-file checks failed.\n");
        return 1;
    }
    HANDLE file = CreateFileW(dll, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Cannot create test DLL: %lu\n", GetLastError());
        return 1;
    }
    CloseHandle(file);
    int dll_result = check_audio_file(GetCurrentProcess());
    if (!DeleteFileW(dll)) {
        fprintf(stderr, "Cannot remove test DLL: %lu\n", GetLastError());
        return 1;
    }
    if (dll_result != 1) {
        fprintf(stderr, "Available-file checks failed.\n");
        return 1;
    }
    printf("Game-local DLL checks passed.\n");
    return 0;
}
