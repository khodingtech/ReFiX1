#include <windows.h>

#include "core.h"
#include "installer.h"
#include "power.h"
#include <bcrypt.h>
#include <commctrl.h>
#include <stdio.h>
#include <winioctl.h>
#define ctl(n) GetDlgItem(win, n)
#define label(n, s) SetDlgItemTextW(win, n, s)
#define msg(n, m, a, b) SendDlgItemMessageW(win, n, m, (WPARAM)(a), (LPARAM)(b))
#define BAD INVALID_HANDLE_VALUE
#define DONE (WM_APP + 1)
#define ASK (WM_APP + 2)
typedef struct {
    WCHAR letter;
    DWORD number, serial;
    u64 size, offset, length;
    BYTE descriptor[1024];
} Drive;
static HWND win;
#include "pixel.h"
static Drive drives[26], selected;
static WCHAR path[4096], summary[1200], prompt[1024];
static bool busy, matched;
static WCHAR expected[132];
static LONG cancelled;
static int mode;
static byte_t *buf;
static const WCHAR *types[] = {L"Unrecognized", L"Optical ISO / UDF", L"Hybrid image candidate",
                               L"Raw disk candidate"};

static bool ioctl0(HANDLE h, DWORD op, void *data, DWORD size) {
    DWORD n;
    return DeviceIoControl(h, op, NULL, 0, data, size, &n, NULL) != 0;
}
static HANDLE openDrive(WCHAR letter, bool write) {
    WCHAR s[] = L"\\\\.\\X:";
    s[4] = letter;
    return CreateFileW(s, write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
}
static HANDLE physical(DWORD number, bool write) {
    WCHAR s[64];
    swprintf(s, 64, L"\\\\.\\PhysicalDrive%lu", number);
    return CreateFileW(s, write ? GENERIC_READ | GENERIC_WRITE : GENERIC_READ,
                       FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                       write ? FILE_FLAG_WRITE_THROUGH : 0, NULL);
}
#include "telemetry.h"
// Refuse any device backing the running Windows volume, including aliases.
static bool outsideSystemDisk(DWORD number) {
    WCHAR sys[MAX_PATH];
    if (!GetWindowsDirectoryW(sys, MAX_PATH) || sys[1] != ':')
        return false;
    HANDLE h = openDrive(sys[0], false);
    if (h == BAD)
        return false;
    VOLUME_DISK_EXTENTS e;
    bool ok = ioctl0(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &e, sizeof e) &&
              e.NumberOfDiskExtents == 1 && e.Extents[0].DiskNumber != number;
    CloseHandle(h);
    return ok;
}
static bool inspect(HANDLE disk, Drive *d) {
    STORAGE_PROPERTY_QUERY q = {StorageDeviceProperty, PropertyStandardQuery, {0}};
    STORAGE_DEVICE_DESCRIPTOR *desc = (void *)d->descriptor;
    DISK_GEOMETRY g;
    GET_LENGTH_INFORMATION len;
    BYTE storage[8192];
    DRIVE_LAYOUT_INFORMATION_EX *layout = (void *)storage;
    DWORD n;
    if (!DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, desc, sizeof d->descriptor,
                         &n, NULL) ||
        n < sizeof *desc || desc->BusType != BusTypeUsb || !desc->RemovableMedia ||
        !desc->SerialNumberOffset || desc->SerialNumberOffset >= n ||
        !d->descriptor[desc->SerialNumberOffset] ||
        !ioctl0(disk, IOCTL_DISK_GET_DRIVE_GEOMETRY, &g, sizeof g) || g.BytesPerSector != 512 ||
        !ioctl0(disk, IOCTL_DISK_GET_LENGTH_INFO, &len, sizeof len) ||
        !ioctl0(disk, IOCTL_DISK_GET_DRIVE_LAYOUT_EX, layout, sizeof storage) ||
        layout->PartitionCount > 32)
        return false;
    d->size = len.Length.QuadPart;
    int found = 0;
    for (DWORD i = 0; i < layout->PartitionCount; i++) {
        PARTITION_INFORMATION_EX *p = layout->PartitionEntry + i;
        if (!p->PartitionLength.QuadPart)
            continue;
        if (p->StartingOffset.QuadPart != d->offset || p->PartitionLength.QuadPart != d->length)
            return false;
        found++;
    }
    return found == 1 && d->size >= 128ull * BLOCK;
}
static bool probe(WCHAR letter, Drive *d) {
    WCHAR root[] = {letter, ':', '\\', 0}, sys[MAX_PATH];
    memset(d, 0, sizeof *d);
    d->letter = letter;
    if (!GetWindowsDirectoryW(sys, MAX_PATH) || towupper(sys[0]) == letter ||
        GetDriveTypeW(root) != DRIVE_REMOVABLE ||
        !GetVolumeInformationW(root, NULL, 0, &d->serial, NULL, NULL, NULL, 0))
        return false;
    HANDLE v = openDrive(letter, false);
    VOLUME_DISK_EXTENTS e;
    bool ok =
        ioctl0(v, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &e, sizeof e) && e.NumberOfDiskExtents == 1;
    if (v != BAD)
        CloseHandle(v);
    if (!ok || !e.Extents[0].DiskNumber || !outsideSystemDisk(e.Extents[0].DiskNumber))
        return false;
    d->number = e.Extents[0].DiskNumber;
    d->offset = e.Extents[0].StartingOffset.QuadPart;
    d->length = e.Extents[0].ExtentLength.QuadPart;
    HANDLE disk = physical(d->number, false);
    ok = inspect(disk, d);
    if (disk != BAD)
        CloseHandle(disk);
    return ok;
}
static void refresh(void) {
    msg(101, CB_RESETCONTENT, 0, 0);
    int count = 0;
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; i++)
        if ((mask & (1u << i)) && probe('A' + i, drives + count)) {
            WCHAR s[100];
            Drive *d = drives + count++;
            swprintf(s, 100, L"%lc:    /    Disk %lu    /    %.2f GiB    /    USB", d->letter,
                     d->number, d->size / 1073741824.);
            msg(101, CB_ADDSTRING, 0, s);
        }
    label(108, count ? L"Select a USB drive. Review the operation before starting."
                     : L"No eligible USB found. You can still check image hashes.");
}
static bool stopped(void) {
    if (watchDisk != BAD && GetTickCount64() - lastProbe >= 1000) {
        lastProbe = GetTickCount64();
        GET_LENGTH_INFORMATION length;
        if (!ioctl0(watchDisk, IOCTL_DISK_GET_LENGTH_INFO, &length, sizeof length) ||
            length.Length.QuadPart != selected.size)
            InterlockedExchange(&lost, 1);
    }
    return InterlockedCompareExchange(&lost, 0, 0) || InterlockedCompareExchange(&cancelled, 0, 0);
}
static bool writing;
static u64 limit;
static bool accessDisk(void *h, u64 pos, void *b, unsigned n) {
    LARGE_INTEGER off;
    off.QuadPart = pos;
    DWORD got;
    if (stopped() || pos > limit || n > limit - pos || !SetFilePointerEx(h, off, NULL, FILE_BEGIN))
        return false;
    bool success = writing ? WriteFile(h, b, n, &got, NULL) : ReadFile(h, b, n, &got, NULL);
    if (success && got == n)
        return true;
    DWORD error = success ? ERROR_HANDLE_EOF : GetLastError();
    WCHAR detail[140];
    swprintf(detail, 140, L"%ls at byte %llu failed (Windows %lu)", writing ? L"Write" : L"Read",
             (unsigned long long)pos, error);
    record(detail);
    if (error == ERROR_DEVICE_NOT_CONNECTED || error == ERROR_NOT_READY) {
        lastProbe = 0;
        stopped();
    }
    return false;
}
static bool source(void *h, u64 pos, void *b, unsigned n) {
    bool save = writing;
    writing = false;
    bool ok = accessDisk(h, pos, b, n);
    writing = save;
    progress(pos + n, limit);
    return ok;
}
static bool hashes(HANDLE file) {
    LPCWSTR names[] = {L"MD5", L"SHA1", L"SHA256", L"SHA512"};
    BCRYPT_ALG_HANDLE alg[4] = {0};
    BCRYPT_HASH_HANDLE hash[4] = {0};
    int lengths[] = {16, 20, 32, 64};
    bool ok = false;
    for (int i = 0; i < 4; i++)
        if (BCryptOpenAlgorithmProvider(alg + i, names[i], NULL, 0) ||
            BCryptCreateHash(alg[i], hash + i, NULL, 0, NULL, 0, 0))
            goto end;
    for (u64 pos = 0; pos < limit;) {
        unsigned n = limit - pos > BLOCK ? BLOCK : limit - pos;
        if (!source(file, pos, buf, n))
            goto end;
        for (int i = 0; i < 4; i++)
            if (BCryptHashData(hash[i], buf, n, 0))
                goto end;
        pos += n;
    }
    for (int i = 0; i < 4; i++) {
        BYTE bytes[64];
        if (BCryptFinishHash(hash[i], bytes, lengths[i], 0))
            goto end;
        wcscat(summary, L"\r\n");
        wcscat(summary, names[i]);
        wcscat(summary, L"  ");
        WCHAR *hex = summary + wcslen(summary);
        for (int j = 0; j < lengths[i]; j++)
            swprintf(summary + wcslen(summary), 3, L"%02x", bytes[j]);
        if (!_wcsicmp(expected, hex))
            matched = true;
    }
    label(106, summary);
    ok = true;
end:
    for (int i = 0; i < 4; i++) {
        if (hash[i])
            BCryptDestroyHash(hash[i]);
        if (alg[i])
            BCryptCloseAlgorithmProvider(alg[i], 0);
    }
    return ok;
}
static bool scan(HANDLE disk) {
    for (unsigned pass = 0; pass < 2; pass++) {
        for (int check = 0; check < 2; check++) {
            writing = !check;
            phase(check ? L"Checking test pattern..." : L"Writing destructive test pattern...");
            for (u64 pos = 0; pos < limit; pos += BLOCK) {
                unsigned n = limit - pos > BLOCK ? BLOCK : limit - pos;
                for (unsigned i = 0; i < n; i += 8)
                    put64(buf + i, (pos + i) ^ (pass ? 0xaaaaaaaaaaaaaaaaull : 0x5555555555555555ull));
                if (!accessDisk(disk, pos, buf + check * BLOCK, n) ||
                    (check && memcmp(buf, buf + BLOCK, n)))
                    return false;
                progress(pos + n, limit);
            }
            if (!check && !FlushFileBuffers(disk))
                return false;
        }
    }
    return true;
}
#include "setup_usb.h"
static DWORD WINAPI worker(void *unused) {
    HANDLE file = BAD, v = BAD, disk = BAD;
    LPCWSTR result = L"Could not open the image.";
    Drive d;
    bool touched = false;
    writing = false;
    WCHAR event[180];
    swprintf(event, 180, L"Operation %ls",
             mode == 4   ? L"Checksums"
             : mode == 5 ? L"Windows ISO"
             : mode == 0 ? L"Raw write"
             : mode == 3 ? L"Memory test + MBR"
             : mode == 2 ? L"GPT format"
                         : L"MBR format");
    record(event);
    if (mode != 4) {
        swprintf(event, 180, L"Target %lc:  Disk %lu  %.2f GiB", selected.letter, selected.number,
                 selected.size / 1073741824.);
        record(event);
        watchDisk = physical(selected.number, false);
        Drive check = selected;
        if (watchDisk == BAD || !inspect(watchDisk, &check) ||
            memcmp(&check, &selected, sizeof check) || !outsideSystemDisk(selected.number)) {
            result = L"Target changed or unavailable. Refresh drives.";
            goto end;
        }
        result = L"Could not open the image.";
    }
    if (mode == 0 || mode == 4 || mode == 5) {
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        LARGE_INTEGER sz;
        if (file == BAD || GetFileType(file) != FILE_TYPE_DISK || !GetFileSizeEx(file, &sz) ||
            sz.QuadPart <= 0)
            goto end;
        limit = sz.QuadPart;
        unsigned n = limit > 65536 ? 65536 : limit;
        if (!accessDisk(file, 0, buf, n))
            goto end;
        enum type t = classify(buf, n, limit);
        WCHAR title[33];
        LPCWSTR hint = imageHint(buf, n, title);
        swprintf(summary, 1200, L"%ls  /  %llu bytes  %ls\r\n%ls", types[t], (unsigned long long)limit,
                 title, hint);
        record(summary);
        label(106, summary);
        if (mode == 4) {
            phase(L"Hashing image...");
            matched = false;
            if (!hashes(file))
                result = L"Checksum failed.";
            else if (!*expected)
                result = L"Checksums ready. Compare SHA256 with the publisher's value.";
            else
                result = matched ? L"Expected checksum matches."
                                 : L"Checksum mismatch. Do not use this image.";
            goto end;
        }
        result = L"Requires a disk image or hybrid ISO that fits the drive.";
        if (mode == 0 && (t < HYBRID || limit > selected.size))
            goto end;
        if (*expected) {
            phase(L"Checking image before writing...");
            matched = false;
            result = L"Checksum failed or mismatched. Nothing written.";
            if (!hashes(file) || !matched)
                goto end;
        }
        if (mode == 5) {
            result = installUSB(&touched);
            goto end;
        }
    } else {
        limit = selected.size;
        result = L"Formatting supports drives up to 256 GiB.";
        if (limit > 256ull * 1024 * BLOCK || limit % 512)
            goto end;
    }
    swprintf(prompt, 1024,
             L"Erase ALL partitions and data on %lc: (physical disk %lu, %.2f GiB)?\n\n%ls\n\nBack up "
             L"your files first. This cannot be undone.",
             selected.letter, selected.number, selected.size / 1073741824.,
             mode == 0   ? L"Write raw image and verify"
             : mode == 3 ? L"Two destructive test passes, then MBR / FAT32"
             : mode == 2 ? L"GPT / FAT32 quick format"
                         : L"MBR / FAT32 quick format");
    result = L"Operation cancelled.";
    record(prompt);
    if (stopped() || SendMessageW(win, ASK, 0, 0) != IDYES)
        goto end;
    result = L"Drive changed or in use. Close open files and refresh.";
    if (!probe(selected.letter, &d) || memcmp(&d, &selected, sizeof d))
        goto end;
    v = openDrive(d.letter, true);
    VOLUME_DISK_EXTENTS e;
    if (v == BAD || !ioctl0(v, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &e, sizeof e) ||
        e.NumberOfDiskExtents != 1 || e.Extents[0].DiskNumber != d.number ||
        !ioctl0(v, FSCTL_LOCK_VOLUME, NULL, 0))
        goto end;
    disk = physical(d.number, true);
    if (disk == BAD || !inspect(disk, &d) || memcmp(&d, &selected, sizeof d) ||
        !ioctl0(disk, IOCTL_DISK_IS_WRITABLE, NULL, 0) || stopped() ||
        !ioctl0(v, FSCTL_DISMOUNT_VOLUME, NULL, 0))
        goto end;
    touched = true;
    result = L"Disk I/O failed. Media may be incomplete.";
    if (!mode) {
        phase(L"Writing image...");
        writing = true;
        if (limit < d.size) {
            memset(buf, 0, BLOCK);
            u64 size = limit;
            limit = d.size;
            unsigned tail = d.size - size > BLOCK ? BLOCK : d.size - size;
            if (!accessDisk(disk, d.size - tail, buf, tail))
                goto end;
            limit = size;
        }
        if (!transfer(source, file, accessDisk, disk, limit, buf, false) || !FlushFileBuffers(disk))
            goto end;
        writing = false;
        phase(L"Verifying image against USB...");
        result = L"Verification failed. Do not use this media.";
        if (!transfer(source, file, accessDisk, disk, limit, buf, true))
            goto end;
        result = L"Image written and verified. Reconnect the drive.";
    } else {
        BYTE ids[32];
        if (BCryptGenRandom(NULL, ids, sizeof ids, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
            goto end;
        for (int i = 0; i < 32; i += 16) {
            ids[i + 7] = (ids[i + 7] & 15) | 64;
            ids[i + 8] = (ids[i + 8] & 63) | 128;
        }
        if (mode == 3 && !scan(disk))
            goto end;
        writing = true;
        phase(L"Creating FAT32 filesystem...");
        if (!format32(accessDisk, disk, limit, mode == 2, ids, buf) || !FlushFileBuffers(disk))
            goto end;
        writing = false;
        if (!accessDisk(disk, 0, buf + BLOCK, 512) || memcmp(buf, buf + BLOCK, 512))
            goto end;
        msg(107, PBM_SETPOS, 100, 0);
        result = L"FAT32 format complete. Reconnect the drive.";
    }
end:
    if (file != BAD)
        CloseHandle(file);
    if (v != BAD)
        CloseHandle(v);
    if (disk != BAD) {
        if (touched)
            ioctl0(disk, IOCTL_DISK_UPDATE_PROPERTIES, NULL, 0);
        CloseHandle(disk);
    }
    if (watchDisk != BAD) {
        CloseHandle(watchDisk);
        watchDisk = BAD;
    }
    if (InterlockedCompareExchange(&lost, 0, 0)) {
        result = touched ? L"USB disconnected or inaccessible. Media may be incomplete."
                         : L"USB unavailable. Refresh and retry.";
        PostMessageW(win, DONE, TRUE, (LPARAM)result);
        return 0;
    }
    PostMessageW(win, DONE, touched,
                 (LPARAM)(stopped() ? (touched ? L"Cancelled. Media may be incomplete." : L"Cancelled.")
                                    : result));
    return 0;
}
static void state(bool running) {
    busy = running;
    EnableWindow(ctl(113), !busy);
    int current = msg(103, CB_GETCURSEL, 0, 0);
    BOOL imageMode = current == 0 || current == 4;
    EnableWindow(ctl(112), !busy && imageMode);
    for (int i = 101; i <= 111; i++)
        if (i != 106 && i != 107 && i != 108)
            EnableWindow(ctl(i),
                         i == 110 ? busy : !busy && (imageMode || (i != 104 && i != 105 && i != 109)));
}
static INT_PTR CALLBACK dialog(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        blit(dc, panel, 0, 704, 632);
        SetTextColor(dc, RGB(255, 203, 41));
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, face);
        LPCWSTR warning = msg(103, CB_GETCURSEL, 0, 0) == 4
                              ? L"Copies to an empty FAT32 USB without formatting."
                              : L"Start erases all data on the selected disk.";
        TextOutW(dc, 67, 346, warning, wcslen(warning));
        EndPaint(w, &ps);
        return TRUE;
    }
    case WM_MEASUREITEM:
        ((MEASUREITEMSTRUCT *)b)->itemHeight = 20;
        return TRUE;
    case WM_DRAWITEM:
        return drawAction((DRAWITEMSTRUCT *)b);
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT: {
        BOOL status = (HWND)b == ctl(108);
        SetTextColor((HDC)a, PAPER);
        SetBkColor((HDC)a, status ? DARK : FIELD);
        return (INT_PTR)(status ? background : field);
    }
    case WM_INITDIALOG:
        win = w;
        pixelInit(w);
        msg(103, CB_ADDSTRING, 0, L"Write disk image / hybrid ISO + verify");
        msg(103, CB_ADDSTRING, 0, L"Quick format    /    MBR + FAT32");
        msg(103, CB_ADDSTRING, 0, L"Quick format    /    GPT + FAT32");
        msg(103, CB_ADDSTRING, 0, L"Full memory test (2 passes) + MBR / FAT32");
        msg(103, CB_ADDSTRING, 0, L"Windows ISO / x64 UEFI + verify (empty FAT32 USB)");
        msg(103, CB_SETCURSEL, 0, 0);
        state(false);
        refresh();
        return TRUE;
    case ASK:
        SetWindowLongPtrW(w, DWLP_MSGRESULT,
                          MessageBoxW(w, prompt,
                                      mode == 5 ? L"ReFiX1   /   Confirm installer copy"
                                                : L"ReFiX1   /   Confirm disk erase",
                                      MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING));
        return TRUE;
    case WM_DEVICECHANGE:
        if (busy && mode != 4 && a == DBT_DEVICEREMOVECOMPLETE && b) {
            DEV_BROADCAST_VOLUME *v = (void *)b;
            if (v->dbcv_devicetype == DBT_DEVTYP_VOLUME &&
                (v->dbcv_unitmask & (1u << (selected.letter - 'A'))) && mode == 5)
                InterlockedExchange(&lost, 1);
        }
        return TRUE;
    case DONE:
        record((LPCWSTR)b);
        state(false);
        if (a)
            msg(101, CB_RESETCONTENT, 0, 0);
        label(108, (LPCWSTR)b);
        return TRUE;
    case WM_CLOSE:
        if (!busy)
            EndDialog(w, 0);
        return TRUE;
    case WM_COMMAND:
        if (busy) {
            if (LOWORD(a) == 110 || LOWORD(a) == IDCANCEL)
                InterlockedExchange(&cancelled, 1);
            return TRUE;
        }
        switch (LOWORD(a)) {
        case IDCANCEL:
            EndDialog(w, 0);
            break;
        case 103:
            if (HIWORD(a) == CBN_SELCHANGE) {
                state(false);
                msg(107, PBM_SETPOS, 0, 0);
                int choice = msg(103, CB_GETCURSEL, 0, 0);
                InvalidateRect(w, NULL, TRUE);
                label(106, choice == 4 ? L"Large install.wim files split locally. No formatting."
                           : choice == 3
                               ? L"Two full write and read passes erase the drive before formatting."
                           : choice ? L"Creates a blank FAT32 partition. No image is used."
                                    : L"Image details and checksums appear here.");
                label(108, choice == 4 ? L"Choose a Windows ISO and an empty FAT32 drive."
                           : choice    ? L"Check the target drive carefully before formatting."
                                       : L"Choose a disk image or a hybrid ISO.");
            }
            break;
        case 113:
            DialogBoxW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(200), w, logDialog);
            break;
        case 102:
            refresh();
            break;
        case 105: {
            OPENFILENAMEW of = {0};
            WCHAR name[4096] = {0};
            of.lStructSize = sizeof of;
            of.hwndOwner = w;
            of.lpstrFile = name;
            of.nMaxFile = 4096;
            of.lpstrFilter = L"Disk images\0*.img;*.iso;*.dd;*.raw\0All files\0*.*\0";
            of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetOpenFileNameW(&of)) {
                wcscpy(path, name);
                label(104, path);
                label(106, L"");
                label(108, L"Image selected.");
            }
            break;
        }
        case 109:
        case 111: {
            mode = LOWORD(a) == 109 ? 4 : msg(103, CB_GETCURSEL, 0, 0);
            if (mode < 0)
                break;
            if (LOWORD(a) == 111 && mode == 4)
                mode = 5;
            int i = msg(101, CB_GETCURSEL, 0, 0);
            if ((mode == 0 || mode == 4 || mode == 5) && !*path) {
                label(108, L"Choose an image first.");
                break;
            }
            if (mode != 4 && i < 0) {
                label(108, L"Select a USB drive first.");
                break;
            }
            if (mode != 4)
                selected = drives[i];
            GetDlgItemTextW(win, 112, expected, 132);
            state(true);
            InterlockedExchange(&cancelled, 0);
            InterlockedExchange(&lost, 0);
            phaseName = NULL;
            lastProbe = 0;
            msg(107, PBM_SETPOS, 0, 0);
            label(108, L"Preparing...");
            HANDLE h = CreateThread(NULL, 0, worker, NULL, 0, NULL);
            if (h)
                CloseHandle(h);
            else {
                state(false);
                label(108, L"Worker failed to start.");
            }
            break;
        }
        default:
            return FALSE;
        }
        return TRUE;
    }
    return FALSE;
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    INITCOMMONCONTROLSEX init = {sizeof init, ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&init);
    buf = VirtualAlloc(NULL, 2 * BLOCK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf)
        return 1;
    return DialogBoxW(inst, MAKEINTRESOURCEW(100), NULL, dialog) == -1;
}
