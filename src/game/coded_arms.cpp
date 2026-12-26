#include "coded_arms.hpp"

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace coded2k5 {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

constexpr std::uint32_t kWlanOff = 0;
constexpr std::uint32_t kDisplayModeLcd = 0;
constexpr std::uint32_t kErrorNoNet = 0x80410001;

constexpr std::uint32_t kMpegAvcDecode = 0x0E3C2E9D;
bool g_movie_picture = false;

constexpr std::uint32_t kIoRead = 0x6A638D83;

struct SlowRead {
    std::uint32_t file;
    std::uint32_t return_address;
};
std::unordered_map<std::uint32_t, SlowRead> g_slow_reads;

void finish(Ctx& ctx, std::uint32_t result) {
    ctx.set_gpr(2, result);
    ctx.pc = ctx.gpr[31];
}

void store(Runtime& rt, std::uint32_t address, std::uint32_t value) {
    if (address != 0) rt.memory().store32(address, value);
}

// Every PRX on the Coded Arms disc (mpeg.prx, pspnet*.prx, sc_sascore.prx, ...) is a Sony
// library already emulated by the host. Report load/start/stop/unload as successful.
void install_modules(Runtime& rt) {
    const char* library = "ModuleMgrForUser";
    auto next_id = std::make_shared<std::uint32_t>(0x7000);
    rt.register_hle(library, 0x977DE386, [next_id](Runtime& r, Ctx& ctx) {  // sceKernelLoadModule
        std::cerr << "[module] emulated: " << r.memory().read_c_string(ctx.gpr[4], 128) << '\n';
        finish(ctx, (*next_id)++);
    });
    rt.register_hle(library, 0xB7BF4661, [next_id](Runtime&, Ctx& ctx) {  // sceKernelLoadModuleByID
        finish(ctx, (*next_id)++);
    });
    const auto start_stop = [](Runtime& r, Ctx& ctx) {
        store(r, ctx.gpr[7], 0);
        finish(ctx, ctx.gpr[4]);
    };
    rt.register_hle(library, 0x50F0C1EC, start_stop);  // sceKernelStartModule
    rt.register_hle(library, 0xD1FF982A, start_stop);  // sceKernelStopModule
    rt.register_hle(library, 0x2E0911AA, [](Runtime&, Ctx& ctx) { finish(ctx, ctx.gpr[4]); });  // sceKernelUnloadModule
}

void install_memory_stick(Runtime& rt) {
    rt.register_hle("IoFileMgrForUser", 0x54F5FB11, [](Runtime& r, Ctx& ctx) {  // sceIoDevctl
        auto& memory = r.memory();
        const std::uint32_t cmd = ctx.gpr[5];
        const std::uint32_t in = ctx.gpr[6];
        const std::uint32_t out = ctx.gpr[8];
        switch (cmd) {
            case 0x02025801: store(r, out, 4); break;  // driver state: 4 = ready
            case 0x02025806: store(r, out, 1); break;  // inserted
            case 0x02425823: store(r, out, 1); break;  // file system mounted
            case 0x02425818:                           // free space
                if (in != 0) {
                    const std::uint32_t info = memory.load32(in);
                    constexpr std::uint32_t kClusters = 0x8000;
                    const std::uint32_t values[] = {kClusters, kClusters, kClusters, 512, 64};
                    for (std::uint32_t i = 0; info != 0 && i < 5; ++i) memory.store32(info + i * 4, values[i]);
                }
                break;
            default: break;
        }
        finish(ctx, 0);
    });
}

void install_clock(Runtime& rt) {
    constexpr std::uint64_t kSameLoopUs = 50;
    constexpr int kQuestions = 8;
    constexpr std::uint32_t kSleepUs = 100;
    auto last = std::make_shared<std::uint64_t>(0);
    auto count = std::make_shared<int>(0);
    rt.register_hle("ThreadManForUser", 0xDB738F35, [last, count](Runtime& r, Ctx& ctx) {  // sceKernelGetSystemTime
        const std::uint32_t out = ctx.gpr[4];
        const std::uint32_t caller = ctx.gpr[31];
        r.invoke_import("ThreadManForUser", 0x82BC5777, ctx);  // sceKernelGetSystemTimeWide
        const std::uint64_t now = ctx.gpr[2] | static_cast<std::uint64_t>(ctx.gpr[3]) << 32;
        store(r, out, static_cast<std::uint32_t>(now));
        store(r, out != 0 ? out + 4 : 0, static_cast<std::uint32_t>(now >> 32));
        *count = now - *last <= kSameLoopUs ? *count + 1 : 0;
        *last = now;
        ctx.pc = caller;
        if (*count < kQuestions) {
            finish(ctx, 0);
            return;
        }
        *count = 0;
        ctx.set_gpr(4, kSleepUs);
        r.invoke_import("ThreadManForUser", 0xCEADEB47, ctx);  // sceKernelDelayThread
    });
}

// Plausible UMD I/O delay prevents the Coded Arms font/resource task race
// (PSPRecomp-Research LEARNINGS.md: instant async I/O lets a secondary font task
// run before the master font allocates its buffers).
bool sleep_before_read(Runtime& rt, Ctx& ctx) {
    constexpr std::uint32_t kBytesPerUs = 16;
    constexpr std::uint32_t kSeekUs = 20;
    if (ctx.gpr[6] < 4096u) return false;
    const std::uint32_t stack = ctx.gpr[29];
    if (const auto it = g_slow_reads.find(stack); it != g_slow_reads.end()) {
        ctx.set_gpr(4, it->second.file);
        ctx.set_gpr(31, it->second.return_address);
        g_slow_reads.erase(it);
        return false;
    }
    g_slow_reads[stack] = {ctx.gpr[4], ctx.gpr[31]};
    const std::uint32_t delay_us = std::min<std::uint32_t>(kSeekUs + ctx.gpr[6] / kBytesPerUs, 4000u);
    ctx.set_gpr(4, delay_us);
    ctx.set_gpr(31, ctx.pc);
    rt.invoke_import("ThreadManForUser", 0xCEADEB47, ctx);  // sceKernelDelayThread
    return true;
}

}  // namespace

