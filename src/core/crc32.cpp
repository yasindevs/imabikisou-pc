#include "core/crc32.hpp"

#include <array>

namespace imbk {

// Slicing-by-8: whole discs (about 9 GB) are checksummed while they are copied.
std::uint32_t crc32(ByteSpan data, std::uint32_t crc) {
    static const auto t = [] {
        std::array<std::array<std::uint32_t, 256>, 8> table{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[0][i] = c;
        }
        for (std::uint32_t i = 0; i < 256; ++i)
            for (std::size_t s = 1; s < 8; ++s) table[s][i] = table[0][table[s - 1][i] & 0xFF] ^ (table[s - 1][i] >> 8);
        return table;
    }();
    crc = ~crc;
    const auto* p = data.data();
    auto n = data.size();
    for (; n >= 8; n -= 8, p += 8) {
        const std::uint32_t a = crc ^ (p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24);
        crc = t[7][a & 0xFF] ^ t[6][(a >> 8) & 0xFF] ^ t[5][(a >> 16) & 0xFF] ^ t[4][a >> 24] ^ t[3][p[4]] ^
              t[2][p[5]] ^ t[1][p[6]] ^ t[0][p[7]];
    }
    for (; n; --n, ++p) crc = t[0][(crc ^ *p) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

} // namespace imbk
