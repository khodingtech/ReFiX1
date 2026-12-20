#pragma once
#define DARK RGB(5, 6, 9)
#define FIELD RGB(17, 22, 31)
#define LIME RGB(166, 239, 49)
#define PAPER RGB(245, 245, 242)
static HBRUSH background, field;
static HBITMAP panel, actions;
static HFONT face;
static void blit(HDC dc, HBITMAP bitmap, int y, int width, int height) {
    HDC src = CreateCompatibleDC(dc);
    HGDIOBJ prev = SelectObject(src, bitmap);
    BitBlt(dc, 0, 0, width, height, src, 0, y, SRCCOPY);
    SelectObject(src, prev);
    DeleteDC(src);
}
static LRESULT CALLBACK meter(HWND h, UINT m, WPARAM a, LPARAM b, UINT_PTR id, DWORD_PTR data) {
    if (m == PBM_SETPOS) {
        int old = GetWindowLongPtrW(h, GWLP_USERDATA);
        int pct = a > 100 ? 100 : (int)a;
        if (old != pct) {
            SetWindowLongPtrW(h, GWLP_USERDATA, pct);
            InvalidateRect(h, NULL, FALSE);
        }
        return old;
    }
    if (m != WM_PAINT)
        return DefSubclassProc(h, m, a, b);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    int pct = GetWindowLongPtrW(h, GWLP_USERDATA);
    RECT r = {0, 0, 540, 20};
    FillRect(dc, &r, background);
    for (int i = 0; i < 32; i++) {
        RECT tile = {15 * i, 3, 15 * i + 12, 17};
        SetDCBrushColor(dc, i < pct * 32 / 100 ? LIME : RGB(70, 80, 94));
        FillRect(dc, &tile, GetStockObject(DC_BRUSH));
    }
    WCHAR value[8];
    swprintf(value, 8, L"%d%%", pct);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, LIME);
    SelectObject(dc, face);
    DrawTextW(dc, value, -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    EndPaint(h, &ps);
    return 0;
}
static void pixelInit(HWND w) {
    HINSTANCE inst = GetModuleHandleW(NULL);
    background = CreateSolidBrush(DARK);
    field = CreateSolidBrush(FIELD);
    panel = LoadBitmapW(inst, MAKEINTRESOURCEW(3));
    actions = LoadBitmapW(inst, MAKEINTRESOURCEW(4));
    face = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    HICON icon = LoadIconW(inst, MAKEINTRESOURCEW(2));
    SendMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)icon);
    RECT bounds, work;
    GetWindowRect(w, &bounds);
    RECT area;
    GetClientRect(w, &area);
    int width = 704 + bounds.right - bounds.left - area.right,
        height = 632 + bounds.bottom - bounds.top - area.bottom;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    MoveWindow(w, work.left + (work.right - work.left - width) / 2,
               work.top + max(0, (work.bottom - work.top - height) / 2), width, height, FALSE);
    const int boxes[][4] = {{49, 156, 458, 180}, {521, 151, 148, 36}, {49, 229, 606, 180},
                            {53, 306, 450, 19},  {521, 297, 148, 36}, {51, 440, 604, 47},
                            {140, 515, 540, 20}, {25, 539, 655, 21},  {24, 565, 200, 48},
                            {276, 565, 152, 48}, {440, 565, 240, 48}, {117, 407, 534, 19}};
    for (int i = 0; i < 12; i++) {
        HWND h = ctl(101 + i);
        const int *p = boxes[i];
        SendMessageW(h, WM_SETFONT, (WPARAM)face, FALSE);
        MoveWindow(h, p[0], p[1], p[2], p[3], FALSE);
    }
    msg(101, CB_SETCUEBANNER, 0, L"Select a removable drive");
    msg(104, EM_SETCUEBANNER, TRUE, L"Choose a local image");
    msg(112, EM_SETCUEBANNER, TRUE, L"Expected checksum (optional)");
    msg(112, EM_SETLIMITTEXT, 131, 0);
    label(106, L"Image details and checksums appear here.");
    MoveWindow(ctl(113), 332, 72, 104, 26, FALSE);
    SetWindowSubclass(ctl(107), meter, 1, 0);
}
static BOOL drawAction(DRAWITEMSTRUCT *item) {
    if (item->CtlID == 113) {
        RECT r = item->rcItem;
        FillRect(item->hDC, &r, background);
        COLORREF color = (item->itemState & ODS_DISABLED) ? RGB(100, 112, 128) : LIME;
        SetDCBrushColor(item->hDC, color);
        FrameRect(item->hDC, &r, GetStockObject(DC_BRUSH));
        SetTextColor(item->hDC, color);
        SetBkMode(item->hDC, TRANSPARENT);
        SelectObject(item->hDC, face);
        DrawTextW(item->hDC, L"LOG", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (item->itemState & (ODS_FOCUS | ODS_SELECTED)) {
            InflateRect(&r, -3, -3);
            DrawFocusRect(item->hDC, &r);
        }
        return TRUE;
    }
    if (item->CtlType == ODT_COMBOBOX) {
        WCHAR line[160] = L"Select a removable drive";
        if (item->itemID != (UINT)-1)
            SendMessageW(item->hwndItem, CB_GETLBTEXT, item->itemID, (LPARAM)line);
        BOOL selected = item->itemState & ODS_SELECTED;
        RECT r = item->rcItem;
        SetDCBrushColor(item->hDC, selected ? RGB(23, 66, 91) : FIELD);
        FillRect(item->hDC, &r, GetStockObject(DC_BRUSH));
        r.left += 4;
        SetBkMode(item->hDC, TRANSPARENT);
        SetTextColor(item->hDC, item->itemID == (UINT)-1 ? RGB(151, 163, 180) : PAPER);
        DrawTextW(item->hDC, line, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        if (item->itemState & ODS_FOCUS)
            DrawFocusRect(item->hDC, &r);
        return TRUE;
    }
    int y;
    switch (item->CtlID) {
    case 102:
        y = 0;
        break;
    case 105:
        y = 120;
        break;
    case 109:
        y = 240;
        break;
    case 110:
        y = 384;
        break;
    case 111:
        y = 528;
        break;
    default:
        return FALSE;
    }
    RECT r = item->rcItem;
    int frame = item->itemState & ODS_DISABLED ? 2 : item->itemState & ODS_SELECTED ? 1 : 0;
    blit(item->hDC, actions, y + frame * (y < 240 ? 40 : 48), r.right, r.bottom);
    if (item->itemState & ODS_FOCUS) {
        InflateRect(&r, -5, -5);
        DrawFocusRect(item->hDC, &r);
    }
    return TRUE;
}
