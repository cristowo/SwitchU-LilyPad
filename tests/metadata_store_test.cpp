#include <steamgriddb/MetadataStore.hpp>
#include <cassert>

int main() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "metadata_store_test";
    fs::remove_all(root);
    const auto dir = [root](std::uint64_t id) { return (root / std::to_string(id)).string(); };
    const auto onCard = [&](std::uint64_t id) {
        std::ifstream in(dir(id) + "/metadata.json");
        return in.is_open() ? nlohmann::json::parse(in) : nlohmann::json();
    };
    steamgriddb::MetadataStore store(dir);

    assert(store.read(1).empty() && store.read(1).is_object());
    store.write(1, {{"a", 1}}); // no worker: at once
    assert(onCard(1)["a"] == 1);

    std::vector<std::function<void()>> jobs;
    store.setWorker([&](std::function<void()> job) { jobs.push_back(std::move(job)); });
    store.write(1, {{"a", 1}}); // as it was
    assert(jobs.empty());
    store.write(1, {{"a", 2}});
    store.write(1, {{"a", 3}});
    assert(store.read(1)["a"] == 3 && onCard(1)["a"] == 1); // known at once, written later
    jobs[1]();
    assert(onCard(1)["a"] == 3);
    fs::remove(dir(1) + "/metadata.json");
    jobs[0](); // nothing left to write
    assert(!fs::exists(dir(1) + "/metadata.json") && store.read(1)["a"] == 3);

    store.write(2, {{"b", 1}});
    store.flush(); // what the worker never got to
    assert(onCard(2)["b"] == 1);

    store.write(2, nlohmann::json::object()); // cleared: file and folder go
    jobs.back()();
    assert(!fs::exists(dir(2)) && store.read(2).empty());

    std::ofstream(dir(1) + "/hero.img") << "x"; // a folder with art stays
    store.write(1, nlohmann::json::object());
    store.flush();
    assert(fs::exists(dir(1) + "/hero.img"));

    store.write(3, {{"c", 1}});
    store.flush();
    store.write(3, {{"c", 2}}); // changed, and its folder deleted before it was written
    store.removing([&] {
        fs::remove_all(dir(3));
        return std::vector<std::uint64_t>{3};
    });
    jobs.back()();
    store.flush();
    assert(!fs::exists(dir(3)) && store.read(3).empty());

    fs::create_directories(dir(4));
    std::ofstream(dir(4) + "/metadata.json") << "{broken";
    assert(store.read(4).is_object() && store.read(4).empty());
    fs::remove_all(root);
}