std::uint32_t psp_language_from_code(std::string_view code) {
    if (code.size() < 2u) return 1u;
    const char c0 = static_cast<char>(std::tolower(static_cast<unsigned char>(code[0])));
    const char c1 = static_cast<char>(std::tolower(static_cast<unsigned char>(code[1])));
    const std::string two{c0, c1};
    // Standard Sony PSP PSP_SYSTEMPARAM_LANGUAGE_* values
    if (two == "ja") return 0u;
    if (two == "en") return 1u;
    if (two == "fr") return 2u;
    if (two == "es") return 3u;
    if (two == "de") return 4u;
    if (two == "it") return 5u;
    if (two == "nl") return 6u;
    if (two == "pt") return 7u;
    if (two == "ru") return 8u;
    if (two == "ko") return 9u;
    if (two == "zh") return 10u;
    return 1u;  // English fallback
}

void install_coded_arms(Runtime& rt, std::uint32_t system_language) {
    g_movie_picture = false;
    g_slow_reads.clear();
    install_modules(rt);
    install_memory_stick(rt);
    install_clock(rt);

    // Report host system language via standard PSP system-param & impose APIs (ULES-00124 supports En/Fr/De/Es/It).
    const std::uint32_t lang = system_language <= 11u ? system_language : 1u;
    rt.register_hle("sceUtility", 0xA5DA2406u, [lang](Runtime& r, Ctx& ctx) {  // sceUtilityGetSystemParamInt
        std::uint32_t value = 0u;
        switch (ctx.gpr[4]) {
            case 2: case 3: case 4: case 5: case 6: case 7: break;
            case 8: value = lang; break;  // PSP_SYSTEMPARAM_ID_INT_LANGUAGE
            case 9: value = 1u; break;    // Cross confirms
            default:
                finish(ctx, 0x80110103u);  // PSP_SYSTEMPARAM_RETVAL_FAIL
                return;
        }
        store(r, ctx.gpr[5], value);
        finish(ctx, 0u);
    });
    rt.register_hle("sceImpose", 0x24FD7BCFu, [lang](Runtime& r, Ctx& ctx) {  // sceImposeGetLanguageMode
        store(r, ctx.gpr[4], lang);
        store(r, ctx.gpr[5], 1u);  // Cross confirms
        finish(ctx, 0u);
    });

    // sceDisplayGetMode(mode*, width*, height*)
    rt.register_hle("sceDisplay", 0xDEA197D4, [](Runtime& r, Ctx& ctx) {
        store(r, ctx.gpr[4], kDisplayModeLcd);
        store(r, ctx.gpr[5], 480);
        store(r, ctx.gpr[6], 272);
        finish(ctx, 0);
    });
    // sceKernelSysClock2USec
    rt.register_hle("ThreadManForUser", 0xBA6B92E2, [](Runtime& r, Ctx& ctx) {
        const std::uint64_t us = r.memory().load32(ctx.gpr[4]) |
                                 static_cast<std::uint64_t>(r.memory().load32(ctx.gpr[4] + 4)) << 32;
        store(r, ctx.gpr[5], static_cast<std::uint32_t>(us / 1'000'000));
        store(r, ctx.gpr[6], static_cast<std::uint32_t>(ctx.gpr[5] != 0 ? us % 1'000'000 : us));
        finish(ctx, 0);
    });
    // sceWlanGetSwitchState: WLAN switch off -> game shows its own "WLAN switch is off" message
    rt.register_hle("sceWlanDrv", 0xD7763699, [](Runtime&, Ctx& ctx) { finish(ctx, kWlanOff); });
    rt.register_hle("sceWlanDrv", 0x0C622081, [](Runtime&, Ctx& ctx) { finish(ctx, kErrorNoNet); });  // sceWlanGetEtherAddr
}

