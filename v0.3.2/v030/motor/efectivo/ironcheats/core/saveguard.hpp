// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
// IronCheats SaveGuard: what a game saves on its memory card while cheats are or have been in use stays off the disk
// for the rest of that session (held), so nothing obtained with them reaches the player's card unless they asked for it
// in so many words. A permanent change first makes a checked copy of the card; restoring one of those copies is done
// when the game starts next, before the card is opened, so the running game can never write over it.
// Game-neutral: the game gives the card file and a test for a whole, usable image.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace ironcheats {

class SaveGuard {
public:
    using Check = std::function<bool(const std::filesystem::path &)>;
    // card: the card file. folder: where the copies and the pending restore are kept (created when needed).
    void open(const std::filesystem::path &card, const std::filesystem::path &folder, Check whole);

    // From now on and until the game is started again, nothing goes to the card file. Never undone in a session: the
    // game's memory may already hold what the cheats gave.
    void hold(const char *why);
    bool holding() const { return holding_.load(std::memory_order_relaxed); }
    std::string why() const;
    // The card writer's question for each image the game hands over: false while holding (the image is dropped and
    // counted; the game is told it was stored, as an unplugged card that keeps its data would not be).
    bool may_store();
    std::uint64_t held() const { return held_.load(std::memory_order_relaxed); }

    // A copy of the card as it is on disk now, read back and compared. name: the copy's file name.
    bool backup(std::string &name, std::string &error);
    std::vector<std::string> backups() const;  // newest first
    // Asks for `name` to replace the card the next time the game starts. The card stays as it is until then.
    bool request_restore(const std::string &name, std::string &error);
    bool restore_pending(std::string &name) const;
    void cancel_restore();
    // At start, before the card is opened: a pending restore is carried out. The card it replaces is kept as a copy
    // too, so a restore can itself be undone. note: what happened, for the player; empty: nothing pending.
    static bool apply_pending(const std::filesystem::path &card, const std::filesystem::path &folder, const Check &whole, std::string &note);

private:
    std::filesystem::path card_, folder_;
    Check whole_;
    std::atomic<bool> holding_{false};
    std::atomic<std::uint64_t> held_{0};
    std::string why_;
};

}  // namespace ironcheats
