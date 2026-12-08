#include "Server.h"
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <cwctype>

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Comctl32.lib")
#include "resource.h"
#include "Image.h"

DebugConsole console("debug-" + std::to_string(GetCurrentProcessId()) + ".log");
Image images(GetModuleHandleW(nullptr), IDR_CABO_IMAGE_BASE, IDR_CABO_IMAGE_COUNT);

#define CTRL_USERNAME 1000
#define CTRL_ROOM_CODE 1001
#define CTRL_IP 1002
#define CTRL_HOST 1003
#define CTRL_GUEST 1004
#define CTRL_ADD_AI 1005
#define CTRL_START 1006
#define CTRL_MAIN_MENU 1007
#define CTRL_NEXT_ROUND 1008
#define CTRL_ACTION 1010
#define CTRL_SCROLL 1020
#define CTRL_LOBBY_PLAYER 1030

enum class Page { MainMenu, Lobby, Gameplay, RoundResults, Results };
Page page = Page::MainMenu;
GameView view;
HWND hUsername, hRoomCode, hIP, hHost, hGuest, hAddAI, hStart, hMainMenu, hNextRound;
HWND hAction[3], hScroll[4], hLobbyPlayer[4];
HFONT uiFont = nullptr, detailFont = nullptr;
int fontSize = 0, detailSize = 0;
bool hint[3] = { true, true, true };
int editOffset[3]{};
int editDrag = -1, editAnchor = 0;
int scrollDrag[4] = { -1, -1, -1, -1 };
int scrollHold[4]{};
constexpr UINT_PTR TIMER_FLIP_SCROLL = 0xCAB0;
const wchar_t* const hints[3] = { L"name", L"code", L"localhost" };
bool dedicatedReady = false, backgroundHost = false;
constexpr UINT_PTR TIMER_CONNECT = 10;
SOCKET clientSocket = INVALID_SOCKET;
std::string incoming, outgoing, username, roomCode;
std::wstring roomIP, status;
bool hosting = false, serverStarting = false, connecting = false, connected = false, pending = false, flipped = false;
int width = 1, height = 1, scroll[4]{};
std::vector<int> selected;
int target = -1, other = -1;
LANGID language = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);

std::wstring Text(UINT id) {
    HMODULE exe = GetModuleHandleW(nullptr);
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(6), MAKEINTRESOURCEW(id / 16 + 1), language);
    if (!res) return {};
    const WORD* p = static_cast<const WORD*>(LockResource(LoadResource(exe, res)));
    for (UINT i = 0; i < id % 16; ++i) p += *p + 1;
    return std::wstring(reinterpret_cast<const wchar_t*>(p + 1), *p);
}

std::wstring Wide(const std::string& value) {
    if (value.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    std::wstring result(n, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), n);
    return result;
}

std::string Narrow(const std::wstring& value) {
    if (value.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), n, nullptr, nullptr);
    return result;
}

std::wstring GetText(HWND hwnd) {
    int n = GetWindowTextLengthW(hwnd);
    std::wstring result(n + 1, L'\0');
    result.resize(GetWindowTextW(hwnd, result.data(), n + 1));
    return result;
}

std::wstring EventText(const GameEvent& event) {
    if (event.type == EventType::None || event.type == EventType::Takeover) return L"-";
    bool chinese = PRIMARYLANGID(language) == LANG_CHINESE;
    std::wstring text = Text(IDS_EVENT_DRAW_DECK + static_cast<int>(event.type) - 1);
    auto number = [](int i) { return L"#" + std::to_wstring(i + 1); };
    std::wstring who = Wide(event.target_name);
    switch (event.type) {
    case EventType::Exchange:
    case EventType::ExchangeFailed:
    {
        for (size_t i = 0; i < event.indices.size(); ++i) text += (i == 0 ? L" " : chinese ? L"、" : L", ") + number(event.indices[i]);
        break;
    }
    case EventType::Peek:
    {
        text += L" " + number(event.own);
        break;
    }
    case EventType::Spy:
    {
        text += chinese ? L" " + who + L" 的 " + number(event.other) : L" " + who + L"'s " + number(event.other);
        break;
    }
    case EventType::Swap:
    {
        text = chinese ? L"将自己的 " + number(event.own) + L" 与 " + who + L" 的 " + number(event.other) + L" 交换"
            : L"Swapped own " + number(event.own) + L" with " + who + L"'s " + number(event.other);
        break;
    }
    default:
    {
        break;
    }
    }
    return text;
}

RECT Rect(float x, float y, float w, float h) {
    return { static_cast<LONG>(x * width), static_cast<LONG>(y * height), static_cast<LONG>((x + w) * width), static_cast<LONG>((y + h) * height) };
}

RECT ScreenRect(RECT r) {
    if (!flipped) return r;
    return { width - r.right, height - r.bottom, width - r.left, height - r.top };
}

RECT PlayerRect(int p) {
    return Rect(0.5f + p % 2 * 0.25f, p / 2 * 0.5f, 0.25f, 0.5f);
}

RECT HandRect(int p, int slot) {
    return Rect(0.515f + p % 2 * 0.25f + slot / 2 * 0.078f, 0.165f + p / 2 * 0.5f + slot % 2 * 0.145f, 0.064f, 0.108f);
}

RECT EventRect(int p) { return Rect(0.51f + p % 2 * 0.25f, p / 2 * 0.5f + 0.083f, 0.23f, 0.078f); }
RECT EditRect(int i) { return Rect(0.72f, 0.04f + (i == 2 ? 4 : i) * 0.18f, 0.26f, 0.14f); }

RECT DeckRect() { return Rect(0.055f, 0.10f, 0.14f, 0.30f); }
RECT DiscardRect() { return Rect(0.305f, 0.10f, 0.14f, 0.30f); }
RECT BufferRect(int i, int n) { return n == 1 ? Rect(0.055f, 0.60f, 0.14f, 0.30f) : Rect(0.012f + i * 0.118f, 0.65f, 0.108f, 0.23f); }

void Place(HWND hwnd, RECT r, bool show) {
    r = ScreenRect(r);
    MoveWindow(hwnd, r.left, r.top, r.right - r.left, r.bottom - r.top, TRUE);
    ShowWindow(hwnd, show ? SW_SHOW : SW_HIDE);
}

bool MyTurn() { return page == Page::Gameplay && view.phase == Phase::Playing && view.current == view.viewer && !pending; }

Action BuildAction(int button) {
    Action a;
    if (!MyTurn()) return a;
    if (view.reveal_pending) {
        if (button == 0) a.type = ActionType::Continue;
    }
    else if (!view.draw_pending) {
        if (button == 0 && view.deck_count) a.type = ActionType::DrawDeck;
        if (button == 1 && view.discard_count) a.type = ActionType::DrawDiscard;
        if (button == 2 && view.cabo == -1) a.type = ActionType::CallCABO;
    }
    else {
        if (button == 0 && !selected.empty() && target == -1) {
            a.type = ActionType::Exchange;
            a.indices = selected;
        }
        if (button == 1) a.type = ActionType::Discard;
        if (button == 2 && view.from_deck) {
            int value = view.drawn_value;
            if ((value == 7 || value == 8) && selected.size() == 1 && target == -1) {
                a.type = ActionType::Peek;
                a.own = selected[0];
            }
            if ((value == 9 || value == 10) && selected.empty() && target != -1) {
                a.type = ActionType::Spy;
                a.target = target;
                a.other = other;
            }
            if ((value == 11 || value == 12) && selected.size() == 1 && target != -1) {
                a.type = ActionType::Swap;
                a.own = selected[0];
                a.target = target;
                a.other = other;
            }
        }
    }
    return a;
}

void UpdateActions() {
    bool revealing = view.reveal_pending && view.current == view.viewer;
    bool drawing = view.draw_pending && view.current == view.viewer;
    UINT ability = IDS_ABILITY;
    if (drawing && view.from_deck) {
        if (view.drawn_value == 7 || view.drawn_value == 8) ability = IDS_PEEK;
        if (view.drawn_value == 9 || view.drawn_value == 10) ability = IDS_SPY;
        if (view.drawn_value == 11 || view.drawn_value == 12) ability = IDS_SWAP;
    }
    SetWindowTextW(hAction[0], Text(revealing ? IDS_CONTINUE : drawing ? IDS_EXCHANGE : IDS_DRAW_DECK).c_str());
    SetWindowTextW(hAction[1], Text(drawing ? IDS_DISCARD : IDS_DRAW_DISCARD).c_str());
    SetWindowTextW(hAction[2], Text(drawing ? ability : IDS_CALL_CABO).c_str());
    for (int i = 0; i < 3; ++i) EnableWindow(hAction[i], BuildAction(i).type != ActionType::None);
}

