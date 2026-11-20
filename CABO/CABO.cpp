#include <Windows.h>
#include <objbase.h>
#include <gdiplus.h>
#include "DebugConsole.h"
#include "resource.h"
#include "Game.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

DebugConsole console("debug.log");
Game game(&console);
Gdiplus::Image* images[20]{};
IStream* imageStreams[20]{};
ULONG_PTR gdiplusToken{};

enum class Language {
    Chinese,
    English
};
Language language = Language::Chinese;
const wchar_t* Text(const wchar_t* chinese, const wchar_t* english) {
    return language == Language::Chinese ? chinese : english;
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

void LoadImageResources(HINSTANCE hInstance) {
    Gdiplus::GdiplusStartupInput input{};
    Gdiplus::GdiplusStartup(&gdiplusToken, &input, nullptr);
    for (int i = 0; i < 20; ++i) {
        HRSRC resource = FindResourceW(hInstance, MAKEINTRESOURCEW(IDR_CABO_IMAGE_BASE + i), MAKEINTRESOURCEW(10));
        HGLOBAL loadedResource = LoadResource(hInstance, resource);
        DWORD size = SizeofResource(hInstance, resource);
        const void* data = LockResource(loadedResource);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
        void* buffer = GlobalLock(memory);
        CopyMemory(buffer, data, size);
        GlobalUnlock(memory);
        CreateStreamOnHGlobal(memory, TRUE, &imageStreams[i]);
        images[i] = Gdiplus::Image::FromStream(imageStreams[i]);
    }
}

void ReleaseImageResources() {
    for (int i = 0; i < 20; ++i) {
        delete images[i];
        imageStreams[i]->Release();
    }
    Gdiplus::GdiplusShutdown(gdiplusToken);
}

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
    ModifyMenuW(hMenu, 1, MF_BYPOSITION | MF_STRING | MF_POPUP, reinterpret_cast<UINT_PTR>(hScaleMenu), Text(L"窗口尺寸", L"Window Size"));
    ModifyMenuW(hScaleMenu, ID_SMALL, MF_BYCOMMAND | MF_STRING, ID_SMALL, Text(L"小 (960×480)", L"Small (960×480)"));
    ModifyMenuW(hScaleMenu, ID_LARGE, MF_BYCOMMAND | MF_STRING, ID_LARGE, Text(L"大 (1920×960)", L"Large (1920×960)"));
    ModifyMenuW(hMenu, ID_FLIP, MF_BYCOMMAND | MF_STRING, ID_FLIP, Text(L"翻转", L"Flip"));
    ModifyMenuW(hMenu, ID_HELP, MF_BYCOMMAND | MF_STRING, ID_HELP, Text(L"帮助", L"Help"));
    CheckMenuItem(hLanguageMenu, ID_CHINESE, MF_BYCOMMAND | (language == Language::Chinese ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(hLanguageMenu, ID_ENGLISH, MF_BYCOMMAND | (language == Language::English ? MF_CHECKED : MF_UNCHECKED));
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
                Text(
                    L"这是一个支持2-4人的卡牌游戏。\n\n"
                    L"每轮开始时，每位玩家获得4张牌，并可以查看其中2张。\n\n"
                    L"玩家需要通过换牌，尽可能降低自己手牌的数字总和。\n\n"
                    L"每回合，玩家可以从牌堆或弃牌堆抽取一张牌，"
                    L"也可以选择喊CABO，结束自己的回合。\n\n"
                    L"玩家可以用抽取的牌交换自己任意数量的手牌，"
                    L"但所有被交换的牌必须具有相同的数字。"
                    L"如果交换失败，所有被交换的牌将放回原位并保持正面朝上，"
                    L"玩家还必须保留抽取的牌。\n\n"
                    L"从弃牌堆获得的牌必须保持正面朝上。\n\n"
                    L"从牌堆抽取的特殊牌可以弃置并发动以下技能：\n"
                    L"7、8：查看自己的一张手牌。\n"
                    L"9、10：查看其他玩家的一张手牌。\n"
                    L"11、12：与其他玩家交换一张手牌。\n\n"
                    L"当一名玩家喊出CABO后，其他玩家各有最后一个回合，"
                    L"随后进行计分。如果牌堆耗尽，本轮也将结束并计分。\n\n"
                    L"没有喊CABO的玩家，得分为自己手牌数字的总和。\n\n"
                    L"对于喊CABO的玩家，如果其手牌总和是所有玩家中最低的"
                    L"（允许并列），则得0分；否则，得分为手牌总和加10分。\n\n"
                    L"每轮结算时，如果一名玩家恰好持有两张12和两张13，"
                    L"且没有其他手牌，则该玩家得0分，其他所有玩家各得50分。\n\n"
                    L"如果一名玩家的累计得分恰好达到100分，"
                    L"则自动重置为50分，每名玩家每局游戏仅限一次。\n\n"
                    L"当至少一名玩家的累计得分超过100分时，游戏结束。\n\n"
                    L"累计得分最低的玩家获胜。"
                    L"如果两名或更多玩家的累计得分并列最低，"
                    L"则比较他们最后一轮的得分。"
                    L"如果最后一轮得分仍然相同，则共同获胜。",
                    L"This is a card game for 2-4 players.\n\n"
                    L"At the beginning of each round, every player receives 4 cards "
                    L"and may look at 2 of them.\n\n"
                    L"Players try to minimize the total value of their cards "
                    L"by exchanging cards.\n\n"
                    L"On each turn, a player may draw a card from the draw pile "
                    L"or discard pile, or call CABO instead.\n\n"
                    L"Players may exchange any number of their cards for the drawn card, "
                    L"but all exchanged cards must have the same value. "
                    L"If the exchange fails, all selected cards are returned to their "
                    L"original positions face up, and the drawn card must be kept.\n\n"
                    L"Cards taken from the discard pile must remain face up.\n\n"
                    L"Special cards drawn from the draw pile may be discarded "
                    L"to activate the following abilities:\n"
                    L"7, 8: Peek at one of your own cards.\n"
                    L"9, 10: Spy on one card belonging to another player.\n"
                    L"11, 12: Swap one card with another player.\n\n"
                    L"When a player calls CABO, each other player takes one final turn "
                    L"before scoring. If the draw pile is depleted, "
                    L"the round also ends and scores are calculated.\n\n"
                    L"Players who did not call CABO score the sum of their cards.\n\n"
                    L"If the player who called CABO has the lowest card total "
                    L"(including ties), they score 0 points. "
                    L"Otherwise, they score their card total plus 10 points.\n\n"
                    L"At the end of a round, if a player has exactly two 12s "
                    L"and two 13s, with no other cards, that player scores 0 points "
                    L"and every other player scores 50 points.\n\n"
                    L"If a player's cumulative score reaches exactly 100 points, "
                    L"it is automatically reset to 50 points. "
                    L"This may happen only once per player per game.\n\n"
                    L"The game ends when at least one player's cumulative score "
                    L"exceeds 100 points.\n\n"
                    L"The player with the lowest cumulative score wins. "
                    L"If two or more players are tied for the lowest total score, "
                    L"the player with the lowest score in the final round wins. "
                    L"If they are still tied, they share the victory."
                ),
                Text(L"帮助", L"Help"),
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
            graphics.DrawImage(images[IDR_CABO_COVER - IDR_CABO_IMAGE_BASE], 0.0f, 0.0f, 480.0f, 480.0f);
            for (int i = 0; i < 19; ++i) {
                int col = i % 5;
                int row = i / 5;

                graphics.DrawImage(
                    images[i],
                    490.0f + col * 94,
                    10.0f + row * 115,
                    90.0f,
                    110.0f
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
    LoadImageResources(hInstance);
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
    AppendMenuW(hLanguageMenu, MF_STRING, ID_CHINESE, L"中文");
    AppendMenuW(hLanguageMenu, MF_STRING, ID_ENGLISH, L"English");
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hLanguageMenu), L"语言 / Language");
    HMENU hScaleMenu = CreatePopupMenu();
    AppendMenuW(hScaleMenu, MF_STRING, ID_SMALL, Text(L"小 (960×480)", L"Small (960×480)"));
    AppendMenuW(hScaleMenu, MF_STRING, ID_LARGE, Text(L"大 (1920×960)", L"Large (1920×960)"));
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hScaleMenu), Text(L"窗口尺寸", L"Window Size"));
    AppendMenuW(hMenu, MF_STRING, ID_FLIP, Text(L"翻转", L"Flip"));
    AppendMenuW(hMenu, MF_STRING, ID_HELP, Text(L"帮助", L"Help"));
    HWND hwnd = CreateWindowExW(
        0, L"CABO", L"CABO",
        dwStyle,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left,
        rect.bottom - rect.top,
        nullptr, hMenu, hInstance, nullptr
    );
    UpdateLanguage(hwnd);
    UpdateWindowSize(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ReleaseImageResources();
    return 0;
}
