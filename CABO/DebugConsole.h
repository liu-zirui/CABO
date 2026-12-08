#pragma once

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
        console_thread = std::thread([this, filename]() {
            AllocConsole();
            std::ofstream logfile;
            if (!filename.empty()) logfile.open(filename);
            FILE* file;
            freopen_s(&file, "CONOUT$", "w", stdout);
            HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
            DWORD mode;
            if (GetConsoleMode(input, &mode)) {
                mode &= ~ENABLE_QUICK_EDIT_MODE;
                mode |= ENABLE_EXTENDED_FLAGS;
                SetConsoleMode(input, mode);
            }
            HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
            keyboard_thread = std::thread([this] {
                while (_getch() != VK_ESCAPE) {}
                {
                    std::unique_lock<std::mutex> lock(m);
                    DEBUG = false;
                }
                cv.notify_one();
                });
            size_t last_width = 0;
            size_t last_height = 0;
            bool needs_update = true;
            system("cls");
            std::cout << TITLE << "\n\n";
            while (true) {
                {
                    std::unique_lock<std::mutex> lock(m);
                    cv.wait_for(lock, std::chrono::milliseconds(REFRESH_INTERVAL));
                    if (!messages.empty()) {
                        needs_update = true;
                        messages.swap(write_buffer);
                    }
                }
                for (auto& message : write_buffer) {
                    if (logfile.is_open()) logfile << message;
                    print_buffer.push_back(message);
                }
                if (logfile.is_open() && !write_buffer.empty()) logfile.flush();
                write_buffer.clear();
                if (!DEBUG) break;
                if (print_buffer.size() > PRINT_BUFFER_SIZE) print_buffer.erase(print_buffer.begin(), print_buffer.end() - PRINT_BUFFER_SIZE);
                CONSOLE_SCREEN_BUFFER_INFO info;
                GetConsoleScreenBufferInfo(output, &info);
                size_t width = info.srWindow.Right - info.srWindow.Left + 1;
                size_t height = info.srWindow.Bottom - info.srWindow.Top + 1;
                if (width != last_width || height != last_height) needs_update = true;
                last_width = width;
                last_height = height;
                if (needs_update) {
                    system("cls");
                    std::cout << TITLE << "\n\n";
                    size_t titleLines = (sizeof(TITLE) + width - 2) / width;
                    size_t remaining = height > titleLines + 2 ? height - titleLines - 2 : 0;
                    size_t start = print_buffer.size();
                    while (start > 0 && remaining > 0) {
                        const auto& message = print_buffer[start - 1];
                        size_t length = message.empty() ? 0 : message.size() - 1;
                        size_t lines = (length + width - 1) / width;
                        if (lines == 0) lines = 1;
                        if (lines > remaining) break;
                        remaining -= lines;
                        --start;
                    }
                    for (size_t i = start; i < print_buffer.size(); ++i) std::cout << print_buffer[i];
                    std::cout.flush();
                    needs_update = false;
                }
            }
            if (keyboard_thread.joinable()) keyboard_thread.join();
            system("cls");
            std::cout << EXIT_MESSAGE << std::endl;
            if (logfile.is_open()) {
                logfile.flush();
                logfile.close();
            }
            FreeConsole();
            });
    }

    ~DebugConsole() {
        if (console_thread.joinable()) console_thread.join();
    }

    DebugConsole(const DebugConsole&) = delete;
    DebugConsole& operator=(const DebugConsole&) = delete;

    template<typename... Args>
    void Log(const Args&... args) {
        std::ostringstream stream;
        (stream << ... << args);
        stream << '\n';
        {
            std::unique_lock<std::mutex> lock(m);
            if (!DEBUG) return;
            messages.push_back(stream.str());
        }
        cv.notify_one();
    }

private:
    std::thread console_thread, keyboard_thread;
    std::mutex m;
    std::condition_variable cv;
    std::vector<std::string> messages, write_buffer, print_buffer;
    static constexpr size_t PRINT_BUFFER_SIZE = 100;
    static constexpr int REFRESH_INTERVAL = 10;
    static constexpr char TITLE[] = "Debug Console (Press ESC to exit)";
    static constexpr char EXIT_MESSAGE[] = "Debug Console closed.";
};
