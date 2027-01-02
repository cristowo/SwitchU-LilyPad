// A song YouTube already said yes to is not asked for again while its link works.
#include "granted_streams.hpp"

#include <cassert>
#include <cstdio>

struct Stream { std::string url; };

int main() {
    using Links = GrantedStreams<Stream>;
    assert(Links::expiry("https://a/videoplayback?expire=1000&x=1") == 1000);
    assert(Links::expiry("https://a/videoplayback?x=1&expire=1000") == 1000);
    assert(Links::expiry("https://a/videoplayback/expire/1000/x/1") == 1000);
    assert(Links::expiry("https://a/videoplayback?noexpire=1000") == 0);
    assert(Links::expiry("") == 0 && Links::expiry("https://a/?expire=x") == 0);

    Links links;
    const auto url = [](int until) { return Stream{"https://a/?expire=" + std::to_string(until)}; };
    assert(!links.find("one", 0, 0));
    links.keep("one", url(1000));
    assert(links.find("one", 500, 200'000)); // 500 + 200 + 60 < 1000
    assert(!links.find("one", 800, 200'000)); // it would end in the middle
    assert(!links.find("two", 0, 0));
    links.keep("none", {"https://a/"}); // no date: asked for each time
    assert(!links.find("none", 0, 0));
    links.keep("one", url(2000)); // the new one in its place
    assert(links.find("one", 800, 200'000));
    links.forget("one");
    assert(!links.find("one", 0, 0));

    for (int i = 0; i < 20; ++i) links.keep(std::to_string(i), url(1000));
    assert(!links.find("3", 0, 0) && links.find("4", 0, 0) && links.find("19", 0, 0)); // the last 16
    std::puts("granted ok");
}
