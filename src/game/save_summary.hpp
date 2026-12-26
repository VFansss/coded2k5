#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace coded2k5 {

struct SaveSlotSummary {
    std::string directory;     // e.g. "ULES00124000"
    int slot = 0;              // 1..5
    std::string player_name;   // SAVEDATA_TITLE
    std::string location;      // e.g. "SECTOR 01: BASE Lv.3" or "SECTOR 02: TERMINAL"
    int files_decoded = -1;
    std::string jack_in_time;  // e.g. "01:24:15"
    std::uint64_t data_bytes = 0;
};

struct SaveSummary {
    std::vector<SaveSlotSummary> slots;
    bool empty() const { return slots.empty(); }
};

std::optional<SaveSlotSummary> parse_sfo_slot(std::span<const std::uint8_t> sfo, const std::string& directory,
                                              int slot, std::uint64_t data_bytes);
SaveSummary read_save_summary(const std::filesystem::path& memstick_root);

}  // namespace coded2k5
