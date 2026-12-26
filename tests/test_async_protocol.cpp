#include "async_overlay.hpp"
#include "async_protocol.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        ++g_failed;
    }
}

void test_cross_language_seed_vectors() {
    // Exact vectors asserted in server/tests/async_server.test.ts
    const std::uint32_t m_seed = coded2k5::month_seed("2026-12");
    expect(m_seed == 0x75BC0396u, "month_seed(2026-12) matches server vector 0x75BC0396");
    expect(coded2k5::format_seed_hex(m_seed) == "75BC0396", "format_seed_hex matches");
    expect(coded2k5::format_seed_code(m_seed) == "TVR-0WP", "format_seed_code matches TVR-0WP");

    expect(coded2k5::floor_seed("2026-12", "ca1", 0, 0, 0, 0) == 0xD7DF2F62u,
           "floor_seed(ca1,0,0,0,0) matches 0xD7DF2F62");
    expect(coded2k5::floor_seed("2026-12", "ca1", 0, 0, 0, 1) == 0x10080683u,
           "floor_seed(ca1,0,0,0,1) matches 0x10080683");
    expect(coded2k5::floor_seed("2026-12", "ca1", 6, 0, 0, 0) == 0x5F7019BAu,
           "floor_seed(ca1,6,0,0,0) matches 0x5F7019BA");

    expect(coded2k5::pool_size_for_floor("ca1", 0) == 10, "campaign pool size = 10");
    expect(coded2k5::pool_size_for_floor("ca1", 6) == 5, "infinity pool size = 5");
    expect(coded2k5::pool_size_for_floor("ca2", 0) == 1, "contagion pool size = 1");

    // Slot normalization wraps cleanly across pool size
    expect(coded2k5::floor_seed("2026-12", "ca1", 0, 0, 0, 10) ==
               coded2k5::floor_seed("2026-12", "ca1", 0, 0, 0, 0),
           "slot 10 wraps to slot 0");
}

void test_utc_month_and_countdown() {
    // 2026-12-26 16:00:00 UTC = 1798300800
    // 2027-01-01 00:00:00 UTC = 1798761600
    const std::int64_t t = 1798300800;
    expect(coded2k5::month_id_from_unix_sec(t) == "2026-12", "month_id_from_unix_sec returns 2026-12");
    expect(coded2k5::month_expires_at_sec("2026-12") == 1798761600, "2026-12 expires 2027-01-01T00:00Z");
    expect(coded2k5::remaining_seconds("2026-12", t) == 460800, "remaining seconds = 5d 08h");
    expect(coded2k5::format_countdown(460800) == "5d 08h 00m", "format_countdown days format");
    expect(coded2k5::format_countdown(3665) == "01h 01m 05s", "format_countdown sub-day format");
    expect(coded2k5::is_valid_month_id("2026-12"), "valid month accepted");
    expect(!coded2k5::is_valid_month_id("2026-13"), "invalid month rejected");
}

void test_sidecar_roundtrip() {
    coded2k5::AsyncSidecar sc;
    sc.agent_id = coded2k5::generate_agent_id(123456789ull, 987654321ull);
    expect(sc.agent_id.size() == 16u, "generated agent_id is 16 chars");
    sc.agent_name = "Agent_K7";
    sc.online_enabled = true;
    sc.month_id = "2026-12";
    sc.campaign_slot = 4;
    sc.infinity_slot = 2;
    sc.echoes_seen = 11;
    sc.echoes_avenged = 3;
    sc.echoes_shared = 6;

    const std::string json = coded2k5::serialize_sidecar_json(sc);
    coded2k5::AsyncSidecar loaded;
    expect(coded2k5::parse_sidecar_json(json, loaded), "sidecar json parses back");
    expect(loaded.agent_id == sc.agent_id, "agent_id preserved");
    expect(loaded.agent_name == "Agent_K7", "agent_name preserved");
    expect(loaded.online_enabled == true, "online_enabled preserved");
    expect(loaded.month_id == "2026-12", "month_id preserved");
    expect(loaded.campaign_slot == 4, "campaign_slot preserved");
    expect(loaded.infinity_slot == 2, "infinity_slot preserved");
    expect(loaded.echoes_seen == 11, "echoes_seen preserved");
    expect(loaded.echoes_avenged == 3, "echoes_avenged preserved");
    expect(loaded.echoes_shared == 6, "echoes_shared preserved");
    // Full-width UTF-8 normalization (Coded Arms writes PARAM.SFO SAVEDATA_TITLE via Text_ToFullWidthUtf8)
    expect(coded2k5::sanitize_agent_name("\xEF\xBC\xA1\xEF\xBC\xAC\xEF\xBC\xA5\xEF\xBC\xB8\xE3\x80\x80\xEF\xBC\x90\xEF\xBC\x97") == "ALEX 07",
           "full-width uppercase + ideographic space + digits normalize to ASCII");
    expect(coded2k5::sanitize_agent_name("\xEF\xBD\x96\xEF\xBC\xA6\xEF\xBD\x81\xEF\xBD\x8E") == "vFan",
           "mixed full-width uppercase/lowercase normalize to ASCII");
    expect(coded2k5::sanitize_agent_name("  <VFansss!>  ") == "VFansss",
           "unsafe punctuation stripped and whitespace trimmed");
    expect(coded2k5::sanitize_agent_name("   ") == "AGENT",
           "empty or whitespace falls back to AGENT");
}

