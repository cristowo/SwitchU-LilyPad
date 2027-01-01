#include "CoverStore.hpp"

#include "Bc7.hpp"
#include "core/ChunkedIo.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace switchu::covers {
namespace {

struct Head {
    std::uint32_t magic = 0x37424353; // "SCB7"
    std::uint32_t version = 1;
    std::uint32_t count = 0;
    std::uint32_t reserved = 0;
};

struct Record {
    std::uint64_t titleId = 0;
    std::uint64_t stamp = 0;
    std::int32_t color = -1;
    std::uint16_t art = 0, w = 0, h = 0, reserved = 0;
    std::uint32_t bytes = 0;
};
static_assert(sizeof(Head) == 16 && sizeof(Record) == 32);

constexpr std::uint32_t kMaxCovers = 256;
constexpr int kMaxSide = 1280; // (a game's background)
constexpr const char* kScreenFile = "/last-screen.bin";
constexpr const char* kPackFile = "/all.bc7";

// What a file has, all that goes ahead of the blocks; nothing if it is not ours.
std::vector<Cover> readHeads(std::ifstream& in) {
    Head head;
    const Head ours;
    if (!in.read(reinterpret_cast<char*>(&head), sizeof(head)) || head.magic != ours.magic
        || head.version != ours.version || head.count > kMaxCovers)
        return {};
    std::vector<Record> records(head.count);
    if (head.count && !in.read(reinterpret_cast<char*>(records.data()),
                               static_cast<std::streamsize>(records.size() * sizeof(Record))))
        return {};
    std::vector<Cover> covers;
    covers.reserve(records.size());
    for (const Record& r : records) {
        // deko3d ends the menu over a size it cannot take: nothing odd goes on.
        if (r.w == 0 || r.h == 0 || r.w > kMaxSide || r.h > kMaxSide || r.w % 4 || r.h % 4
            || r.bytes != bc7::bytesFor(r.w, r.h))
            return {};
        Cover c;
        c.titleId = r.titleId;
        c.stamp = r.stamp;
        c.art = r.art;
        c.color = r.color;
        c.w = r.w;
        c.h = r.h;
        covers.push_back(std::move(c));
    }
    return covers;
}

bool readBlocks(std::ifstream& in, Cover& cover) {
    cover.blocks.resize(bc7::bytesFor(cover.w, cover.h));
    return switchu::io::readChunked(in, cover.blocks.data(), cover.blocks.size());
}

} // namespace

std::string pathOf(const std::string& dir, std::uint64_t titleId, int art) {
    char name[32];
    std::snprintf(name, sizeof(name), "/%016llX-%d.bc7", static_cast<unsigned long long>(titleId), art);
    return dir + name;
}

bool write(const std::string& path, const std::vector<Cover>& covers, const std::atomic<bool>* stop) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string aside = path + ".tmp";
    {
        std::ofstream out(aside, std::ios::binary | std::ios::trunc);
        Head head;
        head.count = static_cast<std::uint32_t>(covers.size());
        out.write(reinterpret_cast<const char*>(&head), sizeof(head));
        // What they are goes together, ahead of the pictures.
        for (const Cover& c : covers) {
            Record record;
            record.titleId = c.titleId;
            record.stamp = c.stamp;
            record.color = c.color;
            record.art = static_cast<std::uint16_t>(c.art);
            record.w = static_cast<std::uint16_t>(c.w);
            record.h = static_cast<std::uint16_t>(c.h);
            record.bytes = static_cast<std::uint32_t>(c.blocks.size());
            out.write(reinterpret_cast<const char*>(&record), sizeof(record));
        }
        for (const Cover& c : covers) {
            if (stop && stop->load()) out.setstate(std::ios::failbit);
            if (!switchu::io::writeChunked(out, c.blocks.data(), c.blocks.size())) break;
        }
        out.close();
        if (!out) {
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

std::vector<Cover> read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<Cover> covers = readHeads(in);
    for (Cover& cover : covers)
        if (!readBlocks(in, cover)) return {};
    return covers;
}

std::string packPath(const std::string& dir) { return dir + kPackFile; }

void readPack(const std::string& path, const Screen& wanted, const std::function<void(const std::vector<Cover>&)>& has,
              const std::function<bool(Cover&&)>& each) {
    std::ifstream in(path, std::ios::binary);
    std::vector<Cover> covers = readHeads(in);
    if (covers.empty()) return;
    has(covers);
    std::streamoff next = static_cast<std::streamoff>(sizeof(Head) + covers.size() * sizeof(Record));
    std::streamoff is = next; // (going where it already is would throw away what it has read ahead)
    for (Cover& cover : covers) {
        const std::streamoff at = next;
        next += static_cast<std::streamoff>(bc7::bytesFor(cover.w, cover.h));
        if (std::find(wanted.begin(), wanted.end(), Screen::value_type{cover.titleId, cover.art}) == wanted.end()) continue;
        if (at != is) in.seekg(at);
        if (!readBlocks(in, cover)) return;
        is = next;
        if (!each(std::move(cover))) return;
    }
}

namespace {

// Listed before deleting: a folder read while it changes skips entries.
std::vector<std::filesystem::path> filesIn(const std::string& dir) {
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) files.push_back(it->path());
    return files;
}

} // namespace

int forgetGone(const std::string& dir, std::uint64_t titleId) {
    std::error_code ec;
    int removed = 0;
    for (int art = 0; art < 3; ++art)
        removed += std::filesystem::remove(pathOf(dir, titleId, art), ec) ? 1 : 0;
    return removed;
}

int forgetAllBut(const std::string& dir, const std::vector<std::uint64_t>& installed) {
    std::error_code ec;
    int removed = 0;
    for (const auto& file : filesIn(dir)) {
        unsigned long long titleId = 0;
        int art = 0, end = 0;
        const std::string name = file.filename().string();
        if (std::sscanf(name.c_str(), "%16llX-%d.bc7%n", &titleId, &art, &end) != 2 || end != static_cast<int>(name.size())
            || std::find(installed.begin(), installed.end(), titleId) != installed.end())
            continue;
        removed += std::filesystem::remove(file, ec) ? 1 : 0;
    }
    return removed;
}

int forget(const std::string& dir, std::uint64_t titleId) {
    std::error_code ec;
    int removed = 0;
    if (titleId != 0) {
        removed = forgetGone(dir, titleId);
        std::filesystem::remove(packPath(dir), ec);
        return removed;
    }
    for (const auto& file : filesIn(dir)) removed += std::filesystem::remove(file, ec) && file != packPath(dir) ? 1 : 0;
    return removed;
}

bool writeScreen(const std::string& dir, const Screen& screen) {
    std::ofstream out(dir + kScreenFile, std::ios::trunc);
    for (const auto& [titleId, art] : screen) out << std::hex << titleId << ' ' << std::dec << art << '\n';
    out.close();
    return static_cast<bool>(out);
}

Screen readScreen(const std::string& dir) {
    Screen screen;
    std::ifstream in(dir + kScreenFile);
    std::uint64_t titleId = 0;
    int art = 0;
    while (screen.size() < kMaxCovers && in >> std::hex >> titleId >> std::dec >> art) screen.emplace_back(titleId, art);
    return screen;
}

} // namespace switchu::covers
