#pragma once

// Signing in to Spotify with a code (OAuth's device flow): what is asked and
// what the answers mean. The menu gets the tokens and leaves them in
// oauth.json; our Switify signs in with them when it starts.

#include <algorithm>
#include <string>
#include <nlohmann/json.hpp>

namespace switchu::spotify {

inline constexpr const char* kDeviceUrl = "https://accounts.spotify.com/oauth2/device/authorize";
inline constexpr const char* kTokenUrl = "https://accounts.spotify.com/api/token";
inline constexpr const char* kPairUrl = "https://spotify.com/pair";
inline constexpr const char* kOAuthPath = "sdmc:/config/Switify/oauth.json";
// Spotify's own desktop program, as Switify presents itself (WEB_CLIENT_ID there).
inline constexpr const char* kClientId = "65b708073fc0480ea92a077233ca87bd";

inline std::string deviceForm() {
    return std::string("client_id=") + kClientId +
        "&scope=streaming,app-remote-control,playlist-modify-private,playlist-modify-public,"
        "playlist-read,playlist-read-collaborative,playlist-read-private,user-follow-read,"
        "user-library-modify,user-library-read,user-modify-playback-state,user-personalized,"
        "user-read-currently-playing,user-read-play-history,user-read-playback-position,"
        "user-read-playback-state,user-read-private,user-read-recently-played,user-top-read";
}

struct DeviceCode {
    std::string device;  // ours, for asking; in a form it goes percent-encoded
    std::string user;    // the one to type
    std::string link;    // the QR's: the page with the code already in it
    float interval = 5.f;
    float lifetime = 600.f;
};

inline std::string formEncode(const std::string& text) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        const bool plain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
            || c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) out += static_cast<char>(c);
        else { out += '%'; out += kHex[c >> 4]; out += kHex[c & 15]; }
    }
    return out;
}

inline std::string tokenForm(const DeviceCode& code) {
    return std::string("client_id=") + kClientId +
        "&grant_type=urn:ietf:params:oauth:grant-type:device_code&device_code=" + formEncode(code.device);
}

inline std::string text(const nlohmann::json& object, const char* key) {
    const auto it = object.is_object() ? object.find(key) : object.end();
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

inline float seconds(const nlohmann::json& object, const char* key, float fallback) {
    const auto it = object.is_object() ? object.find(key) : object.end();
    return it != object.end() && it->is_number() ? it->get<float>() : fallback;
}

// Empty codes: not an answer to use.
inline DeviceCode readDeviceCode(long status, const std::string& body) {
    DeviceCode code;
    const auto json = nlohmann::json::parse(body, nullptr, false);
    if (status != 200 || json.is_discarded()) return code;
    code.device = text(json, "device_code");
    code.user = text(json, "user_code");
    code.link = text(json, "verification_uri_complete");
    if (code.link.empty()) code.link = std::string(kPairUrl) + "?code=" + formEncode(code.user);
    code.interval = std::clamp(seconds(json, "interval", 5.f), 5.f, 30.f);
    code.lifetime = std::max(60.f, seconds(json, "expires_in", 600.f));
    return code;
}

enum class Answer { Wait, WaitLonger, Accepted, Refused };

// Accepted: `file` is what goes in oauth.json.
inline Answer readToken(long status, const std::string& body, std::string& file) {
    const auto json = nlohmann::json::parse(body, nullptr, false);
    if (json.is_discarded()) return Answer::Wait; // the network's page, not Spotify's: again
    if (status == 200) {
        const std::string access = text(json, "access_token"), refresh = text(json, "refresh_token");
        if (access.empty() || refresh.empty()) return Answer::Refused;
        file = nlohmann::json{{"access_token", access}, {"refresh_token", refresh}}.dump();
        return Answer::Accepted;
    }
    const std::string error = text(json, "error");
    if (error == "slow_down") return Answer::WaitLonger;
    if (error == "access_denied" || error == "expired_token" || error == "invalid_grant")
        return Answer::Refused;
    return Answer::Wait;
}

} // namespace switchu::spotify
