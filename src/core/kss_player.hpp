#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace coded2k5 {

struct KssTrack {
    int bank_index = 0;
    std::string title;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
    int sample_rate = 22050;
};

// Parses WaveData.bin ("KSS Wave Link Data") from the player's own disc and lists
// the stereo BGM banks (count == 2, size > 128 KB). Zero copyrighted data is embedded.
std::vector<KssTrack> scan_kss_bgm_tracks(const std::filesystem::path& wave_data_path);

// Decodes a 16-byte Sony VAG ADPCM block into 28 mono 16-bit PCM samples.
void decode_vag_block(const std::uint8_t block[16], std::int16_t out[28], double& hist1, double& hist2);

}  // namespace coded2k5