void call_system(Runtime& rt, std::string_view library, std::uint32_t nid, Ctx& ctx) {
    if (library == "sceMpeg" && nid == kMpegAvcDecode) g_movie_picture = true;
    if (library == "sceMpeg" && nid == 0xB5F6DC87u) {  // sceMpegRingbufferAvailableSize
        rt.invoke_import(library, nid, ctx);
        if (ctx.gpr[2] == 0u) {
            // Coded Arms' readThread spins on AvailableSize == 0; yield briefly without corrupting
            // the next scheduled thread's $v0 (sceKernelDelayThread returns 0 when this thread resumes).
            const std::uint32_t caller = ctx.pc;
            ctx.set_gpr(4, 500u);
            ctx.set_gpr(31, caller);
            rt.invoke_import("ThreadManForUser", 0xCEADEB47u, ctx);  // sceKernelDelayThread
        }
        return;
    }
    if (library != "IoFileMgrForUser") {
        rt.invoke_import(library, nid, ctx);
        return;
    }
    if (nid == 0x109F50BCu || nid == 0x89AA9906u) {  // sceIoOpen / sceIoOpenAsync
        const std::string path = rt.memory().read_c_string(ctx.gpr[4], 256);
        if (path.find(".pmf") != std::string::npos || path.find(".PMF") != std::string::npos) {
            std::cout << "[movie] opened: " << path << std::endl;
        }
    }
    if (nid == kIoRead && sleep_before_read(rt, ctx)) return;
    rt.invoke_import(library, nid, ctx);
}

bool take_movie_picture() { return std::exchange(g_movie_picture, false); }

}  // namespace coded2k5
