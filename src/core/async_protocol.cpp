#include "async_protocol.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace coded2k5 {
namespace {

constexpr const char* kCrockford = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

// Howard Hinnant's civil calendar algorithms (pure UTC, no platform timegm/gmtime quirks).
struct CivilDate {
    int year = 1970;
    int month = 1;
    int day = 1;
};

CivilDate civil_from_days(std::int64_t z) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const std::uint64_t doe = static_cast<std::uint64_t>(z - era * 146097);
    const std::uint64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
    const std::uint64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const std::uint64_t mp = (5 * doy + 2) / 153;
    const std::uint64_t d = doy - (153 * mp + 2) / 5 + 1;
    const std::uint64_t m = mp < 10 ? mp + 3 : mp - 9;
    return CivilDate{static_cast<int>(y + (m <= 2 ? 1 : 0)), static_cast<int>(m), static_cast<int>(d)};
}

std::int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2 ? 1 : 0;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const std::uint64_t yoe = static_cast<std::uint64_t>(y - era * 400);
    const std::uint64_t doy = (153u * static_cast<std::uint64_t>(m > 2 ? m - 3 : m + 9) + 2u) / 5u +
                              static_cast<std::uint64_t>(d) - 1u;
    const std::uint64_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4u);
    for (const char c : s) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(c);
        } else if (static_cast<unsigned char>(c) >= 0x20u) {
            out.push_back(c);
        }
    }
    return out;
}

// Tiny zero-dependency flat JSON field extractors (safe against missing fields & whitespace).
std::size_t find_key_value_start(std::string_view obj, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\"";
    std::size_t pos = 0;
    while (pos < obj.size()) {
        const std::size_t hit = obj.find(needle, pos);
        if (hit == std::string_view::npos) return std::string_view::npos;
        std::size_t i = hit + needle.size();
        while (i < obj.size() && std::isspace(static_cast<unsigned char>(obj[i]))) ++i;
        if (i < obj.size() && obj[i] == ':') {
            ++i;
            while (i < obj.size() && std::isspace(static_cast<unsigned char>(obj[i]))) ++i;
            return i;
        }
        pos = hit + needle.size();
    }
    return std::string_view::npos;
}

bool extract_json_string(std::string_view obj, std::string_view key, std::string& out) {
    std::size_t i = find_key_value_start(obj, key);
    if (i == std::string_view::npos || i >= obj.size() || obj[i] != '"') return false;
    ++i;
    std::string val;
    while (i < obj.size()) {
        const char c = obj[i++];
        if (c == '\\' && i < obj.size()) {
            val.push_back(obj[i++]);
        } else if (c == '"') {
            out = std::move(val);
            return true;
        } else {
            val.push_back(c);
        }
    }
    return false;
}

bool extract_json_bool(std::string_view obj, std::string_view key, bool& out) {
    const std::size_t i = find_key_value_start(obj, key);
    if (i == std::string_view::npos) return false;
    if (obj.substr(i, 4u) == "true") {
        out = true;
        return true;
    }
    if (obj.substr(i, 5u) == "false") {
        out = false;
        return true;
    }
    return false;
}

bool extract_json_i64(std::string_view obj, std::string_view key, std::int64_t& out) {
    const std::size_t i = find_key_value_start(obj, key);
    if (i == std::string_view::npos || i >= obj.size()) return false;
    std::size_t end = i;
    if (obj[end] == '-') ++end;
    const std::size_t digits = end;
    while (end < obj.size() && std::isdigit(static_cast<unsigned char>(obj[end]))) ++end;
    if (end == digits) return false;
    const std::string tok(obj.substr(i, end - i));
    char* stop = nullptr;
    const long long v = std::strtoll(tok.c_str(), &stop, 10);
    if (stop == tok.c_str()) return false;
    out = static_cast<std::int64_t>(v);
    return true;
}

bool extract_json_int(std::string_view obj, std::string_view key, int& out) {
    std::int64_t v = 0;
    if (!extract_json_i64(obj, key, v)) return false;
    out = static_cast<int>(v);
    return true;
}

