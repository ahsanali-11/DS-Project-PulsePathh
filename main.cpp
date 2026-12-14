#include "ui/PulsePathApp.h"

#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

int main() {
#ifdef _WIN32
    char executablePath[MAX_PATH];
    DWORD pathLength = GetModuleFileNameA(NULL, executablePath, MAX_PATH);
    if (pathLength == 0 || pathLength >= MAX_PATH) {
        std::cerr << "Could not find the application folder.\n";
        return 1;
    }

    std::string applicationPath(executablePath, pathLength);
    size_t lastSlash = applicationPath.find_last_of("\\/");
    if (lastSlash == std::string::npos ||
        !SetCurrentDirectoryA(applicationPath.substr(0, lastSlash + 1).c_str())) {
        std::cerr << "Could not open the application folder.\n";
        return 1;
    }
#endif

    PulsePathApp application;
    if (!application.start()) return 1;
    application.run();
    return 0;
}