void UpdateScroll(int p) {
    int columns = p < static_cast<int>(view.players.size()) ? (static_cast<int>(view.players[p].hand.size()) + 1) / 2 : 0;
    scroll[p] = std::clamp(scroll[p], 0, std::max(0, columns - 3));
    SCROLLINFO info{};
    info.cbSize = sizeof(info);
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMax = std::max(0, columns - 1);
    info.nPage = 3;
    info.nPos = scroll[p];
    SetScrollInfo(hScroll[p], SB_CTL, &info, TRUE);
    ShowWindow(hScroll[p], (page == Page::Gameplay || page == Page::RoundResults || page == Page::Results) && columns > 3 ? SW_SHOW : SW_HIDE);
    if (flipped) InvalidateRect(hScroll[p], nullptr, FALSE);
}

bool LobbyPlayerButton(int i) {
    return page == Page::Lobby && view.viewer >= 0 && i >= 0 && i < static_cast<int>(view.players.size()) &&
        (i == view.viewer || view.viewer == view.owner);
}

void Layout(HWND hwnd) {
    if (!hUsername) return;
    RECT r{};
    GetClientRect(hwnd, &r);
    width = std::max(1L, r.right);
    height = std::max(1L, r.bottom);
    bool showHands = page == Page::Gameplay || page == Page::RoundResults || page == Page::Results;
    int size = std::max(12, static_cast<int>(std::min(width / (showHands ? 60.0 : 37.0), height / (showHands ? 35.0 : 21.0))));
    int small = std::max(10, static_cast<int>(std::min(width / 77.0, height / 46.0)));
    if (size != fontSize || small != detailSize) {
        auto font = [](int n) {
            return CreateFontW(-n, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            };
        HFONT old = uiFont, oldDetail = detailFont;
        uiFont = font(size);
        detailFont = font(small);
        fontSize = size;
        detailSize = small;
        HWND controls[] = { hUsername, hRoomCode, hIP, hHost, hGuest, hAddAI, hStart, hMainMenu, hNextRound, hAction[0], hAction[1], hAction[2] };
        for (HWND child : controls) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
        for (HWND child : hLobbyPlayer) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(detailFont), TRUE);
        if (old) DeleteObject(old);
        if (oldDetail) DeleteObject(oldDetail);
    }
    bool main = page == Page::MainMenu;
    bool lobby = page == Page::Lobby;
    bool gameplay = page == Page::Gameplay;
    bool roundResults = page == Page::RoundResults;
    bool preparing = gameplay && view.phase == Phase::RoundPreparation;
    bool owner = view.viewer == view.owner && view.viewer >= 0;
    HWND edits[] = { hUsername, hRoomCode, hIP };
    for (int i = 0; i < 3; ++i) {
        RECT r = EditRect(i);
        int h = fontSize + 6;
        int middle = (r.top + r.bottom) / 2;
        r.top = middle - h / 2;
        r.bottom = r.top + h;
        r.left += 3;
        r.right -= 3;
        if (flipped && main) {
            // Keep the real EDIT focused and functional, but outside the visible client area.
            MoveWindow(edits[i], -width - (r.right - r.left) - 16, r.top,
                r.right - r.left, r.bottom - r.top, FALSE);
            ShowWindow(edits[i], SW_SHOW);
        }
        else Place(edits[i], r, main);
    }
    Place(hHost, Rect(0.52f, 0.40f, 0.46f, 0.14f), main);
    Place(hGuest, Rect(0.52f, 0.58f, 0.46f, 0.14f), main);
    EnableWindow(hHost, !connecting && !connected && !serverStarting);
    EnableWindow(hGuest, !connecting && !connected && !serverStarting);
    Place(hAddAI, Rect(0.05f, 0.82f, 0.42f, 0.13f), lobby && owner);
    Place(hStart, Rect(0.53f, 0.82f, 0.42f, 0.13f), lobby && owner);
    EnableWindow(hAddAI, view.players.size() < 4);
    EnableWindow(hStart, view.players.size() >= 2);
    for (int i = 0; i < 4; ++i) {
        bool show = LobbyPlayerButton(i);
        SetWindowTextW(hLobbyPlayer[i], Text(i == view.viewer ? IDS_LEAVE_ROOM : IDS_REMOVE_PLAYER).c_str());
        Place(hLobbyPlayer[i], Rect(0.77f, 0.12f + i * 0.16f, 0.18f, 0.14f), show);
        EnableWindow(hLobbyPlayer[i], show && connected);
    }
    Place(hMainMenu, Rect(0.05f, 0.82f, 0.42f, 0.12f), page == Page::Results);
    SendMessageW(hNextRound, WM_SETFONT, reinterpret_cast<WPARAM>(preparing ? detailFont : uiFont), TRUE);
    Place(hNextRound, preparing ? Rect(0.265f, 0.69f, 0.22f, 0.09f) : Rect(0.05f, 0.82f, 0.42f, 0.12f), roundResults || preparing);
    SetWindowTextW(hNextRound, Text(view.viewer_ready || pending ? IDS_WAITING_NEXT_ROUND : preparing ? IDS_READY : IDS_NEXT_ROUND).c_str());
    EnableWindow(hNextRound, (roundResults || preparing) && connected && !view.viewer_ready && !pending && view.viewer >= 0 && view.viewer < static_cast<int>(view.players.size()) && !view.players[view.viewer].is_AI);
    for (int i = 0; i < 3; ++i) {
        bool show = gameplay && !preparing && !(view.reveal_pending && view.current == view.viewer && i != 0);
        Place(hAction[i], Rect(0.265f, 0.58f + i * 0.11f, 0.22f, 0.09f), show);
    }
    for (int i = 0; i < 4; ++i) {
        Place(hScroll[i], Rect(0.51f + i % 2 * 0.25f, 0.455f + i / 2 * 0.5f, 0.23f, 0.035f), false);
        UpdateScroll(i);
    }
    UpdateActions();
    InvalidateRect(hwnd, nullptr, FALSE);
}

void UpdateLanguage(HWND hwnd) {
    HMODULE exe = GetModuleHandleW(nullptr);
    HRSRC res = FindResourceExW(exe, MAKEINTRESOURCEW(4), MAKEINTRESOURCEW(IDR_CABO_MENU), language);
    if (res) {
        HMENU menu = LoadMenuIndirectW(static_cast<const MENUTEMPLATEW*>(LockResource(LoadResource(exe, res))));
        HMENU old = GetMenu(hwnd);
        SetMenu(hwnd, menu);
        if (old) DestroyMenu(old);
        CheckMenuRadioItem(GetSubMenu(menu, 0), IDM_CHINESE, IDM_ENGLISH, PRIMARYLANGID(language) == LANG_CHINESE ? IDM_CHINESE : IDM_ENGLISH, MF_BYCOMMAND);
    }
    SetWindowTextW(hHost, Text(IDS_HOST_MODE).c_str());
    SetWindowTextW(hGuest, Text(IDS_GUEST_MODE).c_str());
    SetWindowTextW(hAddAI, Text(IDS_ADD_AI).c_str());
    SetWindowTextW(hStart, Text(IDS_START_GAME).c_str());
    SetWindowTextW(hMainMenu, Text(IDS_MAIN_MENU).c_str());
    SetWindowTextW(hNextRound, Text(IDS_NEXT_ROUND).c_str());
    DrawMenuBar(hwnd);
    Layout(hwnd);
}

void CloseClient(HWND hwnd) {
    KillTimer(hwnd, TIMER_CONNECT);
    if (clientSocket != INVALID_SOCKET) CloseSocket(clientSocket, hwnd);
    clientSocket = INVALID_SOCKET;
    connecting = connected = pending = false;
    incoming.clear();
    outgoing.clear();
    MSG msg{};
    while (PeekMessageW(&msg, hwnd, WM_CLIENT_SOCKET, WM_CLIENT_SOCKET, PM_REMOVE)) {}
}

void StopHosting(HWND hwnd) {
    StopServer();
    hosting = serverStarting = false;
    MSG msg{};
    while (PeekMessageW(&msg, hwnd, WM_SERVER_READY, WM_SERVER_ERROR, PM_REMOVE)) {}
}

