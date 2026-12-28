#include "core/ThumbnailIndex.hpp"

#include <cassert>
#include <vector>

namespace thumbs = switchu::thumbs;

int main() {
    // File layout: cells follow the header and the title table, without overlap.
    const thumbs::AtlasLayout layout{64, 64, 16, 16};
    assert(layout.capacity() == 256);
    assert(layout.atlasBytes() == 4u * 1024u * 1024u);
    assert(thumbs::titleOffset(0) == sizeof(thumbs::FileHeader));
    assert(thumbs::cellOffset(layout, 0) == thumbs::titleOffset(256));
    assert(thumbs::cellOffset(layout, 1) - thumbs::cellOffset(layout, 0) == layout.cellBytes());
    assert(thumbs::fileBytes(layout) == thumbs::cellOffset(layout, 0) + layout.atlasBytes());

    // Index: stable cells, reuse after release, a clean refusal when full.
    thumbs::Index index(2);
    assert(index.find(7) == -1);
    assert(index.acquire(0) == -1);
    assert(index.acquire(7) == 0);
    assert(index.acquire(7) == 0);
    assert(index.acquire(8) == 1);
    assert(index.acquire(9) == -1);
    assert(index.release(7) == 0);
    assert(index.find(7) == -1);
    assert(index.acquire(9) == 0);
    assert(index.release(123) == -1);

    // Full index: the title ranked last makes room for one ranked before it.
    const auto rank = [](std::uint64_t titleId) { return titleId == 9 ? 50u : titleId; };
    assert(index.evictFor(1, rank) == 9); // 9 ranks last (50)
    assert(index.acquire(1) == 0);
    assert(index.evictFor(1, rank) == 0); // already in
    assert(index.evictFor(20, rank) == 0); // ranks after 1 and 8
    assert(index.evictFor(5, rank) == 8);
    assert(index.acquire(5) == 1);
    index.release(5);
    assert(index.evictFor(6, rank) == 0); // a free cell needs no eviction

    // Cover scale: a flat colour stays flat, and a wide source crops its sides.
    std::vector<std::uint8_t> source(16u * 8u * 4u, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 16; ++x) {
            std::uint8_t* pixel = source.data() + (y * 16 + x) * 4;
            // Outer quarter columns are red, the middle half is green.
            const bool middle = x >= 4 && x < 12;
            pixel[0] = middle ? 0 : 255;
            pixel[1] = middle ? 255 : 0;
            pixel[3] = 255;
        }
    }
    std::vector<std::uint8_t> cell(4u * 4u * 4u, 0);
    thumbs::scaleCover(source.data(), 16, 8, cell.data(), 4, 4);
    for (int i = 0; i < 16; ++i) {
        assert(cell[static_cast<std::size_t>(i) * 4u] == 0);
        assert(cell[static_cast<std::size_t>(i) * 4u + 1u] == 255);
        assert(cell[static_cast<std::size_t>(i) * 4u + 3u] == 255);
    }

    // Logo blend: transparent pixels keep the card, opaque ones replace it.
    const std::uint8_t logo[8] = {10, 20, 30, 255, 200, 200, 200, 0};
    std::vector<std::uint8_t> card(2u * 1u * 4u, 100);
    thumbs::blendLogo(logo, 2, 1, card.data(), 2, 1, 0, 0, 2, 1);
    assert(card[0] == 10 && card[1] == 20 && card[2] == 30);
    assert(card[4] == 100 && card[5] == 100 && card[6] == 100);

    // A logo for a spine: without its margins, whole, in the middle, with an edge
    // that is the opposite of its light.
    for (const std::uint8_t ink : {std::uint8_t{250}, std::uint8_t{10}}) {
        std::vector<std::uint8_t> art(40u * 40u * 4u, 0), spine(36u * 12u * 4u, 0);
        for (int y = 10; y < 20; ++y) // 20x10 of it, off centre
            for (int x = 2; x < 22; ++x) {
                std::uint8_t* pixel = art.data() + (y * 40 + x) * 4;
                pixel[0] = pixel[1] = pixel[2] = ink;
                pixel[3] = 255;
            }
        assert(thumbs::fitLogo(art.data(), 40, 40, spine.data(), 36, 12));
        const auto at = [&](int x, int y) { return spine.data() + (y * 36 + x) * 4; };
        assert(at(18, 6)[0] == ink && at(18, 6)[3] == 255); // 16x8, from (10, 2)
        assert(at(10, 2)[3] == 255 && at(25, 9)[3] == 255 && at(10, 2)[0] == ink);
        assert(at(9, 6)[3] > 100 && at(9, 6)[3] < 200 && at(9, 6)[0] == (ink > 128 ? 0 : 255));
        assert(at(26, 6)[3] == at(9, 6)[3] && at(18, 1)[3] == at(18, 10)[3] && at(4, 6)[3] == 0);
        std::fill(art.begin(), art.end(), std::uint8_t{0});
        assert(!thumbs::fitLogo(art.data(), 40, 40, spine.data(), 36, 12));
    }
}
