#include "contagion.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace coded2k5::contagion {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

constexpr std::uint32_t kWlanOff = 0;
constexpr std::uint32_t kDisplayModeLcd = 0;
constexpr std::uint32_t kErrorNoNet = 0x80410001;
constexpr std::uint32_t kMpegAvcDecode = 0x0E3C2E9D;

bool g_movie_picture = false;

void finish(Ctx& ctx, std::uint32_t result) {
    ctx.set_gpr(2, result);
    ctx.pc = ctx.gpr[31];
}

void store(Runtime& rt, std::uint32_t address, std::uint32_t value) {
    if (address != 0) rt.memory().store32(address, value);
}

void install_modules(Runtime& rt) {
    const char* library = "ModuleMgrForUser";
    auto next_id = std::make_shared<std::uint32_t>(0x7100);
    rt.register_hle(library, 0x977DE386, [next_id](Runtime& r, Ctx& ctx) {  // sceKernelLoadModule
        std::cerr << "[contagion/module] emulated: " << r.memory().read_c_string(ctx.gpr[4], 128) << '\n';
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
    rt.register_hle(library, 0x2E0911AA, [](Runtime&, Ctx& ctx) { finish(ctx, ctx.gpr[4]); });
}

void install_memory_stick(Runtime& rt) {
    rt.register_hle("IoFileMgrForUser", 0x54F5FB11, [](Runtime& r, Ctx& ctx) {  // sceIoDevctl
        auto& memory = r.memory();
        const std::uint32_t cmd = ctx.gpr[5];
        const std::uint32_t in = ctx.gpr[6];
        const std::uint32_t out = ctx.gpr[8];
        switch (cmd) {
            case 0x02025801: store(r, out, 4); break;  // ready
            case 0x02025806: store(r, out, 1); break;  // inserted
            case 0x02425823: store(r, out, 1); break;  // mounted
            case 0x02425818:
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

void install_vtimers(Runtime& rt) {
    // Unreal Engine 2 uses PSP VTimers for appSeconds().
    struct VTimer {
        bool running = false;
        std::uint64_t base_us = 0;
        std::uint64_t accum_us = 0;
    };
    auto vtimers = std::make_shared<std::unordered_map<std::uint32_t, VTimer>>();
    auto next_vt = std::make_shared<std::uint32_t>(0x6001u);
    const auto now_us = [](Runtime& r, Ctx& ctx) -> std::uint64_t {
        const std::uint32_t saved_pc = ctx.pc;
        const std::uint32_t saved_v0 = ctx.gpr[2];
        const std::uint32_t saved_v1 = ctx.gpr[3];
        r.invoke_import("ThreadManForUser", 0x82BC5777u, ctx);  // sceKernelGetSystemTimeWide
        const std::uint64_t t = ctx.gpr[2] | (static_cast<std::uint64_t>(ctx.gpr[3]) << 32);
        ctx.pc = saved_pc;
        ctx.set_gpr(2, saved_v0);
        ctx.set_gpr(3, saved_v1);
        return t;
    };

    rt.register_hle("ThreadManForUser", 0x20FFF560u, [vtimers, next_vt](Runtime&, Ctx& ctx) {  // sceKernelCreateVTimer
        const std::uint32_t id = (*next_vt)++;
        (*vtimers)[id] = VTimer{};
        finish(ctx, id);
    });
    rt.register_hle("ThreadManForUser", 0x328F9E52u, [vtimers](Runtime&, Ctx& ctx) {  // sceKernelDeleteVTimer
        vtimers->erase(ctx.gpr[4]);
        finish(ctx, 0);
    });
    rt.register_hle("ThreadManForUser", 0xC68D9437u, [vtimers, now_us](Runtime& r, Ctx& ctx) {  // sceKernelStartVTimer
        if (auto it = vtimers->find(ctx.gpr[4]); it != vtimers->end() && !it->second.running) {
            it->second.base_us = now_us(r, ctx);
            it->second.running = true;
        }
        finish(ctx, 0);
    });
    rt.register_hle("ThreadManForUser", 0xD0AEEE87u, [vtimers, now_us](Runtime& r, Ctx& ctx) {  // sceKernelStopVTimer
        if (auto it = vtimers->find(ctx.gpr[4]); it != vtimers->end() && it->second.running) {
            it->second.accum_us += now_us(r, ctx) - it->second.base_us;
            it->second.running = false;
        }
        finish(ctx, 0);
    });
    rt.register_hle("ThreadManForUser", 0xFB6425C3u, [vtimers, now_us](Runtime& r, Ctx& ctx) {  // sceKernelSetVTimerTimeWide
        const std::uint64_t val = ctx.gpr[6] | (static_cast<std::uint64_t>(ctx.gpr[7]) << 32);
        if (auto it = vtimers->find(ctx.gpr[4]); it != vtimers->end()) {
            it->second.accum_us = val;
            if (it->second.running) it->second.base_us = now_us(r, ctx);
        }
        ctx.set_gpr(2, static_cast<std::uint32_t>(val));
        ctx.set_gpr(3, static_cast<std::uint32_t>(val >> 32));
        ctx.pc = ctx.gpr[31];
    });
    rt.register_hle("ThreadManForUser", 0xC0B3FFD2u, [vtimers, now_us](Runtime& r, Ctx& ctx) {  // sceKernelGetVTimerTimeWide
        std::uint64_t val = now_us(r, ctx);
        if (auto it = vtimers->find(ctx.gpr[4]); it != vtimers->end()) {
            val = it->second.accum_us + (it->second.running ? (val - it->second.base_us) : 0u);
        }
        ctx.set_gpr(2, static_cast<std::uint32_t>(val));
        ctx.set_gpr(3, static_cast<std::uint32_t>(val >> 32));
        ctx.pc = ctx.gpr[31];
    });
    rt.register_hle("ThreadManForUser", 0x034A921Fu, [vtimers, now_us](Runtime& r, Ctx& ctx) {  // sceKernelGetVTimerTime
        std::uint64_t val = now_us(r, ctx);
        if (auto it = vtimers->find(ctx.gpr[4]); it != vtimers->end()) {
            val = it->second.accum_us + (it->second.running ? (val - it->second.base_us) : 0u);
        }
        store(r, ctx.gpr[5], static_cast<std::uint32_t>(val));
        store(r, ctx.gpr[5] ? ctx.gpr[5] + 4u : 0u, static_cast<std::uint32_t>(val >> 32));
        finish(ctx, 0);
    });
    rt.register_hle("sceRtc", 0x011F03C1u, [now_us](Runtime& r, Ctx& ctx) {  // sceRtcGetAccumulativeTime
        const std::uint64_t t = now_us(r, ctx);
        ctx.set_gpr(2, static_cast<std::uint32_t>(t));
        ctx.set_gpr(3, static_cast<std::uint32_t>(t >> 32));
        ctx.pc = ctx.gpr[31];
    });
}

}  // namespace

void install(Runtime& rt) {
    g_movie_picture = false;
    install_modules(rt);
    install_memory_stick(rt);
    install_vtimers(rt);

    rt.register_hle("sceDisplay", 0xDEA197D4, [](Runtime& r, Ctx& ctx) {
        store(r, ctx.gpr[4], kDisplayModeLcd);
        store(r, ctx.gpr[5], 480);
        store(r, ctx.gpr[6], 272);
        finish(ctx, 0);
    });
    rt.register_hle("ThreadManForUser", 0xBA6B92E2, [](Runtime& r, Ctx& ctx) {  // sceKernelSysClock2USec
        const std::uint64_t us = r.memory().load32(ctx.gpr[4]) |
                                 static_cast<std::uint64_t>(r.memory().load32(ctx.gpr[4] + 4)) << 32;
        store(r, ctx.gpr[5], static_cast<std::uint32_t>(us / 1'000'000));
        store(r, ctx.gpr[6], static_cast<std::uint32_t>(ctx.gpr[5] != 0 ? us % 1'000'000 : us));
        finish(ctx, 0);
    });
    rt.register_hle("sceWlanDrv", 0xD7763699, [](Runtime&, Ctx& ctx) { finish(ctx, kWlanOff); });
    rt.register_hle("sceWlanDrv", 0x0C622081, [](Runtime&, Ctx& ctx) { finish(ctx, kErrorNoNet); });

    const auto kprintf_s = [](Runtime& r, Ctx& ctx) {
#if !defined(__ANDROID__)
        static const bool quiet = false;
#else
        static const bool quiet = std::getenv("CODED2K5_TRACE") == nullptr;
#endif
        if (!quiet) {
            std::string fmt = r.memory().read_c_string(ctx.gpr[4], 512);
            if ((fmt == "%s" || fmt == "%s\n") && ctx.gpr[5] != 0u) {
                fmt = r.memory().read_c_string(ctx.gpr[5], 512);
            }
            std::cout << "[contagion] " << fmt << '\n';
        }
        finish(ctx, 0);
    };
    rt.register_hle("SysMemUserForUser", 0x13A5ABEFu, kprintf_s);
    rt.register_hle("KDebugForKernel", 0x84F370BCu, kprintf_s);

    // jkPsmfPlayer / scePsmf (PSMF_JK.PRX movie playback in Contagion)
    rt.register_hle("scePsmf", 0x0BA514E5u, [](Runtime& r, Ctx& ctx) {  // scePsmfGetVideoInfo
        store(r, ctx.gpr[5], 480u);
        store(r, ctx.gpr[5] ? ctx.gpr[5] + 4u : 0u, 272u);
        finish(ctx, 0);
    });
    rt.register_hle("jkPsmfPlayer", 0x235D8787u, [](Runtime&, Ctx& ctx) { finish(ctx, 0x80000001u); }); // Create -> skip PMF cleanly
    rt.register_hle("jkPsmfPlayer", 0x9B71A274u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // Delete
    rt.register_hle("jkPsmfPlayer", 0x3D6D25A9u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // SetPsmf
    rt.register_hle("jkPsmfPlayer", 0x58B83577u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // SetPsmfCB
    rt.register_hle("jkPsmfPlayer", 0xE792CD94u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // ReleasePsmf
    rt.register_hle("jkPsmfPlayer", 0x95A84EE5u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // Start
    rt.register_hle("jkPsmfPlayer", 0x3D41EF71u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // Stop
    rt.register_hle("jkPsmfPlayer", 0xA0B8CA55u, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });       // Update
    rt.register_hle("jkPsmfPlayer", 0xF8EF08A6u, [](Runtime&, Ctx& ctx) { finish(ctx, 0x0200u); }); // GetCurrentStatus: FINISHED
}

void call_system(Runtime& rt, std::string_view library, std::uint32_t nid, Ctx& ctx) {
    if (library == "sceMpeg" && nid == kMpegAvcDecode) g_movie_picture = true;
    if (library == "sceMpeg" && nid == 0xB5F6DC87u) {
        rt.invoke_import(library, nid, ctx);
        if (ctx.gpr[2] == 0u) {
            const std::uint32_t caller = ctx.pc;
            ctx.set_gpr(4, 500u);
            ctx.set_gpr(31, caller);
            rt.invoke_import("ThreadManForUser", 0xCEADEB47u, ctx);
        }
        return;
    }
    if (library == "IoFileMgrForUser" && (nid == 0x109F50BCu || nid == 0x89AA9906u)) {
        const std::string path = rt.memory().read_c_string(ctx.gpr[4], 256);
        if (path.find(".pmf") != std::string::npos || path.find(".PMF") != std::string::npos) {
            std::cout << "[contagion/movie] opened: " << path << std::endl;
        }
    }
    rt.invoke_import(library, nid, ctx);
}

bool take_movie_picture() { return std::exchange(g_movie_picture, false); }

}  // namespace coded2k5::contagion
