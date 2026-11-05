#include <Windows.h>

#include "DebugConsole.h"

#ifdef _DEBUG
std::atomic<bool> DEBUG = true;
#else
std::atomic<bool> DEBUG = false;
#endif

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    DebugConsole console("debug.log");
    for (int i = 0; i < 1000; ++i) {
        console.log("Log ", i, ".");
    }
    for (int i = 0; i < 3; ++i) {
        int r = MessageBox(NULL, TEXT("message"), TEXT("window"), MB_CANCELTRYCONTINUE);
        console.log("MessageBox returned: ", r);
	}
    return 0;
}
