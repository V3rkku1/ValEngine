// Rebuilds the skin file the extraction split into chunks (tools/extractor, Chunks).
#pragma once
#include "engine/core/bytes.h"
#include <string>
#include <vector>
// If "b" is a chunk list, replaces it with the whole content. "file" is the skin's path: the chunks are in ../chunks.
void joinChunks(Bytes& b, const std::wstring& file);
