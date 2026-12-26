#include "kss_player.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace coded2k5 {
namespace {

constexpr double kVagF0[5] = {0.0, 60.0 / 64.0, 115.0 / 64.0, 98.0 / 64.0, 122.0 / 64.0};
constexpr double kVagF1[5] = {0.0, 0.0, -52.0 / 64.0, -55.0 / 64.0, -60.0 / 64.0};

std::uint32_t read_u32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

const char* default_track_name(int bank) {
    switch (bank) {
        case 1: return "Title & Terminal";
        case 2: return "Sector 01 — Base";
        case 3: return "Sector 02 — City";
        case 4: return "Sector 03 — Ruins";
        case 5: return "Infinity / Boss";
        default: return "BGM Track";
    }
}

}  // namespace

std::vector<KssTrack> scan_kss_bgm_tracks(const std::filesystem::path& wave_data_path) {
    std::vector<KssTrack> tracks;
    std::ifstream in(wave_data_path, std::ios::binary);
    if (!in) return tracks;
    std::uint8_t hdr[0x440]{};
    in.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
    if (in.gcount() < 0x100 || std::memcmp(hdr, "KSS Wave Link Data", 18) != 0) return tracks;

    for (int i = 0; i < 64; ++i) {
        const std::size_t off = 0x40u + static_cast<std::size_t>(i) * 16u;
        const std::uint32_t data_off = read_u32(hdr + off);
        const std::uint32_t data_size = read_u32(hdr + off + 4u);
        const std::uint32_t flags_cnt = read_u32(hdr + off + 8u);
        if (data_off == 0u && data_size == 0u) break;
        const std::uint32_t cnt = flags_cnt & 0xFFFFu;
        if (cnt == 2u && data_size > 0x20000u) {
            tracks.push_back(KssTrack{
                .bank_index = i,
                .title = default_track_name(i),
                .offset = data_off,
                .size = data_size,
                .sample_rate = 22050,
            });
        }
    }
    return tracks;
}

void decode_vag_block(const std::uint8_t block[16], std::int16_t out[28], double& hist1, double& hist2) {
    const int shift = block[0] & 0x0F;
    const int pred = std::min((block[0] >> 4) & 0x0F, 4);
    const double f0 = kVagF0[pred];
    const double f1 = kVagF1[pred];
    for (int i = 0; i < 14; ++i) {
        const std::uint8_t byte = block[2 + i];
        for (int n = 0; n < 2; ++n) {
            int nib = (n == 0 ? (byte & 0x0F) : (byte >> 4));
            if (nib >= 8) nib -= 16;
            const double sample = static_cast<double>(nib << 12) / static_cast<double>(1 << shift) +
                                  hist1 * f0 + hist2 * f1;
            hist2 = hist1;
            hist1 = sample;
            out[i * 2 + n] = static_cast<std::int16_t>(std::clamp(sample, -32768.0, 32767.0));
        }
    }
}

}  // namespace coded2k5
