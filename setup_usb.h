#pragma once
#include <virtdisk.h>
#include "installer.h"
#include "split.h"
typedef struct {
    WCHAR src[96], dst[96];
    Plan plan;
    Stage stage;
    unsigned cluster;
    u64 space, done;
    HANDLE in, out;
    bool verify;
    LPCWSTR error;
} Setup;

static bool mountSource(Setup *s, HANDLE *iso) {
    VIRTUAL_STORAGE_TYPE type = {
        VIRTUAL_STORAGE_TYPE_DEVICE_ISO,
        {0xec984aec, 0xa0f9, 0x47e9, {0x90, 0x1f, 0x71, 0x41, 0x5a, 0x66, 0x34, 0x5b}}};
    OPEN_VIRTUAL_DISK_PARAMETERS op = {0};
    op.Version = OPEN_VIRTUAL_DISK_VERSION_1;
    op.Version1.RWDepth = 1;
    if (OpenVirtualDisk(&type, path, VIRTUAL_DISK_ACCESS_READ, OPEN_VIRTUAL_DISK_FLAG_NONE, &op, iso))
        return false;
    ATTACH_VIRTUAL_DISK_PARAMETERS ap = {0};
    ap.Version = ATTACH_VIRTUAL_DISK_VERSION_1;
    if (AttachVirtualDisk(*iso, NULL, ATTACH_VIRTUAL_DISK_FLAG_READ_ONLY, 0, &ap, NULL))
        return false;
    // Match the mounted CD device to its assigned letter, never guess from a new letter.
    for (int retry = 0; retry < 60 && !stopped(); retry++) {
        WCHAR device[256];
        ULONG len = sizeof device;
        if (!GetVirtualDiskPhysicalPath(*iso, &len, device)) {
            for (WCHAR c = 'A'; c <= 'Z'; c++) {
                WCHAR root[] = {c, ':', '\\', 0}, letter[] = {c, ':', 0}, target[512];
                if (GetDriveTypeW(root) != DRIVE_CDROM || !QueryDosDeviceW(letter, target, 512))
                    continue;
                LPCWSTR suffix = wcsrchr(target, '\\'), other = wcsrchr(device, '\\');
                if (suffix && other && !_wcsicmp(suffix, other) &&
                    GetVolumeNameForVolumeMountPointW(root, s->src, 96))
                    return true;
            }
        }
        Sleep(150);
    }
    return false;
}
static bool emptyTarget(Setup *s) {
    Drive now;
    WCHAR root[] = {selected.letter, ':', '\\', 0}, fs[32], pattern[100], guid[96];
    DWORD sectors, bytes, unused, total;
    ULARGE_INTEGER available;
    if (!probe(selected.letter, &now) || memcmp(&selected, &now, sizeof now) ||
        !GetVolumeNameForVolumeMountPointW(root, guid, 96) || (*s->dst && _wcsicmp(guid, s->dst)) ||
        !GetVolumeInformationW(guid, NULL, 0, NULL, NULL, NULL, fs, 32) || _wcsicmp(fs, L"FAT32") ||
        !GetDiskFreeSpaceW(guid, &sectors, &bytes, &unused, &total) ||
        !GetDiskFreeSpaceExW(guid, &available, NULL, NULL))
        return false;
    wcscpy(s->dst, guid);
    s->cluster = sectors * bytes;
    s->space = available.QuadPart;
    swprintf(pattern, 100, L"%ls*", guid);
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pattern, &f);
    if (h == BAD)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    do {
        if (_wcsicmp(f.cFileName, L"System Volume Information") &&
            _wcsicmp(f.cFileName, L"$RECYCLE.BIN") && wcscmp(f.cFileName, L".") &&
            wcscmp(f.cFileName, L"..")) {
            FindClose(h);
            return false;
        }
    } while (FindNextFileW(h, &f));
    bool ok = GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(h);
    return ok;
}
static bool streamIO(void *ctx, bool to, byte_t *data, unsigned n) {
    Setup *s = ctx;
    DWORD count;
    if (stopped())
        return false;
    bool ok = to && !s->verify ? WriteFile(s->out, data, n, &count, NULL)
                               : ReadFile(to ? s->out : s->in, data, n, &count, NULL);
    if (!ok || count != n)
        return false;
    if (to) {
        s->done += n;
        progress(s->done, 2 * s->plan.bytes);
    }
    return true;
}
static bool copyOne(Setup *s, LPCWSTR from, LPCWSTR to, u64 size) {
    s->in = CreateFileW(from, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                        FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (s->in == BAD)
        return false;
    s->out =
        CreateFileW(to, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    bool ok = false;
    if (s->out != BAD) {
        LARGE_INTEGER zero = {0};
        s->verify = false;
        if (copyStream(streamIO, s, size, buf, BLOCK, false) && FlushFileBuffers(s->out) &&
            SetFilePointerEx(s->in, zero, NULL, FILE_BEGIN) &&
            SetFilePointerEx(s->out, zero, NULL, FILE_BEGIN)) {
            s->verify = true;
            ok = copyStream(streamIO, s, size, buf, BLOCK, true);
        }
        CloseHandle(s->out);
    }
    CloseHandle(s->in);
    return ok;
}
static bool splitParts(Setup *s, LPCWSTR relative, u64 size, bool copy) {
    WCHAR sourceName[640], targetName[640], part[MAX_PATH];
    if (!copy) {
        s->error = L"Cannot split WIM. Check local space and Windows imaging support.";
        if (s->stage.dir[0] || size > s->space)
            return false;
        phase(L"Splitting WIM locally. Cancel waits for Windows...");
        swprintf(sourceName, 640, L"%ls%ls", s->src, relative);
        if (!splitImage(&s->stage, sourceName, size, 3600ull * BLOCK) || stopped())
            return false;
        s->error = L"Incomplete or invalid split image. USB untouched.";
    }
    BYTE guid[16] = {0};
    for (unsigned i = 1; i == 1 || i <= s->stage.count; i++) {
        if (stopped())
            return false;
        stagePath(&s->stage, i, part);
        HANDLE h = CreateFileW(part, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (h == BAD)
            return false;
        BYTE header[44];
        DWORD got;
        LARGE_INTEGER length;
        bool ok = GetFileSizeEx(h, &length) && ReadFile(h, header, sizeof header, &got, NULL) &&
                  checkPart(header, got, i, &s->stage.count, guid);
        CloseHandle(h);
        if (!ok)
            return false;
        LPCWSTR leaf = wcsrchr(part, '\\') + 1;
        swprintf(targetName, 640, L"%lssources\\%ls", s->dst, leaf);
        record(leaf);
        if (!copy) {
            if (account(&s->plan, targetName + wcslen(s->dst), false, length.QuadPart, s->cluster,
                        s->space) != OK_PLAN) {
                s->error = L"Split files exceed USB space or FAT32 limits.";
                return false;
            }
        } else if (!copyOne(s, part, targetName, length.QuadPart))
            return false;
    }
    if (!copy) {
        s->error = L"Could not safely enumerate this installer.";
        phase(L"Checking remaining files...");
    }
    return true;
}
static bool walkSetup(Setup *s, LPCWSTR prefix, int depth, bool copy) {
    WCHAR from[640], to[640], relative[512];
    if (depth > 24 || stopped())
        return false;
    swprintf(from, 640, L"%ls%ls*", s->src, prefix);
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(from, &f);
    if (h == BAD)
        return depth > 0 && GetLastError() == ERROR_FILE_NOT_FOUND;
    bool ok = false;
    do {
        LPCWSTR name = f.cFileName;
        if (!wcscmp(name, L".") || !wcscmp(name, L".."))
            continue;
        if (stopped() || !safeName(name) || wcslen(prefix) + wcslen(name) > 508 ||
            (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            goto finish;
        swprintf(relative, 512, L"%ls%ls", prefix, name);
        bool dir = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        u64 size = ((u64)f.nFileSizeHigh << 32) | f.nFileSizeLow;
        if (!dir && splitCandidate(relative, size)) {
            if (!splitParts(s, relative, size, copy))
                goto finish;
            continue;
        }
        if (!copy) {
            enum issue issue = account(&s->plan, relative, dir, size, s->cluster, s->space);
            if (issue != OK_PLAN) {
                s->error = issue == TOO_LARGE ? L"Only install.wim can be split for FAT32."
                                              : L"Not enough free space on the USB.";
                record(relative);
                label(106, relative);
                goto finish;
            }
        } else {
            swprintf(from, 640, L"%ls%ls", s->src, relative);
            swprintf(to, 640, L"%ls%ls", s->dst, relative);
            if (!(dir ? CreateDirectoryW(to, NULL) : copyOne(s, from, to, size))) {
                record(relative);
                label(106, relative);
                goto finish;
            }
        }
        if (dir) {
            wcscat(relative, L"\\");
            if (!walkSetup(s, relative, depth + 1, copy))
                goto finish;
        }
    } while (FindNextFileW(h, &f));
    ok = GetLastError() == ERROR_NO_MORE_FILES;
finish:
    FindClose(h);
    return ok;
}
static LPCWSTR installUSB(bool *touched) {
    Setup s = {0};
    HANDLE iso = NULL;
    LPCWSTR result = L"Use an empty FAT32 USB. Format separately if needed.";
    if (!emptyTarget(&s))
        return result;
    phase(L"Mounting the Windows ISO read-only...");
    result = L"Cannot mount ISO. Eject existing mounts and try a local ISO.";
    if (!mountSource(&s, &iso))
        goto finish;
    phase(L"Checking installer files and free space...");
    s.error = L"Could not safely enumerate this installer.";
    if (!walkSetup(&s, L"", 0, false)) {
        result = s.error;
        goto finish;
    }
    result = L"Missing x64 UEFI boot or Windows installation files.";
    if (complete(&s.plan) != OK_PLAN)
        goto finish;
    swprintf(prompt, 1024,
             L"Copy %u Windows installer files (%.2f GiB) to %lc: on USB disk %lu?\n\nThis will create "
             L"files without formatting. Use only a trusted ISO.",
             s.plan.files, s.plan.bytes / 1073741824., selected.letter, selected.number);
    record(prompt);
    result = L"Cancelled.";
    if (stopped() || SendMessageW(win, ASK, 0, 0) != IDYES || stopped())
        goto finish;
    result = L"USB changed or no longer empty. Refresh and retry.";
    if (!emptyTarget(&s) || s.plan.allocated > s.space)
        goto finish;
    *touched = true;
    phase(L"Copying Windows setup files and verifying each file...");
    result = walkSetup(&s, L"", 0, true) && s.done == 2 * s.plan.bytes
                 ? L"Installer files verified. Eject safely and test UEFI boot."
                 : L"Copy or verification failed. USB is incomplete.";
finish:
    if (!clearStage(&s.stage)) {
        record(L"Temporary cleanup incomplete. Check this directory:");
        record(s.stage.dir);
    }
    if (iso && iso != BAD)
        CloseHandle(iso);
    return result;
}
