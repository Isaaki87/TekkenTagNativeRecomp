// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Tekken 5 Native Recomp contributors
#include "ironcheats/core/cheats.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>

namespace ironcheats {

Values::Values(const std::vector<CheatInfo> &cheats) : cheats_(cheats) {
    if (cheats_.size() > kMaxCheats) cheats_.resize(kMaxCheats);
    reset();
}

int Values::index(const char *id) const {
    for (std::size_t i = 0; i < cheats_.size(); ++i)
        if (std::strcmp(cheats_[i].id, id) == 0) return static_cast<int>(i);
    return -1;
}

bool Values::set(int index, std::int64_t value) {
    if (index < 0 || static_cast<std::size_t>(index) >= cheats_.size()) return false;
    const CheatInfo &c = cheats_[static_cast<std::size_t>(index)];
    if (value < c.low || value > c.high) return false;
    if (c.kind == Kind::toggle && value != 0 && value != 1) return false;
    value_[static_cast<std::size_t>(index)].store(value, std::memory_order_relaxed);
    generation_.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void Values::reset() {
    for (std::size_t i = 0; i < cheats_.size(); ++i) value_[i].store(cheats_[i].standard, std::memory_order_relaxed);
    generation_.fetch_add(1, std::memory_order_relaxed);
}

std::vector<int> Values::active() const {
    std::vector<int> out;
    for (std::size_t i = 0; i < cheats_.size(); ++i)
        if (value_[i].load(std::memory_order_relaxed) != cheats_[i].standard) out.push_back(static_cast<int>(i));
    return out;
}

bool Values::any_active() const { return enabled() && !active().empty(); }

std::string format_value(const CheatInfo &info, std::int64_t value) {
    if (info.kind == Kind::multiplier) {
        char text[32];
        std::snprintf(text, sizeof text, "%.3f", static_cast<double>(value) / 1000.0);
        std::string s = text;
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
        return s;
    }
    return std::to_string(value);
}

bool parse_value(const CheatInfo &info, const std::string &text, std::int64_t &value) {
    if (text.empty()) return false;
    errno = 0;
    char *end = nullptr;
    if (info.kind == Kind::multiplier) {
        const double v = std::strtod(text.c_str(), &end);
        if (errno || *end || !std::isfinite(v)) return false;
        const double t = std::round(v * 1000.0);
        if (std::fabs(t - v * 1000.0) > 1e-6 || t < static_cast<double>(info.low) || t > static_cast<double>(info.high)) return false;
        value = static_cast<std::int64_t>(t);
        return true;
    }
    const long long v = std::strtoll(text.c_str(), &end, 10);
    if (errno || *end || v < info.low || v > info.high) return false;
    if (info.kind == Kind::toggle && v != 0 && v != 1) return false;
    value = v;
    return true;
}

static std::string trim(std::string s) {
    const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && space(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && space(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}

LoadReport parse(const std::string &text, Values &values) {
    LoadReport report;
    std::istringstream in(text);
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        ++number;
        if (const auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        line = trim(line);
        if (line.empty()) continue;
        const auto eq = line.find('=');
        const std::string key = eq == std::string::npos ? line : trim(line.substr(0, eq));
        const std::string val = eq == std::string::npos ? std::string() : trim(line.substr(eq + 1));
        const auto problem = [&](const char *what) {
            report.problems.push_back("línea " + std::to_string(number) + " (" + key + "): " + what);
        };
        if (key == "enabled") {
            if (val == "0" || val == "1") values.set_enabled(val == "1");
            else problem("se esperaba 0 o 1");
            continue;
        }
        const int i = values.index(key.c_str());
        if (i < 0) { problem("truco desconocido"); continue; }
        std::int64_t v = 0;
        if (!parse_value(values.cheats()[static_cast<std::size_t>(i)], val, v) || !values.set(i, v)) problem("valor no válido; se queda el predeterminado");
    }
    return report;
}

std::string serialize(const Values &values) {
    std::string out = "# IronCheats. Todo está desactivado por defecto; este archivo lo escribe el menú (F1, Trucos).\n";
    out += "enabled = " + std::string(values.enabled() ? "1" : "0") + "\n";
    for (std::size_t i = 0; i < values.cheats().size(); ++i) {
        const CheatInfo &c = values.cheats()[i];
        out += std::string(c.id) + " = " + format_value(c, values.get(static_cast<int>(i))) + "\n";
    }
    return out;
}

LoadReport load(const std::filesystem::path &file, Values &values) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::ostringstream text;
    text << in.rdbuf();
    LoadReport report = parse(text.str(), values);
    report.existed = true;
    return report;
}

bool save(const std::filesystem::path &file, const Values &values) {
    const std::filesystem::path next = file.string() + ".new";
    {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << serialize(values);
        out.flush();
        if (!out) return false;
    }
    std::error_code e;
    std::filesystem::rename(next, file, e);
    if (e) std::filesystem::remove(next, e);
    return !e;
}

}  // namespace ironcheats
