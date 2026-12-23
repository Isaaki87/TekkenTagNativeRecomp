// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// IronCheats Core: the part every game shares. A game adapter describes its cheats (CheatInfo); the core keeps their
// values, checks them, reads and writes them as text, and lets the emulation thread read them without a lock. Nothing
// here knows a game's addresses, structures or logic.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ironcheats {

enum class Kind {
    toggle,      // 0 off, 1 on
    multiplier,  // a factor in thousandths (1000 = x1), between low and high
    amount,      // a whole number between low and high
};

enum class Scope { game, player1, player2 };

struct CheatInfo {
    const char *id;            // the key in the file: stable, ASCII, never translated
    const char *label;         // the menu's words (Spanish source; the menu translates)
    const char *help;
    Kind kind;
    Scope scope;
    std::int64_t low, high;    // the range a value must be in (thousandths for a multiplier)
    std::int64_t standard;     // the value when off: never changes what the game does
    std::vector<std::int64_t> presets;  // the values the menu offers first
    bool in_match;             // may change during a fight; false: it waits for the next one
};

inline constexpr std::size_t kMaxCheats = 32;

// One value per cheat, readable from any thread. The menu writes, the emulation reads.
class Values {
public:
    explicit Values(const std::vector<CheatInfo> &cheats);
    const std::vector<CheatInfo> &cheats() const { return cheats_; }
    int index(const char *id) const;                     // -1 when the game has no such cheat
    std::int64_t get(int index) const { return value_[static_cast<std::size_t>(index)].load(std::memory_order_relaxed); }
    // The value is checked first: out of range or not whole, it is refused (false) and nothing changes.
    bool set(int index, std::int64_t value);
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }  // the general switch
    void set_enabled(bool on) { enabled_.store(on, std::memory_order_relaxed); }
    void reset();                                        // every cheat to its standard value; the switch is kept
    bool any_active() const;                             // the switch on and at least one value not standard
    std::vector<int> active() const;                     // indices of the values that are not standard
    std::uint64_t generation() const { return generation_.load(std::memory_order_relaxed); }  // bumps on every change

private:
    std::vector<CheatInfo> cheats_;
    std::array<std::atomic<std::int64_t>, kMaxCheats> value_{};
    std::atomic<bool> enabled_{false};
    std::atomic<std::uint64_t> generation_{0};
};

// Text: "enabled = 0|1" and "<id> = <value>" lines; multipliers as decimals ("1.5"). '#' starts a comment.
struct LoadReport {
    bool existed = false;
    std::vector<std::string> problems;  // lines left out: an invalid value keeps the standard one
};
LoadReport parse(const std::string &text, Values &values);
std::string serialize(const Values &values);
LoadReport load(const std::filesystem::path &file, Values &values);
bool save(const std::filesystem::path &file, const Values &values);  // beside the file, then renamed over it

// "x1.5", "123456", "sí"/"no" style formatting is the menu's; these are for files and logs.
std::string format_value(const CheatInfo &info, std::int64_t value);
bool parse_value(const CheatInfo &info, const std::string &text, std::int64_t &value);

}  // namespace ironcheats
