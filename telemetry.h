#pragma once
#include <dbt.h>
static WCHAR history[30000];
static ULONGLONG phaseStart, lastUpdate, lastProbe;
static LPCWSTR phaseName;
static LONG lost;
static HANDLE watchDisk = BAD;
static void record(LPCWSTR line) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    WCHAR entry[780];
    swprintf(entry, 780, L"%02u:%02u:%02u   %.700ls\r\n", now.wHour, now.wMinute, now.wSecond, line);
    if (wcslen(history) + wcslen(entry) >= 30000) {
        WCHAR *tail = wcschr(history + 4000, L'\n');
        if (tail)
            memmove(history, tail + 1, (wcslen(tail + 1) + 1) * sizeof(WCHAR));
        else
            history[0] = 0;
    }
    wcscat(history, entry);
}
static void phase(LPCWSTR name) {
    phaseName = name;
    phaseStart = lastUpdate = GetTickCount64();
    record(name);
    label(108, name);
    msg(107, PBM_SETPOS, 0, 0);
}
static void progress(u64 done, u64 total) {
    ULONGLONG now = GetTickCount64();
    if (!total || !done || !phaseName || done > total || (done < total && now - lastUpdate < 300))
        return;
    lastUpdate = now;
    msg(107, PBM_SETPOS, (int)(100.0 * done / total), 0);
    double seconds = (now - phaseStart + 1) / 1000., rate = done / seconds;
    u64 eta = (u64)((total - done) / rate);
    WCHAR text[180];
    swprintf(text, 180, L"%.32ls  %.1f MiB/s  ETA %llu:%02llu", phaseName, rate / BLOCK,
             (unsigned long long)(eta / 60), (unsigned long long)(eta % 60));
    label(108, text);
    if (done == total)
        record(text);
}
static INT_PTR CALLBACK logDialog(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_INITDIALOG) {
        SetDlgItemTextW(w, 201, *history ? history : L"No operations yet.");
        return TRUE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && (LOWORD(a) == IDOK || LOWORD(a) == IDCANCEL))) {
        EndDialog(w, 0);
        return TRUE;
    }
    return FALSE;
}
