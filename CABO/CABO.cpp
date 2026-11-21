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

enum class Language {
    Chinese,
    English
};
Language language = Language::Chinese;
std::wstring Text(UINT id) {
    HMODULE exe = GetModuleHandleW(nullptr);
    WORD lang = language == Language::Chinese ? MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED) : MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(6), MAKEINTRESOURCEW(id / 16 + 1), lang);
    const WORD* p = static_cast<const WORD*>(LockResource(LoadResource(exe, res)));
    for (UINT i = 0; i < id % 16; ++i) p += *p + 1;
    return std::wstring(reinterpret_cast<const wchar_t*>(p + 1), *p);
}

constexpr UINT ID_CHINESE = 1001;
constexpr UINT ID_ENGLISH = 1002;
constexpr UINT ID_SMALL = 1003;
constexpr UINT ID_LARGE = 1004;
constexpr UINT ID_FLIP = 1005;
constexpr UINT ID_HELP = 1006;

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
    CheckMenuItem(hScaleMenu, ID_SMALL, MF_BYCOMMAND | (enlarged ? MF_UNCHECKED : MF_CHECKED));
    CheckMenuItem(hScaleMenu, ID_LARGE, MF_BYCOMMAND | (enlarged ? MF_CHECKED : MF_UNCHECKED));
    InvalidateRect(hwnd, nullptr, TRUE);
}

void UpdateLanguage(HWND hwnd) {
    HMENU hMenu = GetMenu(hwnd);
    HMENU hLanguageMenu = GetSubMenu(hMenu, 0);
    HMENU hScaleMenu = GetSubMenu(hMenu, 1);
    ModifyMenuW(hMenu, 0, MF_BYPOSITION | MF_STRING | MF_POPUP, reinterpret_cast<UINT_PTR>(hLanguageMenu), Text(IDS_MENU_LANGUAGE).c_str());
    ModifyMenuW(hMenu, 1, MF_BYPOSITION | MF_STRING | MF_POPUP, reinterpret_cast<UINT_PTR>(hScaleMenu), Text(IDS_MENU_WINDOW_SIZE).c_str());
    ModifyMenuW(hLanguageMenu, ID_CHINESE, MF_BYCOMMAND | MF_STRING, ID_CHINESE, Text(IDS_LANGUAGE_CHINESE).c_str());
    ModifyMenuW(hLanguageMenu, ID_ENGLISH, MF_BYCOMMAND | MF_STRING, ID_ENGLISH, Text(IDS_LANGUAGE_ENGLISH).c_str());
    ModifyMenuW(hScaleMenu, ID_SMALL, MF_BYCOMMAND | MF_STRING, ID_SMALL, Text(IDS_MENU_SMALL).c_str());
    ModifyMenuW(hScaleMenu, ID_LARGE, MF_BYCOMMAND | MF_STRING, ID_LARGE, Text(IDS_MENU_LARGE).c_str());
    ModifyMenuW(hMenu, ID_FLIP, MF_BYCOMMAND | MF_STRING, ID_FLIP, Text(IDS_MENU_FLIP).c_str());
    ModifyMenuW(hMenu, ID_HELP, MF_BYCOMMAND | MF_STRING, ID_HELP, Text(IDS_MENU_HELP).c_str());
    CheckMenuItem(hLanguageMenu, ID_CHINESE, MF_BYCOMMAND | (language == Language::Chinese ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hLanguageMenu, ID_ENGLISH, MF_BYCOMMAND | (language == Language::English ? MF_CHECKED : MF_UNCHECKED));
    SetWindowTextW(hwnd, Text(IDS_APP_TITLE).c_str());
    DrawMenuBar(hwnd);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case ID_CHINESE:
            language = Language::Chinese;
            UpdateLanguage(hwnd);
            return 0;
        case ID_ENGLISH:
            language = Language::English;
            UpdateLanguage(hwnd);
            return 0;
        case ID_SMALL:
            enlarged = false;
            UpdateWindowSize(hwnd);
            return 0;
        case ID_LARGE:
            enlarged = true;
            UpdateWindowSize(hwnd);
            return 0;
        case ID_FLIP:
            flipped = !flipped;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case ID_HELP:
            MessageBoxW(
                hwnd,
                Text(IDS_HELP_CONTENT).c_str(),
                Text(IDS_MENU_HELP).c_str(),
                MB_OK
            );
            return 0;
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
    HMENU hMenu = CreateMenu();
    HMENU hLanguageMenu = CreatePopupMenu();
    AppendMenuW(hLanguageMenu, MF_STRING, ID_CHINESE, Text(IDS_LANGUAGE_CHINESE).c_str());
    AppendMenuW(hLanguageMenu, MF_STRING, ID_ENGLISH, Text(IDS_LANGUAGE_ENGLISH).c_str());
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hLanguageMenu), Text(IDS_MENU_LANGUAGE).c_str());
    HMENU hScaleMenu = CreatePopupMenu();
    AppendMenuW(hScaleMenu, MF_STRING, ID_SMALL, Text(IDS_MENU_SMALL).c_str());
    AppendMenuW(hScaleMenu, MF_STRING, ID_LARGE, Text(IDS_MENU_LARGE).c_str());
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hScaleMenu), Text(IDS_MENU_WINDOW_SIZE).c_str());
    AppendMenuW(hMenu, MF_STRING, ID_FLIP, Text(IDS_MENU_FLIP).c_str());
    AppendMenuW(hMenu, MF_STRING, ID_HELP, Text(IDS_MENU_HELP).c_str());
    HWND hwnd = CreateWindowExW(0, L"CABO", Text(IDS_APP_TITLE).c_str(), dwStyle, CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top, nullptr, hMenu, hInstance, nullptr);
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
