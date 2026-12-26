#pragma once

#include <cstdint>
#include <string_view>

namespace psprecomp {
struct AllegrexContext;
class Runtime;
}  // namespace psprecomp

namespace coded2k5 {

void install_coded_arms(psprecomp::Runtime& rt);
void call_system(psprecomp::Runtime& rt, std::string_view library, std::uint32_t nid, psprecomp::AllegrexContext& ctx);
bool take_movie_picture();

}  // namespace coded2k5
