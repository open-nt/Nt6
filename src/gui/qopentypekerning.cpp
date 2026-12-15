// MIT License - see LICENSE
#include "qopentypekerning_p.h"

#include <algorithm>
#include <bitset>
#include <set>
#include <utility>

// Written from the OpenType specification of the GPOS table (ScriptList, FeatureList, LookupList, PairPos).

namespace QtPrivate {

namespace {

class Reader {
public:
    explicit Reader(const std::vector<std::uint8_t> &data) : m_data(data) {}

    bool has(std::size_t offset, std::size_t size) const {
        return offset <= m_data.size() && size <= m_data.size() - offset;
    }
    // A big-endian 16-bit value, or 0 past the end, which every caller reads as "none".
    std::uint16_t u16(std::size_t offset) const {
        if (!has(offset, 2))
            return 0;
        return static_cast<std::uint16_t>((m_data[offset] << 8) | m_data[offset + 1]);
    }
    std::int16_t s16(std::size_t offset) const { return static_cast<std::int16_t>(u16(offset)); }
    std::uint32_t u32(std::size_t offset) const {
        return (static_cast<std::uint32_t>(u16(offset)) << 16) | u16(offset + 2);
    }
    bool tagIs(std::size_t offset, const char *tag) const {
        return has(offset, 4) && m_data[offset] == static_cast<std::uint8_t>(tag[0]) &&
               m_data[offset + 1] == static_cast<std::uint8_t>(tag[1]) &&
               m_data[offset + 2] == static_cast<std::uint8_t>(tag[2]) &&
               m_data[offset + 3] == static_cast<std::uint8_t>(tag[3]);
    }

private:
    const std::vector<std::uint8_t> &m_data;
};

constexpr std::uint16_t PairAdjustment = 2;
constexpr std::uint16_t ExtensionPositioning = 9;
constexpr std::uint16_t XAdvanceBit = 0x0004;

// The size of a value record of `format`: each of the eight low bits adds one 16-bit field.
std::size_t valueRecordSize(std::uint16_t format) { return 2 * std::bitset<8>(format & 0xFFu).count(); }

// The XAdvance of the value record at `offset` written with `format`, or 0 if it has none.
int xAdvance(const Reader &r, std::size_t offset, std::uint16_t format) {
    if (!(format & XAdvanceBit))
        return 0;
    return r.s16(offset + valueRecordSize(format & (XAdvanceBit - 1)));
}

// The coverage index of `glyph` in the coverage table at `offset`, or -1.
int coverageIndex(const Reader &r, std::size_t offset, std::uint16_t glyph) {
    const std::uint16_t format = r.u16(offset);
    const std::uint16_t count = r.u16(offset + 2);
    if (format == 1) {
        int lo = 0;
        int hi = count - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            const std::uint16_t g = r.u16(offset + 4 + 2 * static_cast<std::size_t>(mid));
            if (g == glyph)
                return mid;
            if (g < glyph)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
    } else if (format == 2) {
        int lo = 0;
        int hi = count - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            const std::size_t range = offset + 4 + 6 * static_cast<std::size_t>(mid);
            if (glyph < r.u16(range))
                hi = mid - 1;
            else if (glyph > r.u16(range + 2))
                lo = mid + 1;
            else
                return r.u16(range + 4) + (glyph - r.u16(range));
        }
    }
    return -1;
}

// The class of `glyph` in the class definition at `offset`; 0 for a glyph it does not list.
std::uint16_t glyphClass(const Reader &r, std::size_t offset, std::uint16_t glyph) {
    const std::uint16_t format = r.u16(offset);
    if (format == 1) {
        const std::uint16_t start = r.u16(offset + 2);
        const std::uint16_t count = r.u16(offset + 4);
        if (glyph >= start && glyph - start < count)
            return r.u16(offset + 6 + 2 * static_cast<std::size_t>(glyph - start));
    } else if (format == 2) {
        int lo = 0;
        int hi = r.u16(offset + 2) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            const std::size_t range = offset + 4 + 6 * static_cast<std::size_t>(mid);
            if (glyph < r.u16(range))
                hi = mid - 1;
            else if (glyph > r.u16(range + 2))
                lo = mid + 1;
            else
                return r.u16(range + 4);
        }
    }
    return 0;
}

