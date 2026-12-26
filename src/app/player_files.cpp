#include "player_files.hpp"

#include "iso_extract.hpp"  // hell2k, MIT

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>

namespace coded2k5 {
namespace {

namespace fs = std::filesystem;
constexpr const char* kDiscIdEu = "ULES-00124";
constexpr const char* kDiscIdUs = "ULUS-10019";
constexpr std::streamoff kSector = 2048;

bool is_supported_disc(const std::string& id) {
    return id == kDiscIdEu || id == kDiscIdUs;
}

}  // namespace

std::string disc_id(const fs::path& iso) {
    // The ID is repeated in the volume descriptor, in the area reserved for applications.
    std::ifstream in(iso, std::ios::binary);
    std::array<char, 2048> volume{};
    in.seekg(16 * kSector);
    if (!in.read(volume.data(), volume.size()) || std::string(volume.data() + 1, 5) != "CD001") return {};
    const std::string text(volume.data() + 883, 10);
    const bool id = text[4] == '-' && std::all_of(text.begin() + 5, text.end(), [](unsigned char c) { return std::isdigit(c); });
    return id ? text : std::string{};
}

bool has_game(const fs::path& folder) {
    std::error_code ignored;
    return fs::is_regular_file(folder / "PSP_GAME" / "SYSDIR" / "BOOT.BIN", ignored) &&
           fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "MAIN.ARC", ignored);
}

bool import_iso(const fs::path& iso, const fs::path& folder, std::string& error) {
    const std::string id = disc_id(iso);
    if (id.empty()) {
        error = "This file is not the image of a PSP disc.";
        return false;
    }
    if (!is_supported_disc(id)) {
        error = "This is the disc " + id + ". coded2k5 needs Coded Arms (ULES-00124 Europe or ULUS-10019 USA).";
        return false;
    }
    std::error_code ignored;
    fs::create_directories(folder.parent_path(), ignored);
    if (!hell2k::extract_psp_iso(iso, folder, error)) {
        error = "The disc image could not be copied. It may be damaged, or the drive may be full.";
        return false;
    }
    return has_game(folder);
}

fs::path find_iso(const fs::path& folder) {
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::string extension = it->path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension == ".iso" && is_supported_disc(disc_id(it->path()))) return it->path();
    }
    return {};
}

}  // namespace coded2k5
