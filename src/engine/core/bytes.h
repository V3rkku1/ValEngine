// A whole file in memory. The map has hundreds of megabytes: they are read by several threads, over memory that is not cleaned first.
#pragma once
#include <filesystem>
#include <memory>
#include <vector>

template <class T> struct Uncleaned : std::allocator<T> {
    template <class U> struct rebind { using other = Uncleaned<U>; };
    template <class U> void construct(U* p) noexcept { ::new (static_cast<void*>(p)) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new (static_cast<void*>(p)) U(std::forward<A>(a)...); }
};
using Bytes = std::vector<char, Uncleaned<char>>;

bool readWhole(const std::filesystem::path& file, Bytes& to);  // false: it cannot be opened or read
