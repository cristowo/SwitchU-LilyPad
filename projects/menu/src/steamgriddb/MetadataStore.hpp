#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace steamgriddb {

// Each title's metadata.json, kept once read. The UI thread asks for them and
// changes them, and the card can take seconds to answer while it is writing a
// picture: a change is known at once and written by the worker.
class MetadataStore {
public:
    using Json = nlohmann::json;
    using Worker = std::function<void(std::function<void()>)>;

    explicit MetadataStore(std::function<std::string(std::uint64_t)> directoryOf)
        : m_directoryOf(std::move(directoryOf)) {}

    // Without one, written by whoever changes it.
    void setWorker(Worker worker) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_worker = std::move(worker);
    }

    // An empty object when it has none.
    Json read(std::uint64_t titleId) {
        std::uint64_t round = 0;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (const auto kept = m_kept.find(titleId); kept != m_kept.end()) return kept->second.json;
            round = m_round;
        }
        Json json = Json::object();
        if (std::ifstream input(pathOf(titleId)); input.is_open()) {
            json = Json::parse(input, nullptr, false);
            if (!json.is_object()) json = Json::object();
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        if (round != m_round) return json; // its folder may be gone by now
        return m_kept.try_emplace(titleId, Kept{std::move(json)}).first->second.json; // or a newer one
    }

    // An empty one: the file goes, and its folder if nothing else is in it.
    void write(std::uint64_t titleId, Json json) {
        Worker worker;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            auto& kept = m_kept[titleId];
            if (!json.empty() && kept.json == json) return;
            kept = {std::move(json), true};
            worker = m_worker;
        }
        if (worker) worker([this, titleId]() { save(titleId); });
        else save(titleId);
    }

    // What no worker got to.
    void flush() {
        std::vector<std::uint64_t> waiting;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const auto& [titleId, kept] : m_kept)
                if (kept.dirty) waiting.push_back(titleId);
        }
        for (const std::uint64_t titleId : waiting) save(titleId);
    }

    // Deletes folders, with no metadata being written meanwhile.
    std::vector<std::uint64_t> removing(const std::function<std::vector<std::uint64_t>()>& remove) {
        std::lock_guard<std::mutex> files(m_files);
        auto removed = remove();
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_round;
        for (const std::uint64_t titleId : removed) m_kept.erase(titleId);
        return removed;
    }

private:
    struct Kept {
        Json json;
        bool dirty = false;
    };

    std::string pathOf(std::uint64_t titleId) const { return m_directoryOf(titleId) + "/metadata.json"; }

    // Always the latest: two saves of one title can come in any order.
    void save(std::uint64_t titleId) {
        std::lock_guard<std::mutex> files(m_files);
        Json json;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            const auto kept = m_kept.find(titleId);
            if (kept == m_kept.end() || !kept->second.dirty) return;
            kept->second.dirty = false;
            json = kept->second.json;
        }
        std::error_code ec;
        const std::string path = pathOf(titleId);
        if (json.empty()) {
            std::filesystem::remove(path, ec);
            std::filesystem::remove(m_directoryOf(titleId), ec);
            return;
        }
        std::filesystem::create_directories(m_directoryOf(titleId), ec);
        // Swapped in whole: a cut mid-write lost the player's choices.
        const std::string tmp = path + ".tmp";
        {
            std::ofstream output(tmp, std::ios::trunc);
            output << json.dump(2, ' ', false, Json::error_handler_t::replace);
            output.flush();
            if (!output.good()) {
                output.close();
                std::filesystem::remove(tmp, ec);
                std::lock_guard<std::mutex> lock(m_mutex); // flush() tries again
                if (const auto kept = m_kept.find(titleId); kept != m_kept.end()) kept->second.dirty = true;
                return;
            }
        }
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
    }

    std::function<std::string(std::uint64_t)> m_directoryOf;
    std::mutex m_mutex; // what is kept: never held while the card is used
    std::mutex m_files; // the files; taken before the other
    std::unordered_map<std::uint64_t, Kept> m_kept;
    Worker m_worker;
    std::uint64_t m_round = 0; // of removing()
};

} // namespace steamgriddb