bool extract_json_float(std::string_view obj, std::string_view key, float& out) {
    const std::size_t i = find_key_value_start(obj, key);
    if (i == std::string_view::npos || i >= obj.size()) return false;
    std::size_t end = i;
    while (end < obj.size()) {
        const char c = obj[end];
        if (std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
            ++end;
        } else {
            break;
        }
    }
    if (end == i) return false;
    const std::string tok(obj.substr(i, end - i));
    char* stop = nullptr;
    const float v = std::strtof(tok.c_str(), &stop);
    if (stop == tok.c_str() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

std::string round1_str(float v) {
    if (!std::isfinite(v)) v = 0.0f;
    const float r = std::round(v * 10.0f) / 10.0f;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(r));
    return buf;
}

bool parse_echo_kind(std::string_view s, EchoKind& out) {
    if (s == "d") { out = EchoKind::Death; return true; }
    if (s == "w") { out = EchoKind::WeaponFound; return true; }
    if (s == "u") { out = EchoKind::UpgradeFound; return true; }
    if (s == "l") { out = EchoKind::WeaponLevel; return true; }
    return false;
}

}  // namespace

std::uint32_t fnv1a32(std::string_view text) {
    std::uint32_t h = 0x811C9DC5u;
    for (const char c : text) {
        h ^= static_cast<std::uint8_t>(c);
        h *= 0x01000193u;
    }
    return h;
}

std::uint32_t mix32(std::uint32_t h) {
    h ^= h >> 16u;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13u;
    h *= 0xC2B2AE35u;
    h ^= h >> 16u;
    return h;
}

std::string month_id_from_unix_sec(std::int64_t unix_sec) {
    const std::int64_t days = unix_sec >= 0 ? (unix_sec / 86400) : ((unix_sec - 86399) / 86400);
    const CivilDate d = civil_from_days(days);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d", d.year, d.month);
    return buf;
}

bool is_valid_month_id(std::string_view month_id) {
    if (month_id.size() != 7u || month_id[4] != '-') return false;
    for (std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u}) {
        if (!std::isdigit(static_cast<unsigned char>(month_id[i]))) return false;
    }
    const int m = (month_id[5] - '0') * 10 + (month_id[6] - '0');
    return m >= 1 && m <= 12;
}

std::int64_t month_expires_at_sec(std::string_view month_id) {
    if (!is_valid_month_id(month_id)) return 0;
    const int year = (month_id[0] - '0') * 1000 + (month_id[1] - '0') * 100 +
                     (month_id[2] - '0') * 10 + (month_id[3] - '0');
    const int month = (month_id[5] - '0') * 10 + (month_id[6] - '0');
    const int next_year = (month == 12) ? (year + 1) : year;
    const int next_month = (month == 12) ? 1 : (month + 1);
    return days_from_civil(next_year, next_month, 1) * 86400;
}

std::int64_t remaining_seconds(std::string_view month_id, std::int64_t now_unix_sec) {
    const std::int64_t exp = month_expires_at_sec(month_id);
    return exp > now_unix_sec ? (exp - now_unix_sec) : 0;
}

std::string format_countdown(std::int64_t remaining_sec) {
    if (remaining_sec <= 0) return "00h 00m";
    const std::int64_t days = remaining_sec / 86400;
    const std::int64_t hours = (remaining_sec % 86400) / 3600;
    const std::int64_t mins = (remaining_sec % 3600) / 60;
    const std::int64_t secs = remaining_sec % 60;
    char buf[40];
    if (days > 0) {
        std::snprintf(buf, sizeof(buf), "%lldd %02lldh %02lldm",
                      static_cast<long long>(days), static_cast<long long>(hours), static_cast<long long>(mins));
    } else {
        std::snprintf(buf, sizeof(buf), "%02lldh %02lldm %02llds",
                      static_cast<long long>(hours), static_cast<long long>(mins), static_cast<long long>(secs));
    }
    return buf;
}

std::uint32_t month_seed(std::string_view month_id) {
    return mix32(fnv1a32("coded2k5:month:v1:" + std::string(month_id)));
}

std::string format_seed_hex(std::uint32_t seed) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08X", seed);
    return buf;
}

