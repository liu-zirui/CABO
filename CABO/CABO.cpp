#include <Windows.h>
#include <gdiplus.h>
#include <string>
#include "DebugConsole.h"
#include "resource.h"
#include "Game.h"
#include "Image.h"

DebugConsole console("debug.log");
Game game(&console);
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
bool enlarged = false;

void UpdateWindowSize(HWND hwnd) {
    int scale = enlarged ? 2 : 1;
    RECT rect{0, 0, GAME_WIDTH * scale, GAME_HEIGHT * scale};
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    AdjustWindowRectEx(&rect, style, TRUE, exStyle);
    SetWindowPos(
        hwnd,
        nullptr,
        0, 0,
        rect.right - rect.left,
        rect.bottom - rect.top,
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE
    );
    HMENU hScaleMenu = GetSubMenu(GetMenu(hwnd), 1);
    CheckMenuItem(hScaleMenu, IDM_SMALL, MF_BYCOMMAND | (enlarged ? MF_UNCHECKED : MF_CHECKED));
    CheckMenuItem(hScaleMenu, IDM_LARGE, MF_BYCOMMAND | (enlarged ? MF_CHECKED : MF_UNCHECKED));
    InvalidateRect(hwnd, nullptr, TRUE);
}

void UpdateLanguage(HWND hwnd) {
    HMODULE exe = GetModuleHandleW(nullptr);
    WORD lang = GetThreadUILanguage();
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(4), MAKEINTRESOURCEW(IDR_CABO_MENU), lang);
    HMENU hMenu = LoadMenuIndirectW(static_cast<const MENUTEMPLATEW*>(LockResource(LoadResource(exe, res))));
    HMENU oldMenu = GetMenu(hwnd);
    SetMenu(hwnd, hMenu);
    if (oldMenu) DestroyMenu(oldMenu);
    HMENU hLanguageMenu = GetSubMenu(hMenu, 0);
    HMENU hScaleMenu = GetSubMenu(hMenu, 1);
    CheckMenuItem(hLanguageMenu, IDM_CHINESE, MF_BYCOMMAND | (lang == MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED) ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hLanguageMenu, IDM_ENGLISH, MF_BYCOMMAND | (lang == MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US) ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hScaleMenu, IDM_SMALL, MF_BYCOMMAND | (enlarged ? MF_UNCHECKED : MF_CHECKED));
    CheckMenuItem(hScaleMenu, IDM_LARGE, MF_BYCOMMAND | (enlarged ? MF_CHECKED : MF_UNCHECKED));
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
        case IDM_SMALL:
            enlarged = false;
            UpdateWindowSize(hwnd);
            return 0;
        case IDM_LARGE:
            enlarged = true;
            UpdateWindowSize(hwnd);
            return 0;
        case IDM_FLIP:
            flipped = !flipped;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case IDM_HELP:
            {
                wchar_t title[32];
                GetMenuStringW(GetMenu(hwnd), IDM_HELP, title, 32, MF_BYCOMMAND);
                MessageBoxExW(hwnd, Text(IDS_HELP).c_str(), title, MB_OK, GetThreadUILanguage());
                return 0;
            }
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        {
            Gdiplus::Graphics graphics(hdc);
            graphics.SetPageUnit(Gdiplus::UnitPixel);
            graphics.Clear(Gdiplus::Color(255, 24, 39, 59));
            Gdiplus::REAL scale = enlarged ? 2.0f : 1.0f;
            Gdiplus::Matrix transform(
                flipped ? -scale : scale, 0.0f,
                0.0f, flipped ? -scale : scale,
                flipped ? GAME_WIDTH * scale : 0.0f,
                flipped ? GAME_HEIGHT * scale : 0.0f
            );
            graphics.SetTransform(&transform);
            graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            graphics.DrawImage(
                images[IDR_CABO_COVER - IDR_CABO_IMAGE_BASE],
                0.0f, 0.0f, 480.0f, 480.0f
            );
            for (int i = 0; i < 19; ++i) {
                int col = i % 5;
                int row = i / 5;

                graphics.DrawImage(
                    images[i],
                    490.0f + col * 94,
                    10.0f + row * 115,
                    90.0f, 110.0f
                );
            }
        }
        console.Log("WM_PAINT, flipped: ", flipped, ", enlarged: ", enlarged);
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
    constexpr DWORD dwStyle = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{ 0, 0, GAME_WIDTH, GAME_HEIGHT };
    AdjustWindowRect(&rect, dwStyle, TRUE);
    HWND hwnd = CreateWindowExW(0, L"CABO", Text(IDS_APP_TITLE).c_str(), dwStyle, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, hInstance, nullptr);
    UpdateLanguage(hwnd);
    UpdateWindowSize(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
