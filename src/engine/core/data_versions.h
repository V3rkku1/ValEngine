// The version of what each file read from the game holds: data_versions.txt, which the extractor reads too.
#pragma once
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

class DataVersions {
public:
    explicit DataVersions(const std::string& text);
    static const DataVersions& current();  // the one this application was built with
    // name: inside the data folder, with "/". The sum of the lines it fits; 0 for a file that is never read again.
    int of(const std::string& name) const;
    static int madeWith(const std::filesystem::path& file);  // 1 when nothing says it
    bool isOld(const std::filesystem::path& data, const std::string& name) const;  // it exists, and has a lower number
    std::vector<std::string> old(const std::filesystem::path& data) const;  // all of them but the skins, which are read as they are used
private:
    std::vector<std::pair<std::string, int>> lines_;
};
