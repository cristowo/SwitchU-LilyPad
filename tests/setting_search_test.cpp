// Looking a setting up: case, accents, plurals, other words for the same, and what goes first.
#undef NDEBUG
#include "core/SettingSearch.hpp"

#include <cassert>

using namespace switchu::search;

int main() {
    assert(foldText("ÁÉÍÓÚÜÑ ñandú") == "aeiouun nandu" && foldText("Ő ű") == "o u");
    assert(foldText("e\xCC\x81l") == "el"); // the accent apart
    assert(foldText("Яркость ЁЖ ёж") == "яркость еж еж" && foldText("明るさ") == "明るさ");

    assert(hasWord("brillo automatico", "auto") && !hasWord("ahora", "hora") && hasWord("画面の明るさ", "明るさ"));
    assert(hasWord("режим сна", "сна") && !hasWord("весна", "сна"));

    const std::string same = "brillo luz; wifi internet red; cartucho caja caratula; bluetooth auriculares cascos";
    const std::string skip = "el la de los";
    const Text brightness{"Brillo", "Pantalla › Pantalla", "Cuánta luz da"}, color{"Color de los menús", "Colores", ""},
        covers{"Tamaño de las carátulas", "Fila", ""}, bluetooth{"Bluetooth", "", ""},
        address{"Dirección IP", "Internet › Detalles", ""};
    const auto points = [&](const char* typed, const Text& text) { return Query(typed, same, skip).match(text).points; };
    assert(points("BRILLO", brightness) == 8 && points("bri", brightness) == 8 && points("luz", brightness) == 4);
    assert(points("cartuchos", covers) == 4 && points("caratulas", covers) == 8 && points("tamano", covers) == 8);
    assert(points("menu", color) == 8 && points("colores", color) == 8 && points("Menús", color) == 8);
    assert(points("cascos", bluetooth) == 4 && points("internet", address) == 2 && points("wifi", address) == 0);
    assert(points("zelda", brightness) == 0);

    const Query two("el color de los menús", same, skip);
    assert(two.words() == 2 && two.match(color).words == 2 && two.match(brightness).words == 0);
    assert(Query("  ", same, skip).empty() && !Query("de", same, skip).empty()); // only little words: those
    assert(Query("ip", same, skip).match(address).points == 8);
}
