#include "save_summary.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

namespace coded2k5 {
namespace {

std::uint16_t read_u16(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint16_t>(b[off] | (static_cast<std::uint16_t>(b[off + 1]) << 8u));
}

std::uint32_t read_u32(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint32_t>(b[off]) |
           (static_cast<std::uint32_t>(b[off + 1]) << 8u) |
           (static_cast<std::uint32_t>(b[off + 2]) << 16u) |
           (static_cast<std::uint32_t>(b[off + 3]) << 24u);
}

std::string trim(std::string s) {
    const auto not_space = [](unsigned char c) { return c > ' '; };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

void parse_detail_lines(const std::string& detail, SaveSlotSummary& out) {
    std::istringstream iss(detail);
    std::string line;
    std::vector<std::string> lines;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (!line.empty()) lines.push_back(line);
    }
    for (const auto& l : lines) {
        if (l.find(':') != std::string::npos && l.size() >= 8) {
            // Check for HH:MM:SS time pattern
            const auto colon2 = l.rfind(':');
            if (colon2 >= 3 && l[colon2 - 3] == ':') {
                const auto start = colon2 >= 5 ? colon2 - 5 : 0;
                const std::string t = l.substr(start, std::min<std::size_t>(8, l.size() - start));
                if (t.size() == 8 && std::isdigit(static_cast<unsigned char>(t[0])) && t[2] == ':' && t[5] == ':') {
                    out.jack_in_time = t;
                    continue;
                }
            }
        }
        if (out.files_decoded < 0 && l.find(':') != std::string::npos &&
            (l.find("decoded") != std::string::npos || l.find("Decoded") != std::string::npos ||
             l.find("Files") != std::string::npos)) {
            const auto pos = l.rfind(':');
            const std::string num = trim(l.substr(pos + 1));
            if (!num.empty() && std::isdigit(static_cast<unsigned char>(num[0]))) {
                out.files_decoded = std::atoi(num.c_str());
                continue;
            }
        }
        if (out.location.empty()) {
            out.location = l;
        } else if (out.location.back() == ':') {
            out.location += " " + l;
        }
    }
}

}  // namespace

std::optional<SaveSlotSummary> parse_sfo_slot(std::span<const std::uint8_t> sfo, const std::string& directory,
                                              int slot, std::uint64_t data_bytes) {
    if (sfo.size() < 20u || sfo[0] != 0x00 || sfo[1] != 'P' || sfo[2] != 'S' || sfo[3] != 'F') return std::nullopt;
    const std::uint32_t key_table = read_u32(sfo, 8u);
    const std::uint32_t data_table = read_u32(sfo, 12u);
    const std::uint32_t count = read_u32(sfo, 16u);
    if (20u + static_cast<std::uint64_t>(count) * 16u > sfo.size()) return std::nullopt;

    SaveSlotSummary out;
    out.directory = directory;
    out.slot = slot;
    out.data_bytes = data_bytes;

    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t ent = 20u + i * 16u;
        const std::uint16_t k_off = read_u16(sfo, ent);
        const std::uint16_t fmt = read_u16(sfo, ent + 2u);
        const std::uint32_t len = read_u32(sfo, ent + 4u);
        const std::uint32_t d_off = read_u32(sfo, ent + 12u);
        if (key_table + k_off >= sfo.size() || data_table + d_off + len > sfo.size()) continue;
        const char* kptr = reinterpret_cast<const char*>(sfo.data() + key_table + k_off);
        const std::size_t kmax = sfo.size() - (key_table + k_off);
        const std::string key(kptr, strnlen(kptr, kmax));
        if (fmt == 0x0204u) {
            const char* vptr = reinterpret_cast<const char*>(sfo.data() + data_table + d_off);
            const std::string val(vptr, strnlen(vptr, len));
            if (key == "SAVEDATA_TITLE") out.player_name = trim(val);
            else if (key == "SAVEDATA_DETAIL") parse_detail_lines(val, out);
        }
    }
    if (out.player_name.empty()) out.player_name = "Slot " + std::to_string(slot);
    return out;
}

SaveSummary read_save_summary(const std::filesystem::path& memstick_root) {
    SaveSummary summary;
    const auto base = memstick_root / "PSP" / "SAVEDATA";
    if (!std::filesystem::is_directory(base)) return summary;
    for (const char* prefix : {"ULES00124", "ULUS10019"}) {
        for (int i = 0; i < 5; ++i) {
            char dir_name[16];
            std::snprintf(dir_name, sizeof(dir_name), "%s%03d", prefix, i);
            const auto dir = base / dir_name;
            const auto data_file = dir / "CODED.ARM";
            if (!std::filesystem::is_regular_file(data_file)) continue;
            const std::uint64_t bytes = std::filesystem::file_size(data_file);
            const auto sfo_file = dir / "PARAM.SFO";
            if (std::filesystem::is_regular_file(sfo_file)) {
                std::ifstream in(sfo_file, std::ios::binary);
                std::vector<std::uint8_t> buf((std::istreambuf_iterator<char>(in)), {});
                if (auto parsed = parse_sfo_slot(buf, dir_name, i + 1, bytes)) {
                    summary.slots.push_back(std::move(*parsed));
                    continue;
                }
            }
            summary.slots.push_back(SaveSlotSummary{dir_name, i + 1, "Slot " + std::to_string(i + 1), "", -1, "", bytes});
        }
    }
    return summary;
}

}  // namespace coded2k5
