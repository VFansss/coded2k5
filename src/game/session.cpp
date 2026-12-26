// Start sequence adapted from hell2k/bomb2k5 for Coded Arms (ULES-00124 / ULUS-10019).
#include "session.hpp"

#include "coded_arms.hpp"

#include "jit_engine.hpp"
#include "region_jit.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace coded2k5 {
namespace {

constexpr const char* kGuestPath = "disc0:/PSP_GAME/SYSDIR/BOOT.BIN";

std::unordered_map<std::uint32_t, std::pair<std::string, std::uint32_t>> g_imports;

void dispatch_import(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    const auto it = g_imports.find(ctx.pc);
    if (it != g_imports.end())
        call_system(rt, it->second.first, it->second.second, ctx);
    else
        rt.stop("unknown import stub at " + psprecomp::hex32(ctx.pc));
}

}  // namespace

Session::Session(const Config& config) : runtime_(std::make_unique<psprecomp::Runtime>()), config_(config) {
    auto& rt = *runtime_;
    const auto path = config.disc / "PSP_GAME" / "SYSDIR" / "BOOT.BIN";
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("BOOT.BIN not found in " + config.disc.string());
    const auto elf = psprecomp::Elf32Image::from_file(path.string());
    const std::uint32_t base = psprecomp::kDefaultPspUserLoadBase;
    (void)elf.load_and_relocate(rt.memory(), base);
    const auto module = elf.find_module_info(rt.memory(), base);
    if (!module || module->name != "Coded_Arms")
        throw std::runtime_error("this is not the executable of Coded Arms");
    const auto imports = elf.scan_imports(rt.memory(), *module);

    std::uint32_t start = ~0u;
    std::uint32_t end = 0;
    for (std::size_t i = 0; i < elf.segments().size(); ++i) {
        if (elf.segments()[i].type != 1) continue;
        const std::uint32_t at = elf.segment_runtime_address(i, base);
        start = std::min(start, at);
        end = std::max(end, at + elf.segments()[i].memory_size);
    }

    g_imports.clear();
    for (const auto& import : imports) {
        g_imports[import.stub_address] = {import.library, import.nid};
        rt.register_function(import.stub_address, &dispatch_import, import.library + ":" + psprecomp::hex32(import.nid));
    }
    pspvjit::reset_jit();
    set_jit(config.jit);

    std::filesystem::create_directories(config.memstick);
    kernel_ = std::make_unique<pspweb::Kernel>(rt);
    if (config.simulated_clock) kernel_->use_simulated_clock();
    kernel_->reserve(start, end - start, "module:" + module->name);
    kernel_->set_roots(config.disc, config.memstick);
    if (!config.manifest.empty() && !kernel_->enable_webfs(config.manifest.string(), "disc"))
        throw std::runtime_error("the list of the disc's files is missing");
    kernel_->add_main_module(*module, start, end - start);
    kernel_->install(imports);
    if (config.skip_intro) kernel_->set_movie_decoder(nullptr);
    install_coded_arms(rt);
    if (regionjit::available())
        regionjit::start(rt, {.code_start = start, .code_end = end, .background = config.jit_in_background});
    kernel_->boot(elf.runtime_entry(base), module->gp, kGuestPath);
}

void Session::set_jit(bool on) {
    translating_ = on && regionjit::available();
    pspvjit::set_jit_enabled(on && !translating_);
    psprecomp::set_runtime_missing_code_handler(translating_ ? &regionjit::run : &pspvjit::execute_jit_or_interpret);
}

void Session::set_pad(const Pad& pad) {
    kernel_->set_pad(pad.buttons, pad.x, pad.y);
}

bool Session::frame(double budget_ms) {
    const bool alive = kernel_->frame(budget_ms);
    constexpr int kMoviePause = 30;
    movie_left_ = take_movie_picture() ? kMoviePause : std::max(0, movie_left_ - 1);
    if (translating_) regionjit::compile_pending();
    return alive;
}

Session::~Session() = default;

}  // namespace coded2k5