std::string format_seed_code(std::uint32_t seed) {
    std::uint32_t v = seed;
    char raw[6];
    for (int i = 5; i >= 0; --i) {
        raw[i] = kCrockford[v & 31u];
        v >>= 5u;
    }
    return std::string(raw, 3u) + "-" + std::string(raw + 3, 3u);
}

int pool_size_for_floor(std::string_view game, int sector) {
    if (game == "ca2") return 1;
    return sector >= 6 ? 5 : 10;
}

std::uint32_t floor_seed(std::string_view month_id, std::string_view game,
                         int sector, int stage, int level, int slot) {
    const int size = pool_size_for_floor(game, sector);
    const int norm_slot = ((slot % size) + size) % size;
    std::ostringstream oss;
    oss << "coded2k5:floor:v1:" << month_id << ':' << game << ':'
        << sector << ':' << stage << ':' << level << ':' << norm_slot;
    return mix32(fnv1a32(oss.str()));
}

std::string generate_agent_id(std::uint64_t entropy_a, std::uint64_t entropy_b) {
    std::uint64_t s0 = entropy_a ^ 0x9E3779B97F4A7C15ull;
    std::uint64_t s1 = entropy_b ^ 0xBF58476D1CE4E5B9ull;
    std::string id;
    id.reserve(16u);
    for (int i = 0; i < 16; ++i) {
        s0 ^= s0 >> 12u;
        s0 ^= s0 << 25u;
        s0 ^= s0 >> 27u;
        const std::uint64_t mixed = (s0 * 0x2545F4914F6CDD1Dull) ^ s1;
        s1 = (s1 >> 7u) | (s1 << 57u);
        id.push_back(kCrockford[mixed & 31u]);
    }
    return id;
}

std::string sanitize_agent_name(std::string_view raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size() && out.size() < 16u;) {
        const auto b0 = static_cast<unsigned char>(raw[i]);
        char ch = 0;
        if (b0 < 0x80u) {
            ch = static_cast<char>(b0);
            ++i;
        } else if (i + 2u < raw.size()) {
            const auto b1 = static_cast<unsigned char>(raw[i + 1u]);
            const auto b2 = static_cast<unsigned char>(raw[i + 2u]);
            // Coded Arms writes PARAM.SFO SAVEDATA_TITLE via Text_ToFullWidthUtf8:
            //   U+3000 (E3 80 80)        -> ASCII ' '
            //   U+FF01..U+FF3F (EF BC 81..BF) -> ASCII 0x21..0x5F
            //   U+FF40..U+FF5E (EF BD 80..9E) -> ASCII 0x60..0x7E
            if (b0 == 0xE3u && b1 == 0x80u && b2 == 0x80u) {
                ch = ' ';
                i += 3u;
            } else if (b0 == 0xEFu && b1 == 0xBCu && b2 >= 0x81u && b2 <= 0xBFu) {
                ch = static_cast<char>(0x21u + (b2 - 0x81u));
                i += 3u;
            } else if (b0 == 0xEFu && b1 == 0xBDu && b2 >= 0x80u && b2 <= 0x9Eu) {
                ch = static_cast<char>(0x60u + (b2 - 0x80u));
                i += 3u;
            } else {
                ++i;
                continue;
            }
        } else {
            ++i;
            continue;
        }
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) || ch == ' ' || ch == '_' || ch == '.' || ch == '-') {
            out.push_back(ch);
        }
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? "AGENT" : out;
}

std::string weapon_display_name(int weapon_id) {
    static constexpr const char* kWeapons[] = {
        "Assault Rifle",  "Pulse Rifle",   "Handgun",        "Magnum",
        "Shotgun",        "Plasma Shotgun","Submachine Gun", "Machine Gun",
        "Sniper Rifle",   "Laser Rifle",   "Grenade Launcher","Rocket Launcher",
        "Pulse Cannon",   "Ion Rifle",     "Vulcan",         "Smart Gun",
        "Nano Rifle",     "Railgun",       "Bolt Rifle",     "Beam Gun",
        "Frag Grenade",   "EMP Grenade",   "Virus Grenade",
    };
    if (weapon_id >= 0 && weapon_id < static_cast<int>(sizeof(kWeapons) / sizeof(kWeapons[0]))) {
        return kWeapons[weapon_id];
    }
    if (weapon_id == 250) return "Optiskill Boost";
    return "Weapon #" + std::to_string(weapon_id);
}

