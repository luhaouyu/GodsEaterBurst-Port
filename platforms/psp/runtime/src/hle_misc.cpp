// InterruptManager, virtual timers, dispatch control, modules, UMD, and small system services.

#include "hle.hpp"
#include "kernel.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"

#include "Core/ELF/PrxDecrypter.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <exception>
#include <unordered_map>
#include <vector>

namespace mhf::psp::hle {

namespace {

Kernel &k(Runtime &rt) { return rt.kernel(); }

// ---------------------------------------------------------------- InterruptManager (vblank only)

void RegisterSubIntrHandler(Runtime &rt, Context &ctx) {
    if (sarg(ctx, 0) != Kernel::kVblankInterrupt) {
        std::fprintf(stderr, "[hle] sub-interrupt handler for interrupt %d ignored\n", sarg(ctx, 0));
        ret(ctx, 0);
        return;
    }
    auto &h = k(rt).vblank_handlers[sarg(ctx, 1)];
    h.handler = arg(ctx, 2);
    h.argument = arg(ctx, 3);
    h.enabled = false;
    ret(ctx, 0);
}

void ReleaseSubIntrHandler(Runtime &rt, Context &ctx) {
    if (sarg(ctx, 0) == Kernel::kVblankInterrupt) k(rt).vblank_handlers.erase(sarg(ctx, 1));
    ret(ctx, 0);
}

void EnableSubIntr(Runtime &rt, Context &ctx) {
    if (sarg(ctx, 0) == Kernel::kVblankInterrupt) {
        auto it = k(rt).vblank_handlers.find(sarg(ctx, 1));
        if (it == k(rt).vblank_handlers.end()) {
            ret(ctx, 0x80020068u); // SCE_KERNEL_ERROR_NOTFOUND_HANDLER
            return;
        }
        it->second.enabled = true;
    }
    ret(ctx, 0);
}

void DisableSubIntr(Runtime &rt, Context &ctx) {
    if (sarg(ctx, 0) == Kernel::kVblankInterrupt) {
        auto it = k(rt).vblank_handlers.find(sarg(ctx, 1));
        if (it != k(rt).vblank_handlers.end()) it->second.enabled = false;
    }
    ret(ctx, 0);
}

// ---------------------------------------------------------------- virtual timers

Kernel::VTimer *vtimer(Runtime &rt, int uid) {
    auto it = k(rt).vtimers.find(uid);
    return it != k(rt).vtimers.end() ? &it->second : nullptr;
}

constexpr std::uint32_t kUnknownVTimer = 0x800201B2u;

void CreateVTimer(Runtime &rt, Context &ctx) {
    Kernel::VTimer t;
    t.uid = k(rt).next_uid();
    t.name = read_string(rt, arg(ctx, 0), 32);
    const int uid = t.uid;
    k(rt).vtimers.emplace(uid, std::move(t));
    ret(ctx, static_cast<std::uint32_t>(uid));
}

void DeleteVTimer(Runtime &rt, Context &ctx) {
    ret(ctx, k(rt).vtimers.erase(sarg(ctx, 0)) != 0 ? 0u : kUnknownVTimer);
}

void StartVTimer(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    if (t == nullptr) {
        ret(ctx, kUnknownVTimer);
        return;
    }
    if (t->running) {
        ret(ctx, 1);
        return;
    }
    t->running = true;
    t->started_at = k(rt).now_us();
    ret(ctx, 0);
}

void StopVTimer(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    if (t == nullptr) {
        ret(ctx, kUnknownVTimer);
        return;
    }
    if (!t->running) {
        ret(ctx, 0);
        return;
    }
    t->accumulated = k(rt).vtimer_time(*t);
    t->running = false;
    ret(ctx, 1);
}

void GetVTimerTimeWide(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    ret64(ctx, t != nullptr ? k(rt).vtimer_time(*t) : 0u);
}

void GetVTimerBaseWide(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    ret64(ctx, t != nullptr ? t->started_at : 0u);
}

// (uid, u64 time in a2:a3, handler t0, common t1)
void SetVTimerHandlerWide(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    if (t == nullptr) {
        ret(ctx, kUnknownVTimer);
        return;
    }
    t->schedule = arg(ctx, 2) | (static_cast<std::uint64_t>(arg(ctx, 3)) << 32u);
    t->handler = arg(ctx, 4);
    t->common = arg(ctx, 5);
    ret(ctx, 0);
}

// (uid, SceKernelSysClock *time, handler, common)
void SetVTimerHandler(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    if (t == nullptr) {
        ret(ctx, kUnknownVTimer);
        return;
    }
    const std::uint32_t clock = arg(ctx, 1);
    t->schedule = clock == 0 ? 0u
                             : (rt.memory().load32(clock) |
                                (static_cast<std::uint64_t>(rt.memory().load32(clock + 4)) << 32u));
    t->handler = arg(ctx, 2);
    t->common = arg(ctx, 3);
    ret(ctx, 0);
}

void CancelVTimerHandler(Runtime &rt, Context &ctx) {
    auto *t = vtimer(rt, sarg(ctx, 0));
    if (t == nullptr) {
        ret(ctx, kUnknownVTimer);
        return;
    }
    t->handler = 0;
    ret(ctx, 0);
}

// Cooperative scheduling: nothing preempts a running thread anyway.
int g_dispatch_suspended = 0;
void SuspendDispatchThread(Runtime &, Context &ctx) {
    ret(ctx, g_dispatch_suspended == 0 ? 1u : 0u);
    ++g_dispatch_suspended;
}
void ResumeDispatchThread(Runtime &, Context &ctx) {
    if (g_dispatch_suspended > 0) --g_dispatch_suspended;
    ret(ctx, 0);
}

// ---------------------------------------------------------------- modules
// Firmware/SDK PRX modules are high-level emulated; game/user PRX modules are loaded, relocated,
// linked against guest exports (.lib.ent) and HLE syscalls, and executed via module_start.

struct LoadedModule {
    int uid{};
    std::string name;
    std::string path;
    bool is_hle_stub = false;
    bool started = false;
    int mem_block_uid = -1;
    std::uint32_t base{};
    std::uint32_t size{};
    std::uint32_t gp{};
    std::uint32_t entry_addr{};
    std::uint32_t start_addr{};
    std::uint32_t stop_addr{};
    std::uint32_t text_size{};
    std::uint32_t data_size{};
    std::uint32_t bss_size{};
    std::uint16_t attributes{};
    std::uint8_t version[2]{};
    std::uint8_t nsegment{};
    std::uint32_t segment_addr[4]{};
    std::uint32_t segment_size[4]{};
};

struct MiscState {
    int next_module = 0x2000;
    std::unordered_map<int, LoadedModule> modules;
};

std::unordered_map<const Runtime *, MiscState> g_misc_states;

MiscState &misc_state(Runtime &rt) { return g_misc_states[&rt]; }

std::string to_lower_ascii(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool is_hle_firmware_module(const std::string &path) {
    const std::string low = to_lower_ascii(path);
    if (low.rfind("flash0:", 0) == 0) return true;
    static constexpr const char *kFirmwareNames[] = {
        "libfont", "libdeflt", "libccc", "libmd5", "libatrac3plus", "libmpeg",
        "audiocodec", "videocodec", "mpegbase", "sc_sascore", "pspnet",
        "ifhandle", "avcodec", "libhttp", "libssl", "libparse",
        "libaac", "libmp3", "libmp4", "mpeg_vsh", "npdrm",
    };
    for (const char *tag : kFirmwareNames) {
        if (low.find(tag) != std::string::npos) return true;
    }
    return false;
}

void parse_lm_option(Runtime &rt, std::uint32_t opt_addr, int &partition, SysMem::Placement &placement) {
    partition = 2;
    placement = SysMem::Placement::Low;
    if (opt_addr == 0u || !rt.memory().contains(opt_addr, 20u)) return;
    const std::uint32_t size = rt.memory().load32(opt_addr);
    const int mpidtext = static_cast<int>(rt.memory().load32(opt_addr + 4u));
    if (mpidtext == 1 || mpidtext == 2) partition = mpidtext;
    if (size >= 20u) {
        const std::uint8_t pos = rt.memory().load8(opt_addr + 16u);
        placement = (pos == 1u) ? SysMem::Placement::High : SysMem::Placement::Low;
    }
}

std::optional<std::uint32_t> find_sys_export(const psprecomp::GuestMemory &mem,
                                             const psprecomp::PspModuleInfo &mod,
                                             std::uint32_t want_nid) {
    if (mod.ent_top == 0u || mod.ent_end <= mod.ent_top) return std::nullopt;
    std::uint32_t cursor = mod.ent_top;
    while (cursor < mod.ent_end && mem.contains(cursor, 16u)) {
        const std::uint32_t libname_ptr = mem.load32(cursor);
        const std::uint8_t len_words = mem.load8(cursor + 8u);
        const std::uint8_t vcount = mem.load8(cursor + 9u);
        const std::uint16_t fcount = mem.load16(cursor + 10u);
        const std::uint32_t table_ptr = mem.load32(cursor + 12u);
        const std::uint32_t entry_bytes = std::max<std::uint32_t>(16u, static_cast<std::uint32_t>(len_words) * 4u);
        if (entry_bytes == 0u || cursor + entry_bytes < cursor || cursor + entry_bytes > mod.ent_end) break;
        if (libname_ptr == 0u && table_ptr != 0u) {
            const std::uint32_t total = static_cast<std::uint32_t>(fcount) + static_cast<std::uint32_t>(vcount);
            if (mem.contains(table_ptr, static_cast<std::size_t>(total) * 8u)) {
                for (std::uint32_t i = 0u; i < total; ++i) {
                    if (mem.load32(table_ptr + i * 4u) == want_nid) {
                        return mem.load32(table_ptr + (total + i) * 4u);
                    }
                }
            }
        }
        cursor += entry_bytes;
    }
    return std::nullopt;
}

std::uint32_t link_var_imports(Runtime &rt, const psprecomp::PspModuleInfo &mod, const std::string &mod_name,
                               std::uint32_t &unresolved_vars) {
    if (mod.stub_top == 0u || mod.stub_end <= mod.stub_top) return 0u;
    auto &mem = rt.memory();
    std::uint32_t linked_sites = 0u;
    std::uint32_t cursor = mod.stub_top;
    while (cursor < mod.stub_end && mem.contains(cursor, 20u)) {
        const std::uint32_t libname_ptr = mem.load32(cursor);
        const std::uint8_t len_words = mem.load8(cursor + 8u);
        const std::uint8_t vstub_count = mem.load8(cursor + 9u);
        const std::uint32_t table_bytes = std::max<std::uint32_t>(20u, static_cast<std::uint32_t>(len_words) * 4u);
        if (table_bytes == 0u || cursor + table_bytes < cursor || cursor + table_bytes > mod.stub_end) break;

        if (vstub_count > 0u && len_words >= 6u && mem.contains(cursor + 20u, 4u)) {
            const std::string library = libname_ptr != 0u ? mem.read_c_string(libname_ptr, 128u) : std::string{};
            const std::uint32_t vstub_table = mem.load32(cursor + 20u);
            if (vstub_table != 0u && mem.contains(vstub_table, static_cast<std::size_t>(vstub_count) * 8u)) {
                for (std::uint8_t v = 0u; v < vstub_count; ++v) {
                    const std::uint32_t list_addr = mem.load32(vstub_table + static_cast<std::uint32_t>(v) * 8u);
                    const std::uint32_t nid = mem.load32(vstub_table + static_cast<std::uint32_t>(v) * 8u + 4u);
                    const auto target = rt.find_export(library, nid);
                    if (!target) {
                        std::fprintf(stderr, "[prx] UNRESOLVED var import %s 0x%08X in '%s'\n",
                                     library.c_str(), nid, mod_name.c_str());
                        ++unresolved_vars;
                        continue;
                    }
                    if (list_addr == 0u) continue;
                    struct VarRel {
                        std::uint32_t type;
                        std::uint32_t addr;
                        std::uint32_t orig;
                    };
                    std::vector<VarRel> rels;
                    for (std::uint32_t p = list_addr; mem.contains(p, 4u); p += 4u) {
                        const std::uint32_t raw = mem.load32(p);
                        if (raw == 0u) break;
                        const std::uint32_t rtype = raw >> 26u;
                        const std::uint32_t addr = (raw & 0x03FFFFFFu) << 2u;
                        if (!mem.contains(addr, 4u)) continue;
                        rels.push_back({rtype, addr, mem.load32(addr)});
                    }
                    const std::uint32_t val_add = *target;
                    for (std::size_t i = 0; i < rels.size(); ++i) {
                        std::uint32_t op = rels[i].orig;
                        if (rels[i].type == 2u) { // R_MIPS_32
                            op += val_add;
                        } else if (rels[i].type == 4u) { // R_MIPS_26
                            op = (op & 0xFC000000u) | (((op & 0x03FFFFFFu) + (val_add >> 2u)) & 0x03FFFFFFu);
                        } else if (rels[i].type == 5u) { // R_MIPS_HI16
                            std::int16_t low = 0;
                            for (std::size_t j = i + 1; j < rels.size(); ++j) {
                                if (rels[j].type == 6u) {
                                    low = static_cast<std::int16_t>(rels[j].orig & 0xFFFFu);
                                    break;
                                }
                            }
                            const std::uint32_t full = ((op & 0xFFFFu) << 16u) +
                                                       static_cast<std::uint32_t>(static_cast<std::int32_t>(low)) +
                                                       val_add;
                            const auto signed_lo = static_cast<std::int16_t>(full & 0xFFFFu);
                            const std::uint32_t hi =
                                ((full - static_cast<std::uint32_t>(static_cast<std::int32_t>(signed_lo))) >> 16u) & 0xFFFFu;
                            op = (op & 0xFFFF0000u) | hi;
                        } else if (rels[i].type == 6u) { // R_MIPS_LO16
                            op = (op & 0xFFFF0000u) | ((op + val_add) & 0xFFFFu);
                        } else {
                            continue;
                        }
                        mem.store32(rels[i].addr, op);
                        ++linked_sites;
                    }
                }
            }
        }
        cursor += table_bytes;
    }
    return linked_sites;
}

std::uint32_t register_hle_stub_module(Runtime &rt, const std::string &path) {
    auto &ms = misc_state(rt);
    LoadedModule mod;
    mod.uid = ms.next_module++;
    mod.name = path;
    mod.path = path;
    mod.is_hle_stub = true;
    const int uid = mod.uid;
    ms.modules[uid] = std::move(mod);
    return static_cast<std::uint32_t>(uid);
}

std::uint32_t load_user_prx(Runtime &rt, std::vector<std::uint8_t> bytes, const std::string &source_name,
                            int partition, SysMem::Placement placement) {
    constexpr std::uint32_t kUnsupportedPrx = 0x80020148u;
    if (bytes.size() >= 4u && bytes[0] == '~' && bytes[1] == 'P' && bytes[2] == 'S' && bytes[3] == 'P') {
        std::vector<std::uint8_t> dec(bytes.size() * 4u + 65536u);
        const int dec_len = pspDecryptPRX(bytes.data(), dec.data(), static_cast<int>(bytes.size()), nullptr);
        if (dec_len <= 0) {
            std::fprintf(stderr, "[prx] failed to decrypt ~PSP '%s'\n", source_name.c_str());
            return kUnsupportedPrx;
        }
        dec.resize(static_cast<std::size_t>(dec_len));
        bytes = std::move(dec);
    }
    if (bytes.size() < 52u || bytes[0] != 0x7Fu || bytes[1] != 'E' || bytes[2] != 'L' || bytes[3] != 'F') {
        std::fprintf(stderr, "[prx] '%s' is not an ELF/PRX (%zu bytes)\n", source_name.c_str(), bytes.size());
        return kUnsupportedPrx;
    }

    int allocated_block_uid = -1;
    try {
        const auto elf = psprecomp::Elf32Image::from_bytes(std::move(bytes), source_name);
        std::uint32_t min_vaddr = ~0u;
        std::uint32_t max_end = 0u;
        for (const auto &seg : elf.segments()) {
            if (seg.type == 1u && seg.memory_size > 0u) {
                min_vaddr = std::min(min_vaddr, seg.vaddr);
                max_end = std::max(max_end, seg.vaddr + seg.memory_size);
            }
        }
        if (min_vaddr >= max_end) {
            std::fprintf(stderr, "[prx] '%s' has no PT_LOAD segments\n", source_name.c_str());
            return kUnsupportedPrx;
        }
        const std::uint32_t span_size = max_end - min_vaddr;
        auto block = k(rt).sysmem().allocate(partition, "prx", placement, span_size);
        if (!block && partition != 2) {
            block = k(rt).sysmem().allocate(2, "prx", placement, span_size);
        }
        if (!block) {
            const auto alt = (placement == SysMem::Placement::High) ? SysMem::Placement::Low : SysMem::Placement::High;
            block = k(rt).sysmem().allocate(2, "prx", alt, span_size);
        }
        if (!block) {
            std::fprintf(stderr, "[prx] out of memory loading '%s' (%u bytes)\n", source_name.c_str(), span_size);
            return error::kNoMemory;
        }
        allocated_block_uid = block->uid;

        const std::uint32_t load_base = elf.is_psp_prx() ? (block->address - min_vaddr) : 0u;
        psprecomp::RelocationStats rel_stats{};
        if (elf.is_psp_prx()) {
            rel_stats = elf.load_and_relocate(rt.memory(), load_base);
        } else {
            elf.load_into(rt.memory(), 0u);
        }

        auto &ms = misc_state(rt);
        LoadedModule mod;
        mod.uid = ms.next_module++;
        mod.path = source_name;
        mod.name = source_name;
        mod.mem_block_uid = block->uid;
        mod.base = block->address;
        mod.size = block->size;
        mod.entry_addr = elf.runtime_entry(load_base);
        mod.start_addr = mod.entry_addr;

        const auto &segs = elf.segments();
        for (std::size_t i = 0; i < segs.size(); ++i) {
            const auto &seg = segs[i];
            if (seg.type != 1u || seg.memory_size == 0u) continue;
            const std::uint32_t seg_addr = elf.segment_runtime_address(i, load_base);
            if (mod.nsegment < 4u) {
                mod.segment_addr[mod.nsegment] = seg_addr;
                mod.segment_size[mod.nsegment] = seg.memory_size;
                ++mod.nsegment;
            }
            if ((seg.flags & 1u) != 0u) {
                mod.text_size += seg.file_size;
            } else {
                mod.data_size += seg.file_size;
                if (seg.memory_size > seg.file_size) mod.bss_size += (seg.memory_size - seg.file_size);
            }
        }

        std::size_t n_exp = 0u;
        std::uint32_t linked_guest = 0u, linked_hle = 0u, unresolved = 0u;
        std::uint32_t linked_vars = 0u, unresolved_vars = 0u;
        if (const auto info = elf.find_module_info(rt.memory(), load_base)) {
            if (!info->name.empty()) mod.name = info->name;
            mod.gp = info->gp;
            mod.attributes = info->attributes;
            mod.version[0] = info->minor_version;
            mod.version[1] = info->major_version;
            n_exp = rt.register_module_exports(*info, mod.uid);
            if (const auto ms_addr = find_sys_export(rt.memory(), *info, 0xD632ACDBu)) mod.start_addr = *ms_addr;
            if (const auto mp_addr = find_sys_export(rt.memory(), *info, 0xCEE8593Cu)) mod.stop_addr = *mp_addr;

            const auto imports = elf.scan_imports(rt.memory(), *info);
            auto &mem = rt.memory();
            for (const auto &imp : imports) {
                if (const auto target = rt.find_export(imp.library, imp.nid)) {
                    // Patch 8-byte stub to: j target; nop
                    mem.store32(imp.stub_address, 0x08000000u | ((*target >> 2u) & 0x03FFFFFFu));
                    mem.store32(imp.stub_address + 4u, 0x00000000u);
                    ++linked_guest;
                } else if (const HleFunction *hle = rt.find_hle(imp.library, imp.nid)) {
                    rt.register_dynamic_hle(imp.stub_address, hle);
                    mem.store32(imp.stub_address, 0x03E00008u); // jr $ra
                    mem.store32(imp.stub_address + 4u, 0x00000000u); // nop
                    ++linked_hle;
                } else {
                    std::fprintf(stderr, "[prx] UNRESOLVED import %s 0x%08X at 0x%08X in '%s'\n",
                                 imp.library.c_str(), imp.nid, imp.stub_address, mod.name.c_str());
                    mem.store32(imp.stub_address, 0x03E00008u); // jr $ra
                    mem.store32(imp.stub_address + 4u, 0x24020000u); // addiu $v0, $zero, 0
                    ++unresolved;
                }
            }
            linked_vars = link_var_imports(rt, *info, mod.name, unresolved_vars);
        }

        const int uid = mod.uid;
        std::fprintf(stderr,
                     "[prx] loaded '%s' (%s) uid=0x%X base=0x%08X size=0x%X start=0x%08X gp=0x%08X "
                     "(relocs=%u/%u invalid, exports=%zu, linked=%u guest + %u hle + %u var-sites, unresolved=%u/%u)\n",
                     mod.name.c_str(), source_name.c_str(), uid, mod.base, mod.size, mod.start_addr, mod.gp,
                     rel_stats.total, rel_stats.invalid, n_exp, linked_guest, linked_hle, linked_vars,
                     unresolved, unresolved_vars);
        ms.modules[uid] = std::move(mod);
        allocated_block_uid = -1;
        return static_cast<std::uint32_t>(uid);
    } catch (const std::exception &e) {
        if (allocated_block_uid >= 0) k(rt).sysmem().free(allocated_block_uid);
        std::fprintf(stderr, "[prx] error loading '%s': %s\n", source_name.c_str(), e.what());
        return kUnsupportedPrx;
    }
}

void LoadModule(Runtime &rt, Context &ctx) {
    const std::string path = read_string(rt, arg(ctx, 0));
    if (is_hle_firmware_module(path)) {
        const std::uint32_t uid = register_hle_stub_module(rt, path);
        std::fprintf(stderr, "[hle] sceKernelLoadModule(\"%s\") -> HLE module 0x%X\n", path.c_str(), uid);
        ret(ctx, uid);
        return;
    }
    int partition = 2;
    SysMem::Placement placement = SysMem::Placement::Low;
    parse_lm_option(rt, arg(ctx, 2), partition, placement);
    auto bytes = io_read_all(rt, path);
    if (!bytes) {
        std::fprintf(stderr, "[prx] sceKernelLoadModule(\"%s\"): file not found\n", path.c_str());
        ret(ctx, error::kIoFileNotFound);
        return;
    }
    ret(ctx, load_user_prx(rt, std::move(*bytes), path, partition, placement));
}

void LoadModuleByID(Runtime &rt, Context &ctx) {
    const int fd = sarg(ctx, 0);
    std::string path;
    auto bytes = io_read_fd(rt, fd, &path);
    if (!bytes) {
        std::fprintf(stderr, "[prx] sceKernelLoadModuleByID(fd %d): bad fd\n", fd);
        ret(ctx, error::kIoBadFile);
        return;
    }
    if (is_hle_firmware_module(path)) {
        const std::uint32_t uid = register_hle_stub_module(rt, path);
        std::fprintf(stderr, "[hle] sceKernelLoadModuleByID(fd %d, \"%s\") -> HLE module 0x%X\n", fd, path.c_str(), uid);
        ret(ctx, uid);
        return;
    }
    int partition = 2;
    SysMem::Placement placement = SysMem::Placement::Low;
    parse_lm_option(rt, arg(ctx, 2), partition, placement);
    ret(ctx, load_user_prx(rt, std::move(*bytes), path.empty() ? ("fd:" + std::to_string(fd)) : path, partition, placement));
}

std::uint32_t call_module_entry(Runtime &rt, Context &ctx, std::uint32_t entry_addr, std::uint32_t mod_gp,
                                std::uint32_t argsize, std::uint32_t argp, std::uint32_t sentinel_ra) {
    const std::uint32_t saved_ra = ctx.gpr[31];
    const std::uint32_t saved_gp = ctx.gpr[28];
    const std::uint32_t saved_fp = ctx.gpr[30];
    std::uint32_t saved_s[8];
    for (int i = 0; i < 8; ++i) saved_s[i] = ctx.gpr[16 + i];
    std::uint32_t saved_a[4];
    for (int i = 0; i < 4; ++i) saved_a[i] = ctx.gpr[4 + i];

    ctx.gpr[4] = argsize;
    ctx.gpr[5] = argp;
    ctx.gpr[31] = sentinel_ra;
    if (mod_gp != 0u) ctx.gpr[28] = mod_gp;

    rt.call(ctx, entry_addr);
    const std::uint32_t result = ctx.gpr[2];

    ctx.gpr[31] = saved_ra;
    ctx.gpr[28] = saved_gp;
    ctx.gpr[30] = saved_fp;
    for (int i = 0; i < 8; ++i) ctx.gpr[16 + i] = saved_s[i];
    for (int i = 0; i < 4; ++i) ctx.gpr[4 + i] = saved_a[i];
    return result;
}

void StartModule(Runtime &rt, Context &ctx) {
    const int modid = sarg(ctx, 0);
    const std::uint32_t argsize = arg(ctx, 1);
    const std::uint32_t argp = arg(ctx, 2);
    const std::uint32_t status_ptr = arg(ctx, 3);

    auto &ms = misc_state(rt);
    const auto it = ms.modules.find(modid);
    if (it == ms.modules.end() || it->second.is_hle_stub || it->second.start_addr == 0u) {
        if (status_ptr != 0u) rt.memory().store32(status_ptr, 0u);
        ret(ctx, static_cast<std::uint32_t>(modid));
        return;
    }

    const std::string name = it->second.name;
    const std::uint32_t start_addr = it->second.start_addr;
    const std::uint32_t mod_gp = it->second.gp;
    std::fprintf(stderr, "[prx] starting '%s' uid=0x%X entry=0x%08X (argsize=%u, argp=0x%08X)\n",
                 name.c_str(), modid, start_addr, argsize, argp);

    const std::uint32_t start_ret = call_module_entry(rt, ctx, start_addr, mod_gp, argsize, argp, 0xDEADBEE0u);

    if (const auto after_it = misc_state(rt).modules.find(modid); after_it != misc_state(rt).modules.end()) {
        after_it->second.started = true;
    }
    if (status_ptr != 0u) rt.memory().store32(status_ptr, start_ret);
    std::fprintf(stderr, "[prx] started '%s' uid=0x%X -> status=%d\n", name.c_str(), modid, static_cast<int>(start_ret));
    ret(ctx, static_cast<std::uint32_t>(modid));
}

void StopModule(Runtime &rt, Context &ctx) {
    const int modid = sarg(ctx, 0);
    const std::uint32_t argsize = arg(ctx, 1);
    const std::uint32_t argp = arg(ctx, 2);
    const std::uint32_t status_ptr = arg(ctx, 3);

    auto &ms = misc_state(rt);
    const auto it = ms.modules.find(modid);
    std::uint32_t stop_ret = 0u;
    if (it != ms.modules.end() && !it->second.is_hle_stub && it->second.started && it->second.stop_addr != 0u) {
        const std::uint32_t stop_addr = it->second.stop_addr;
        const std::uint32_t mod_gp = it->second.gp;
        stop_ret = call_module_entry(rt, ctx, stop_addr, mod_gp, argsize, argp, 0xDEADBEE4u);
        if (const auto after_it = misc_state(rt).modules.find(modid); after_it != misc_state(rt).modules.end()) {
            after_it->second.started = false;
        }
    }
    if (status_ptr != 0u) rt.memory().store32(status_ptr, stop_ret);
    ret(ctx, 0u);
}

void UnloadModule(Runtime &rt, Context &ctx) {
    const int modid = sarg(ctx, 0);
    auto &ms = misc_state(rt);
    const auto it = ms.modules.find(modid);
    if (it != ms.modules.end()) {
        if (!it->second.is_hle_stub) {
            std::fprintf(stderr, "[prx] unloading '%s' uid=0x%X\n", it->second.name.c_str(), modid);
            rt.unregister_module_exports(modid);
            rt.unregister_dynamic_hle_range(it->second.base, it->second.base + it->second.size);
            if (it->second.mem_block_uid >= 0) k(rt).sysmem().free(it->second.mem_block_uid);
        }
        ms.modules.erase(it);
    }
    ret(ctx, 0u);
}

void GetModuleIdList(Runtime &rt, Context &ctx) {
    const std::uint32_t ids_addr = arg(ctx, 0);
    const std::uint32_t max_bytes = arg(ctx, 1);
    const std::uint32_t count_ptr = arg(ctx, 2);
    const std::uint32_t max_count = max_bytes / 4u;
    std::vector<std::uint32_t> ids;
    ids.push_back(0x1001u);
    for (const auto &[uid, mod] : misc_state(rt).modules) {
        ids.push_back(static_cast<std::uint32_t>(uid));
    }
    const std::uint32_t written = std::min<std::uint32_t>(static_cast<std::uint32_t>(ids.size()), max_count);
    if (ids_addr != 0u) {
        for (std::uint32_t i = 0u; i < written; ++i) {
            rt.memory().store32(ids_addr + i * 4u, ids[i]);
        }
    }
    if (count_ptr != 0u) rt.memory().store32(count_ptr, static_cast<std::uint32_t>(ids.size()));
    ret(ctx, 0u);
}

void QueryModuleInfo(Runtime &rt, Context &ctx) {
    const int modid = sarg(ctx, 0);
    const std::uint32_t info_addr = arg(ctx, 1);
    if (info_addr == 0u || !rt.memory().contains(info_addr, 4u)) {
        ret(ctx, error::kIllegalArgument);
        return;
    }
    const std::uint32_t sz = rt.memory().load32(info_addr);
    if (sz > 4u && sz <= 256u && rt.memory().contains(info_addr, sz)) {
        rt.memory().zero(info_addr + 4u, sz - 4u);
    }
    auto &ms = misc_state(rt);
    const auto it = ms.modules.find(modid);
    if (it != ms.modules.end() && sz >= 0x60u && rt.memory().contains(info_addr, 0x60u)) {
        const auto &m = it->second;
        auto &mem = rt.memory();
        mem.store8(info_addr + 4u, m.nsegment);
        for (std::uint8_t i = 0u; i < m.nsegment && i < 4u; ++i) {
            mem.store32(info_addr + 8u + i * 4u, m.segment_addr[i]);
            mem.store32(info_addr + 24u + i * 4u, m.segment_size[i]);
        }
        mem.store32(info_addr + 0x28u, m.entry_addr);
        mem.store32(info_addr + 0x2Cu, m.gp);
        mem.store32(info_addr + 0x30u, m.base);
        mem.store32(info_addr + 0x34u, m.text_size);
        mem.store32(info_addr + 0x38u, m.data_size);
        mem.store32(info_addr + 0x3Cu, m.bss_size);
        mem.store16(info_addr + 0x40u, m.attributes);
        mem.store8(info_addr + 0x42u, m.version[0]);
        mem.store8(info_addr + 0x43u, m.version[1]);
        const std::size_t nlen = std::min<std::size_t>(m.name.size(), 27u);
        for (std::size_t i = 0u; i < nlen; ++i) {
            mem.store8(info_addr + 0x44u + static_cast<std::uint32_t>(i), static_cast<std::uint8_t>(m.name[i]));
        }
    }
    ret(ctx, 0u);
}

void GetModuleIdByAddress(Runtime &rt, Context &ctx) {
    const std::uint32_t addr = arg(ctx, 0) & 0x3FFFFFFFu;
    for (const auto &[uid, mod] : misc_state(rt).modules) {
        if (!mod.is_hle_stub && addr >= mod.base && addr < mod.base + mod.size) {
            ret(ctx, static_cast<std::uint32_t>(uid));
            return;
        }
    }
    ret(ctx, 0x1001u);
}

void GetModuleId(Runtime &, Context &ctx) { ret(ctx, 0x1001u); }
void StopUnloadSelfModuleWithStatus(Runtime &rt, Context &ctx) { rt.exit_program(sarg(ctx, 0)); }

void UtilityLoadModule(Runtime &, Context &ctx) { ret(ctx, 0); }
void UtilityUnloadModule(Runtime &, Context &ctx) { ret(ctx, 0); }

void SetCompilerVersion(Runtime &, Context &ctx) { ret(ctx, 0); }

// ---------------------------------------------------------------- volatile memory (the 4 MB the system can lend)

bool g_volatile_locked = false;
bool g_volatile_reserved = false;

void VolatileMemLock(Runtime &rt, Context &ctx) {
    if (!g_volatile_reserved) {
        g_volatile_reserved = k(rt).sysmem().reserve(1, "volatile", 0x08400000u, 0x00400000u).has_value();
    }
    if (g_volatile_locked) {
        ret(ctx, 0x802B0200u); // SCE_KERNEL_ERROR_POWER_VMEM_IN_USE
        return;
    }
    g_volatile_locked = true;
    if (arg(ctx, 1) != 0) rt.memory().store32(arg(ctx, 1), 0x08400000u);
    if (arg(ctx, 2) != 0) rt.memory().store32(arg(ctx, 2), 0x00400000u);
    ret(ctx, 0);
}

void VolatileMemUnlock(Runtime &, Context &ctx) {
    g_volatile_locked = false;
    ret(ctx, 0);
}

// ---------------------------------------------------------------- UMD

void UmdCheckMedium(Runtime &, Context &ctx) { ret(ctx, 1); }
void UmdActivate(Runtime &, Context &ctx) { ret(ctx, 0); }
void UmdGetDriveStat(Runtime &, Context &ctx) { ret(ctx, 0x32u); } // present | initialized | ready
void UmdWaitDriveStat(Runtime &, Context &ctx) { ret(ctx, 0); }
void UmdGetErrorStat(Runtime &, Context &ctx) { ret(ctx, 0); }
void UmdRegisterCallback(Runtime &, Context &ctx) { ret(ctx, 0); }
void UmdGetDiscInfo(Runtime &rt, Context &ctx) {
    if (arg(ctx, 0) != 0) rt.memory().store32(arg(ctx, 0) + 4, 0x10u); // UMD type: game
    ret(ctx, 0);
}

// ---------------------------------------------------------------- misc

void ImposeSetLanguageMode(Runtime &, Context &ctx) { ret(ctx, 0); }
void ImposeGetLanguageMode(Runtime &rt, Context &ctx) {
    if (arg(ctx, 0) != 0) rt.memory().store32(arg(ctx, 0), 1); // English
    if (arg(ctx, 1) != 0) rt.memory().store32(arg(ctx, 1), 1); // cross confirms
    ret(ctx, 0);
}

void DmacMemcpy(Runtime &rt, Context &ctx) {
    const std::uint32_t size = arg(ctx, 2);
    std::vector<std::uint8_t> buffer(size);
    rt.memory().copy_out(arg(ctx, 1), buffer);
    rt.memory().copy_in(arg(ctx, 0), buffer);
    ret(ctx, 0);
}

void GetOpenPSID(Runtime &rt, Context &ctx) {
    // A fixed, made-up console id: the game only uses it as an opaque value.
    static constexpr std::uint8_t id[16] = {0x10, 0x02, 0xA3, 0x44, 0x13, 0xF5, 0x93, 0xB0,
                                            0xCC, 0x6E, 0xD1, 0x32, 0x27, 0x85, 0x0F, 0x9B};
    rt.memory().copy_in(arg(ctx, 0), id);
    ret(ctx, 0);
}

// scePauth: the game opens a protected block of its own data, in place, with a key of its own (Portable 3rd, at its start).
// (data, size, where to write the size of the result, 16-byte key). The result stays in the game's memory: an exception to
// CONTRIBUTING.md's content rule 3, which names it.
void PauthOpen(Runtime &rt, Context &ctx) {
    constexpr std::uint32_t kLargest = 16u << 20u, kFailed = 0x80000108u;
    auto &mem = rt.memory();
    const std::uint32_t size = arg(ctx, 1);
    if (size == 0 || size > kLargest) {
        mem.store32(arg(ctx, 2), 0u);
        ret(ctx, kFailed);
        return;
    }
    std::vector<std::uint8_t> in(size), out(size + 16u);
    std::array<std::uint8_t, 16> key{};
    mem.copy_out(arg(ctx, 0), in);
    mem.copy_out(arg(ctx, 3), key);
    const int length = pspDecryptPRX(in.data(), out.data(), size, key.data());
    if (length <= 0 || static_cast<std::uint32_t>(length) > size) {
        std::fprintf(stderr, "[hle] scePauth: %u bytes at %08X could not be opened\n", size, arg(ctx, 0));
        mem.store32(arg(ctx, 2), 0u);
        ret(ctx, kFailed);
        return;
    }
    mem.copy_in(arg(ctx, 0), std::span<const std::uint8_t>(out).first(static_cast<std::size_t>(length)));
    mem.store32(arg(ctx, 2), static_cast<std::uint32_t>(length));
    ret(ctx, 0);
}

const HleFunction kFunctions[] = {
    {"InterruptManager", 0xCA04A2B9u, "sceKernelRegisterSubIntrHandler", &RegisterSubIntrHandler},
    {"InterruptManager", 0xD61E6961u, "sceKernelReleaseSubIntrHandler", &ReleaseSubIntrHandler},
    {"InterruptManager", 0xFB8E22ECu, "sceKernelEnableSubIntr", &EnableSubIntr},
    {"InterruptManager", 0x8A389411u, "sceKernelDisableSubIntr", &DisableSubIntr},
    {"ThreadManForUser", 0x20FFF560u, "sceKernelCreateVTimer", &CreateVTimer},
    {"ThreadManForUser", 0x328F9E52u, "sceKernelDeleteVTimer", &DeleteVTimer},
    {"ThreadManForUser", 0xC68D9437u, "sceKernelStartVTimer", &StartVTimer},
    {"ThreadManForUser", 0xD0AEEE87u, "sceKernelStopVTimer", &StopVTimer},
    {"ThreadManForUser", 0xC0B3FFD2u, "sceKernelGetVTimerTimeWide", &GetVTimerTimeWide},
    {"ThreadManForUser", 0xB7C18B77u, "sceKernelGetVTimerBaseWide", &GetVTimerBaseWide},
    {"ThreadManForUser", 0x53B00E9Au, "sceKernelSetVTimerHandlerWide", &SetVTimerHandlerWide},
    {"ThreadManForUser", 0xD8B299AEu, "sceKernelSetVTimerHandler", &SetVTimerHandler},
    {"ThreadManForUser", 0xD2D615EFu, "sceKernelCancelVTimerHandler", &CancelVTimerHandler},
    {"ThreadManForUser", 0x3AD58B8Cu, "sceKernelSuspendDispatchThread", &SuspendDispatchThread},
    {"ThreadManForUser", 0x27E22EC2u, "sceKernelResumeDispatchThread", &ResumeDispatchThread},
    {"ModuleMgrForUser", 0x977DE386u, "sceKernelLoadModule", &LoadModule},
    {"ModuleMgrForUser", 0x710F61B5u, "sceKernelLoadModuleMs", &LoadModule},
    {"ModuleMgrForUser", 0xF2D8D1B4u, "sceKernelLoadModuleNpDrm", &LoadModule},
    {"ModuleMgrForUser", 0xB7F46618u, "sceKernelLoadModuleByID", &LoadModuleByID},
    {"ModuleMgrForUser", 0x50F0C1ECu, "sceKernelStartModule", &StartModule},
    {"ModuleMgrForUser", 0xD1FF982Au, "sceKernelStopModule", &StopModule},
    {"ModuleMgrForUser", 0x2E0911AAu, "sceKernelUnloadModule", &UnloadModule},
    {"ModuleMgrForUser", 0xF0A26395u, "sceKernelGetModuleId", &GetModuleId},
    {"ModuleMgrForUser", 0xD8B73127u, "sceKernelGetModuleIdByAddress", &GetModuleIdByAddress},
    {"ModuleMgrForUser", 0x644395E2u, "sceKernelGetModuleIdList", &GetModuleIdList},
    {"ModuleMgrForUser", 0x748CBED9u, "sceKernelQueryModuleInfo", &QueryModuleInfo},
    {"ModuleMgrForUser", 0x8F2DF740u, "sceKernelStopUnloadSelfModuleWithStatus", &StopUnloadSelfModuleWithStatus},
    {"SysMemUserForUser", 0xF77D77CBu, "sceKernelSetCompilerVersion", &SetCompilerVersion},
    {"SysMemUserForUser", 0x91DE343Cu, "sceKernelSetCompiledSdkVersion500_505", &SetCompilerVersion},
    {"sceUtility", 0x2A2B3DE0u, "sceUtilityLoadModule", &UtilityLoadModule},
    {"sceUtility", 0xE49BFE92u, "sceUtilityUnloadModule", &UtilityUnloadModule},
    {"sceSuspendForUser", 0x3E0271D3u, "sceKernelVolatileMemLock", &VolatileMemLock},
    {"sceSuspendForUser", 0xA14F40B2u, "sceKernelVolatileMemTryLock", &VolatileMemLock},
    {"sceSuspendForUser", 0xA569E425u, "sceKernelVolatileMemUnlock", &VolatileMemUnlock},
    {"sceUmdUser", 0x46EBB729u, "sceUmdCheckMedium", &UmdCheckMedium},
    {"sceUmdUser", 0xC6183D47u, "sceUmdActivate", &UmdActivate},
    {"sceUmdUser", 0xE83742BAu, "sceUmdDeactivate", &UmdActivate},
    {"sceUmdUser", 0x6B4A146Cu, "sceUmdGetDriveStat", &UmdGetDriveStat},
    {"sceUmdUser", 0x8EF08FCEu, "sceUmdWaitDriveStat", &UmdWaitDriveStat},
    {"sceUmdUser", 0x56202973u, "sceUmdWaitDriveStatWithTimer", &UmdWaitDriveStat},
    {"sceUmdUser", 0x4A9E5E29u, "sceUmdWaitDriveStatCB", &UmdWaitDriveStat},
    {"sceUmdUser", 0x20628E6Fu, "sceUmdGetErrorStat", &UmdGetErrorStat},
    {"sceUmdUser", 0xAEE7404Du, "sceUmdRegisterUMDCallBack", &UmdRegisterCallback},
    {"sceUmdUser", 0xBD2BDE07u, "sceUmdUnRegisterUMDCallBack", &UmdRegisterCallback},
    {"sceUmdUser", 0x340B7686u, "sceUmdGetDiscInfo", &UmdGetDiscInfo},
    {"sceImpose", 0x36AA6E91u, "sceImposeSetLanguageMode", &ImposeSetLanguageMode},
    {"sceImpose", 0x24FD7BCFu, "sceImposeGetLanguageMode", &ImposeGetLanguageMode},
    {"sceDmac", 0x617F3FE6u, "sceDmacMemcpy", &DmacMemcpy},
    {"scePauth", 0xF7AA47F6u, "scePauth_F7AA47F6", &PauthOpen},
    {"scePauth", 0x98B83B5Du, "scePauth_98B83B5D", &PauthOpen},
    {"sceOpenPSID", 0xC69BEBCEu, "sceOpenPSIDGetOpenPSID", &GetOpenPSID},
};

} // namespace

std::span<const HleFunction> misc_functions() { return kFunctions; }

void misc_release(Runtime &rt) { g_misc_states.erase(&rt); }

} // namespace mhf::psp::hle
