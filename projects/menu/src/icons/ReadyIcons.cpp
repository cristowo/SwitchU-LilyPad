#include "ReadyIcons.hpp"
#include "core/ChunkedIo.hpp"

#include <zlib.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace switchu::icons {
namespace {

struct Head {
    std::uint32_t magic = 0x4E434953; // "SICN"
    std::uint32_t version = 1;        // (one more when a picture is decoded in another way)
    std::uint64_t stamp = 0;
    std::uint32_t key = 0, bytes = 0, zipped = 0, unused = 0;
};
constexpr std::uint32_t kMaxKey = 4096, kMaxBytes = 48u << 20;
constexpr int kMaxSide = 2048;

struct Out {
    std::vector<std::uint8_t> bytes;
    void raw(const void* data, std::size_t size) {
        const auto* p = static_cast<const std::uint8_t*>(data);
        bytes.insert(bytes.end(), p, p + size);
    }
    void number(std::uint32_t v) { raw(&v, sizeof(v)); }
    void text(const std::string& s) {
        number(static_cast<std::uint32_t>(s.size()));
        raw(s.data(), s.size());
    }
};

// Past the end it says so once and gives nothing from then on.
struct In {
    const std::uint8_t* at;
    std::size_t left;
    bool ok = true;
    bool raw(void* to, std::size_t size) {
        if (!ok || size > left) return ok = false;
        if (size) std::memcpy(to, at, size);
        at += size;
        left -= size;
        return true;
    }
    std::uint32_t number() {
        std::uint32_t v = 0;
        raw(&v, sizeof(v));
        return ok ? v : 0;
    }
    std::string text() {
        std::string s;
        const std::uint32_t size = number();
        if (size > left) ok = false;
        if (ok) s.resize(size);
        raw(s.data(), s.size());
        return s;
    }
};

void put(Out& out, const std::vector<ReadyPicture>& pictures) {
    out.number(static_cast<std::uint32_t>(pictures.size()));
    for (const ReadyPicture& p : pictures) {
        out.text(p.name);
        out.text(p.path);
        const bool mask = !p.icon.contrastMask.empty();
        out.number((p.tinted ? 1u : 0u) | (p.icon.adaptive ? 2u : 0u) | (mask ? 4u : 0u));
        out.raw(&p.icon.meanLuma, sizeof(float));
        out.number(static_cast<std::uint32_t>(p.icon.w));
        out.number(static_cast<std::uint32_t>(p.icon.h));
        out.raw(p.icon.rgba.data(), p.icon.rgba.size());
        out.raw(p.icon.contrastMask.data(), p.icon.contrastMask.size());
    }
}

void get(In& in, std::vector<ReadyPicture>& pictures) {
    for (std::uint32_t n = in.number(); n > 0 && in.ok; --n) {
        ReadyPicture p;
        p.name = in.text();
        p.path = in.text();
        const std::uint32_t flags = in.number();
        p.tinted = flags & 1u;
        p.icon.adaptive = flags & 2u;
        in.raw(&p.icon.meanLuma, sizeof(float));
        const std::uint32_t w = in.number(), h = in.number();
        const std::size_t size = static_cast<std::size_t>(w) * h * 4u;
        if (w > kMaxSide || h > kMaxSide || size > in.left) in.ok = false;
        if (!in.ok) return;
        p.icon.w = static_cast<int>(w);
        p.icon.h = static_cast<int>(h);
        p.icon.rgba.resize(size);
        in.raw(p.icon.rgba.data(), size);
        if (flags & 4u && size <= in.left) {
            p.icon.contrastMask.resize(size);
            in.raw(p.icon.contrastMask.data(), size);
        } else if (flags & 4u) {
            in.ok = false;
        }
        pictures.push_back(std::move(p));
    }
}

bool readHead(std::ifstream& in, const std::string& key, Head& head) {
    const Head ours;
    if (!in.read(reinterpret_cast<char*>(&head), sizeof(head)) || head.magic != ours.magic || head.version != ours.version
        || head.key != key.size() || head.key > kMaxKey || head.bytes > kMaxBytes || head.zipped > kMaxBytes)
        return false;
    std::string its(head.key, '\0');
    return in.read(its.data(), static_cast<std::streamsize>(its.size())) && its == key;
}

} // namespace

