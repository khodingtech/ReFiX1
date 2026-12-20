#pragma once
#include <sddl.h>
typedef struct {
    WCHAR dir[MAX_PATH];
    unsigned count;
} Stage;
static void stagePath(Stage *s, unsigned i, WCHAR name[MAX_PATH]) {
    if (i == 1)
        swprintf(name, MAX_PATH, L"%ls\\install.swm", s->dir);
    else
        swprintf(name, MAX_PATH, L"%ls\\install%u.swm", s->dir, i);
}
static bool clearStage(Stage *s) {
    if (!s->dir[0])
        return true;
    WCHAR name[MAX_PATH];
    for (unsigned i = 1; i <= 999; i++) {
        stagePath(s, i, name);
        if (!DeleteFileW(name) && GetLastError() == ERROR_FILE_NOT_FOUND && i > s->count)
            break;
    }
    return RemoveDirectoryW(s->dir) != 0;
}
static bool createStage(Stage *s, u64 size) {
    WCHAR root[MAX_PATH], volume[MAX_PATH], candidate[MAX_PATH];
    DWORD len = GetTempPathW(MAX_PATH, root);
    ULARGE_INTEGER freeBytes;
    BYTE id[16];
    if (!len || len > MAX_PATH - 70 || !GetVolumePathNameW(root, volume, MAX_PATH) ||
        GetDriveTypeW(volume) != DRIVE_FIXED || !GetDiskFreeSpaceExW(root, &freeBytes, NULL, NULL) ||
        freeBytes.QuadPart < size || freeBytes.QuadPart - size < 512ull * BLOCK ||
        BCryptGenRandom(NULL, id, sizeof id, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
        return false;
    swprintf(candidate, MAX_PATH, L"%lsReFiX1-", root);
    for (unsigned i = 0; i < sizeof id; i++)
        swprintf(candidate + wcslen(candidate), 3, L"%02x", id[i]);
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;OW)", SDDL_REVISION_1,
            &sa.lpSecurityDescriptor, NULL))
        return false;
    bool made = CreateDirectoryW(candidate, &sa);
    LocalFree(sa.lpSecurityDescriptor);
    if (made)
        wcscpy(s->dir, candidate);
    return made;
}
// Load only the system copy. No dependency on the Windows ADK or shell commands.
static bool splitImage(Stage *s, LPCWSTR src, u64 size, u64 partSize) {
    if (!createStage(s, size))
        return false;
    HMODULE dll = LoadLibraryExW(L"wimgapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll)
        return false;
    HANDLE(WINAPI * openWim)(LPCWSTR, DWORD, DWORD, DWORD, DWORD, PDWORD) =
        (void *)GetProcAddress(dll, "WIMCreateFile");
    BOOL(WINAPI * split)(HANDLE, LPCWSTR, PLARGE_INTEGER, DWORD) =
        (void *)GetProcAddress(dll, "WIMSplitFile");
    BOOL(WINAPI * closeWim)(HANDLE) = (void *)GetProcAddress(dll, "WIMCloseHandle");
    BOOL(WINAPI * temp)(HANDLE, LPCWSTR) = (void *)GetProcAddress(dll, "WIMSetTemporaryPath");
    bool ok = false;
    if (openWim && split && closeWim && temp) {
        HANDLE w = openWim(src, GENERIC_READ, OPEN_EXISTING, 0, 0, NULL);
        if (w && w != INVALID_HANDLE_VALUE) {
            WCHAR name[MAX_PATH];
            stagePath(s, 1, name);
            LARGE_INTEGER bytes;
            bytes.QuadPart = partSize;
            ok = temp(w, s->dir) && split(w, name, &bytes, 0);
            closeWim(w);
        }
    }
    FreeLibrary(dll);
    return ok;
}