void test_save_load_lock_and_toggle() {
    coded2k5::AsyncSessionState st;
    coded2k5::AsyncSidecar sc;
    sc.agent_id = "AGENTSELF1234567";
    sc.online_enabled = true;
    st.init(sc, 1798300800);

    // Main Menu, no save loaded -> toggle allowed
    st.set_in_main_menu(true);
    st.set_save_loaded(false);
    expect(st.can_toggle_online(), "toggle allowed in main menu before save load");
    expect(st.toggle_online() && !st.online_enabled(), "toggled OFF in main menu");
    expect(st.toggle_online() && st.online_enabled(), "toggled ON in main menu");

    // Once save is loaded -> locked!
    st.set_save_loaded(true);
    expect(!st.can_toggle_online(), "toggle locked after save loaded");
    expect(!st.toggle_online() && st.online_enabled(), "toggle refused while save is loaded");

    // In gameplay -> also locked
    st.set_in_main_menu(false);
    expect(!st.can_toggle_online(), "toggle locked in gameplay");

    // Return to Main Menu (save unloaded) -> unlocked again
    st.set_save_loaded(false);
    st.set_in_main_menu(true);
    expect(st.can_toggle_online(), "toggle unlocked upon returning to main menu");
    expect(st.toggle_online() && !st.online_enabled(), "toggle succeeds again in main menu");
}

void test_self_exclusion_max6_cap_and_proximity() {
    const std::string floor_json = R"({
      "month": "2026-12",
      "echoes": [
        {"id": 1, "k": "d", "a": "AGENTSELF1234567", "n": "ME", "x": 0.0, "y": 0.0, "z": 0.0, "w": 1, "lv": 2, "av": 0, "ts": 100},
        {"id": 2, "k": "d", "a": "OTHERAGENT000001", "n": "K7", "x": 10.0, "y": 0.0, "z": 5.0, "w": 1, "lv": 3, "av": 0, "ts": 101},
        {"id": 3, "k": "w", "a": "OTHERAGENT000002", "n": "M2", "x": 120.0, "y": 0.0, "z": 0.0, "w": 5, "lv": 1, "av": 0, "ts": 102},
        {"id": 4, "k": "u", "a": "OTHERAGENT000003", "n": "R4", "x": 200.0, "y": 0.0, "z": 0.0, "w": 250, "lv": 1, "av": 0, "ts": 103},
        {"id": 5, "k": "l", "a": "OTHERAGENT000004", "n": "V9", "x": 250.0, "y": 0.0, "z": 0.0, "w": 0, "lv": 4, "av": 0, "ts": 104},
        {"id": 6, "k": "d", "a": "OTHERAGENT000005", "n": "Z1", "x": 300.0, "y": 0.0, "z": 0.0, "w": 2, "lv": 1, "av": 0, "ts": 105},
        {"id": 7, "k": "w", "a": "OTHERAGENT000006", "n": "X8", "x": 350.0, "y": 0.0, "z": 0.0, "w": 9, "lv": 1, "av": 0, "ts": 106},
        {"id": 8, "k": "d", "a": "OTHERAGENT000007", "n": "Q3", "x": 400.0, "y": 0.0, "z": 0.0, "w": 3, "lv": 2, "av": 0, "ts": 107}
      ]
    })";

    std::vector<coded2k5::AsyncEcho> parsed;
    expect(coded2k5::parse_floor_response(floor_json, "AGENTSELF1234567", parsed), "floor JSON parses");
    expect(parsed.size() == 6u, "floor echoes hard-capped at 6");
    for (const auto& e : parsed) {
        expect(e.agent_id != "AGENTSELF1234567", "self echo strictly excluded");
    }

    coded2k5::AsyncSessionState st;
    coded2k5::AsyncSidecar sc;
    sc.agent_id = "AGENTSELF1234567";
    sc.online_enabled = true;
    st.init(sc, 1798300800);
    st.enter_floor({"ca1", "2026-12", 0, 0, 0, 0});
    st.apply_floor_echoes(parsed);

    // Near echo #2 (10, 0, 5)
    const auto hit = st.check_proximity(0.0f, 0.0f, 0.0f, 45.0f);
    expect(hit.has_value() && hit->id == 2, "proximity detects closest unseen other-agent echo");
    expect(coded2k5::format_echo_intel(*hit, "+10 HP").find("K7 fell here") != std::string::npos, "intel formatted");
    expect(coded2k5::format_echo_intel(*hit, "+10 HP").find("[+10 HP]") != std::string::npos, "intel includes reward tag");
    expect(st.sidecar().echoes_seen == 1, "echoes_seen incremented");

    // Second proximity check at same spot does not re-trigger already seen echo
    expect(!st.check_proximity(0.0f, 0.0f, 0.0f, 45.0f).has_value(), "echo not repeated once seen");

    // Avenging on floor clear returns death echo #2 once
    const auto av = st.collect_avenge_target();
    expect(av.has_value() && *av == 2, "avenge picks other agent death echo");
    expect(st.sidecar().echoes_avenged == 1, "echoes_avenged incremented");
    expect(!st.collect_avenge_target().has_value(), "avenge only fires once per floor");
}

