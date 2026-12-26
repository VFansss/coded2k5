#pragma once

#include "game_state.hpp"

#include <filesystem>
#include <string>

namespace coded2k5 {

/// Returns the PSP disc ID (e.g. "ULES-00124", "ULES-00718") or empty if not a PSP ISO.
std::string disc_id(const std::filesystem::path& iso);

/// Identifies whether an ISO is Coded Arms (CA1) or Coded Arms: Contagion (CA2).
GameTitle iso_title(const std::filesystem::path& iso);

/// True when `folder` holds an extracted Coded Arms (CA1) disc.
bool has_coded_arms(const std::filesystem::path& folder);

/// True when `folder` holds an extracted Coded Arms: Contagion (CA2) disc.
bool has_contagion(const std::filesystem::path& folder);

/// True when `folder` holds either supported game.
bool has_game(const std::filesystem::path& folder);

/// Copies the player's ISO into `folder` (accepts CA1 or Contagion; if `expected != Unknown`, enforces it).
bool import_iso(const std::filesystem::path& iso, const std::filesystem::path& folder, std::string& error,
                GameTitle expected = GameTitle::Unknown);

/// First supported Coded Arms / Contagion ISO directly inside `folder`, or an empty path.
std::filesystem::path find_iso(const std::filesystem::path& folder, GameTitle preferred = GameTitle::Unknown);

}  // namespace coded2k5
