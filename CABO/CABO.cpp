// Windows-specific headers
#include <Windows.h>

// C++ standard library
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

// Project headers
#include "DebugConsole.h"

#ifdef _DEBUG
std::atomic<bool> DEBUG = true;
#else
std::atomic<bool> DEBUG = false;
#endif

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int) {
    DebugConsole console("debug.log");
    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = h;
    wc.lpszClassName = L"CABO";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, L"CABO", L"CABO",
        WS_OVERLAPPEDWINDOW, 100, 100, 800, 600,
        nullptr, nullptr, h, nullptr);
    ShowWindow(hwnd, SW_SHOW);
	UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
