// The controller's buttons: told apart by maker, drawn and named by place.
#include "core/PadLook.hpp"
#include <cassert>

using namespace switchu::pads;

int main() {
    assert(lookOf(0x054C, 0x09CC) == Look::PlayStation && lookOf(0x054C, 0x0CE6) == Look::PlayStation);
    assert(lookOf(0x045E, 0x02FD) == Look::Xbox);
    assert(lookOf(0x057E, 0x2009) == Look::Switch && lookOf(0, 0) == Look::Switch);
    assert(lookOf(0x1532, 0x1009) == Look::PlayStation && lookOf(0x1532, 0x0001) == Look::Switch);

    // The Switch's A is where the Xbox's B is.
    assert(name("A", Look::Xbox) == "B" && name("B", Look::Xbox) == "A" && name("X", Look::Xbox) == "Y");
    assert(name("A", Look::Switch).empty() && name("", Look::Xbox).empty() && name("?", Look::Xbox).empty());
    assert(glyph(0xE0E0, Look::Xbox) == 0xE0E1 && glyph(0xE0E0, Look::PlayStation) == 0xE200);
    assert(glyph(0xE0E0, Look::Switch) == 0xE0E0 && glyph(0xE0C5, Look::Xbox) == 0xE0C5); // the sticks are everyone's

    const std::string text = "[[A]] opens. [[+|Plus]] ends; [[ZL]]/[[ZR]]";
    assert(nxui::expandButtons(text, nullptr) == "A opens. Plus ends; ZL/ZR");
    const auto xbox = [](std::string_view b) { return name(b, Look::Xbox); };
    assert(nxui::expandButtons(text, xbox) == "B opens. Menu ends; LT/RT");
    const auto ps = [](std::string_view b) { return name(b, Look::PlayStation); };
    assert(nxui::expandButtons("[[A]][[B]]", ps) == "\u25CB\u00D7");
    assert(nxui::expandButtons("no marks [[A", xbox) == "no marks [[A");
    assert(nxui::expandButtons("", xbox).empty());
}
