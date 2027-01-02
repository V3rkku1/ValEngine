// The first time everything but the skins is read from the installed VALORANT before the game opens, and the screen says what is going on.
// After a version that reads something else, only what the game needs to open: the rest is read while playing (App::startReaders).
#pragma once
#include "game/weapons/skins.h"
#include <filesystem>
#include <list>
#include <optional>
#include <string>
#include <vector>

class Setup {
public:
    enum State { Waiting, Reading, Ready, Failed };

    struct Job {
        std::string name, now;  // now: what it is doing, or why it failed
        std::vector<std::string> args;
        int parts = 1, done = 0;  // files
        State state = Waiting;
        std::unique_ptr<GameReader> reader;
        bool optional = false;  // waited for, but the game opens without it
    };

    Setup(const std::filesystem::path& data, bool ascentComes);  // finds what is missing. ascentComes: it is being read while one plays
    bool needed() const { return !jobs.empty(); }
    void step(double time);  // a few at a time
    void retry();
    bool finished() const;
    bool failed() const;  // nothing else is running, and something went wrong
    const std::optional<std::string>& blocked() const { return blocked_; }  // why nothing at all can be read: no key, no mappings, no VALORANT
    float progress() const;
    std::list<Job> jobs;
private:
    std::filesystem::path data_;
    double checked_ = 0;
    bool opened_ = false;  // a reader already opened the packages of the game
    std::optional<std::string> blocked_;
};