// Applies the PairPos subtable at `offset` to the pair: true, with the advance change in `value`, if it covers it.
bool applyPair(const Reader &r, std::size_t offset, std::uint16_t left, std::uint16_t right, int *value) {
    const std::uint16_t format = r.u16(offset);
    const int covered = coverageIndex(r, offset + r.u16(offset + 2), left);
    if (covered < 0)
        return false;
    const std::uint16_t format1 = r.u16(offset + 4);
    const std::uint16_t format2 = r.u16(offset + 6);
    if (format == 1) {
        if (covered >= r.u16(offset + 8))
            return false;
        const std::size_t set = offset + r.u16(offset + 10 + 2 * static_cast<std::size_t>(covered));
        const std::size_t record = 2 + valueRecordSize(format1) + valueRecordSize(format2);
        int lo = 0;
        int hi = r.u16(set) - 1;
        while (lo <= hi) {
            const int mid = (lo + hi) / 2;
            const std::size_t at = set + 2 + record * static_cast<std::size_t>(mid);
            const std::uint16_t second = r.u16(at);
            if (second == right) {
                *value = xAdvance(r, at + 2, format1);
                return true;
            }
            if (second < right)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
        return false;
    }
    if (format == 2) {
        const std::uint16_t class1 = glyphClass(r, offset + r.u16(offset + 8), left);
        const std::uint16_t class2 = glyphClass(r, offset + r.u16(offset + 10), right);
        const std::uint16_t class1Count = r.u16(offset + 12);
        const std::uint16_t class2Count = r.u16(offset + 14);
        if (class1 >= class1Count || class2 >= class2Count)
            return false;
        const std::size_t record = valueRecordSize(format1) + valueRecordSize(format2);
        const std::size_t at = offset + 16 + record * (static_cast<std::size_t>(class1) * class2Count + class2);
        *value = xAdvance(r, at, format1);
        return true;
    }
    return false;
}

} // namespace

OpenTypeKerning::OpenTypeKerning(std::vector<std::uint8_t> gpos) : m_data(std::move(gpos)) {
    const Reader r(m_data);
    if (!r.has(0, 10) || r.u16(0) != 1)
        return;
    const std::size_t scripts = r.u16(4);
    const std::size_t features = r.u16(6);
    const std::size_t lookups = r.u16(8);
    if (!scripts || !features || !lookups)
        return;

    // The 'kern' features that the default language of some script uses, and so their lookups.
    std::set<std::uint16_t> featureIndices;
    const std::uint16_t scriptCount = r.u16(scripts);
    for (std::size_t s = 0; s < scriptCount; ++s) {
        const std::size_t script = scripts + r.u16(scripts + 2 + 6 * s + 4);
        const std::uint16_t defaultLang = r.u16(script);
        if (!defaultLang)
            continue;
        const std::size_t lang = script + defaultLang;
        const std::uint16_t count = r.u16(lang + 4);
        for (std::size_t i = 0; i < count; ++i)
            featureIndices.insert(r.u16(lang + 6 + 2 * i));
    }
    const std::uint16_t featureCount = r.u16(features);
    std::set<std::uint16_t> lookupIndices;
    for (const std::uint16_t f : featureIndices) {
        if (f >= featureCount || !r.tagIs(features + 2 + 6 * static_cast<std::size_t>(f), "kern"))
            continue;
        const std::size_t feature = features + r.u16(features + 2 + 6 * static_cast<std::size_t>(f) + 4);
        const std::uint16_t count = r.u16(feature + 2);
        for (std::size_t i = 0; i < count; ++i)
            lookupIndices.insert(r.u16(feature + 4 + 2 * i));
    }

    const std::uint16_t lookupCount = r.u16(lookups);
    for (const std::uint16_t l : lookupIndices) {
        if (l >= lookupCount)
            continue;
        const std::size_t lookup = lookups + r.u16(lookups + 2 + 2 * static_cast<std::size_t>(l));
        const std::uint16_t type = r.u16(lookup);
        const std::uint16_t subtableCount = r.u16(lookup + 4);
        for (std::size_t i = 0; i < subtableCount; ++i) {
            std::size_t subtable = lookup + r.u16(lookup + 6 + 2 * i);
            if (type == ExtensionPositioning) {
                if (r.u16(subtable) != 1 || r.u16(subtable + 2) != PairAdjustment)
                    continue;
                subtable += r.u32(subtable + 4);
            } else if (type != PairAdjustment) {
                continue;
            }
            if (r.has(subtable, 16) && subtable <= UINT32_MAX)
                m_subtables.push_back({static_cast<std::uint32_t>(subtable), l});
        }
    }
}

int OpenTypeKerning::adjustment(std::uint16_t left, std::uint16_t right) const {
    const Reader r(m_data);
    int total = 0;
    // Each lookup adjusts the pair once, with the first of its subtables that covers it.
    for (std::size_t i = 0; i < m_subtables.size(); ++i) {
        int value = 0;
        if (!applyPair(r, m_subtables[i].offset, left, right, &value))
            continue;
        total += value;
        const std::uint16_t lookup = m_subtables[i].lookup;
        while (i + 1 < m_subtables.size() && m_subtables[i + 1].lookup == lookup)
            ++i;
    }
    return total;
}

} // namespace QtPrivate