std::string format_echo_intel(const AsyncEcho& echo, std::string_view reward_tag) {
    const std::string name = sanitize_agent_name(echo.agent_name);
    const std::string weap = weapon_display_name(echo.weapon_id);
    std::string msg;
    switch (echo.kind) {
        case EchoKind::Death:
            if (echo.weapon_level > 0) {
                msg = "ECHO: " + name + " fell here (" + weap + " Lv." + std::to_string(echo.weapon_level) + ")";
            } else {
                msg = "ECHO: " + name + " fell here (" + weap + ")";
            }
            break;
        case EchoKind::WeaponFound:
            msg = "DISCOVERY: " + name + " found " + weap + " here";
            break;
        case EchoKind::UpgradeFound:
            msg = "DISCOVERY: " + name + " found Optiskill Upgrade here";
            break;
        case EchoKind::WeaponLevel:
            msg = "MILESTONE: " + name + " reached " + weap + " Lv." + std::to_string(std::max(1, echo.weapon_level));
            break;
        default:
            msg = "ECHO: " + name;
            break;
    }
    if (!reward_tag.empty()) {
        msg += " [";
        msg += reward_tag;
        msg += "]";
    }
    return msg;
}

std::string serialize_sidecar_json(const AsyncSidecar& sc) {
    std::ostringstream oss;
    oss << "{\n"
        << "  \"version\": " << sc.version << ",\n"
        << "  \"agentId\": \"" << json_escape(sc.agent_id) << "\",\n"
        << "  \"agentName\": \"" << json_escape(sanitize_agent_name(sc.agent_name)) << "\",\n"
        << "  \"onlineEnabled\": " << (sc.online_enabled ? "true" : "false") << ",\n"
        << "  \"monthId\": \"" << json_escape(sc.month_id) << "\",\n"
        << "  \"campaignSlot\": " << sc.campaign_slot << ",\n"
        << "  \"infinitySlot\": " << sc.infinity_slot << ",\n"
        << "  \"echoesSeen\": " << sc.echoes_seen << ",\n"
        << "  \"echoesAvenged\": " << sc.echoes_avenged << ",\n"
        << "  \"echoesShared\": " << sc.echoes_shared << "\n"
        << "}\n";
    return oss.str();
}

bool parse_sidecar_json(std::string_view json, AsyncSidecar& out) {
    if (json.find('{') == std::string_view::npos) return false;
    AsyncSidecar parsed = out;
    bool got_any = false;
    got_any |= extract_json_int(json, "version", parsed.version);
    got_any |= extract_json_string(json, "agentId", parsed.agent_id);
    std::string raw_name;
    if (extract_json_string(json, "agentName", raw_name)) {
        parsed.agent_name = sanitize_agent_name(raw_name);
        got_any = true;
    }
    got_any |= extract_json_bool(json, "onlineEnabled", parsed.online_enabled);
    got_any |= extract_json_string(json, "monthId", parsed.month_id);
    got_any |= extract_json_int(json, "campaignSlot", parsed.campaign_slot);
    got_any |= extract_json_int(json, "infinitySlot", parsed.infinity_slot);
    got_any |= extract_json_int(json, "echoesSeen", parsed.echoes_seen);
    got_any |= extract_json_int(json, "echoesAvenged", parsed.echoes_avenged);
    got_any |= extract_json_int(json, "echoesShared", parsed.echoes_shared);
    if (!got_any) return false;
    parsed.campaign_slot = std::clamp(parsed.campaign_slot, 0, 9);
    parsed.infinity_slot = std::clamp(parsed.infinity_slot, 0, 4);
    parsed.echoes_seen = std::max(0, parsed.echoes_seen);
    parsed.echoes_avenged = std::max(0, parsed.echoes_avenged);
    parsed.echoes_shared = std::max(0, parsed.echoes_shared);
    out = std::move(parsed);
    return true;
}

