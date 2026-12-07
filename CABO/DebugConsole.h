#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <conio.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _DEBUG
inline std::atomic<bool> DEBUG = true;
#else
inline std::atomic<bool> DEBUG = false;
#endif

class DebugConsole {
public:
    DebugConsole(const std::string& filename = "") {
        if (!DEBUG) return;
        console_thread = std::thread([this, filename] {
            bool attached = AllocConsole() != FALSE;
            if (attached) {
                FILE* file = nullptr;
                freopen_s(&file, "CONOUT$", "w", stdout);
                SetConsoleTitleW(L"Debug Console (Press ESC to exit)");
                HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
                DWORD mode = 0;
                if (GetConsoleMode(input, &mode)) SetConsoleMode(input, (mode & ~ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS);
                HWND hwnd = GetConsoleWindow();
                if (hwnd) DeleteMenu(GetSystemMenu(hwnd, FALSE), SC_CLOSE, MF_BYCOMMAND);
            }
            std::ofstream logfile;
            if (!filename.empty()) logfile.open(filename);
            while (true) {
                std::vector<std::string> buffer;
                if (attached && _kbhit() && _getch() == VK_ESCAPE) {
                    std::lock_guard<std::mutex> lock(m);
                    DEBUG = false;
                }
                {
                    std::unique_lock<std::mutex> lock(m);
                    cv.wait_for(lock, std::chrono::milliseconds(50), [&] { return !DEBUG || !messages.empty(); });
                    buffer.swap(messages);
                }
                for (const auto& message : buffer) {
                    if (attached) std::cout << message;
                    if (logfile.is_open()) logfile << message;
                }
                if (attached && !buffer.empty()) std::cout.flush();
                if (logfile.is_open() && !buffer.empty()) logfile.flush();
                if (!DEBUG) {
                    std::lock_guard<std::mutex> lock(m);
                    if (messages.empty()) break;
                }
            }
            if (attached) FreeConsole();
            });
    }

    ~DebugConsole() {
        {
            std::lock_guard<std::mutex> lock(m);
            DEBUG = false;
        }
        cv.notify_one();
        if (console_thread.joinable()) console_thread.join();
    }

    DebugConsole(const DebugConsole&) = delete;
    DebugConsole& operator=(const DebugConsole&) = delete;

    template<typename... Args>
    void Log(const Args&... args) {
        if (!DEBUG) return;
        std::ostringstream stream;
        (stream << ... << args);
        stream << '\n';
        {
            std::lock_guard<std::mutex> lock(m);
            if (!DEBUG) return;
            messages.push_back(stream.str());
        }
        cv.notify_one();
    }

private:
    std::thread console_thread;
    std::mutex m;
    std::condition_variable cv;
    std::vector<std::string> messages;
};
