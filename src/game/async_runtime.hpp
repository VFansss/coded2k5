#pragma once

#include "async_overlay.hpp"
#include "async_protocol.hpp"
#include "game_state.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace psprecomp {
struct AllegrexContext;
class Runtime;
}  // namespace psprecomp

namespace coded2k5 {

struct AsyncHttpRequest {
    std::uint64_t id = 0;
    std::string method;  // "GET" or "POST"
    std::string path;    // e.g. "/api/cycle?g=ca1&a=..."
    std::string body;    // empty for GET
};

class AsyncRuntime {
public:
    AsyncRuntime(GameTitle title, const std::filesystem::path& memstick, const Addresses& addr);
    ~AsyncRuntime();

    // Install verified guest function hooks (DebugPrintf for Main Menu detection, Rlv_SetRandSeed for monthly seeds).
    // Must be called BEFORE regionjit::start().
    void install_hooks(psprecomp::Runtime& rt);

    // Filter pad buttons and vertical analog stick when the Main Menu's extra ASYNC ONLINE entry or screen is active.
    std::uint32_t filter_pad(std::uint32_t raw_buttons, std::uint8_t& analog_y, psprecomp::GuestMemory& memory);

    // Per-frame tick: detects floor transitions, proximity intel + reward (+10 HP or ammo), deaths, clears, milestones.
    void tick(psprecomp::GuestMemory& memory, bool in_gameplay, bool in_movie);

    // Toggle/open the dedicated ASYNC ONLINE screen manually (e.g. desktop shortcut F4).
    void toggle_screen_hotkey();

    // Renders active overlay layers into rgba_out (480x272 RGBA8). Returns true if non-empty.
    bool render_overlay(bool show_desktop_online_pill, int desktop_fps, std::vector<std::uint8_t>& rgba_out);

    // Non-blocking platform HTTP transport queue (0 requests emitted when Offline).
    std::optional<AsyncHttpRequest> poll_http_request();
    void deliver_http_response(std::uint64_t id, int http_status, std::string body);

    [[nodiscard]] bool is_online() const;
    [[nodiscard]] bool is_screen_open() const;
    [[nodiscard]] const AsyncSessionState& state() const { return state_; }

    void handle_debug_printf(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx);
    void handle_rlv_set_rand_seed(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx);

private:
    enum class ReqKind { Cycle, Floor, Echo, Avenge };

    void load_sidecar(const std::filesystem::path& memstick);
    void save_sidecar();
    void sync_profile_name(const psprecomp::GuestMemory& memory);
    std::string apply_echo_reward(psprecomp::GuestMemory& memory, std::uint32_t player) const;
    void enqueue_request(ReqKind kind, std::string method, std::string path, std::string body);
    void request_cycle_if_due(bool force);
    void snapshot_inventory(const psprecomp::GuestMemory& memory);
    void poll_milestones(const psprecomp::GuestMemory& memory, float px, float py, float pz);
    void read_equipped_weapon(const psprecomp::GuestMemory& memory, int& out_id, int& out_level) const;
    void show_intel(std::string text, float duration_sec = 4.5f);
    std::string game_id() const { return title_ == GameTitle::Contagion ? "ca2" : "ca1"; }

    GameTitle title_ = GameTitle::CodedArms;
    std::filesystem::path sidecar_path_;
    Addresses addr_;
    std::uint32_t rlv_rand_seed_addr_ = 0;

    mutable std::mutex mutex_;
    AsyncSessionState state_;

    // Menu / UI state
    int game_select_frames_ = 0;
    int title_frames_ = 0;
    bool async_entry_selected_ = false;
    bool async_screen_open_ = false;
    std::uint32_t prev_buttons_ = 0;
    std::uint32_t swallow_until_release_ = 0;
    int close_cooldown_frames_ = 0;
    std::string status_line_;

    // Intel banner state
    std::string intel_banner_;
    int intel_frames_left_ = 0;
    int intel_total_frames_ = 270;

    // Gameplay tracking
    int last_sector_ = -1;
    int last_level_ = -1;
    bool was_dead_ = false;
    int last_level_end_ = 0;
    int milestone_poll_counter_ = 0;
    int profile_poll_counter_ = 0;
    std::uint32_t sample_rng_ = 0x51F15EEDu;
    bool has_inv_snapshot_ = false;
    std::array<std::int8_t, 52> inv_ids_{};
    std::array<std::uint8_t, 52> inv_vers_{};
    std::int16_t inv_max_hp_ = 0;

    // Timing & HTTP queue
    std::int64_t last_month_tick_sec_ = 0;
    std::int64_t last_cycle_fetch_sec_ = 0;
    bool cycle_in_flight_ = false;
    std::uint64_t next_req_id_ = 1;
    std::deque<AsyncHttpRequest> pending_reqs_;
    std::vector<std::pair<std::uint64_t, ReqKind>> inflight_kinds_;
    std::uint64_t overlay_revision_ = 1;
};

}  // namespace coded2k5
