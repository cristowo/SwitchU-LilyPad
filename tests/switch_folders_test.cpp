// Which folder of /switch each title of HOME opens.
#include "core/SwitchFolders.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>

using namespace switchu::folders_of_switch;

static std::string nro(const std::string& name, const std::string& maker, std::size_t language) {
    std::string body(0x100, '\0'), asset(0x38, '\0'), titles(16 * 0x300, '\0');
    const std::uint32_t size = 0x100;
    const std::uint64_t at = 0x38 + 5;
    body.replace(0x10, 4, "NRO0");
    body.replace(0x18, 4, reinterpret_cast<const char*>(&size), 4);
    asset.replace(0, 4, "ASET");
    asset.replace(0x18, 8, reinterpret_cast<const char*>(&at), 8);
    titles.replace(language * 0x300, name.size(), name);
    titles.replace(language * 0x300 + 0x200, maker.size(), maker);
    return body + asset + "icon." + titles;
}

int main() {
    const std::vector<Nro> nros{
        {"", "IPTV Player", "gomprime"}, {"iptv", "IPTV Player", "one, two"}, {"iptv", "IPTV Player", "two"},
        {"", "Silent Hill", "D"}, {"sh2-nx", "Silent Hill 2", "sh2-nx"}, {"gow-nx", "God of War", "G"},
        {"gow-nx", "God of War II", "G"}, {"legobatman", "LEGO Batman", "legobatman-nx"}, {"", "tico", "t"},
        {"megabonk_nx", "Megabonk", "B\xC3\xA1nh M\xC3\xAC"}, {"a", "Twin", "x"}, {"b", "Twin", "y"}, {"a", "Twin", "x"}};
    assert(folderOf("Silent Hill 2", "sh2-nx", nros) == "sh2-nx");
    assert(folderOf("Silent Hill 2", "DBI: 912", nros) == "sh2-nx"); // the one that made the title signs it
    assert(folderOf("God of War II", "G", nros) == "gow-nx");
    assert(folderOf("LEGO Batman 1", "legobatman-nx", nros) == "legobatman");
    assert(folderOf("LEGO Batman 1", "another", nros).empty());
    assert(folderOf("megabonk", "B\xC3\xA1nh M\xC3\xAC", nros) == "megabonk_nx");
    assert(folderOf("IPTV Player", "two", nros) == "iptv");      // its author says which
    assert(folderOf("IPTV Player", "nobody", nros).empty());     // in two places
    assert(folderOf("Twin", "x", nros) == "a" && folderOf("Twin", "z", nros).empty());
    assert(folderOf("tico", "t", nros).empty());                 // loose
    assert(folderOf("Something Else", "G", nros).empty() && folderOf("", "", nros).empty());
    assert(folderOf("Any", "", {{"x", "", ""}}).empty());

    const std::string path = (std::filesystem::temp_directory_path() / "switchu-nro-test.nro").string();
    const auto write = [&](const std::string& bytes) { std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes; };
    Nro read;
    write(nro("Left 4 Dead 2", "Unknown", 3));
    assert(readNro(path.c_str(), read) && read.name == "Left 4 Dead 2" && read.maker == "Unknown");
    write(nro("", "", 0));
    assert(!readNro(path.c_str(), read)); // no name
    write(nro("Cut", "short", 0).substr(0, 0x400));
    assert(!readNro(path.c_str(), read));
    write("not a program");
    assert(!readNro(path.c_str(), read));
    std::filesystem::remove(path);
    assert(!readNro(path.c_str(), read));
}
