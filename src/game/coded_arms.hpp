#pragma once

#include <cstdint>
#include <string_view>

namespace psprecomp {
struct AllegrexContext;
class Runtime;
}  // namespace psprecomp

namespace coded2k5 {

// Maps an ISO 639-1 / BCP-47 language tag (e.g. "it", "it-IT", "fr", "de", "es", "en-US")
// to the standard Sony PSP PSP_SYSTEMPARAM_LANGUAGE_* integer (defaults to 1 = English).
std::uint32_t psp_language_from_code(std::string_view code);

void install_coded_arms(psprecomp::Runtime& rt, std::uint32_t system_language = 1u);
void call_system(psprecomp::Runtime& rt, std::string_view library, std::uint32_t nid, psprecomp::AllegrexContext& ctx);
bool take_movie_picture();

}  // namespace coded2k5