std::string build_cycle_query_path(std::string_view game, std::string_view agent_id) {
    std::string path = "/api/cycle?g=" + std::string(game);
    if (!agent_id.empty()) {
        path += "&a=" + std::string(agent_id);
    }
    return path;
}

std::string build_floor_query_path(const FloorKey& fk, std::string_view exclude_agent, int limit) {
    const int capped = std::clamp(limit, 1, kMaxEchoesPerFloor);
    std::ostringstream oss;
    oss << "/api/floor?g=" << fk.game
        << "&m=" << fk.month_id
        << "&s=" << fk.sector
        << "&st=" << fk.stage
        << "&l=" << fk.level
        << "&sl=" << fk.slot
        << "&ex=" << exclude_agent
        << "&n=" << capped;
    return oss.str();
}

std::string build_echo_post_body(const FloorKey& fk, EchoKind kind, std::string_view agent_id,
                                 std::string_view agent_name, float x, float y, float z,
                                 int weapon_id, int weapon_level) {
    std::ostringstream oss;
    oss << "{\"g\":\"" << fk.game
        << "\",\"m\":\"" << fk.month_id
        << "\",\"k\":\"" << static_cast<char>(kind)
        << "\",\"a\":\"" << json_escape(agent_id)
        << "\",\"n\":\"" << json_escape(sanitize_agent_name(agent_name))
        << "\",\"s\":" << fk.sector
        << ",\"st\":" << fk.stage
        << ",\"l\":" << fk.level
        << ",\"sl\":" << fk.slot
        << ",\"x\":" << round1_str(x)
        << ",\"y\":" << round1_str(y)
        << ",\"z\":" << round1_str(z)
        << ",\"w\":" << std::clamp(weapon_id, 0, 255)
        << ",\"lv\":" << std::clamp(weapon_level, 0, 20)
        << "}";
    return oss.str();
}

std::string build_avenge_post_body(std::int64_t echo_id, std::string_view agent_id) {
    std::ostringstream oss;
    oss << "{\"id\":" << echo_id << ",\"a\":\"" << json_escape(agent_id) << "\"}";
    return oss.str();
}

bool parse_cycle_response(std::string_view json, CycleStatus& out) {
    std::string month;
    if (!extract_json_string(json, "month", month) || !is_valid_month_id(month)) return false;
    CycleStatus parsed = out;
    parsed.month_id = month;
    std::int64_t seed_i64 = 0;
    if (extract_json_i64(json, "seed", seed_i64)) {
        parsed.seed = static_cast<std::uint32_t>(seed_i64);
    } else {
        parsed.seed = month_seed(month);
    }
    if (!extract_json_string(json, "seedHex", parsed.seed_hex)) {
        parsed.seed_hex = format_seed_hex(parsed.seed);
    }
    if (!extract_json_string(json, "seedCode", parsed.seed_code)) {
        parsed.seed_code = format_seed_code(parsed.seed);
    }
    std::int64_t exp_ms = 0;
    if (extract_json_i64(json, "expiresAt", exp_ms)) {
        parsed.expires_at_sec = exp_ms / 1000;
    } else {
        parsed.expires_at_sec = month_expires_at_sec(month);
    }
    extract_json_i64(json, "remainingSec", parsed.remaining_sec);
    extract_json_int(json, "totalEchoes", parsed.total_echoes);
    extract_json_int(json, "uniqueAgents", parsed.unique_agents);
    // Optional byKind breakdown
    const std::size_t bk = json.find("\"byKind\"");
    if (bk != std::string_view::npos) {
        const std::size_t brace_open = json.find('{', bk);
        const std::size_t brace_close = brace_open != std::string_view::npos ? json.find('}', brace_open) : std::string_view::npos;
        if (brace_open != std::string_view::npos && brace_close != std::string_view::npos) {
            const std::string_view sub = json.substr(brace_open, brace_close - brace_open + 1u);
            extract_json_int(sub, "d", parsed.deaths);
            extract_json_int(sub, "w", parsed.weapons);
            extract_json_int(sub, "u", parsed.upgrades);
            extract_json_int(sub, "l", parsed.levels);
        }
    }
    parsed.synced = true;
    out = std::move(parsed);
    return true;
}