void MainMenu(HWND hwnd, bool stop) {
    CloseClient(hwnd);
    if (stop) StopHosting(hwnd);
    page = Page::MainMenu;
    view = {};
    selected.clear();
    target = other = -1;
    for (int& s : scroll) s = 0;
    Layout(hwnd);
}

void Disconnected(HWND hwnd) {
    if (page == Page::RoundResults || page == Page::Results) {
        CloseClient(hwnd);
        return;
    }
    bool playing = page == Page::Gameplay;
    if (status != Text(IDS_ROOM_REJECTED)) status = Text(playing || page == Page::Lobby ? IDS_CONNECTION_LOST : IDS_CONNECTION_FAILED);
    if (playing && hosting) DestroyWindow(hwnd);
    else MainMenu(hwnd, true);
}

bool SendLine(HWND hwnd, const std::string& line) {
    if (!connected || clientSocket == INVALID_SOCKET) return false;
    outgoing += line;
    if (outgoing.size() > MAX_QUEUE || !Flush(clientSocket, outgoing)) {
        Disconnected(hwnd);
        return false;
    }
    return true;
}

void ClientConnected(HWND hwnd) {
    if (connected) return;
    connecting = false;
    connected = true;
    KeepAlive(clientSocket);
    if (hosting) roomIP = GetLocalIPAddress();
    else {
        sockaddr_in address{};
        int n = sizeof(address);
        wchar_t text[INET_ADDRSTRLEN]{};
        if (getpeername(clientSocket, reinterpret_cast<sockaddr*>(&address), &n) == 0 && InetNtopW(AF_INET, &address.sin_addr, text, INET_ADDRSTRLEN)) roomIP = text;
    }
    std::ostringstream line;
    line << "JOIN " << std::quoted(roomCode) << ' ' << std::quoted(username) << '\n';
    SendLine(hwnd, line.str());
    Layout(hwnd);
}

void ConnectClient(HWND hwnd, const std::wstring& ip) {
    roomIP = ip;
    addrinfo hints{}, * result = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(Narrow(ip).c_str(), std::to_string(RoomPort(roomCode)).c_str(), &hints, &result) != 0) {
        Disconnected(hwnd);
        return;
    }
    clientSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (clientSocket == INVALID_SOCKET || WSAAsyncSelect(clientSocket, hwnd, WM_CLIENT_SOCKET, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE) == SOCKET_ERROR) {
        freeaddrinfo(result);
        Disconnected(hwnd);
        return;
    }
    connecting = true;
    int ret = connect(clientSocket, result->ai_addr, static_cast<int>(result->ai_addrlen));
    int error = ret == SOCKET_ERROR ? WSAGetLastError() : 0;
    freeaddrinfo(result);
    if (ret == 0) ClientConnected(hwnd);
    else if (error != WSAEWOULDBLOCK) Disconnected(hwnd);
    Layout(hwnd);
}

void StartSession(HWND hwnd, bool host) {
    if (connecting || connected || serverStarting) return;
    if (hosting) StopHosting(hwnd);
    username = Narrow(GetText(hUsername));
    roomCode = Narrow(GetText(hRoomCode));
    std::wstring ip = GetText(hIP);
    if (username.empty()) username = "name";
    if (roomCode.empty()) roomCode = "code";
    if (ip.empty()) ip = L"localhost";
    if (!ValidField(username) || !ValidField(roomCode)) {
        status = Text(IDS_INVALID_FIELDS);
        Layout(hwnd);
        return;
    }
    status = Text(IDS_CONNECTING);
    SetTimer(hwnd, TIMER_CONNECT, JOIN_TIMEOUT, nullptr);
    hosting = host;
    if (host) {
        serverStarting = StartServer(hwnd, roomCode, &console);
        if (!serverStarting) {
            hosting = false;
            KillTimer(hwnd, TIMER_CONNECT);
            status = Text(IDS_SERVER_FAILED);
        }
    }
    else ConnectClient(hwnd, ip);
    Layout(hwnd);
}

