#include "AppMain.h"

#include <windows.h>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    AppMain app;
    if (!app.Initialize(hInstance)) {
        return 1;
    }

    const int exitCode = app.Run();
    app.Shutdown();
    return exitCode;
}