bool parse_floor_response(std::string_view json, std::string_view self_agent_id,
                          std::vector<AsyncEcho>& out) {
    const std::size_t key = json.find("\"echoes\"");
    if (key == std::string_view::npos) return false;
    const std::size_t arr_open = json.find('[', key);
    if (arr_open == std::string_view::npos) return false;
    out.clear();

    std::size_t pos = arr_open + 1u;
    while (pos < json.size() && static_cast<int>(out.size()) < kMaxEchoesPerFloor) {
        const std::size_t obj_open = json.find('{', pos);
        const std::size_t arr_close = json.find(']', pos);
        if (obj_open == std::string_view::npos || (arr_close != std::string_view::npos && arr_close < obj_open)) {
            break;
        }
        const std::size_t obj_close = json.find('}', obj_open);
        if (obj_close == std::string_view::npos) break;
        const std::string_view item = json.substr(obj_open, obj_close - obj_open + 1u);
        pos = obj_close + 1u;

        AsyncEcho e;
        std::string kind_str;
        if (!extract_json_string(item, "k", kind_str) || !parse_echo_kind(kind_str, e.kind)) continue;
        if (!extract_json_string(item, "a", e.agent_id)) continue;
        // Strict client-side self-exclusion: never load or show your own echo!
        if (!self_agent_id.empty() && e.agent_id == self_agent_id) continue;

        extract_json_i64(item, "id", e.id);
        std::string raw_name;
        if (extract_json_string(item, "n", raw_name)) e.agent_name = sanitize_agent_name(raw_name);
        extract_json_float(item, "x", e.x);
        extract_json_float(item, "y", e.y);
        extract_json_float(item, "z", e.z);
        extract_json_int(item, "w", e.weapon_id);
        extract_json_int(item, "lv", e.weapon_level);
        extract_json_int(item, "av", e.avenged);
        extract_json_i64(item, "ts", e.ts);
        out.push_back(std::move(e));
    }
    return true;
}

void AsyncSessionState::init(AsyncSidecar sidecar, std::int64_t now_unix_sec) {
    sidecar_ = std::move(sidecar);
    if (sidecar_.agent_id.size() < 8u) {
        sidecar_.agent_id = generate_agent_id(static_cast<std::uint64_t>(now_unix_sec), 0xC0DED205ull);
    }
    sidecar_.agent_name = sanitize_agent_name(sidecar_.agent_name);
    if (sidecar_.agent_name == "AGENT" && sidecar_.agent_id.size() >= 4u) {
        sidecar_.agent_name = "AGENT-" + sidecar_.agent_id.substr(0, 4u);
    }
    sync_month(now_unix_sec);
}

void AsyncSessionState::sync_month(std::int64_t now_unix_sec) {
    const std::string current = month_id_from_unix_sec(now_unix_sec);
    if (sidecar_.month_id != current) {
        sidecar_.month_id = current;
        sidecar_.campaign_slot = 0;
        sidecar_.infinity_slot = 0;
    }
    cycle_.month_id = current;
    cycle_.seed = month_seed(current);
    cycle_.seed_hex = format_seed_hex(cycle_.seed);
    cycle_.seed_code = format_seed_code(cycle_.seed);
    cycle_.expires_at_sec = month_expires_at_sec(current);
    cycle_.remaining_sec = remaining_seconds(current, now_unix_sec);
}

bool AsyncSessionState::set_online_enabled(bool enabled) {
    if (!can_toggle_online()) return false;
    sidecar_.online_enabled = enabled;
    if (!enabled) {
        floor_echoes_.clear();
        has_active_floor_ = false;
    }
    return true;
}

bool AsyncSessionState::toggle_online() {
    return set_online_enabled(!sidecar_.online_enabled);
}

void AsyncSessionState::apply_cycle_status(const CycleStatus& remote) {
    if (!is_valid_month_id(remote.month_id)) return;
    if (sidecar_.month_id != remote.month_id) {
        sidecar_.month_id = remote.month_id;
        sidecar_.campaign_slot = 0;
        sidecar_.infinity_slot = 0;
    }
    cycle_ = remote;
    cycle_.synced = true;
}

