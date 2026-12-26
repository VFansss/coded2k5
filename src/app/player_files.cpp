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
constexpr std::streamoff kSector = 2048;

GameTitle title_for_disc_id(const std::string& id) {
    if (id == "ULES-00124" || id == "ULUS-10019") return GameTitle::CodedArms;
    if (id == "ULES-00718" || id == "ULUS-10249") return GameTitle::Contagion;
    return GameTitle::Unknown;
}

}  // namespace

std::string disc_id(const fs::path& iso) {
    std::ifstream in(iso, std::ios::binary);
    std::array<char, 2048> volume{};
    in.seekg(16 * kSector);
    if (!in.read(volume.data(), volume.size()) || std::string(volume.data() + 1, 5) != "CD001") return {};
    const std::string text(volume.data() + 883, 10);
    const bool id = text[4] == '-' && std::all_of(text.begin() + 5, text.end(), [](unsigned char c) { return std::isdigit(c); });
    return id ? text : std::string{};
}

GameTitle iso_title(const fs::path& iso) {
    return title_for_disc_id(disc_id(iso));
}

bool has_coded_arms(const fs::path& folder) {
    std::error_code ignored;
    if (!fs::is_regular_file(folder / "PSP_GAME" / "SYSDIR" / "BOOT.BIN", ignored)) return false;
    return fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "Arc" / "MAIN.ARC", ignored) ||
           fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "ARC" / "MAIN.ARC", ignored) ||
           fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "MAIN.ARC", ignored);
}

bool has_contagion(const fs::path& folder) {
    std::error_code ignored;
    if (!fs::is_regular_file(folder / "PSP_GAME" / "SYSDIR" / "BOOT.BIN", ignored)) return false;
    return fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "LANGUAGE" / "ENGLISH.TBL", ignored) ||
           fs::is_regular_file(folder / "PSP_GAME" / "USRDIR" / "AUTOEXEC.GM", ignored);
}

bool has_game(const fs::path& folder) {
    return has_coded_arms(folder) || has_contagion(folder);
}

bool import_iso(const fs::path& iso, const fs::path& folder, std::string& error, GameTitle expected) {
    const std::string id = disc_id(iso);
    if (id.empty()) {
        error = "This file is not the image of a PSP disc.";
        return false;
    }
    const GameTitle detected = title_for_disc_id(id);
    if (detected == GameTitle::Unknown) {
        error = "This is the disc " + id +
                ". coded2k5 supports Coded Arms (ULES-00124 / ULUS-10019) and Coded Arms: Contagion (ULES-00718 / ULUS-10249).";
        return false;
    }
    if (expected != GameTitle::Unknown && detected != expected) {
        error = (expected == GameTitle::CodedArms)
                    ? "This ISO is Coded Arms: Contagion (" + id + "). Please select a Coded Arms (2005) ISO for this slot."
                    : "This ISO is Coded Arms (" + id + "). Please select a Coded Arms: Contagion (2007) ISO for this slot.";
        return false;
    }
    std::error_code ignored;
    fs::create_directories(folder.parent_path(), ignored);
    if (!hell2k::extract_psp_iso(iso, folder, error)) {
        error = "The disc image could not be copied. It may be damaged, or the drive may be full.";
        return false;
    }
    return detected == GameTitle::CodedArms ? has_coded_arms(folder) : has_contagion(folder);
}

fs::path find_iso(const fs::path& folder, GameTitle preferred) {
    std::error_code error;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::string extension = it->path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (extension != ".iso") continue;
        const GameTitle t = iso_title(it->path());
        if (t != GameTitle::Unknown && (preferred == GameTitle::Unknown || t == preferred)) return it->path();
    }
    return {};
}

}  // namespace coded2k5
