// In the place of the game, for update_tests: it opens, unless there is a breaks.txt next to it, and writes what it found.
#include "update/install.h"
#include <windows.h>
#include <fstream>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wchar_t self[32768];
    GetModuleFileNameW(nullptr, self, 32768);
    const auto play = std::filesystem::path(self).parent_path();
    std::error_code e;
    if (std::filesystem::exists(play / L"breaks.txt", e)) {
        std::filesystem::remove(play / L"breaks.txt", e);
        return 3;
    }
    const std::string failed = update::opened(play);
    if (!failed.empty()) std::ofstream(play / L"told.txt") << failed;
    std::ofstream(play / L"opened.txt") << "1";
    return 0;
}
