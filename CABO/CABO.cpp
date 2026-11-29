#include <Windows.h>
#include <string>
#include "DebugConsole.h"
#include "resource.h"
#include "Game.h"
#include "Image.h"

DebugConsole console("debug.log");
Game game(&console, 1);
Image images(GetModuleHandleW(nullptr), IDR_CABO_IMAGE_BASE, IDR_CABO_IMAGE_COUNT);

std::wstring Text(UINT id) {
    HMODULE exe = GetModuleHandleW(nullptr);
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(6), MAKEINTRESOURCEW(id / 16 + 1), GetThreadUILanguage());
    const WORD* p = static_cast<const WORD*>(LockResource(LoadResource(exe, res)));
    for (UINT i = 0; i < id % 16; ++i) p += *p + 1;
    return std::wstring(reinterpret_cast<const wchar_t*>(p + 1), *p);
}

constexpr int GAME_WIDTH = 960;
constexpr int GAME_HEIGHT = 480;
bool flipped = false;
bool resizing = false;

void UpdateLanguage(HWND hwnd) {
    HMODULE exe = GetModuleHandleW(nullptr);
    WORD lang = GetThreadUILanguage();
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(4), MAKEINTRESOURCEW(IDR_CABO_MENU), lang);
    HMENU hMenu = LoadMenuIndirectW(static_cast<const MENUTEMPLATEW*>(LockResource(LoadResource(exe, res))));
    HMENU oldMenu = GetMenu(hwnd);
    SetMenu(hwnd, hMenu);
    if (oldMenu) DestroyMenu(oldMenu);
    HMENU hLanguageMenu = GetSubMenu(hMenu, 0);
    CheckMenuItem(hLanguageMenu, IDM_CHINESE, MF_BYCOMMAND | (lang == MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED) ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hLanguageMenu, IDM_ENGLISH, MF_BYCOMMAND | (lang == MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US) ? MF_CHECKED : MF_UNCHECKED));
    SetWindowTextW(hwnd, Text(IDS_APP_TITLE).c_str());
    DrawMenuBar(hwnd);
    InvalidateRect(hwnd, nullptr, TRUE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_CHINESE:
            SetThreadUILanguage(MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED));
            UpdateLanguage(hwnd);
            return 0;
        case IDM_ENGLISH:
            SetThreadUILanguage(MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US));
            UpdateLanguage(hwnd);
            return 0;
        case IDM_FLIP:
            flipped = !flipped;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case IDM_HELP: {
            wchar_t title[32];
            GetMenuStringW(GetMenu(hwnd), IDM_HELP, title, 32, MF_BYCOMMAND);
            MessageBoxExW(hwnd, Text(IDS_HELP).c_str(), title, MB_OK, GetThreadUILanguage());
            return 0;
        }
        }
        break;
    case WM_ENTERSIZEMOVE:
        resizing = true;
        return 0;
    case WM_EXITSIZEMOVE:
        resizing = false;
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    case WM_SIZE:
        if (!resizing && wParam != SIZE_MINIMIZED)
            InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        if (resizing) {
            EndPaint(hwnd, &ps);
            return 0;
        }
        images.BeginDraw(hwnd, hdc, flipped);
        images.Draw(IDR_CABO_COVER, { 0.0f, 0.0f }, { 0.5f, 1.0f });
        for (int i = 0; i < 19; ++i) {
            int col = i % 5;
            int row = i / 5;
            float x = 490.0f + col * 94;
            float y = 10.0f + row * 115;
            images.Draw(
                IDR_CABO_IMAGE_BASE + i,
                { x / GAME_WIDTH, y / GAME_HEIGHT },
                { (x + 90.0f) / GAME_WIDTH, (y + 110.0f) / GAME_HEIGHT }
            );
        }
        images.EndDraw();
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, PSTR lpCmdLine, int nCmdShow) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_CABO_ICON));
    wc.lpszClassName = L"CABO";
    RegisterClassW(&wc);
    constexpr DWORD dwStyle = WS_OVERLAPPEDWINDOW;
    HWND hwnd = CreateWindowExW(0, L"CABO", Text(IDS_APP_TITLE).c_str(), dwStyle, CW_USEDEFAULT, CW_USEDEFAULT,
        CW_USEDEFAULT, CW_USEDEFAULT, nullptr, nullptr, hInstance, nullptr);
    UpdateLanguage(hwnd);
    ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}