void ReceiveClient(HWND hwnd) {
    char buffer[4096];
    while (clientSocket != INVALID_SOCKET) {
        int n = recv(clientSocket, buffer, sizeof(buffer), 0);
        if (n <= 0) {
            if (n == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return;
            Disconnected(hwnd);
            return;
        }
        incoming.append(buffer, n);
        while (true) {
            size_t end = incoming.find('\n');
            if (end == std::string::npos) break;
            if (end > MAX_LINE) {
                Disconnected(hwnd);
                return;
            }
            std::istringstream in(incoming.substr(0, end));
            incoming.erase(0, end + 1);
            std::string type;
            in >> type;
            if (type == "VIEW") {
                GameView next;
                if (!ParseView(in, next)) {
                    Disconnected(hwnd);
                    return;
                }
                if (next.round != view.round || (next.phase != view.phase && (next.phase == Phase::RoundResults || next.phase == Phase::Results))) for (int& s : scroll) s = 0;
                if (next.revision != view.revision) {
                    selected.clear();
                    target = other = -1;
                }
                KillTimer(hwnd, TIMER_CONNECT);
                view = std::move(next);
                page = view.phase == Phase::Lobby ? Page::Lobby : (view.phase == Phase::Playing || view.phase == Phase::RoundPreparation) ? Page::Gameplay : view.phase == Phase::RoundResults ? Page::RoundResults : Page::Results;
                status.clear();
                Layout(hwnd);
            }
            else if (type == "ACK") {
                pending = false;
                UpdateActions();
                if (page == Page::RoundResults || view.phase == Phase::RoundPreparation) Layout(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (type == "REMOVED") {
                status.clear();
                MainMenu(hwnd, true);
                return;
            }
            else if (type == "ERROR") {
                status = Text(IDS_ROOM_REJECTED);
                MainMenu(hwnd, true);
                return;
            }
            else {
                Disconnected(hwnd);
                return;
            }
        }
        if (incoming.size() > MAX_LINE) {
            Disconnected(hwnd);
            return;
        }
    }
}

void SendAction(HWND hwnd, int button) {
    Action a = BuildAction(button);
    if (a.type == ActionType::None) return;
    pending = true;
    if (!SendLine(hwnd, SerializeAction(view.revision, a))) return;
    UpdateActions();
    InvalidateRect(hwnd, nullptr, FALSE);
}

void SendNextRound(HWND hwnd) {
    bool preparing = page == Page::Gameplay && view.phase == Phase::RoundPreparation;
    if ((!preparing && page != Page::RoundResults) || !connected || pending || view.viewer_ready || view.viewer < 0 || view.viewer >= static_cast<int>(view.players.size()) || view.players[view.viewer].is_AI) return;
    Action action;
    action.type = preparing ? ActionType::Ready : ActionType::NextRound;
    action.own = view.round;
    pending = true;
    SetWindowTextW(hNextRound, Text(IDS_WAITING_NEXT_ROUND).c_str());
    EnableWindow(hNextRound, FALSE);
    if (!SendLine(hwnd, SerializeAction(view.revision, action))) return;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void DrawImage(int id, RECT r) {
    images.Draw(id, { static_cast<float>(r.left) / width, static_cast<float>(r.top) / height }, { static_cast<float>(r.right) / width, static_cast<float>(r.bottom) / height });
}

void DrawCard(int value, RECT r) { DrawImage(value >= 0 && value <= 13 ? IDR_CABO_0 + value : IDR_CABO_BACK, r); }

constexpr COLORREF WHITE = RGB(255, 255, 255), GRAY = RGB(170, 185, 200), CYAN = RGB(75, 220, 230), YELLOW = RGB(255, 210, 70);

void Label(HDC hdc, const std::wstring& text, RECT r, UINT align = DT_CENTER, COLORREF color = WHITE) {
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    DrawTextW(hdc, text.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

void WrappedLabel(HDC hdc, const std::wstring& text, RECT r, COLORREF color = GRAY) {
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    HGDIOBJ old = SelectObject(hdc, detailFont);
    DrawTextW(hdc, text.c_str(), -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_END_ELLIPSIS);
    SelectObject(hdc, old);
}

void Frame(HDC hdc, RECT r, COLORREF color, int thickness = 1) {
    HBRUSH brush = CreateSolidBrush(color);
    for (int i = 0; i < thickness; ++i) {
        FrameRect(hdc, &r, brush);
        InflateRect(&r, -1, -1);
    }
    DeleteObject(brush);
}

struct EditVisual {
    std::wstring text;
    std::vector<int> positions;
    RECT clip{};
    int x = 0, y = 0, height = 0, first = 0, last = 0, caret = 0;
    bool focused = false;
};

HWND EditControl(int i) {
    HWND edits[] = { hUsername, hRoomCode, hIP };
    return edits[i];
}

void InvalidateEdit(int i) {
    RECT r = ScreenRect(EditRect(i));
    InvalidateRect(GetParent(EditControl(i)), &r, FALSE);
}

EditVisual MeasureEdit(HDC hdc, int i) {
    HWND edit = EditControl(i);
    EditVisual v;
    v.text = GetText(edit);
    int n = static_cast<int>(v.text.size());
    v.positions.resize(n + 1);
    for (int j = 1; j <= n; ++j) {
        SIZE size{};
        GetTextExtentPoint32W(hdc, v.text.c_str(), j, &size);
        v.positions[j] = size.cx;
    }
    DWORD first = 0, last = 0;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&first), reinterpret_cast<LPARAM>(&last));
    v.first = std::min(n, static_cast<int>(first));
    v.last = std::min(n, static_cast<int>(last));
    v.caret = v.last;
    v.focused = GetFocus() == edit;
    if (v.focused && v.first != v.last) {
        POINT point{};
        LRESULT start = SendMessageW(edit, EM_POSFROMCHAR, v.first, 0);
        if (start != -1 && GetCaretPos(&point) && point.x == GET_X_LPARAM(start)) v.caret = v.first;
    }
    v.clip = EditRect(i);
    InflateRect(&v.clip, -6, -3);
    int available = std::max(1, static_cast<int>(v.clip.right - v.clip.left) - 2);
    int total = v.positions.back();
    if (total <= available) {
        editOffset[i] = 0;
        v.x = v.clip.left + (available - total) / 2;
    }
    else {
        int offset = std::clamp(editOffset[i], 0, total - available);
        if (v.focused) offset = std::clamp(offset, std::max(0, v.positions[v.caret] - available),
            std::min(v.positions[v.caret], total - available));
        editOffset[i] = offset;
        v.x = v.clip.left - offset;
    }
    TEXTMETRICW metrics{};
    GetTextMetricsW(hdc, &metrics);
    v.height = std::max(1L, metrics.tmHeight);
    v.y = (v.clip.top + v.clip.bottom - v.height) / 2;
    return v;
}

void DrawEdit(HDC hdc, int i) {
    EditVisual v = MeasureEdit(hdc, i);
    if (v.clip.right <= v.clip.left || v.clip.bottom <= v.clip.top) return;
    int saved = SaveDC(hdc);
    if (!saved) return;
    IntersectClipRect(hdc, v.clip.left, v.clip.top, v.clip.right, v.clip.bottom);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, hint[i] ? RGB(150, 150, 150) : RGB(0, 0, 0));
    UINT n = static_cast<UINT>(v.text.size());
    if (n) ExtTextOutW(hdc, v.x, v.y, ETO_CLIPPED, &v.clip, v.text.c_str(), n, nullptr);
    if (v.focused && v.first != v.last) {
        RECT selection{ v.x + v.positions[v.first], v.y, v.x + v.positions[v.last], v.y + v.height };
        if (IntersectRect(&selection, &selection, &v.clip)) {
            SetBkColor(hdc, GetSysColor(COLOR_HIGHLIGHT));
            SetTextColor(hdc, GetSysColor(COLOR_HIGHLIGHTTEXT));
            ExtTextOutW(hdc, v.x, v.y, ETO_CLIPPED | ETO_OPAQUE, &selection, v.text.c_str(), n, nullptr);
        }
    }
    else if (v.focused && !hint[i] && v.clip.right - v.clip.left >= 2) {
        int x = std::clamp(v.x + v.positions[v.caret], static_cast<int>(v.clip.left), static_cast<int>(v.clip.right) - 2);
        RECT caret{ x, v.y, x + 2, v.y + v.height };
        FillRect(hdc, &caret, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
    RestoreDC(hdc, saved);
}

int HitEdit(POINT point) {
    if (!flipped || page != Page::MainMenu) return -1;
    for (int i = 0; i < 3; ++i) {
        RECT r = ScreenRect(EditRect(i));
        if (PtInRect(&r, point)) return i;
    }
    return -1;
}

void SelectEdit(HWND hwnd, int i, POINT point, bool start, bool shift, bool word) {
    HWND edit = EditControl(i);
    if (start) SetFocus(edit);
    HDC hdc = GetDC(hwnd);
    if (!hdc) return;
    HGDIOBJ old = SelectObject(hdc, uiFont);
    EditVisual v = MeasureEdit(hdc, i);
    if (old && old != HGDI_ERROR) SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    int x = width - 1 - point.x - v.x;
    int index = 0, n = static_cast<int>(v.text.size());
    while (index < n && x >= v.positions[index] + (v.positions[index + 1] - v.positions[index]) / 2) ++index;
    if (start) {
        editDrag = i;
        editAnchor = shift ? (v.caret == v.first ? v.last : v.first) : index;
        SetCapture(hwnd);
    }
    if (word && n) {
        int first = std::min(index, n - 1), last = first + 1;
        bool space = std::iswspace(v.text[first]) != 0;
        while (first > 0 && (std::iswspace(v.text[first - 1]) != 0) == space) --first;
        while (last < n && (std::iswspace(v.text[last]) != 0) == space) ++last;
        editAnchor = first;
        index = last;
    }
    SendMessageW(edit, EM_SETSEL, editAnchor, index);
    InvalidateEdit(i);
}

// Render owner-drawn buttons into a DIB, then reverse the pixels exactly.
void DrawButton(const DRAWITEMSTRUCT& item) {
    int w = item.rcItem.right - item.rcItem.left, h = item.rcItem.bottom - item.rcItem.top;
    if (w <= 0 || h <= 0) return;
    HDC memory = CreateCompatibleDC(item.hDC);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = memory ? CreateDIBSection(item.hDC, &info, DIB_RGB_COLORS, &pixels, nullptr, 0) : nullptr;
    HGDIOBJ old = bitmap ? SelectObject(memory, bitmap) : nullptr;
    if (old && old != HGDI_ERROR) {
        RECT r{ 0, 0, w, h };
        bool pushed = (item.itemState & ODS_SELECTED) != 0;
        bool disabled = (item.itemState & ODS_DISABLED) != 0;
        FillRect(memory, &r, GetSysColorBrush(COLOR_BTNFACE));
        DrawFrameControl(memory, &r, DFC_BUTTON, DFCS_BUTTONPUSH | (pushed ? DFCS_PUSHED : 0) | (disabled ? DFCS_INACTIVE : 0));
        HGDIOBJ font = SelectObject(memory, (item.CtlID >= CTRL_LOBBY_PLAYER && item.CtlID < CTRL_LOBBY_PLAYER + 4) || (item.CtlID == CTRL_NEXT_ROUND && view.phase == Phase::RoundPreparation) ? detailFont : uiFont);
        InflateRect(&r, -3, -3);
        if (pushed) OffsetRect(&r, 1, 1);
        Label(memory, GetText(item.hwndItem), r, DT_CENTER, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) DrawFocusRect(memory, &r);
        if (font && font != HGDI_ERROR) SelectObject(memory, font);
        if (flipped) {
            GdiFlush();
            auto* first = static_cast<DWORD*>(pixels);
            std::reverse(first, first + static_cast<size_t>(w) * h);
        }
        BitBlt(item.hDC, item.rcItem.left, item.rcItem.top, w, h, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (memory) DeleteDC(memory);
}

void Paint(HWND hwnd, HDC hdc) {
    bool preparing = view.phase == Phase::RoundPreparation;
    std::vector<RevealedCard> buffer = view.reveal_buffer;
    if (preparing && (pending || view.viewer_ready)) buffer.clear();
    if (view.draw_pending && view.current == view.viewer) buffer = { { view.viewer, -1, view.drawn_value } };
    hdc = images.BeginDraw(hwnd, hdc, flipped);
    if (!hdc) return;
    if (page == Page::MainMenu) DrawImage(IDR_CABO_COVER, Rect(0, 0, 0.5f, 1));
    bool showHands = page == Page::Gameplay || page == Page::RoundResults || page == Page::Results;
    if (page == Page::Gameplay) {
        if (view.deck_count) DrawCard(-1, DeckRect());
        if (view.discard_top != -1) DrawCard(view.discard_top, DiscardRect());
        for (int i = 0; i < static_cast<int>(buffer.size()); ++i) DrawCard(buffer[i].value, BufferRect(i, static_cast<int>(buffer.size())));
    }
    if (showHands) {
        for (int p = 0; p < static_cast<int>(view.players.size()); ++p) {
            const auto& hand = view.players[p].hand;
            for (int slot = 0; slot < 6; ++slot) {
                int i = scroll[p] * 2 + slot;
                if (i >= static_cast<int>(hand.size())) break;
                DrawCard(hand[i], HandRect(p, slot));
            }
        }
    }
    HGDIOBJ oldFont = uiFont ? SelectObject(hdc, uiFont) : nullptr;
    switch (page) {
    case Page::MainMenu:
    {
        UINT ids[] = { IDS_USERNAME, IDS_ROOM_CODE, IDS_IP_ADDRESS };
        for (int i = 0; i < 3; ++i) {
            RECT r = Rect(0.52f, 0.04f + (i == 2 ? 4 : i) * 0.18f, 0.19f, 0.14f);
            Frame(hdc, r, GRAY, 2);
            Label(hdc, Text(ids[i]), r);
            r = EditRect(i);
            FillRect(hdc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            Frame(hdc, EditRect(i), GRAY, 2);
            if (flipped) DrawEdit(hdc, i);
        }
        WrappedLabel(hdc, status, Rect(0.52f, 0.91f, 0.46f, 0.085f));
        break;
    }
    case Page::Lobby:
    {
        Label(hdc, Text(IDS_IP_ADDRESS) + L": " + roomIP + L"    " + Text(IDS_ROOM_CODE) + L": " + Wide(roomCode), Rect(0.03f, 0.01f, 0.94f, 0.10f), DT_CENTER, CYAN);
        for (int i = 0; i < 4; ++i) {
            RECT r = Rect(0.05f, 0.12f + i * 0.16f, LobbyPlayerButton(i) ? 0.72f : 0.90f, 0.14f);
            Frame(hdc, r, i == view.viewer ? CYAN : GRAY, i == view.viewer ? 3 : 1);
            std::wstring name = Text(IDS_WAITING);
            if (i < static_cast<int>(view.players.size())) {
                name = Wide(view.players[i].username);
                if (i == view.owner) name += L" [" + Text(IDS_HOST) + L"]";
                if (i == view.viewer) name += L" [" + Text(IDS_YOU) + L"]";
            }
            Label(hdc, name, r);
        }
        break;
    }
    case Page::Gameplay:
    {
        std::wstring round = Text(IDS_ROUND) + L" " + std::to_wstring(view.round);
        if (view.cabo >= 0 && view.cabo < static_cast<int>(view.players.size())) round += L" | CABO: " + Wide(view.players[view.cabo].username);
        Label(hdc, round, Rect(0.01f, 0, 0.48f, 0.055f), DT_CENTER, CYAN);
        Label(hdc, Text(IDS_DECK), Rect(0, 0.055f, 0.25f, 0.045f));
        Label(hdc, Text(IDS_DISCARD_PILE), Rect(0.25f, 0.055f, 0.25f, 0.045f));
        Label(hdc, std::to_wstring(view.deck_count), Rect(0, 0.40f, 0.25f, 0.08f));
        Label(hdc, std::to_wstring(view.discard_count), Rect(0.25f, 0.40f, 0.25f, 0.08f));
        Label(hdc, Text(IDS_CARD_BUFFER), Rect(0, 0.50f, 0.25f, 0.07f));
        for (int i = 0; i < static_cast<int>(buffer.size()); ++i) {
            auto c = buffer[i];
            std::wstring name = c.index == -1 ? Text(IDS_DRAWN_CARD) : preparing ? L"#" + std::to_wstring(c.index + 1) : Wide(view.players[c.player].username) + L" #" + std::to_wstring(c.index + 1);
            RECT r = BufferRect(i, static_cast<int>(buffer.size()));
            r.top = r.bottom;
            r.bottom = static_cast<LONG>(height * 0.98f);
            Label(hdc, name, r, DT_CENTER, GRAY);
        }
        for (int p = 0; p < 4; ++p) {
            bool current = !preparing && p == view.current;
            Frame(hdc, PlayerRect(p), current ? CYAN : GRAY, current ? 4 : 1);
            if (p >= static_cast<int>(view.players.size())) continue;
            const auto& player = view.players[p];
            float x = 0.51f + p % 2 * 0.25f, y = p / 2 * 0.5f;
            std::wstring name = Wide(player.username);
            if (p == view.viewer) name += L" [" + Text(IDS_YOU) + L"]";
            Label(hdc, name, Rect(x, y + 0.005f, 0.23f, 0.04f), DT_LEFT, current ? CYAN : WHITE);
            Label(hdc, Text(IDS_SCORE) + L": " + std::to_wstring(player.score) + L" | " + Text(IDS_LAST_ROUND) + L": " + std::to_wstring(player.last_turn_score), Rect(x, y + 0.045f, 0.23f, 0.04f), DT_LEFT);
            WrappedLabel(hdc, Text(IDS_LAST_ACTION) + L": " + EventText(player.last_action), EventRect(p));
            for (int slot = 0; slot < 6; ++slot) {
                int i = scroll[p] * 2 + slot;
                if (i >= static_cast<int>(player.hand.size())) break;
                RECT number = HandRect(p, slot);
                number.top = number.bottom;
                number.bottom += static_cast<LONG>(height * 0.034f);
                HGDIOBJ old = SelectObject(hdc, detailFont);
                Label(hdc, L"#" + std::to_wstring(i + 1), number);
                SelectObject(hdc, old);
                bool marked = p == view.viewer ? std::find(selected.begin(), selected.end(), i) != selected.end() : p == target && i == other;
                if (marked) {
                    RECT r = HandRect(p, slot);
                    InflateRect(&r, 3, 3);
                    Frame(hdc, r, YELLOW, 3);
                }
            }
        }
        break;
    }
    case Page::RoundResults:
    case Page::Results:
    {
        if (page == Page::RoundResults) {
            Label(hdc, Text(IDS_ROUND) + L" " + std::to_wstring(view.round) + L" | " + Text(IDS_ROUND_RESULTS), Rect(0.03f, 0.04f, 0.44f, 0.10f), DT_CENTER, CYAN);
        }
        else {
            std::wstring winners;
            for (int i : view.winners) {
                if (!winners.empty()) winners += L", ";
                winners += Wide(view.players[i].username);
            }
            Label(hdc, Text(IDS_WINNERS) + L": " + winners, Rect(0.03f, 0.04f, 0.44f, 0.12f), DT_CENTER, CYAN);
        }
        for (int i = 0; i < static_cast<int>(view.players.size()); ++i) {
            const auto& player = view.players[i];
            float y = 0.20f + i * 0.14f;
            COLORREF color = page == Page::Results && std::find(view.winners.begin(), view.winners.end(), i) != view.winners.end() ? CYAN : WHITE;
            Label(hdc, Wide(player.username), Rect(0.05f, y, 0.23f, 0.05f), DT_LEFT, color);
            Label(hdc, Text(IDS_ROUND_SCORE) + L": " + std::to_wstring(player.last_turn_score), Rect(0.28f, y, 0.19f, 0.05f), DT_RIGHT, CYAN);
            Label(hdc, Text(IDS_SCORE) + L": " + std::to_wstring(player.score), Rect(0.05f, y + 0.05f, 0.42f, 0.04f), DT_LEFT, GRAY);
            Frame(hdc, PlayerRect(i), color == CYAN ? CYAN : GRAY, color == CYAN ? 3 : 1);
            float x = 0.51f + i % 2 * 0.25f, panelY = i / 2 * 0.5f;
            Label(hdc, Wide(player.username), Rect(x, panelY + 0.005f, 0.23f, 0.04f), DT_LEFT, color);
            for (int slot = 0; slot < 6; ++slot) {
                int card = scroll[i] * 2 + slot;
                if (card >= static_cast<int>(player.hand.size())) break;
                RECT number = HandRect(i, slot);
                number.top = number.bottom;
                number.bottom += static_cast<LONG>(height * 0.034f);
                HGDIOBJ old = SelectObject(hdc, detailFont);
                Label(hdc, L"#" + std::to_wstring(card + 1), number);
                SelectObject(hdc, old);
            }
        }
        break;
    }
    }
    if (oldFont && oldFont != HGDI_ERROR) SelectObject(hdc, oldFont);
    images.EndDraw();
}

void ClickCard(HWND hwnd, POINT point) {
    if (page == Page::MainMenu) {
        HWND edits[] = { hUsername, hRoomCode, hIP };
        for (int i = 0; i < 3; ++i) {
            RECT r = ScreenRect(EditRect(i));
            if (PtInRect(&r, point)) SetFocus(edits[i]);
        }
        return;
    }
    if (page != Page::Gameplay) return;
    for (int p = 0; p < static_cast<int>(view.players.size()); ++p) {
        RECT r = ScreenRect(EventRect(p));
        if (PtInRect(&r, point)) {
            MessageBoxExW(hwnd, EventText(view.players[p].last_action).c_str(), Wide(view.players[p].username).c_str(), MB_OK, language);
            return;
        }
    }
    if (!MyTurn() || view.reveal_pending) return;
    if (flipped) {
        point.x = width - 1 - point.x;
        point.y = height - 1 - point.y;
    }
    if (!view.draw_pending) {
        RECT deck = DeckRect(), discard = DiscardRect();
        if (PtInRect(&deck, point)) SendAction(hwnd, 0);
        else if (PtInRect(&discard, point)) SendAction(hwnd, 1);
        return;
    }
    for (int p = 0; p < static_cast<int>(view.players.size()); ++p) {
        for (int slot = 0; slot < 6; ++slot) {
            int i = scroll[p] * 2 + slot;
            if (i >= static_cast<int>(view.players[p].hand.size())) break;
            RECT r = HandRect(p, slot);
            if (!PtInRect(&r, point)) continue;
            if (p == view.viewer) {
                auto it = std::find(selected.begin(), selected.end(), i);
                if (it == selected.end()) selected.push_back(i);
                else selected.erase(it);
            }
            else if (view.from_deck && view.drawn_value >= 9 && view.drawn_value <= 12) {
                if (p == target && i == other) target = other = -1;
                else {
                    target = p;
                    other = i;
                }
            }
            UpdateActions();
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
    }
}

struct ScrollGeometry {
    int arrow = 0, left = 0, right = 0, maximum = 0;
};

ScrollGeometry ScrollMetrics(HWND hwnd, int p, RECT r) {
    int w = r.right - r.left, h = r.bottom - r.top;
    int columns = p < static_cast<int>(view.players.size()) ? (static_cast<int>(view.players[p].hand.size()) + 1) / 2 : 0;
    ScrollGeometry g;
    g.maximum = std::max(0, columns - 3);
    g.arrow = std::min(w / 2, std::max(1, GetSystemMetrics(SM_CXHSCROLL)));
    int track = std::max(0, w - 2 * g.arrow);
    int thumb = g.maximum ? std::clamp(MulDiv(track, 3, columns), std::min(track, std::max(1, h / 2)), track) : track;
    g.left = g.arrow + (g.maximum ? MulDiv(track - thumb, scroll[p], g.maximum) : 0);
    g.right = g.left + thumb;
    SCROLLBARINFO info{};
    info.cbSize = sizeof(info);
    if (GetScrollBarInfo(hwnd, OBJID_CLIENT, &info) && info.dxyLineButton > 0 &&
        info.xyThumbTop >= info.dxyLineButton && info.xyThumbBottom >= info.xyThumbTop &&
        info.xyThumbBottom <= w - info.dxyLineButton) {
        g.arrow = info.dxyLineButton;
        g.left = info.xyThumbTop;
        g.right = info.xyThumbBottom;
    }
    return g;
}

LRESULT CALLBACK ControlProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    int edit = id >= CTRL_USERNAME && id <= CTRL_IP ? static_cast<int>(id - CTRL_USERNAME) : -1;
    int bar = id >= CTRL_SCROLL && id < CTRL_SCROLL + 4 ? static_cast<int>(id - CTRL_SCROLL) : -1;
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, ControlProc, id);
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }
    if (flipped && bar >= 0 && msg == WM_ERASEBKGND) return 1;
    if (flipped && bar >= 0 && msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        int w = r.right, h = r.bottom;
        HDC memory = CreateCompatibleDC(hdc);
        HBITMAP bitmap = w > 0 && h > 0 ? CreateCompatibleBitmap(hdc, w, h) : nullptr;
        HGDIOBJ old = memory && bitmap ? SelectObject(memory, bitmap) : nullptr;
        if (old && old != HGDI_ERROR) {
            ScrollGeometry g = ScrollMetrics(hwnd, bar, r);
            FillRect(memory, &r, GetSysColorBrush(COLOR_SCROLLBAR));
            RECT left{ 0, 0, g.arrow, h }, right{ w - g.arrow, 0, w, h };
            RECT thumb{ g.left, 0, g.right, h };
            DrawFrameControl(memory, &left, DFC_SCROLL, DFCS_SCROLLLEFT | (scroll[bar] == 0 ? DFCS_INACTIVE : 0) | (scrollHold[bar] == -1 ? DFCS_PUSHED : 0));
            DrawFrameControl(memory, &right, DFC_SCROLL, DFCS_SCROLLRIGHT | (scroll[bar] == g.maximum ? DFCS_INACTIVE : 0) | (scrollHold[bar] == 1 ? DFCS_PUSHED : 0));
            if (g.right > g.left) DrawFrameControl(memory, &thumb, DFC_BUTTON, DFCS_BUTTONPUSH);
            Image::Present(hdc, memory, w, h, true);
            SelectObject(memory, old);
        }
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (bar >= 0 && msg == WM_TIMER && wParam == TIMER_FLIP_SCROLL) {
        if (!flipped || GetCapture() != hwnd || !scrollHold[bar]) {
            KillTimer(hwnd, TIMER_FLIP_SCROLL);
            return 0;
        }
        RECT r{};
        GetClientRect(hwnd, &r);
        POINT point{};
        GetCursorPos(&point);
        ScreenToClient(hwnd, &point);
        point.x = r.right - 1 - point.x;
        point.y = r.bottom - 1 - point.y;
        ScrollGeometry g = ScrollMetrics(hwnd, bar, r);
        int step = point.x < g.arrow ? -1 : point.x >= r.right - g.arrow ? 1 : point.x < g.left ? -3 : point.x >= g.right ? 3 : 0;
        if (PtInRect(&r, point) && step == scrollHold[bar]) {
            scroll[bar] += step;
            UpdateScroll(bar);
            InvalidateRect(GetParent(hwnd), nullptr, FALSE);
        }
        SetTimer(hwnd, TIMER_FLIP_SCROLL, 60, nullptr);
        return 0;
    }
    if (flipped && bar >= 0 && msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && msg != WM_MOUSEWHEEL && msg != WM_MOUSEHWHEEL) {
        RECT r{};
        GetClientRect(hwnd, &r);
        int x = r.right - 1 - GET_X_LPARAM(lParam);
        int y = r.bottom - 1 - GET_Y_LPARAM(lParam);
        lParam = MAKELPARAM(x, y);
        if (bar >= 0) {
            if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK || msg == WM_MOUSEMOVE || msg == WM_LBUTTONUP) {
                if (msg == WM_MOUSEMOVE && scrollDrag[bar] < 0) return 0;
                ScrollGeometry g = ScrollMetrics(hwnd, bar, r);
                if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
                    SetFocus(hwnd);
                    scrollHold[bar] = x < g.arrow ? -1 : x >= r.right - g.arrow ? 1 : x < g.left ? -3 : x >= g.right ? 3 : 0;
                    scrollDrag[bar] = -1;
                    SetCapture(hwnd);
                    if (scrollHold[bar]) {
                        scroll[bar] += scrollHold[bar];
                        SetTimer(hwnd, TIMER_FLIP_SCROLL, 350, nullptr);
                    }
                    else scrollDrag[bar] = x - g.left;
                }
                else if (msg == WM_MOUSEMOVE && scrollDrag[bar] >= 0 && GetCapture() == hwnd) {
                    int travel = r.right - 2 * g.arrow - (g.right - g.left);
                    if (travel > 0) scroll[bar] = MulDiv(std::clamp(x - scrollDrag[bar] - g.arrow, 0, travel), g.maximum, travel);
                }
                else if (msg == WM_LBUTTONUP) {
                    scrollDrag[bar] = -1;
                    scrollHold[bar] = 0;
                    KillTimer(hwnd, TIMER_FLIP_SCROLL);
                    if (GetCapture() == hwnd) ReleaseCapture();
                }
                UpdateScroll(bar);
                InvalidateRect(GetParent(hwnd), nullptr, FALSE);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
    }
    if (bar >= 0 && (msg == WM_CAPTURECHANGED || msg == WM_CANCELMODE)) {
        scrollDrag[bar] = -1;
        scrollHold[bar] = 0;
        KillTimer(hwnd, TIMER_FLIP_SCROLL);
        if (msg == WM_CANCELMODE && GetCapture() == hwnd) ReleaseCapture();
    }
    LRESULT result = DefSubclassProc(hwnd, msg, wParam, lParam);
    if (flipped && IsWindow(hwnd)) {
        switch (msg) {
        case WM_SETTEXT:
        case WM_SETFONT:
        case WM_ENABLE:
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_CHAR:
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
        case WM_MOUSEMOVE:
        case WM_MOUSELEAVE:
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
        case WM_PASTE:
        case WM_CUT:
        case WM_CLEAR:
        case WM_UNDO:
        case WM_IME_STARTCOMPOSITION:
        case WM_IME_COMPOSITION:
        case WM_IME_ENDCOMPOSITION:
        case WM_TIMER:
        case WM_CONTEXTMENU:
        case EM_SETSEL:
        case EM_REPLACESEL:
        case BM_SETSTATE:
        case BM_CLICK:
        case SBM_SETSCROLLINFO:
        case SBM_SETPOS:
        case SBM_SETRANGE:
        case WM_SIZE:
        {
            if (edit >= 0) InvalidateEdit(edit);
            else if (bar >= 0) InvalidateRect(hwnd, nullptr, FALSE);
            break;
        }
        }
    }
    return result;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
    {
        auto control = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
            HWND child = CreateWindowExW(0, cls, text, WS_CHILD | style, 0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
            if (child) {
                SetWindowSubclass(child, ControlProc, id, 0);
                SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont), TRUE);
            }
            return child;
            };
        DWORD edit = ES_CENTER | ES_AUTOHSCROLL | WS_TABSTOP;
        DWORD button = BS_PUSHBUTTON | WS_TABSTOP;
        hUsername = control(L"EDIT", hints[0], edit, CTRL_USERNAME);
        hRoomCode = control(L"EDIT", hints[1], edit, CTRL_ROOM_CODE);
        hIP = control(L"EDIT", hints[2], edit, CTRL_IP);
        SendMessageW(hUsername, EM_SETLIMITTEXT, 32, 0);
        SendMessageW(hRoomCode, EM_SETLIMITTEXT, 32, 0);
        SendMessageW(hIP, EM_SETLIMITTEXT, 255, 0);
        hHost = control(L"BUTTON", L"", button, CTRL_HOST);
        hGuest = control(L"BUTTON", L"", button, CTRL_GUEST);
        hAddAI = control(L"BUTTON", L"", button, CTRL_ADD_AI);
        hStart = control(L"BUTTON", L"", button, CTRL_START);
        hMainMenu = control(L"BUTTON", L"", button, CTRL_MAIN_MENU);
        hNextRound = control(L"BUTTON", L"", button, CTRL_NEXT_ROUND);
        for (int i = 0; i < 3; ++i) hAction[i] = control(L"BUTTON", L"", button, CTRL_ACTION + i);
        for (int i = 0; i < 4; ++i) hScroll[i] = control(L"SCROLLBAR", L"", SBS_HORZ, CTRL_SCROLL + i);
        for (int i = 0; i < 4; ++i) hLobbyPlayer[i] = control(L"BUTTON", L"", button, CTRL_LOBBY_PLAYER + i);
        UpdateLanguage(hwnd);
        return 0;
    }
    case WM_COMMAND:
    {
        HWND edits[] = { hUsername, hRoomCode, hIP };
        int id = LOWORD(wParam);
        if (id >= CTRL_USERNAME && id <= CTRL_IP && reinterpret_cast<HWND>(lParam) == edits[id - CTRL_USERNAME]) {
            int i = id - CTRL_USERNAME;
            if (HIWORD(wParam) == EN_SETFOCUS && hint[i]) {
                hint[i] = false;
                SetWindowTextW(edits[i], L"");
                InvalidateRect(edits[i], nullptr, TRUE);
            }
            else if (HIWORD(wParam) == EN_KILLFOCUS && GetWindowTextLengthW(edits[i]) == 0) {
                hint[i] = true;
                SetWindowTextW(edits[i], hints[i]);
                InvalidateRect(edits[i], nullptr, TRUE);
            }
            if (flipped) InvalidateEdit(i);
            return 0;
        }
        switch (id) {
        case IDM_CHINESE:
        case IDM_ENGLISH:
        {
            language = LOWORD(wParam) == IDM_CHINESE ? MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED) : MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
            UpdateLanguage(hwnd);
            return 0;
        }
        case IDM_FLIP:
        {
            if (GetCapture()) ReleaseCapture();
            flipped = !flipped;
            HWND buttons[] = { hHost, hGuest, hAddAI, hStart, hMainMenu, hNextRound, hAction[0], hAction[1], hAction[2], hLobbyPlayer[0], hLobbyPlayer[1], hLobbyPlayer[2], hLobbyPlayer[3] };
            for (HWND button : buttons) SendMessageW(button, BM_SETSTYLE, flipped ? BS_OWNERDRAW : BS_PUSHBUTTON, TRUE);
            Layout(hwnd);
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
            return 0;
        }
        case IDM_HELP:
        {
            MessageBoxExW(hwnd, Text(IDS_HELP).c_str(), L"CABO", MB_OK, language);
            return 0;
        }
        case CTRL_HOST:
        case CTRL_GUEST:
        {
            StartSession(hwnd, LOWORD(wParam) == CTRL_HOST);
            return 0;
        }
        case CTRL_ADD_AI:
        case CTRL_START:
        {
            if (page == Page::Lobby && view.viewer == view.owner) SendLine(hwnd, LOWORD(wParam) == CTRL_ADD_AI ? "ADD_AI\n" : "START\n");
            return 0;
        }
        case CTRL_ACTION:
        case CTRL_ACTION + 1:
        case CTRL_ACTION + 2:
        {
            SendAction(hwnd, LOWORD(wParam) - CTRL_ACTION);
            return 0;
        }
        case CTRL_LOBBY_PLAYER:
        case CTRL_LOBBY_PLAYER + 1:
        case CTRL_LOBBY_PLAYER + 2:
        case CTRL_LOBBY_PLAYER + 3:
        {
            int i = id - CTRL_LOBBY_PLAYER;
            if (!connected || !LobbyPlayerButton(i)) return 0;
            if (i == view.viewer) {
                status.clear();
                MainMenu(hwnd, true);
            }
            else SendLine(hwnd, "REMOVE " + std::to_string(view.revision) + " " + std::to_string(i) + "\n");
            return 0;
        }
        case CTRL_NEXT_ROUND:
        {
            SendNextRound(hwnd);
            return 0;
        }
        case CTRL_MAIN_MENU:
        {
            status.clear();
            if (hosting && page == Page::Results && serverThread.joinable()) serverThread.join();
            MainMenu(hwnd, true);
            return 0;
        }
        }
        break;
    }
    case WM_DRAWITEM:
    {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (item && item->CtlType == ODT_BUTTON) {
            DrawButton(*item);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLOREDIT:
    {
        HWND edits[] = { hUsername, hRoomCode, hIP };
        HDC hdc = reinterpret_cast<HDC>(wParam);
        for (int i = 0; i < 3; ++i) {
            if (reinterpret_cast<HWND>(lParam) == edits[i]) {
                SetTextColor(hdc, hint[i] ? RGB(150, 150, 150) : RGB(0, 0, 0));
                SetBkColor(hdc, RGB(255, 255, 255));
                return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
            }
        }
        break;
    }
    case WM_TIMER:
    {
        if (wParam == TIMER_CONNECT) {
            KillTimer(hwnd, TIMER_CONNECT);
            if (page == Page::MainMenu && (connecting || connected || serverStarting)) {
                status = Text(IDS_CONNECTION_TIMEOUT);
                MainMenu(hwnd, true);
            }
        }
        return 0;
    }
    case WM_SERVER_READY:
    {
        if (serverStarting) {
            serverStarting = false;
            ConnectClient(hwnd, L"127.0.0.1");
        }
        return 0;
    }
    case WM_SERVER_ERROR:
    {
        status = Text(wParam == WSAEADDRINUSE || wParam == WSAEACCES ? IDS_PORT_UNAVAILABLE : IDS_SERVER_FAILED);
        MainMenu(hwnd, true);
        return 0;
    }
    case WM_CLIENT_SOCKET:
    {
        if (clientSocket == INVALID_SOCKET || static_cast<SOCKET>(wParam) != clientSocket) return 0;
        if (WSAGETSELECTERROR(lParam)) {
            Disconnected(hwnd);
            return 0;
        }
        switch (WSAGETSELECTEVENT(lParam)) {
        case FD_CONNECT:
        {
            ClientConnected(hwnd);
            break;
        }
        case FD_READ:
        case FD_CLOSE:
        {
            ReceiveClient(hwnd);
            if (WSAGETSELECTEVENT(lParam) == FD_CLOSE && clientSocket != INVALID_SOCKET) Disconnected(hwnd);
            break;
        }
        case FD_WRITE:
        {
            if (!Flush(clientSocket, outgoing)) Disconnected(hwnd);
            break;
        }
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        POINT point{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        int i = HitEdit(point);
        if (i >= 0) {
            SelectEdit(hwnd, i, point, true, (wParam & MK_SHIFT) != 0, msg == WM_LBUTTONDBLCLK);
            return 0;
        }
        if (msg == WM_LBUTTONDOWN) ClickCard(hwnd, point);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        if (editDrag >= 0 && GetCapture() == hwnd && (wParam & MK_LBUTTON))
            SelectEdit(hwnd, editDrag, { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) }, false, false, false);
        return 0;
    }
    case WM_LBUTTONUP:
    {
        if (editDrag >= 0) {
            editDrag = -1;
            if (GetCapture() == hwnd) ReleaseCapture();
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:
    {
        editDrag = -1;
        if (msg == WM_CANCELMODE && GetCapture() == hwnd) ReleaseCapture();
        break;
    }
    case WM_CONTEXTMENU:
    {
        if (flipped && page == Page::MainMenu && reinterpret_cast<HWND>(wParam) == hwnd && lParam != -1) {
            POINT point{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hwnd, &point);
            int i = HitEdit(point);
            if (i >= 0) {
                SetFocus(EditControl(i));
                SendMessageW(EditControl(i), WM_CONTEXTMENU, reinterpret_cast<WPARAM>(EditControl(i)), lParam);
                return 0;
            }
        }
        break;
    }
    case WM_SETCURSOR:
    {
        if (LOWORD(lParam) == HTCLIENT && reinterpret_cast<HWND>(wParam) == hwnd && flipped && page == Page::MainMenu) {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            if (HitEdit(point) >= 0) {
                SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32513)));
                return TRUE;
            }
        }
        break;
    }
    case WM_HSCROLL:
    {
        for (int i = 0; i < 4; ++i) {
            if (reinterpret_cast<HWND>(lParam) != hScroll[i]) continue;
            SCROLLINFO info{};
            info.cbSize = sizeof(info);
            info.fMask = SIF_ALL;
            GetScrollInfo(hScroll[i], SB_CTL, &info);
            switch (LOWORD(wParam)) {
            case SB_LINELEFT:
            {
                --scroll[i];
                break;
            }
            case SB_LINERIGHT:
            {
                ++scroll[i];
                break;
            }
            case SB_PAGELEFT:
            {
                scroll[i] -= 3;
                break;
            }
            case SB_PAGERIGHT:
            {
                scroll[i] += 3;
                break;
            }
            case SB_THUMBTRACK:
            case SB_THUMBPOSITION:
            {
                scroll[i] = info.nTrackPos;
                break;
            }
            case SB_LEFT:
            {
                scroll[i] = 0;
                break;
            }
            case SB_RIGHT:
            {
                scroll[i] = info.nMax;
                break;
            }
            }
            UpdateScroll(i);
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
    {
        if (page != Page::Gameplay && page != Page::RoundResults && page != Page::Results) return 0;
        POINT point{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hwnd, &point);
        for (int i = 0; i < 4; ++i) {
            RECT r = ScreenRect(PlayerRect(i));
            if (!PtInRect(&r, point)) continue;
            scroll[i] += GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1;
            UpdateScroll(i);
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        }
        return 0;
    }
    case WM_GETMINMAXINFO:
    {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize = { 900, 600 };
        return 0;
    }
    case WM_SIZE:
    {
        if (wParam != SIZE_MINIMIZED) Layout(hwnd);
        return 0;
    }
    case WM_ERASEBKGND:
    {
        return 1;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        Paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
    {
        backgroundHost = hosting && (page == Page::Gameplay || page == Page::RoundResults || page == Page::Results || serverPhase.load() == Phase::Playing || serverPhase.load() == Phase::RoundResults || serverPhase.load() == Phase::RoundPreparation);
        CloseClient(hwnd);
        if (!backgroundHost) StopHosting(hwnd);
        if (uiFont) DeleteObject(uiFont);
        if (detailFont) DeleteObject(detailFont);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK DedicatedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
    {
        uiFont = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        roomIP = GetLocalIPAddress();
        status = Text(IDS_CONNECTING);
        if (!ValidField(roomCode)) status = Text(IDS_INVALID_FIELDS);
        else if (!StartServer(hwnd, roomCode, &console, true)) status = Text(IDS_SERVER_FAILED);
        SetTimer(hwnd, 1, 500, nullptr);
        return 0;
    }
    case WM_SERVER_READY:
    {
        dedicatedReady = true;
        status.clear();
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_SERVER_ERROR:
    {
        dedicatedReady = false;
        status = Text(wParam == WSAEADDRINUSE || wParam == WSAEACCES ? IDS_PORT_UNAVAILABLE : IDS_SERVER_FAILED);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_TIMER:
    {
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        FillRect(hdc, &r, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        HGDIOBJ old = SelectObject(hdc, uiFont);
        SetBkMode(hdc, TRANSPARENT);
        std::wstring text = Text(IDS_IP_ADDRESS) + L": " + roomIP + L"\n" + Text(IDS_ROOM_CODE) + L": " + Wide(roomCode)
            + L"\n" + Text(IDS_PORT) + L": " + std::to_wstring(RoomPort(roomCode));
        if (dedicatedReady) {
            Phase phase = serverPhase.load();
            text += L"\n" + Text(IDS_PLAYERS) + L": " + std::to_wstring(serverPlayerCount.load()) + L" / 4\n" + Text(phase == Phase::Lobby ? IDS_LOBBY_STATUS : phase == Phase::Results ? IDS_FINISHED_STATUS : IDS_PLAYING_STATUS);
        }
        else text += L"\n" + status;
        InflateRect(&r, -14, -10);
        DrawTextW(hdc, text.c_str(), -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(hdc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
    {
        KillTimer(hwnd, 1);
        StopServer();
        if (uiFont) DeleteObject(uiFont);
        PostQuitMessage(0);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, PSTR, int nCmdShow) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;
    INITCOMMONCONTROLSEX common{ sizeof(common), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&common);
    if (PRIMARYLANGID(GetThreadUILanguage()) == LANG_CHINESE) language = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool dedicated = argv && argc >= 2 && std::wstring(argv[1]) == L"server";
    if (dedicated) roomCode = argc >= 3 ? Narrow(argv[2]) : "CABO";
    if (roomCode.empty()) roomCode = "CABO";
    if (argv) LocalFree(argv);
    WNDCLASSW wc{};
    wc.lpfnWndProc = dedicated ? DedicatedWndProc : WndProc;
    if (!dedicated) wc.style = CS_DBLCLKS;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_CABO_ICON));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"CABO";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"CABO", dedicated ? L"CABO Server" : L"CABO",
        dedicated ? WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX : WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, dedicated ? 470 : 1200, dedicated ? 280 : 800, nullptr, nullptr, hInstance, nullptr);
    if (hwnd) {
        ShowWindow(hwnd, nCmdShow);
        UpdateWindow(hwnd);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (backgroundHost && serverThread.joinable()) serverThread.join();
    StopServer();
    WSACleanup();
    return 0;
}