std::uint64_t stampOf(const ReadyIcons& icons) {
    std::uint64_t stamp = 1469598103934665603ull;
    const auto mix = [&stamp](const void* data, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i)
            stamp = (stamp ^ static_cast<const std::uint8_t*>(data)[i]) * 1099511628211ull;
    };
    for (const auto* group : {&icons.bar, &icons.glyphs, &icons.buttons, &icons.fixed})
        for (const ReadyPicture& p : *group) {
            std::error_code ec;
            std::uint64_t size = p.path.empty() ? 0 : std::filesystem::file_size(p.path, ec);
            if (ec) size = 0;
            mix(p.name.c_str(), p.name.size() + 1);
            mix(p.path.c_str(), p.path.size() + 1);
            mix(&size, sizeof(size));
        }
    for (const std::string& path : icons.animations) mix(path.c_str(), path.size() + 1);
    return stamp ? stamp : 1;
}

bool writeReadyIcons(const std::string& path, const ReadyIcons& icons) {
    Out out;
    for (const auto* group : {&icons.bar, &icons.glyphs, &icons.buttons, &icons.fixed}) put(out, *group);
    out.number(static_cast<std::uint32_t>(icons.animations.size()));
    for (const std::string& animation : icons.animations) out.text(animation);
    if (out.bytes.size() > kMaxBytes || icons.key.size() > kMaxKey) return false;

    uLongf size = compressBound(static_cast<uLong>(out.bytes.size()));
    std::vector<std::uint8_t> zipped(size);
    if (compress2(zipped.data(), &size, out.bytes.data(), static_cast<uLong>(out.bytes.size()), Z_BEST_SPEED) != Z_OK)
        return false;
    Head head;
    head.stamp = icons.stamp;
    head.key = static_cast<std::uint32_t>(icons.key.size());
    head.bytes = static_cast<std::uint32_t>(out.bytes.size());
    head.zipped = static_cast<std::uint32_t>(size);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string aside = path + ".tmp";
    {
        std::ofstream file(aside, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(&head), sizeof(head));
        file.write(icons.key.data(), static_cast<std::streamsize>(icons.key.size()));
        switchu::io::writeChunked(file, zipped.data(), size);
        file.close();
        if (!file) {
            std::filesystem::remove(aside, ec);
            return false;
        }
    }
    std::filesystem::remove(path, ec);
    ec.clear();
    std::filesystem::rename(aside, path, ec);
    if (!ec) return true;
    std::filesystem::remove(aside, ec);
    return false;
}

bool readReadyIcons(const std::string& path, const std::string& key, ReadyIcons& out) {
    std::ifstream file(path, std::ios::binary);
    Head head;
    if (!readHead(file, key, head)) return false;
    std::vector<std::uint8_t> zipped(head.zipped), bytes(head.bytes);
    if (!switchu::io::readChunked(file, zipped.data(), zipped.size())) return false;
    uLongf size = head.bytes;
    if (uncompress(bytes.data(), &size, zipped.data(), head.zipped) != Z_OK || size != head.bytes) return false;

    In in{bytes.data(), bytes.size()};
    ReadyIcons icons;
    icons.key = key;
    icons.stamp = head.stamp;
    for (auto* group : {&icons.bar, &icons.glyphs, &icons.buttons, &icons.fixed}) get(in, *group);
    for (std::uint32_t n = in.number(); n > 0 && in.ok; --n) icons.animations.push_back(in.text());
    if (!in.ok || in.left != 0) return false;
    out = std::move(icons);
    return true;
}

std::uint64_t readReadyStamp(const std::string& path, const std::string& key) {
    std::ifstream file(path, std::ios::binary);
    Head head;
    return readHead(file, key, head) ? head.stamp : 0;
}

} // namespace switchu::icons
