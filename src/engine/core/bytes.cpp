#include "engine/core/bytes.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <thread>

bool readWhole(const std::filesystem::path& file, Bytes& to) {
    const HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER size{};
    if (h == INVALID_HANDLE_VALUE || !GetFileSizeEx(h, &size)) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        return false;
    }
    to.resize(size_t(size.QuadPart));
    constexpr size_t kPart = 8 << 20;
    const size_t parts = (to.size() + kPart - 1) / kPart;
    std::atomic<size_t> next = 0;
    std::atomic<bool> good = true;
    const auto work = [&] {
        for (size_t k; good && (k = next++) < parts;) {
            const size_t from = k * kPart;
            const DWORD want = DWORD(std::min(kPart, to.size() - from));
            OVERLAPPED at{};
            at.Offset = DWORD(from);
            at.OffsetHigh = DWORD(uint64_t(from) >> 32);
            DWORD got = 0;
            if (!ReadFile(h, to.data() + from, want, &got, &at) || got != want) good = false;
        }
    };
    std::vector<std::thread> others;
    for (size_t k = 1; k < std::min<size_t>(parts, 4); k++) others.emplace_back(work);
    work();
    for (auto& t : others) t.join();
    CloseHandle(h);
    return good;
}
