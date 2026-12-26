#pragma once

#include <cstdint>
#include <string_view>

namespace psprecomp {
class Runtime;
struct AllegrexContext;
}  // namespace psprecomp

namespace coded2k5::contagion {

/// Installs HLE hooks specific to Coded Arms: Contagion (UE2, module "CA2").
void install(psprecomp::Runtime& rt);

/// Dispatches guest import calls for Contagion.
void call_system(psprecomp::Runtime& rt, std::string_view library, std::uint32_t nid,
                 psprecomp::AllegrexContext& ctx);

/// Returns true once per decoded movie picture frame.
bool take_movie_picture();

}  // namespace coded2k5::contagion
