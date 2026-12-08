#pragma once

#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mstcpip.h>
#include <sstream>
#include <iomanip>
#include <atomic>
#include <cstdint>
#include <thread>
#include <map>
#include "Game.h"

#pragma comment(lib, "Ws2_32.lib")

inline unsigned short RoomPort(const std::string& code) {
    std::uint32_t hash = 2166136261u;
    for (unsigned char c : code) {
        hash ^= c;
        hash *= 16777619u;
    }
    return static_cast<unsigned short>(1024u + hash % 48128u);
}

inline bool ValidField(const std::string& value) {
    return !value.empty() && value.size() <= 128 && std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

inline std::atomic<int> serverPlayerCount = 0;
inline std::atomic<Phase> serverPhase = Phase::Lobby;
inline std::atomic<bool> serverRunning = false;
inline constexpr UINT WM_SERVER_SOCKET = WM_APP + 1;
inline constexpr UINT WM_SERVER_READY = WM_APP + 2;
inline constexpr UINT WM_SERVER_ERROR = WM_APP + 3;
inline constexpr UINT WM_CLIENT_SOCKET = WM_APP + 4;
inline constexpr UINT_PTR TIMER_AI = 1;
inline constexpr UINT_PTR TIMER_MAINTAIN = 2;
inline constexpr UINT AI_INTERVAL = 1000;
inline constexpr UINT JOIN_TIMEOUT = 15000;
inline constexpr size_t MAX_LINE = 16384;
inline constexpr size_t MAX_QUEUE = 1024 * 1024;

struct Connection {
    std::string incoming, outgoing;
    int player = -1;
    ULONGLONG accepted = 0;
    bool loopback = false;
    bool closing = false;
};

inline bool Flush(SOCKET socket, std::string& outgoing) {
    while (!outgoing.empty()) {
        int sent = send(socket, outgoing.data(), static_cast<int>(outgoing.size()), 0);
        if (sent == SOCKET_ERROR) return WSAGetLastError() == WSAEWOULDBLOCK;
        if (sent == 0) return false;
        outgoing.erase(0, sent);
    }
    return true;
}

inline void CloseSocket(SOCKET socket, HWND hwnd) {
    WSAAsyncSelect(socket, hwnd, 0, 0);
    closesocket(socket);
}

inline void KeepAlive(SOCKET socket) {
    tcp_keepalive settings{ 1, 15000, 3000 };
    DWORD bytes = 0;
    WSAIoctl(socket, SIO_KEEPALIVE_VALS, &settings, sizeof(settings), nullptr, 0, &bytes, nullptr, nullptr);
}

inline std::string SerializeAction(int revision, const Action& a) {
    std::ostringstream out;
    out << "ACTION " << revision << ' ' << static_cast<int>(a.type) << ' ' << a.own << ' ' << a.target << ' ' << a.other << ' ' << a.indices.size();
    for (int i : a.indices) out << ' ' << i;
    return out.str() + '\n';
}

inline std::string SerializeView(const GameView& v) {
    std::ostringstream out;
    out << "VIEW " << static_cast<int>(v.phase) << ' ' << v.revision << ' ' << v.viewer << ' ' << v.owner << ' ' << v.current << ' ' << v.cabo << ' ' << v.round << ' '
        << v.deck_count << ' ' << v.discard_count << ' ' << v.discard_top << ' ' << v.draw_pending << ' ' << v.from_deck << ' ' << v.reveal_pending << ' ' << v.drawn_value << ' ' << v.viewer_ready << ' ' << v.players.size();
    for (const auto& p : v.players) {
        out << ' ' << std::quoted(p.username) << ' ' << p.score << ' ' << p.last_turn_score << ' ' << p.is_AI << ' '
            << static_cast<int>(p.last_action.type) << ' ' << p.last_action.count << ' ' << p.last_action.target << ' '
            << p.last_action.own << ' ' << p.last_action.other << ' ' << std::quoted(p.last_action.target_name) << ' ' << p.last_action.indices.size();
        for (int i : p.last_action.indices) out << ' ' << i;
        out << ' ' << p.hand.size();
        for (int value : p.hand) out << ' ' << value;
    }
    out << ' ' << v.reveal_buffer.size();
    for (const auto& c : v.reveal_buffer) out << ' ' << c.player << ' ' << c.index << ' ' << c.value;
    out << ' ' << v.winners.size();
    for (int i : v.winners) out << ' ' << i;
    return out.str() + '\n';
}

inline bool ParseView(std::istringstream& in, GameView& v) {
    int phase = 0, count = 0;
    if (!(in >> phase >> v.revision >> v.viewer >> v.owner >> v.current >> v.cabo >> v.round >> v.deck_count >> v.discard_count >> v.discard_top
        >> v.draw_pending >> v.from_deck >> v.reveal_pending >> v.drawn_value >> v.viewer_ready >> count)) return false;
    if (phase < 0 || phase > static_cast<int>(Phase::RoundPreparation) || count < 1 || count > 4 || v.viewer < 0 || v.viewer >= count || v.owner < 0 || v.owner >= count) return false;
    v.phase = static_cast<Phase>(phase);
    if ((v.phase == Phase::Playing || v.phase == Phase::RoundPreparation) && (v.current < 0 || v.current >= count)) return false;
    if (v.cabo < -1 || v.cabo >= count) return false;
    if (v.draw_pending && v.reveal_pending) return false;
    if (v.deck_count < 0 || v.deck_count > 52 || v.discard_count < 0 || v.discard_count > 52 || v.discard_top < -1 || v.discard_top > 13 || v.drawn_value < -1 || v.drawn_value > 13) return false;
    v.players.resize(count);
    for (auto& p : v.players) {
        int event = 0, n = 0;
        if (!(in >> std::quoted(p.username) >> p.score >> p.last_turn_score >> p.is_AI >> event >> p.last_action.count >> p.last_action.target
            >> p.last_action.own >> p.last_action.other >> std::quoted(p.last_action.target_name) >> n)) return false;
        if (n < 0 || n > 52 || p.username.empty() || p.username.size() > 160) return false;
        p.last_action.indices.resize(n);
        for (int& i : p.last_action.indices) if (!(in >> i) || i < 0 || i >= 52) return false;
        if (!(in >> n)) return false;
        if (n < 0 || n > 52 || event < 0 || event > static_cast<int>(EventType::Takeover)) return false;
        p.last_action.type = static_cast<EventType>(event);
        p.hand.resize(n);
        for (int& value : p.hand) if (!(in >> value) || value < -1 || value > 13) return false;
    }
    int n = 0;
    if (!(in >> n) || n < 0 || n > 2) return false;
    v.reveal_buffer.resize(n);
    for (auto& c : v.reveal_buffer) {
        if (!(in >> c.player >> c.index >> c.value) || c.player < 0 || c.player >= count || c.index < -1 || c.index >= 52 || c.value < 0 || c.value > 13) return false;
        if (c.index >= static_cast<int>(v.players[c.player].hand.size())) return false;
    }
    if (!(in >> n) || n < 0 || n > 4) return false;
    v.winners.resize(n);
    for (int& i : v.winners) if (!(in >> i) || i < 0 || i >= count) return false;
    return (in >> std::ws).eof();
}

inline std::wstring GetLocalIPAddress() {
    char hostname[256]{};
    if (gethostname(hostname, sizeof(hostname)) != 0) return L"127.0.0.1";
    addrinfo hints{}, * result = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    std::wstring ip = L"127.0.0.1";
    if (getaddrinfo(hostname, nullptr, &hints, &result) == 0) {
        for (auto* p = result; p; p = p->ai_next) {
            auto* address = reinterpret_cast<sockaddr_in*>(p->ai_addr);
            if ((ntohl(address->sin_addr.s_addr) >> 24) == 127) continue;
            wchar_t text[INET_ADDRSTRLEN]{};
            if (InetNtopW(AF_INET, &address->sin_addr, text, INET_ADDRSTRLEN)) {
                ip = text;
                break;
            }
        }
        freeaddrinfo(result);
    }
    return ip;
}

struct ServerState {
    HWND hwnd = nullptr;
    HWND notify = nullptr;
    SOCKET listener = INVALID_SOCKET;
    Game game;
    std::string room_code;
    std::map<SOCKET, Connection> connections;
    ULONGLONG ai_due = 0, finish_due = 0;
    bool dedicated = false, had_player = false, finished = false;

    ServerState(HWND notify, const std::string& code, DebugConsole* console, bool dedicated)
        : notify(notify), game(console), room_code(code), dedicated(dedicated) {
    }

    void RemoveLobbyPlayer(int player) {
        game.RemoveLobbyPlayer(player);
        for (auto& [other, c] : connections) if (c.player > player) --c.player;
    }

    void Drop(SOCKET socket) {
        auto it = connections.find(socket);
        if (it == connections.end()) return;
        int player = it->second.player;
        CloseSocket(socket, hwnd);
        connections.erase(it);
        if (player >= 0) {
            if (game.GetPhase() == Phase::Lobby) RemoveLobbyPlayer(player);
            else game.SetPlayerDisconnected(player);
        }
    }

    bool Queue(SOCKET socket, const std::string& message) {
        auto it = connections.find(socket);
        if (it == connections.end()) return false;
        auto& outgoing = it->second.outgoing;
        if (outgoing.size() + message.size() > MAX_QUEUE) return false;
        outgoing += message;
        return Flush(socket, outgoing);
    }

    void Broadcast() {
        serverPhase = game.GetPhase();
        std::vector<SOCKET> failed;
        do {
            failed.clear();
            for (const auto& [socket, c] : connections) {
                if (c.player >= 0 && !Queue(socket, SerializeView(game.BuildGameView(c.player)))) failed.push_back(socket);
            }
            for (SOCKET socket : failed) Drop(socket);
        } while (!failed.empty());
    }

    void ScheduleAI() {
        KillTimer(hwnd, TIMER_AI);
        if (game.IsCurrentPlayerAI()) {
            ai_due = GetTickCount64() + AI_INTERVAL;
            SetTimer(hwnd, TIMER_AI, AI_INTERVAL, nullptr);
        }
    }

    void Disconnect(SOCKET socket) {
        int revision = game.GetRevision();
        Drop(socket);
        if (game.GetRevision() != revision) {
            Broadcast();
            ScheduleAI();
        }
    }

    void Reject(SOCKET socket) {
        connections.at(socket).closing = true;
        if (!Queue(socket, "ERROR\n") || connections.at(socket).outgoing.empty()) Drop(socket);
    }

    void Process(SOCKET socket, const std::string& line) {
        auto& c = connections.at(socket);
        if (c.closing) return;
        std::istringstream in(line);
        std::string type;
        in >> type;
        if (c.player == -1) {
            std::string code, name;
            if (type != "JOIN" || !(in >> std::quoted(code) >> std::quoted(name)) || !(in >> std::ws).eof() || code != room_code || !ValidField(name)
                || (!dedicated && !had_player && !c.loopback)) {
                Reject(socket);
                return;
            }
            int player = game.AddPlayer(name);
            if (player == -1) {
                Reject(socket);
                return;
            }
            c.player = player;
            had_player = true;
            Broadcast();
            return;
        }
        if (type == "REMOVE") {
            int version = -1, player = -1;
            if (!(in >> version >> player) || !(in >> std::ws).eof() || game.GetPhase() != Phase::Lobby ||
                c.player != game.GetOwnerIndex() || version != game.GetRevision() ||
                player < 0 || player >= game.GetPlayerCount() || player == c.player) return;
            SOCKET removed = INVALID_SOCKET;
            for (const auto& [other, peer] : connections) {
                if (peer.player == player) {
                    removed = other;
                    break;
                }
            }
            if (removed != INVALID_SOCKET) {
                auto& peer = connections.at(removed);
                peer.player = -1;
                peer.closing = true;
                peer.accepted = GetTickCount64();
                if (!Queue(removed, "REMOVED\n") || peer.outgoing.empty()) {
                    shutdown(removed, SD_SEND);
                    Drop(removed);
                }
            }
            RemoveLobbyPlayer(player);
            Broadcast();
            return;
        }
        if (type == "ADD_AI" || type == "START") {
            if (!(in >> std::ws).eof()) return;
            if (c.player != game.GetOwnerIndex() || game.GetPhase() != Phase::Lobby) return;
            if (type == "ADD_AI") game.AddAIPlayer();
            else game.NewGame();
            Broadcast();
            ScheduleAI();
            return;
        }
        if (type != "ACTION") return;
        Action a;
        int version = -1, action = 0, n = 0;
        bool valid = static_cast<bool>(in >> version >> action >> a.own >> a.target >> a.other >> n);
        if (valid && n >= 0 && n <= 52 && action > 0 && action <= static_cast<int>(ActionType::Ready)) {
            a.type = static_cast<ActionType>(action);
            a.indices.resize(n);
            for (int& i : a.indices) if (!(in >> i)) valid = false;
            valid = valid && (in >> std::ws).eof();
        }
        else valid = false;
        bool round_confirmation = valid && version >= 0 && version <= game.GetRevision() && a.own == game.GetRoundNumber()
            && ((a.type == ActionType::NextRound && game.GetPhase() == Phase::RoundResults)
                || (a.type == ActionType::Ready && game.GetPhase() == Phase::RoundPreparation));
        if (valid && (version == game.GetRevision() || round_confirmation) && game.ProcessAction(c.player, a)) {
            Broadcast();
            ScheduleAI();
        }
        else if (!Queue(socket, SerializeView(game.BuildGameView(c.player)))) {
            Disconnect(socket);
            return;
        }
        if (connections.contains(socket) && !Queue(socket, "ACK\n")) Disconnect(socket);
    }

    void Receive(SOCKET socket) {
        char buffer[4096];
        while (connections.contains(socket)) {
            int count = recv(socket, buffer, sizeof(buffer), 0);
            if (count <= 0) {
                if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) return;
                Disconnect(socket);
                return;
            }
            connections.at(socket).incoming.append(buffer, count);
            while (connections.contains(socket)) {
                auto& input = connections.at(socket).incoming;
                size_t end = input.find('\n');
                if (end == std::string::npos) {
                    if (input.size() > MAX_LINE) Disconnect(socket);
                    break;
                }
                if (end > MAX_LINE) {
                    Disconnect(socket);
                    return;
                }
                std::string line = input.substr(0, end);
                input.erase(0, end + 1);
                Process(socket, line);
            }
        }
    }

    void Maintain() {
        ULONGLONG now = GetTickCount64();
        for (auto it = connections.begin(); it != connections.end();) {
            SOCKET socket = it->first;
            bool expired = it->second.player < 0 && now - it->second.accepted >= JOIN_TIMEOUT;
            ++it;
            if (expired) Drop(socket);
        }
        serverPlayerCount = game.GetPlayerCount();
        serverPhase = game.GetPhase();
        bool humans = false, queued = false;
        for (const auto& [socket, c] : connections) {
            if (c.player >= 0) {
                humans = true;
                queued = queued || !c.outgoing.empty();
            }
        }
        bool done = had_player && !humans;
        if (game.GetPhase() == Phase::Results) {
            if (!finish_due) finish_due = GetTickCount64() + 5000;
            done = !queued || GetTickCount64() >= finish_due;
        }
        if (!done) return;
        KillTimer(hwnd, TIMER_AI);
        if (!dedicated) {
            finished = true;
            return;
        }
        for (const auto& [socket, c] : connections) {
            shutdown(socket, SD_SEND);
            CloseSocket(socket, hwnd);
        }
        connections.clear();
        game.ResetRoom();
        had_player = false;
        finish_due = 0;
        serverPlayerCount = 0;
        serverPhase = Phase::Lobby;
    }

    void Accept() {
        while (true) {
            sockaddr_in address{};
            int length = sizeof(address);
            SOCKET socket = accept(listener, reinterpret_cast<sockaddr*>(&address), &length);
            if (socket == INVALID_SOCKET) break;
            if (connections.size() >= 16) {
                closesocket(socket);
                continue;
            }
            Connection c;
            c.accepted = GetTickCount64();
            c.loopback = (ntohl(address.sin_addr.s_addr) >> 24) == 127;
            if (WSAAsyncSelect(socket, hwnd, WM_SERVER_SOCKET, FD_READ | FD_WRITE | FD_CLOSE) == SOCKET_ERROR) {
                closesocket(socket);
                continue;
            }
            KeepAlive(socket);
            connections.emplace(socket, std::move(c));
        }
    }
};

