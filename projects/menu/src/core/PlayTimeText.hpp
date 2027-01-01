#pragma once
// How much a game was played, and how long ago, in words.

#include <nxui/core/I18n.hpp>

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>

// pdm counts in minutes; the older systems, in seconds.
inline std::int64_t posixOf(std::uint64_t t) {
    return t != 0 && t < 100'000'000ULL ? static_cast<std::int64_t>(t * 60) : static_cast<std::int64_t>(t);
}

inline std::string playTime(std::uint64_t seconds) {
    const unsigned h = static_cast<unsigned>(seconds / 3600), m = static_cast<unsigned>(seconds / 60 % 60);
    char buf[32];
    if (h == 0) std::snprintf(buf, sizeof(buf), "%u min", m);
    else if (h < 10 && m) std::snprintf(buf, sizeof(buf), "%u h %u min", h, m);
    else std::snprintf(buf, sizeof(buf), "%u h", h);
    return buf;
}

inline std::string ago(std::int64_t when) {
    auto& i18n = nxui::I18n::instance();
    const std::int64_t s = static_cast<std::int64_t>(std::time(nullptr)) - when;
    if (s < 60) return i18n.tr("social.just_now", "just now");
    char buf[64];
    if (s < 3600)
        std::snprintf(buf, sizeof(buf), i18n.tr("social.min_ago", "%d min ago").c_str(), (int)(s / 60));
    else if (s < 2 * 86400) // the text for days is a plural
        std::snprintf(buf, sizeof(buf), i18n.tr("social.hours_ago", "%d h ago").c_str(), (int)(s / 3600));
    else if (s < 60 * 86400) // (and so is that for months)
        std::snprintf(buf, sizeof(buf), i18n.tr("social.days_ago", "%d days ago").c_str(), (int)(s / 86400));
    else
        std::snprintf(buf, sizeof(buf), i18n.tr("social.months_ago", "%d months ago").c_str(), (int)(s / (86400 * 30)));
    return buf;
}
