#include <nxui/core/ReadFile.hpp>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <vector>

int main() {
    const std::string path = "read_file_test.tmp";
    std::string text;
    for (int i = 0; i < 60000; ++i) text += static_cast<char>(i * 7); // zeros and line ends too
    std::ofstream(path, std::ios::binary) << text;

    std::string back = "old";
    assert(nxui::readFile(path, back) && back == text);
    std::vector<std::uint8_t> bytes;
    assert(nxui::readFile(path, bytes) && std::string(bytes.begin(), bytes.end()) == text);

    std::ofstream(path, std::ios::trunc) << "12 word\nline two\n";
    auto in = nxui::openText(path);
    int number = 0;
    std::string word, line;
    assert(in >> number >> word && number == 12 && word == "word");
    assert(std::getline(in, line) && std::getline(in, line) && line == "line two");

    std::ofstream(path, std::ios::trunc).flush(); // empty, but there
    assert(nxui::readFile(path, back) && back.empty());
    assert(nxui::openText(path));
    std::remove(path.c_str());
    back = "old";
    assert(!nxui::readFile(path, back) && back.empty());
    assert(!nxui::openText(path));
    assert(!nxui::readFile("/", bytes) && bytes.empty()); // a folder
}
