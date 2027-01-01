// Shaders, from their text to what the video card takes. The result of each one is kept in a folder, by a hash of its text: compiling
// them takes most of a second, every time a place opens.
#pragma once
#include <d3dcommon.h>
#include <filesystem>

void keepShaders(const std::filesystem::path& folder);  // where; without it, only for as long as the program runs
// As D3DCompile. why: the errors, which can be null.
HRESULT compileShader(const char* source, size_t size, const char* entry, const char* target, UINT flags, ID3DBlob** code, ID3DBlob** why);
