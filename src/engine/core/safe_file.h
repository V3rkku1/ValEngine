#pragma once
#include <filesystem>

// Puts a file written aside in the place of the definitive one. What was there stays whole until the new one is on the disk, even if
// the power goes out.
bool settleFile(const std::filesystem::path& fresh, const std::filesystem::path& file);
