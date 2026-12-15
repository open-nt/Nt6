// MIT License - see LICENSE
#pragma once

#include <cstdint>
#include <vector>

namespace QtPrivate {

// The pair kerning of an OpenType font, read from the lookups of its GPOS table that the 'kern' feature of a script's
// default language uses: pair adjustments of format 1 (glyph pairs) and 2 (class pairs), also behind extension
// lookups. Only the advance of the first glyph is used, which is what horizontal kerning changes.
class OpenTypeKerning {
public:
    OpenTypeKerning() = default;
    // Reads the GPOS table in `gpos`; an empty, damaged or kerning-free table gives no kerning.
    explicit OpenTypeKerning(std::vector<std::uint8_t> gpos);

    // Whether the table has any kerning lookup.
    bool isEmpty() const { return m_subtables.empty(); }
    // The change to the advance of glyph `left` when glyph `right` follows it, in font units.
    int adjustment(std::uint16_t left, std::uint16_t right) const;

private:
    struct Subtable {
        std::uint32_t offset; // of a PairPos subtable in m_data
        std::uint16_t lookup; // the index of the lookup it belongs to, in order
    };
    std::vector<std::uint8_t> m_data;
    std::vector<Subtable> m_subtables;
};

} // namespace QtPrivate
