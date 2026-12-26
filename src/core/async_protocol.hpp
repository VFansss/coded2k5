#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace coded2k5 {

inline constexpr int kMaxEchoesPerFloor = 6;
inline constexpr float kDefaultEchoRadius = 45.0f;

enum class EchoKind : char {
    Death = 'd',
    WeaponFound = 'w',
    UpgradeFound = 'u',
    WeaponLevel = 'l',
};

struct AsyncEcho {
    std::int64_t id = 0;
    EchoKind kind = EchoKind::Death;
    std::string agent_id;
    std::string agent_name = "AGENT";
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int weapon_id = 0;
    int weapon_level = 0;
    int avenged = 0;
    std::int64_t ts = 0;
    bool seen = false;
};

struct CycleStatus {
    std::string month_id;
    std::uint32_t seed = 0;
    std::string seed_hex;
    std::string seed_code;
    std::int64_t expires_at_sec = 0;
    std::int64_t remaining_sec = 0;
    int total_echoes = 0;
    int unique_agents = 0;
    int deaths = 0;
    int weapons = 0;
    int upgrades = 0;
    int levels = 0;
    bool synced = false;
};

struct FloorKey {
    std::string game = "ca1";
    std::string month_id;
    int sector = 0;
    int stage = 0;
    int level = 0;
    int slot = 0;

    bool operator==(const FloorKey&) const = default;
};

struct AsyncSidecar {
    int version = 1;
    std::string agent_id;
    std::string agent_name = "AGENT";
    bool online_enabled = true;
    std::string month_id;
    int campaign_slot = 0;
    int infinity_slot = 0;
    int echoes_seen = 0;
    int echoes_avenged = 0;
    int echoes_shared = 0;
};

// Bit-identical to server/src/core/cycle.ts
std::uint32_t fnv1a32(std::string_view text);
std::uint32_t mix32(std::uint32_t x);
std::string month_id_from_unix_sec(std::int64_t unix_sec);
bool is_valid_month_id(std::string_view month_id);
std::int64_t month_expires_at_sec(std::string_view month_id);
std::int64_t remaining_seconds(std::string_view month_id, std::int64_t now_unix_sec);
std::string format_countdown(std::int64_t remaining_sec);
std::uint32_t month_seed(std::string_view month_id);
std::string format_seed_hex(std::uint32_t seed);
std::string format_seed_code(std::uint32_t seed);
int pool_size_for_floor(std::string_view game, int sector);
std::uint32_t floor_seed(std::string_view month_id, std::string_view game,
                         int sector, int stage, int level, int slot);

std::string generate_agent_id(std::uint64_t entropy_a, std::uint64_t entropy_b);
std::string sanitize_agent_name(std::string_view raw);
std::string weapon_display_name(int weapon_id);
std::string format_echo_intel(const AsyncEcho& echo, std::string_view reward_tag = {});

// Sidecar JSON (ms0/PSP/SAVEDATA/CODED_ASYNC.JSON)
std::string serialize_sidecar_json(const AsyncSidecar& sc);
bool parse_sidecar_json(std::string_view json, AsyncSidecar& out);

// Compact HTTP query/body helpers
std::string build_cycle_query_path(std::string_view game, std::string_view agent_id);
std::string build_floor_query_path(const FloorKey& fk, std::string_view exclude_agent,
                                   int limit = kMaxEchoesPerFloor);
std::string build_echo_post_body(const FloorKey& fk, EchoKind kind, std::string_view agent_id,
                                 std::string_view agent_name, float x, float y, float z,
                                 int weapon_id, int weapon_level);
std::string build_avenge_post_body(std::int64_t echo_id, std::string_view agent_id);

bool parse_cycle_response(std::string_view json, CycleStatus& out);
bool parse_floor_response(std::string_view json, std::string_view self_agent_id,
                          std::vector<AsyncEcho>& out);

class AsyncSessionState {
public:
    AsyncSessionState() = default;

    void init(AsyncSidecar sidecar, std::int64_t now_unix_sec);
    void sync_month(std::int64_t now_unix_sec);

    void set_in_main_menu(bool in_menu) { in_main_menu_ = in_menu; }
    void set_save_loaded(bool loaded) { save_loaded_ = loaded; }
    [[nodiscard]] bool in_main_menu() const { return in_main_menu_; }
    [[nodiscard]] bool save_loaded() const { return save_loaded_; }
    [[nodiscard]] bool can_toggle_online() const { return in_main_menu_ && !save_loaded_; }
    [[nodiscard]] bool online_enabled() const { return sidecar_.online_enabled; }

    bool set_online_enabled(bool enabled);
    bool toggle_online();

    [[nodiscard]] const AsyncSidecar& sidecar() const { return sidecar_; }
    [[nodiscard]] AsyncSidecar& mutable_sidecar() { return sidecar_; }
    [[nodiscard]] const CycleStatus& cycle() const { return cycle_; }
    void apply_cycle_status(const CycleStatus& remote);

    [[nodiscard]] int slot_for_sector(std::string_view game, int sector) const;
    int advance_slot_on_death(std::string_view game, int sector);
    [[nodiscard]] std::uint32_t current_floor_seed(std::string_view game, int sector, int stage, int level) const;

    void enter_floor(const FloorKey& fk);
    void leave_floor();
    void apply_floor_echoes(std::vector<AsyncEcho> echoes);
    [[nodiscard]] const std::vector<AsyncEcho>& floor_echoes() const { return floor_echoes_; }
    [[nodiscard]] const FloorKey& active_floor() const { return active_floor_; }
    [[nodiscard]] bool has_active_floor() const { return has_active_floor_; }

    std::optional<AsyncEcho> check_proximity(float x, float y, float z, float radius = kDefaultEchoRadius);
    std::optional<std::int64_t> collect_avenge_target();
    bool should_emit_milestone(EchoKind kind, std::uint32_t sample_roll);
    void note_echo_shared();

private:
    AsyncSidecar sidecar_;
    CycleStatus cycle_;
    FloorKey active_floor_;
    bool has_active_floor_ = false;
    bool in_main_menu_ = true;
    bool save_loaded_ = false;
    bool milestone_sent_this_floor_ = false;
    bool avenge_sent_this_floor_ = false;
    int discoveries_this_session_ = 0;
    std::vector<AsyncEcho> floor_echoes_;
};

}  // namespace coded2k5
