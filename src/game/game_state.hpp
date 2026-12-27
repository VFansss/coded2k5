#pragma once

#include <cstdint>

namespace psprecomp {
class GuestMemory;
}  // namespace psprecomp

namespace coded2k5 {

enum class GameTitle {
    Unknown,
    CodedArms,  // Coded Arms (ULES-00124 / ULUS-10019), module "Coded_Arms"
    Contagion,  // Coded Arms: Contagion (ULES-00718 / ULUS-10249), module "CA2"
};

enum class Edition {
    Unknown,
    Europe,          // ULES-00124 (CA1)
    Usa,             // ULUS-10019 (CA1)
    ContagionEurope, // ULES-00718 (CA2)
    ContagionUsa,    // ULUS-10249 (CA2)
};

struct Addresses {
    Edition edition = Edition::Unknown;
    std::uint32_t set_frame_interval = 0;
    std::uint32_t g_system = 0;
    std::uint32_t g_players = 0;
    std::uint32_t g_game_scene = 0;
    std::uint32_t player_state_main = 0;
    std::uint32_t radar_task = 0;
    std::uint32_t zoom_factor = 0;
    std::uint32_t g_dev_flags = 0;
    std::uint32_t g_obj_mgr = 0;
    std::uint32_t g_ammo_reserve = 0;
    std::uint32_t g_ammo_param_table = 0;
    std::uint32_t g_game_options = 0;
    std::uint32_t g_game_data = 0;
    std::uint32_t g_game_flow = 0;
    std::uint32_t g_title_mode_select = 0;
    std::uint32_t g_title_game_select = 0;
    std::uint32_t g_weapon_mgrs = 0;
    std::uint32_t debug_printf = 0;
    std::uint32_t rlv_set_rand_seed = 0;
};

struct PlayerTelemetry {
    bool in_control = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float health = 0.0f;
    int max_health = 0;
    int enemies_alive = 0;
    int gimmicks = 0;
    int level_end = 0;
};

Addresses detect_edition(const psprecomp::GuestMemory& memory);
bool player_in_control(const psprecomp::GuestMemory& memory, const Addresses& addr, std::uint32_t& player_out);
bool apply_smooth_aim(psprecomp::GuestMemory& memory, const Addresses& addr, float dyaw, float dpitch, bool host_invert_y);
void apply_frame_rate(psprecomp::GuestMemory& memory, const Addresses& addr, int target_fps, float actual_fps = 60.0f);
bool patch_disable_multiplayer(psprecomp::GuestMemory& memory, const Addresses& addr);
bool patch_game_select_cursor(psprecomp::GuestMemory& memory, const Addresses& addr);

// Debug & headless autoplay helpers (all byte-verified for EU ULES-00124 and US ULUS-10019).
void set_dev_flags(psprecomp::GuestMemory& memory, const Addresses& addr,
                   bool sector_select, bool level_select, bool all_weapons);
void apply_debug_god_mode(psprecomp::GuestMemory& memory, const Addresses& addr);
void apply_debug_inf_ammo(psprecomp::GuestMemory& memory, const Addresses& addr);
PlayerTelemetry read_telemetry(const psprecomp::GuestMemory& memory, const Addresses& addr);
bool aim_at_nearest_enemy(psprecomp::GuestMemory& memory, const Addresses& addr, float& out_dist);
int debug_defeat_enemies(psprecomp::GuestMemory& memory, const Addresses& addr);
bool debug_teleport_to_gimmick(psprecomp::GuestMemory& memory, const Addresses& addr, int index);
bool debug_trigger_sector_clear(psprecomp::GuestMemory& memory, const Addresses& addr, bool final_ending);

}  // namespace coded2k5