int AsyncSessionState::slot_for_sector(std::string_view game, int sector) const {
    const int size = pool_size_for_floor(game, sector);
    if (size <= 1) return 0;
    const int raw = (sector >= 6) ? sidecar_.infinity_slot : sidecar_.campaign_slot;
    return ((raw % size) + size) % size;
}

int AsyncSessionState::advance_slot_on_death(std::string_view game, int sector) {
    const int size = pool_size_for_floor(game, sector);
    if (size <= 1) return 0;
    int& slot = (sector >= 6) ? sidecar_.infinity_slot : sidecar_.campaign_slot;
    slot = (slot + 1) % size;
    return slot;
}

std::uint32_t AsyncSessionState::current_floor_seed(std::string_view game, int sector, int stage, int level) const {
    const int slot = slot_for_sector(game, sector);
    return floor_seed(cycle_.month_id, game, sector, stage, level, slot);
}

void AsyncSessionState::enter_floor(const FloorKey& fk) {
    active_floor_ = fk;
    has_active_floor_ = true;
    floor_echoes_.clear();
    milestone_sent_this_floor_ = false;
    avenge_sent_this_floor_ = false;
}

void AsyncSessionState::leave_floor() {
    has_active_floor_ = false;
    floor_echoes_.clear();
    milestone_sent_this_floor_ = false;
    avenge_sent_this_floor_ = false;
}

void AsyncSessionState::apply_floor_echoes(std::vector<AsyncEcho> echoes) {
    floor_echoes_.clear();
    for (auto& e : echoes) {
        if (static_cast<int>(floor_echoes_.size()) >= kMaxEchoesPerFloor) break;
        if (!sidecar_.agent_id.empty() && e.agent_id == sidecar_.agent_id) continue;
        floor_echoes_.push_back(std::move(e));
    }
}

std::optional<AsyncEcho> AsyncSessionState::check_proximity(float x, float y, float z, float radius) {
    if (!sidecar_.online_enabled || floor_echoes_.empty()) return std::nullopt;
    const float r2 = radius * radius;
    std::size_t best_idx = floor_echoes_.size();
    float best_d2 = r2;
    for (std::size_t i = 0; i < floor_echoes_.size(); ++i) {
        const auto& e = floor_echoes_[i];
        if (e.seen) continue;
        if (!sidecar_.agent_id.empty() && e.agent_id == sidecar_.agent_id) continue;
        const float dx = e.x - x;
        const float dy = e.y - y;
        const float dz = e.z - z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best_idx = i;
        }
    }
    if (best_idx == floor_echoes_.size()) return std::nullopt;
    floor_echoes_[best_idx].seen = true;
    ++sidecar_.echoes_seen;
    return floor_echoes_[best_idx];
}

std::optional<std::int64_t> AsyncSessionState::collect_avenge_target() {
    if (!sidecar_.online_enabled || avenge_sent_this_floor_) return std::nullopt;
    for (const auto& e : floor_echoes_) {
        if (e.kind != EchoKind::Death || e.id <= 0) continue;
        if (!sidecar_.agent_id.empty() && e.agent_id == sidecar_.agent_id) continue;
        avenge_sent_this_floor_ = true;
        ++sidecar_.echoes_avenged;
        return e.id;
    }
    return std::nullopt;
}

bool AsyncSessionState::should_emit_milestone(EchoKind kind, std::uint32_t sample_roll) {
    if (!sidecar_.online_enabled || kind == EchoKind::Death || milestone_sent_this_floor_) return false;
    // Guarantee the player's first discovery of a session, then apply a 50% organic gate
    // (and max 1 milestone per floor) so milestones feel natural and server traffic stays minimal.
    const bool pass = (discoveries_this_session_ == 0) || ((sample_roll & 1u) == 0u);
    ++discoveries_this_session_;
    if (!pass) return false;
    milestone_sent_this_floor_ = true;
    return true;
}

void AsyncSessionState::note_echo_shared() {
    ++sidecar_.echoes_shared;
}

}  // namespace coded2k5
