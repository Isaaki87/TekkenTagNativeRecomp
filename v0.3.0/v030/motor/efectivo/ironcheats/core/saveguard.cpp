// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
#include "ironcheats/core/saveguard.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <iterator>
#include <mutex>

namespace ironcheats {

namespace fs = std::filesystem;

namespace {

std::mutex g_why;
constexpr const char *kPending = "restore.pending";

bool same_bytes(const fs::path &a, const fs::path &b) {
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    if (!x || !y) return false;
    return std::equal(std::istreambuf_iterator<char>(x), std::istreambuf_iterator<char>(), std::istreambuf_iterator<char>(y), std::istreambuf_iterator<char>());
}

// A copy beside its final name, compared, then renamed: there is never half a copy under a copy's name.
bool checked_copy(const fs::path &from, const fs::path &to, std::string &error) {
    std::error_code ec;
    const fs::path part = to.string() + ".part";
    fs::remove(part, ec);
    fs::copy_file(from, part, ec);
    if (ec || !same_bytes(from, part)) {
        fs::remove(part, ec);
        error = "no se pudo copiar " + from.filename().string();
        return false;
    }
    fs::rename(part, to, ec);
    if (ec) {
        fs::remove(part, ec);
        error = "no se pudo crear " + to.filename().string();
        return false;
    }
    return true;
}

std::string stamp_name(const fs::path &card, const fs::path &folder, const char *kind) {
    char when[32];
    const std::time_t t = std::time(nullptr);
    std::strftime(when, sizeof when, "%Y%m%d-%H%M%S", std::localtime(&t));
    std::string base = card.stem().string() + "-" + kind + "-" + when;
    std::string name = base + ".ps2";
    std::error_code ec;
    for (int n = 2; fs::exists(folder / name, ec); ++n) name = base + "-" + std::to_string(n) + ".ps2";
    return name;
}

bool plain_name(const std::string &name) {
    return !name.empty() && name.find_first_of("/\\:") == std::string::npos && name != "." && name != ".." && fs::path(name).extension() == ".ps2";
}

}  // namespace

void SaveGuard::open(const fs::path &card, const fs::path &folder, Check whole) {
    card_ = card, folder_ = folder, whole_ = std::move(whole);
}

void SaveGuard::hold(const char *why) {
    const std::lock_guard lock(g_why);
    if (!holding_.exchange(true)) why_ = why;
}

std::string SaveGuard::why() const {
    const std::lock_guard lock(g_why);
    return why_;
}

bool SaveGuard::may_store() {
    if (!holding()) return true;
    held_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

bool SaveGuard::backup(std::string &name, std::string &error) {
    std::error_code ec;
    if (card_.empty() || !whole_ || !whole_(card_)) {
        error = "no hay una tarjeta de memoria válida que copiar";
        return false;
    }
    fs::create_directories(folder_, ec);
    name = stamp_name(card_, folder_, "copia");
    if (!checked_copy(card_, folder_ / name, error)) return false;
    if (!whole_(folder_ / name)) {
        fs::remove(folder_ / name, ec);
        error = "la copia no es una tarjeta completa";
        return false;
    }
    return true;
}

std::vector<std::string> SaveGuard::backups() const {
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && it->path().extension() == ".ps2") out.push_back(it->path().filename().string());
    std::sort(out.begin(), out.end(), std::greater<>());  // the names carry the time
    return out;
}

bool SaveGuard::request_restore(const std::string &name, std::string &error) {
    if (!plain_name(name) || !whole_ || !whole_(folder_ / name)) {
        error = "esa copia no es una tarjeta completa";
        return false;
    }
    const fs::path next = folder_ / (std::string(kPending) + ".new");
    {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        out << name << "\n";
        if (!out.flush()) {
            error = "no se pudo anotar la restauración";
            return false;
        }
    }
    std::error_code ec;
    fs::rename(next, folder_ / kPending, ec);
    if (ec) error = "no se pudo anotar la restauración";
    return !ec;
}

bool SaveGuard::restore_pending(std::string &name) const {
    std::ifstream in(folder_ / kPending);
    return in && std::getline(in, name) && plain_name(name);
}

void SaveGuard::cancel_restore() {
    std::error_code ec;
    fs::remove(folder_ / kPending, ec);
}

bool SaveGuard::apply_pending(const fs::path &card, const fs::path &folder, const Check &whole, std::string &note) {
    std::string name;
    {
        std::ifstream in(folder / kPending);
        if (!in || !std::getline(in, name)) return true;
    }
    std::error_code ec;
    const auto done = [&](bool ok, std::string text) {
        fs::remove(folder / kPending, ec);
        note = std::move(text);
        return ok;
    };
    if (!plain_name(name) || !whole(folder / name)) return done(false, "IronCheats: la copia que se iba a restaurar ya no es válida. La tarjeta no se ha tocado.");
    std::string error;
    if (whole(card)) {  // the card being replaced is kept too
        const std::string before = stamp_name(card, folder, "antes-de-restaurar");
        if (!checked_copy(card, folder / before, error)) return done(false, "IronCheats: no se pudo guardar la tarjeta actual antes de restaurar. No se ha tocado.");
    }
    if (!checked_copy(folder / name, card.string() + ".restore", error) || !whole(card.string() + ".restore"))
        return done(false, "IronCheats: no se pudo preparar la restauración. La tarjeta no se ha tocado.");
    fs::rename(card.string() + ".restore", card, ec);
    if (ec) {
        fs::remove(card.string() + ".restore", ec);
        return done(false, "IronCheats: no se pudo restaurar la tarjeta. No se ha tocado.");
    }
    return done(true, "IronCheats: tarjeta restaurada desde la copia " + name + ".");
}

}  // namespace ironcheats