inline LRESULT CALLBACK ServerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    auto* state = reinterpret_cast<ServerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
    case WM_SERVER_SOCKET:
    {
        if (!state) return 0;
        SOCKET socket = static_cast<SOCKET>(wParam);
        int event = WSAGETSELECTEVENT(lParam);
        if (socket == state->listener) {
            if (event == FD_ACCEPT && !WSAGETSELECTERROR(lParam)) state->Accept();
            return 0;
        }
        if (!state->connections.contains(socket)) return 0;
        if (WSAGETSELECTERROR(lParam)) {
            state->Disconnect(socket);
            return 0;
        }
        switch (event) {
        case FD_READ:
        case FD_CLOSE:
        {
            state->Receive(socket);
            if (event == FD_CLOSE) state->Disconnect(socket);
            break;
        }
        case FD_WRITE:
        {
            auto& c = state->connections.at(socket);
            if (!Flush(socket, c.outgoing) || (c.closing && c.outgoing.empty())) state->Disconnect(socket);
            break;
        }
        }
        return 0;
    }
    case WM_TIMER:
    {
        if (state && wParam == TIMER_AI) {
            if (state->game.IsCurrentPlayerAI()) {
                ULONGLONG now = GetTickCount64();
                if (now < state->ai_due) {
                    SetTimer(hwnd, TIMER_AI, static_cast<UINT>(state->ai_due - now), nullptr);
                    return 0;
                }
                Action a = state->game.GetAIAction();
                if (state->game.ProcessAction(state->game.GetCurrentPlayer(), a)) state->Broadcast();
            }
            state->ScheduleAI();
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

inline std::thread serverThread;
inline HANDLE serverStopEvent = nullptr;

inline void RunServer(HWND notify, std::string code, DebugConsole* console, HANDLE stop, bool dedicated) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        serverRunning = false;
        PostMessageW(notify, WM_SERVER_ERROR, 0, 0);
        return;
    }
    ServerState state(notify, code, console, dedicated);
    WNDCLASSW wc{};
    wc.lpfnWndProc = ServerWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"CABO.Server";
    RegisterClassW(&wc);
    state.hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, &state);
    state.listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(RoomPort(code));
    BOOL exclusive = TRUE;
    bool ready = state.hwnd && state.listener != INVALID_SOCKET;
    int error = 0;
    if (ready) {
        ready = setsockopt(state.listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) == 0
            && bind(state.listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0
            && listen(state.listener, SOMAXCONN) == 0
            && WSAAsyncSelect(state.listener, state.hwnd, WM_SERVER_SOCKET, FD_ACCEPT) == 0;
        if (!ready) error = WSAGetLastError();
    }
    if (ready) {
        SetTimer(state.hwnd, TIMER_MAINTAIN, 200, nullptr);
        PostMessageW(notify, WM_SERVER_READY, 0, 0);
        while (!state.finished && MsgWaitForMultipleObjectsEx(1, &stop, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0 + 1) {
            MSG msg{};
            while (!state.finished && WaitForSingleObject(stop, 0) != WAIT_OBJECT_0 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
                state.Maintain();
            }
        }
    }
    else PostMessageW(notify, WM_SERVER_ERROR, error, 0);
    for (const auto& [socket, c] : state.connections) {
        shutdown(socket, SD_SEND);
        CloseSocket(socket, state.hwnd);
    }
    if (state.listener != INVALID_SOCKET) CloseSocket(state.listener, state.hwnd);
    if (state.hwnd) {
        KillTimer(state.hwnd, TIMER_AI);
        KillTimer(state.hwnd, TIMER_MAINTAIN);
        DestroyWindow(state.hwnd);
    }
    WSACleanup();
    serverRunning = false;
}

inline bool StartServer(HWND notify, const std::string& code, DebugConsole* console, bool dedicated = false) {
    if (serverThread.joinable() || !ValidField(code)) return false;
    serverStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!serverStopEvent) return false;
    serverPlayerCount = 0;
    serverPhase = Phase::Lobby;
    serverRunning = true;
    serverThread = std::thread(RunServer, notify, code, console, serverStopEvent, dedicated);
    return true;
}

inline void StopServer() {
    if (serverStopEvent) SetEvent(serverStopEvent);
    if (serverThread.joinable()) serverThread.join();
    if (serverStopEvent) CloseHandle(serverStopEvent);
    serverStopEvent = nullptr;
}