void test_milestone_sampling_and_slot_rotation() {
    coded2k5::AsyncSessionState st;
    coded2k5::AsyncSidecar sc;
    sc.agent_id = "AGENTTEST1234567";
    sc.online_enabled = true;
    st.init(sc, 1798300800);

    st.enter_floor({"ca1", "2026-12", 0, 0, 0, 0});
    expect(st.should_emit_milestone(coded2k5::EchoKind::WeaponFound, 1u), "first discovery emits");
    expect(!st.should_emit_milestone(coded2k5::EchoKind::UpgradeFound, 0u), "max 1 milestone per floor");

    st.enter_floor({"ca1", "2026-12", 0, 0, 1, 0});
    expect(!st.should_emit_milestone(coded2k5::EchoKind::WeaponLevel, 1u), "odd roll skipped by 50% organic gate");
    expect(st.should_emit_milestone(coded2k5::EchoKind::WeaponLevel, 2u), "even roll emitted");

    // Death rotates campaign slot mod 10
    for (int i = 1; i <= 10; ++i) {
        const int next = st.advance_slot_on_death("ca1", 0);
        expect(next == (i % 10), "campaign slot rotates 0..9");
    }
    // Infinity rotates mod 5
    for (int i = 1; i <= 5; ++i) {
        const int next = st.advance_slot_on_death("ca1", 6);
        expect(next == (i % 5), "infinity slot rotates 0..4");
    }
}

void test_cycle_response_and_overlay_render() {
    const std::string body = R"({
      "month": "2026-12",
      "seed": 1975255958,
      "seedHex": "75BC0396",
      "seedCode": "TVR-0WP",
      "expiresAt": 1798761600000,
      "remainingSec": 460800,
      "totalEchoes": 42,
      "uniqueAgents": 9,
      "byKind": {"d": 20, "w": 10, "u": 7, "l": 5}
    })";
    coded2k5::CycleStatus cs;
    expect(coded2k5::parse_cycle_response(body, cs), "cycle response parses");
    expect(cs.total_echoes == 42 && cs.unique_agents == 9 && cs.deaths == 20 && cs.levels == 5,
           "cycle counts parsed accurately");

    coded2k5::AsyncOverlayView view;
    view.show_async_screen = true;
    view.online_enabled = true;
    view.cycle = cs;
    std::vector<std::uint8_t> rgba;
    expect(coded2k5::render_async_overlay(view, rgba), "overlay renders full async screen");
    expect(rgba.size() == 480u * 272u * 4u, "overlay RGBA buffer is 480x272x4");

    coded2k5::AsyncOverlayView empty_view;
    empty_view.online_enabled = false;
    expect(!coded2k5::render_async_overlay(empty_view, rgba), "empty offline overlay renders nothing");
    expect(rgba.empty(), "empty overlay clears RGBA buffer");
}

}  // namespace

int main() {
    test_cross_language_seed_vectors();
    test_utc_month_and_countdown();
    test_sidecar_roundtrip();
    test_save_load_lock_and_toggle();
    test_self_exclusion_max6_cap_and_proximity();
    test_milestone_sampling_and_slot_rotation();
    test_cycle_response_and_overlay_render();
    if (g_failed == 0) {
        std::cout << "async_protocol: all tests passed\n";
    }
    return g_failed == 0 ? 0 : 1;
}
