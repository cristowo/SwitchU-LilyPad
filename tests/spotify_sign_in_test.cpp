// The code sign-in: Spotify's answers, and the QR drawn for its link.
#include <cassert>
#include <cstdio>
#include "QrCode.hpp"
#include "SpotifySignIn.hpp"

using namespace switchu;
using spotify::Answer;

int main() {
    const auto code = spotify::readDeviceCode(200,
        R"({"device_code":"AbC==","user_code":"SFQ6AN","verification_uri":"https://spotify.com/pair",)"
        R"("verification_uri_complete":"https://spotify.com/pair?code=SFQ6AN","expires_in":3599,"interval":5})");
    assert(code.user == "SFQ6AN" && code.link == "https://spotify.com/pair?code=SFQ6AN");
    assert(code.interval == 5.f && code.lifetime == 3599.f);
    assert(spotify::tokenForm(code).ends_with("&device_code=AbC%3D%3D"));
    assert(spotify::readDeviceCode(200, R"({"device_code":"a","user_code":"B C"})").link
           == "https://spotify.com/pair?code=B%20C");
    assert(spotify::readDeviceCode(403, "{}").user.empty());
    assert(spotify::readDeviceCode(200, "<html>").user.empty());
    assert(spotify::readDeviceCode(200, "[1]").user.empty());

    std::string file;
    assert(spotify::readToken(400, R"({"error":"authorization_pending"})", file) == Answer::Wait);
    assert(spotify::readToken(400, R"({"error":"slow_down"})", file) == Answer::WaitLonger);
    assert(spotify::readToken(400, R"({"error":"expired_token"})", file) == Answer::Refused);
    assert(spotify::readToken(403, R"({"error":"access_denied"})", file) == Answer::Refused);
    assert(spotify::readToken(503, "busy", file) == Answer::Wait);
    assert(spotify::readToken(0, "", file) == Answer::Wait);
    assert(spotify::readToken(200, R"({"access_token":"x"})", file) == Answer::Refused && file.empty());
    assert(spotify::readToken(200, R"({"access_token":"x","refresh_token":"y","expires_in":3600})", file)
           == Answer::Accepted);
    assert(file == R"({"access_token":"x","refresh_token":"y"})");

    // Read by OpenCV's detector when it was written; this only pins it.
    const auto qr = qr::encode("https://spotify.com/pair?code=SFQ6AN");
    std::uint64_t hash = 14695981039346656037ULL;
    for (const bool dark : qr.dark) hash = (hash ^ (dark ? '1' : '0')) * 1099511628211ULL;
    std::printf("qr %016llx\n", static_cast<unsigned long long>(hash));
    assert(qr.valid && hash == 0x8341c9d01eb5533bULL);
    assert(!qr::encode("").valid && !qr::encode(std::string(54, 'a')).valid);
    assert(qr::encode(std::string(53, 'a')).valid);
}
