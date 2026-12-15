#include "geb_hle.hpp"

#include "mhf/psp/runtime.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <unordered_map>
#include <vector>

namespace geb {

namespace {

using mhf::psp::Context;
using mhf::psp::HleFunction;
using mhf::psp::Runtime;

inline std::uint32_t arg(const Context &ctx, unsigned i) { return ctx.gpr[4u + i]; }
inline std::int32_t sarg(const Context &ctx, unsigned i) { return static_cast<std::int32_t>(ctx.gpr[4u + i]); }
inline void ret(Context &ctx, std::uint32_t v) { ctx.gpr[2] = v; }
inline void ret64(Context &ctx, std::uint64_t v) {
    ctx.gpr[2] = static_cast<std::uint32_t>(v);
    ctx.gpr[3] = static_cast<std::uint32_t>(v >> 32u);
}

void RetZero(Runtime &, Context &ctx) { ret(ctx, 0); }
void RetOne(Runtime &, Context &ctx) { ret(ctx, 1); }

// ------------------------------------------------------------------ scePower / sceUmd / sceImpose

void PowerGetBatteryLifeTime(Runtime &, Context &ctx) { ret(ctx, 300); }
void PowerGetPllClock(Runtime &, Context &ctx) { ret(ctx, 333); }

// ------------------------------------------------------------------ Kernel_Library

// sceKernelMemcpy(dst, src, size)
void KernelMemcpy(Runtime &rt, Context &ctx) {
    const std::uint32_t dst = arg(ctx, 0);
    const std::uint32_t src = arg(ctx, 1);
    const std::uint32_t sz = arg(ctx, 2);
    auto &mem = rt.memory();
    for (std::uint32_t i = 0; i < sz; ++i) {
        mem.store8(dst + i, mem.load8(src + i));
    }
    ret(ctx, dst);
}

// sceKernelTryLockLwMutex_600(workarea, count)
void KernelTryLockLwMutex600(Runtime &rt, Context &ctx) {
    if (const auto *fn = rt.find_hle("Kernel_Library", 0xDC692EE3u)) {
        fn->handler(rt, ctx);
        return;
    }
    ret(ctx, 0);
}

// ------------------------------------------------------------------ sceMd5 (RFC 1321)

struct Md5State {
    std::uint32_t h[4] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u};
    std::uint64_t total_len = 0;
    std::uint8_t buf[64] = {};
    std::uint32_t buf_len = 0;

    static inline std::uint32_t rotl(std::uint32_t x, std::uint32_t c) { return (x << c) | (x >> (32u - c)); }

    void process_block(const std::uint8_t block[64]) {
        static constexpr std::uint32_t kS[64] = {
            7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
            5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
            4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
            6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
        };
        static constexpr std::uint32_t kK[64] = {
            0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
            0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
            0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
            0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
            0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
            0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
            0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
            0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
        };
        std::uint32_t m[16];
        for (int i = 0; i < 16; ++i) {
            m[i] = static_cast<std::uint32_t>(block[i * 4]) |
                   (static_cast<std::uint32_t>(block[i * 4 + 1]) << 8) |
                   (static_cast<std::uint32_t>(block[i * 4 + 2]) << 16) |
                   (static_cast<std::uint32_t>(block[i * 4 + 3]) << 24);
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        for (std::uint32_t i = 0; i < 64; ++i) {
            std::uint32_t f, g;
            if (i < 16) { f = (b & c) | ((~b) & d); g = i; }
            else if (i < 32) { f = (d & b) | ((~d) & c); g = (5 * i + 1) & 15; }
            else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
            else { f = c ^ (b | (~d)); g = (7 * i) & 15; }
            const std::uint32_t tmp = d;
            d = c;
            c = b;
            b = b + rotl(a + f + kK[i] + m[g], kS[i]);
            a = tmp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    }

    void update(const std::uint8_t *data, std::size_t len) {
        total_len += len;
        std::size_t i = 0;
        if (buf_len > 0) {
            const std::size_t take = std::min<std::size_t>(64 - buf_len, len);
            std::memcpy(buf + buf_len, data, take);
            buf_len += static_cast<std::uint32_t>(take);
            i += take;
            if (buf_len == 64) {
                process_block(buf);
                buf_len = 0;
            }
        }
        while (i + 64 <= len) {
            process_block(data + i);
            i += 64;
        }
        if (i < len) {
            buf_len = static_cast<std::uint32_t>(len - i);
            std::memcpy(buf, data + i, buf_len);
        }
    }

    void finish(std::uint8_t out[16]) {
        const std::uint64_t bits = total_len * 8u;
        std::uint8_t pad = 0x80;
        update(&pad, 1);
        std::uint8_t zero = 0;
        while (buf_len != 56) update(&zero, 1);
        std::uint8_t len_bytes[8];
        for (int i = 0; i < 8; ++i) len_bytes[i] = static_cast<std::uint8_t>((bits >> (i * 8)) & 0xFFu);
        update(len_bytes, 8);
        for (int i = 0; i < 4; ++i) {
            out[i * 4 + 0] = static_cast<std::uint8_t>(h[i] & 0xFFu);
            out[i * 4 + 1] = static_cast<std::uint8_t>((h[i] >> 8) & 0xFFu);
            out[i * 4 + 2] = static_cast<std::uint8_t>((h[i] >> 16) & 0xFFu);
            out[i * 4 + 3] = static_cast<std::uint8_t>((h[i] >> 24) & 0xFFu);
        }
    }
};

std::unordered_map<std::uint32_t, Md5State> g_md5_ctx;

void Md5BlockInit(Runtime &, Context &ctx) {
    g_md5_ctx[arg(ctx, 0)] = Md5State{};
    ret(ctx, 0);
}

void Md5BlockUpdate(Runtime &rt, Context &ctx) {
    auto &st = g_md5_ctx[arg(ctx, 0)];
    const std::uint32_t src = arg(ctx, 1);
    const std::uint32_t len = arg(ctx, 2);
    if (src != 0 && len > 0) {
        std::vector<std::uint8_t> tmp(len);
        rt.memory().copy_out(src, tmp);
        st.update(tmp.data(), tmp.size());
    }
    ret(ctx, 0);
}

void Md5BlockResult(Runtime &rt, Context &ctx) {
    auto it = g_md5_ctx.find(arg(ctx, 0));
    Md5State st = it != g_md5_ctx.end() ? it->second : Md5State{};
    std::uint8_t digest[16];
    st.finish(digest);
    const std::uint32_t dst = arg(ctx, 1);
    if (dst != 0) rt.memory().copy_in(dst, std::span<const std::uint8_t>(digest, 16));
    ret(ctx, 0);
}

void Md5Digest(Runtime &rt, Context &ctx) {
    const std::uint32_t src = arg(ctx, 0);
    const std::uint32_t len = arg(ctx, 1);
    const std::uint32_t dst = arg(ctx, 2);
    Md5State st;
    if (src != 0 && len > 0) {
        std::vector<std::uint8_t> tmp(len);
        rt.memory().copy_out(src, tmp);
        st.update(tmp.data(), tmp.size());
    }
    std::uint8_t digest[16];
    st.finish(digest);
    if (dst != 0) rt.memory().copy_in(dst, std::span<const std::uint8_t>(digest, 16));
    ret(ctx, 0);
}

// ------------------------------------------------------------------ sceRtc

constexpr std::uint64_t kRtcEpochOffsetUs = 62135596800ULL * 1000000ULL; // 0001-01-01 to 1970-01-01

std::uint64_t read_u64(Runtime &rt, std::uint32_t addr) {
    return static_cast<std::uint64_t>(rt.memory().load32(addr)) |
           (static_cast<std::uint64_t>(rt.memory().load32(addr + 4u)) << 32u);
}

void write_u64(Runtime &rt, std::uint32_t addr, std::uint64_t val) {
    rt.memory().store32(addr, static_cast<std::uint32_t>(val));
    rt.memory().store32(addr + 4u, static_cast<std::uint32_t>(val >> 32u));
}

void RtcGetAccumulativeTime(Runtime &rt, Context &ctx) { ret64(ctx, rt.now_us()); }

void RtcGetTick(Runtime &rt, Context &ctx) {
    const std::uint32_t ptime = arg(ctx, 0);
    const std::uint32_t ptick = arg(ctx, 1);
    if (ptime == 0 || ptick == 0) {
        ret(ctx, 0x80510003u);
        return;
    }
    std::tm tm{};
    tm.tm_year = static_cast<int>(rt.memory().load16(ptime + 0)) - 1900;
    tm.tm_mon = static_cast<int>(rt.memory().load16(ptime + 2)) - 1;
    tm.tm_mday = static_cast<int>(rt.memory().load16(ptime + 4));
    tm.tm_hour = static_cast<int>(rt.memory().load16(ptime + 6));
    tm.tm_min = static_cast<int>(rt.memory().load16(ptime + 8));
    tm.tm_sec = static_cast<int>(rt.memory().load16(ptime + 10));
    const std::uint32_t us = rt.memory().load32(ptime + 12);
    std::time_t epoch = std::mktime(&tm);
    if (epoch < 0) epoch = 0;
    write_u64(rt, ptick, kRtcEpochOffsetUs + static_cast<std::uint64_t>(epoch) * 1000000ULL + us);
    ret(ctx, 0);
}

void RtcConvertUtcToLocalTime(Runtime &rt, Context &ctx) {
    const std::uint32_t src = arg(ctx, 0), dst = arg(ctx, 1);
    if (src != 0 && dst != 0) write_u64(rt, dst, read_u64(rt, src));
    ret(ctx, 0);
}

void RtcGetTime64_t(Runtime &rt, Context &ctx) {
    const std::uint32_t ptime = arg(ctx, 0), pout = arg(ctx, 1);
    if (ptime != 0 && pout != 0) {
        std::tm tm{};
        tm.tm_year = static_cast<int>(rt.memory().load16(ptime + 0)) - 1900;
        tm.tm_mon = static_cast<int>(rt.memory().load16(ptime + 2)) - 1;
        tm.tm_mday = static_cast<int>(rt.memory().load16(ptime + 4));
        tm.tm_hour = static_cast<int>(rt.memory().load16(ptime + 6));
        tm.tm_min = static_cast<int>(rt.memory().load16(ptime + 8));
        tm.tm_sec = static_cast<int>(rt.memory().load16(ptime + 10));
        std::time_t epoch = std::mktime(&tm);
        if (epoch < 0) epoch = 0;
        write_u64(rt, pout, static_cast<std::uint64_t>(epoch));
    }
    ret(ctx, 0);
}

void RtcTickAddUnit(Runtime &rt, Context &ctx, std::int64_t unit_us) {
    const std::uint32_t dst = arg(ctx, 0), src = arg(ctx, 1);
    const std::int64_t delta = static_cast<std::int64_t>(sarg(ctx, 2));
    if (dst != 0 && src != 0) {
        const std::int64_t val = static_cast<std::int64_t>(read_u64(rt, src)) + delta * unit_us;
        write_u64(rt, dst, static_cast<std::uint64_t>(std::max<std::int64_t>(0, val)));
    }
    ret(ctx, 0);
}

void RtcTickAddSeconds(Runtime &rt, Context &ctx) { RtcTickAddUnit(rt, ctx, 1000000LL); }
void RtcTickAddMinutes(Runtime &rt, Context &ctx) { RtcTickAddUnit(rt, ctx, 60LL * 1000000LL); }
void RtcTickAddHours(Runtime &rt, Context &ctx) { RtcTickAddUnit(rt, ctx, 3600LL * 1000000LL); }
void RtcTickAddDays(Runtime &rt, Context &ctx) { RtcTickAddUnit(rt, ctx, 86400LL * 1000000LL); }

void RtcFormatRFC3339LocalTime(Runtime &rt, Context &ctx) {
    const std::uint32_t dst = arg(ctx, 0);
    const char *s = "2026-01-01T00:00:00+00:00";
    if (dst != 0) {
        rt.memory().copy_in(dst, std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(s), std::strlen(s) + 1));
    }
    ret(ctx, 0);
}

// ------------------------------------------------------------------ ThreadManForUser Mailbox & Alarms & Status

struct Mailbox {
    std::string name;
    std::uint32_t attr = 0;
    std::deque<std::uint32_t> msgs;
};
std::unordered_map<std::uint32_t, Mailbox> g_mbx;
std::uint32_t g_next_mbx = 0x4100u;

void CreateMbx(Runtime &rt, Context &ctx) {
    const std::uint32_t id = g_next_mbx++;
    Mailbox m;
    const std::uint32_t name_addr = arg(ctx, 0);
    if (name_addr != 0) {
        for (std::uint32_t i = 0; i < 31; ++i) {
            const char c = static_cast<char>(rt.memory().load8(name_addr + i));
            if (!c) break;
            m.name.push_back(c);
        }
    }
    m.attr = arg(ctx, 1);
    g_mbx[id] = std::move(m);
    ret(ctx, id);
}

void DeleteMbx(Runtime &, Context &ctx) {
    g_mbx.erase(arg(ctx, 0));
    ret(ctx, 0);
}

void SendMbx(Runtime &, Context &ctx) {
    auto it = g_mbx.find(arg(ctx, 0));
    if (it == g_mbx.end()) {
        ret(ctx, 0x8002019Du); // SCE_KERNEL_ERROR_UNKNOWN_MBXID
        return;
    }
    it->second.msgs.push_back(arg(ctx, 1));
    ret(ctx, 0);
}

void PollMbx(Runtime &rt, Context &ctx) {
    auto it = g_mbx.find(arg(ctx, 0));
    if (it == g_mbx.end()) {
        ret(ctx, 0x8002019Du);
        return;
    }
    if (it->second.msgs.empty()) {
        ret(ctx, 0x800201A7u); // SCE_KERNEL_ERROR_MBOX_NOMSG
        return;
    }
    const std::uint32_t msg = it->second.msgs.front();
    it->second.msgs.pop_front();
    if (arg(ctx, 1) != 0) rt.memory().store32(arg(ctx, 1), msg);
    ret(ctx, 0);
}

void ReceiveMbxCB(Runtime &rt, Context &ctx) {
    const std::uint32_t id = arg(ctx, 0);
    const std::uint32_t out_ptr = arg(ctx, 1);
    const std::uint32_t timeout_ptr = arg(ctx, 2);
    const std::uint64_t deadline = timeout_ptr != 0 ? (rt.now_us() + rt.memory().load32(timeout_ptr)) : ~0ULL;
    for (;;) {
        auto it = g_mbx.find(id);
        if (it == g_mbx.end()) {
            ret(ctx, 0x8002019Du);
            return;
        }
        if (!it->second.msgs.empty()) {
            const std::uint32_t msg = it->second.msgs.front();
            it->second.msgs.pop_front();
            if (out_ptr != 0) rt.memory().store32(out_ptr, msg);
            ret(ctx, 0);
            return;
        }
        if (rt.now_us() >= deadline) {
            ret(ctx, 0x800201A8u); // SCE_KERNEL_ERROR_WAIT_TIMEOUT
            return;
        }
        // Yield briefly via sceKernelDelayThreadCB (1 ms)
        if (const auto *delay = rt.find_hle("ThreadManForUser", 0x68DA9E36u)) {
            Context tmp = ctx;
            tmp.gpr[4] = 1000u;
            delay->handler(rt, tmp);
        } else {
            ret(ctx, 0x800201A8u);
            return;
        }
    }
}

void ReferMbxStatus(Runtime &rt, Context &ctx) {
    auto it = g_mbx.find(arg(ctx, 0));
    const std::uint32_t info = arg(ctx, 1);
    if (it == g_mbx.end() || info == 0) {
        ret(ctx, 0x8002019Du);
        return;
    }
    const std::uint32_t sz = rt.memory().load32(info);
    if (sz >= 4u) rt.memory().zero(info + 4u, sz - 4u);
    if (sz >= 48u) {
        rt.memory().store32(info + 36u, it->second.attr);
        rt.memory().store32(info + 44u, static_cast<std::uint32_t>(it->second.msgs.size()));
    }
    ret(ctx, 0);
}

void ReferGenericStatus(Runtime &rt, Context &ctx) {
    const std::uint32_t info = arg(ctx, 1);
    if (info != 0) {
        const std::uint32_t sz = rt.memory().load32(info);
        if (sz > 4u && sz <= 512u) rt.memory().zero(info + 4u, sz - 4u);
    }
    ret(ctx, 0);
}

void ReferSystemStatus(Runtime &rt, Context &ctx) {
    const std::uint32_t info = arg(ctx, 0);
    if (info != 0) {
        const std::uint32_t sz = rt.memory().load32(info);
        if (sz > 4u && sz <= 512u) rt.memory().zero(info + 4u, sz - 4u);
    }
    ret(ctx, 0);
}

std::uint32_t g_next_alarm = 0x4500u;
void SetAlarm(Runtime &, Context &ctx) { ret(ctx, g_next_alarm++); }

void GetThreadmanIdList(Runtime &rt, Context &ctx) {
    const std::uint32_t out_count = arg(ctx, 3);
    if (out_count != 0) rt.memory().store32(out_count, 0);
    ret(ctx, 0);
}

// ------------------------------------------------------------------ sceLibFont OpenUserMemory

void FontOpenUserMemory(Runtime &rt, Context &ctx) {
    if (const auto *open_fn = rt.find_hle("sceLibFont", 0xA834319Du)) {
        // sceFontOpenUserMemory(lib, buf, size, errPtr) -> delegate to sceFontOpen(lib, 0, 0, errPtr)
        Context tmp = ctx;
        tmp.gpr[5] = 0;
        tmp.gpr[6] = 0;
        open_fn->handler(rt, tmp);
        ret(ctx, tmp.gpr[2]);
        return;
    }
    ret(ctx, 1);
}

// ------------------------------------------------------------------ ModuleMgrForUser

void GetModuleIdList(Runtime &rt, Context &ctx) {
    const std::uint32_t ids = arg(ctx, 0);
    const std::uint32_t count_ptr = arg(ctx, 2);
    if (ids != 0) rt.memory().store32(ids, 1u);
    if (count_ptr != 0) rt.memory().store32(count_ptr, 1u);
    ret(ctx, 0);
}

void QueryModuleInfo(Runtime &rt, Context &ctx) {
    const std::uint32_t info = arg(ctx, 1);
    if (info != 0) {
        const std::uint32_t sz = rt.memory().load32(info);
        if (sz > 4u && sz <= 256u) rt.memory().zero(info + 4u, sz - 4u);
    }
    ret(ctx, 0);
}

// ------------------------------------------------------------------ sceNetAdhocctl

void AdhocctlGetState(Runtime &rt, Context &ctx) {
    if (arg(ctx, 0) != 0) rt.memory().store32(arg(ctx, 0), 0u); // disconnected
    ret(ctx, 0);
}

void AdhocctlGetParameter(Runtime &rt, Context &ctx) {
    const std::uint32_t p = arg(ctx, 0);
    if (p != 0) rt.memory().zero(p, 44u);
    ret(ctx, 0);
}

// ------------------------------------------------------------------ sceAtrac3plus / sceMpeg extras

void AtracGetBufferInfoForResetting(Runtime &rt, Context &ctx) {
    if (const auto *fn = rt.find_hle("sceAtrac3plus", 0x2DD3E298u)) {
        fn->handler(rt, ctx);
        return;
    }
    ret(ctx, 0);
}

void MpegRingbufferConstruct(Runtime &rt, Context &ctx) {
    if (const auto *fn = rt.find_hle("sceMpeg", 0x37295ED8u)) {
        fn->handler(rt, ctx);
        return;
    }
    ret(ctx, 0);
}

void MpegAtracDecode(Runtime &rt, Context &ctx) {
    if (const auto *fn = rt.find_hle("sceMpeg", 0x800C44DFu)) {
        fn->handler(rt, ctx);
        return;
    }
    ret(ctx, 0);
}

const HleFunction kExtraFunctions[] = {
    // sceUmdUser
    {"sceUmdUser", 0x87533940u, "sceUmdReplaceProhibit", &RetZero},
    {"sceUmdUser", 0xCBE9F02Au, "sceUmdReplacePermit", &RetZero},

    // scePower
    {"scePower", 0x34F9C463u, "scePowerGetPllClockFrequencyInt", &PowerGetPllClock},
    {"scePower", 0x8EFB3FA2u, "scePowerGetBatteryLifeTime", &PowerGetBatteryLifeTime},
    {"scePower", 0xA85880D0u, "scePowerIsPowerOnline600", &RetOne},
    {"scePower", 0xAC32C9CCu, "scePowerRequestSuspend", &RetZero},

    // sceImpose
    {"sceImpose", 0x72189C48u, "sceImposeSetUMDPopup", &RetZero},

    // sceAtrac3plus
    {"sceAtrac3plus", 0x132F1ECAu, "sceAtracReinit", &RetZero},
    {"sceAtrac3plus", 0x231FC6B7u, "sceAtracGetBufferInfoForReseting", &AtracGetBufferInfoForResetting},

    // sceMpeg
    {"sceMpeg", 0x4571CC64u, "sceMpegAtracDecode", &MpegAtracDecode},
    {"sceMpeg", 0x769BEBB6u, "sceMpegRingbufferConstruct", &MpegRingbufferConstruct},

    // sceJpeg (clean stubs)
    {"sceJpeg", 0x04B5AE02u, "sceJpegMJpegCsc", &RetZero},
    {"sceJpeg", 0x04B93CEFu, "sceJpegDecodeMJpeg", &RetZero},
    {"sceJpeg", 0x227662D7u, "sceJpegDecodeMJpegYCbCrSuccessively", &RetZero},
    {"sceJpeg", 0x48B602B7u, "sceJpegDeleteMJpeg", &RetZero},
    {"sceJpeg", 0x64B6F978u, "sceJpegDecodeMJpegSuccessively", &RetZero},
    {"sceJpeg", 0x7D2F3D7Fu, "sceJpegFinishMJpeg", &RetZero},
    {"sceJpeg", 0x8F2BB012u, "sceJpegGetOutputInfo", &RetZero},
    {"sceJpeg", 0x91EED83Cu, "sceJpegDecodeMJpegYCbCr", &RetZero},
    {"sceJpeg", 0x9D47469Cu, "sceJpegCreateMJpeg", &RetZero},
    {"sceJpeg", 0xA06A75C4u, "sceJpegDecompressAllImage", &RetZero},
    {"sceJpeg", 0xAC9E70E6u, "sceJpegInitMJpeg", &RetZero},

    // sceMd5 (RFC 1321)
    {"sceMd5", 0x19884A15u, "sceMd5BlockInit", &Md5BlockInit},
    {"sceMd5", 0x4876AFFFu, "sceMd5BlockUpdate", &Md5BlockUpdate},
    {"sceMd5", 0x98E31A9Eu, "sceMd5BlockResult", &Md5BlockResult},
    {"sceMd5", 0xA30206C2u, "sceMd5Digest", &Md5Digest},

    // sceLibFont
    {"sceLibFont", 0xBB8E7FE6u, "sceFontOpenUserMemory", &FontOpenUserMemory},

    // sceRtc
    {"sceRtc", 0x011F03C1u, "sceRtcGetAccumulativeTime", &RtcGetAccumulativeTime},
    {"sceRtc", 0x26D7A24Au, "sceRtcTickAddHours", &RtcTickAddHours},
    {"sceRtc", 0x27F98543u, "sceRtcFormatRFC3339LocalTime", &RtcFormatRFC3339LocalTime},
    {"sceRtc", 0x34885E0Du, "sceRtcConvertUtcToLocalTime", &RtcConvertUtcToLocalTime},
    {"sceRtc", 0x6FF40ACCu, "sceRtcGetTick", &RtcGetTick},
    {"sceRtc", 0x7D1FBED3u, "sceRtcCheckValid", &RetZero},
    {"sceRtc", 0xE1C93E47u, "sceRtcGetTime64_t", &RtcGetTime64_t},
    {"sceRtc", 0xE51B4B7Au, "sceRtcTickAddDays", &RtcTickAddDays},
    {"sceRtc", 0xE6605BCAu, "sceRtcTickAddMinutes", &RtcTickAddMinutes},
    {"sceRtc", 0xF2A4AFE5u, "sceRtcTickAddSeconds", &RtcTickAddSeconds},

    // sceNetAdhocctl
    {"sceNetAdhocctl", 0x0AD043EDu, "sceNetAdhocctlConnect", &RetZero},
    {"sceNetAdhocctl", 0x5E7F79C9u, "sceNetAdhocctlJoin", &RetZero},
    {"sceNetAdhocctl", 0x75ECD386u, "sceNetAdhocctlGetState", &AdhocctlGetState},
    {"sceNetAdhocctl", 0xDED9D28Eu, "sceNetAdhocctlGetParameter", &AdhocctlGetParameter},
    {"sceNetAdhocctl", 0xEC0635C1u, "sceNetAdhocctlCreate", &RetZero},

    // scePspNpDrm_user
    {"scePspNpDrm_user", 0x08D98894u, "sceNpDrmSetLicenseeKey", &RetZero},
    {"scePspNpDrm_user", 0x219EF5CCu, "sceNpDrmEdataSetupKey", &RetZero},
    {"scePspNpDrm_user", 0x275987D1u, "sceNpDrmRenameCheck", &RetZero},
    {"scePspNpDrm_user", 0xA1336091u, "sceNpDrmClearLicenseeKey", &RetZero},

    // Kernel_Library
    {"Kernel_Library", 0x1839852Au, "sceKernelMemcpy", &KernelMemcpy},
    {"Kernel_Library", 0x37431849u, "sceKernelTryLockLwMutex_600", &KernelTryLockLwMutex600},

    // ModuleMgrForUser
    {"ModuleMgrForUser", 0xF2D8D1B4u, "sceKernelLoadModuleByID", &RetOne},
    {"ModuleMgrForUser", 0x644395E2u, "sceKernelGetModuleIdList", &GetModuleIdList},
    {"ModuleMgrForUser", 0x748CBED9u, "sceKernelQueryModuleInfo", &QueryModuleInfo},

    // SysMemUserForUser
    {"SysMemUserForUser", 0x35669D4Cu, "sceKernelSetCompiledSdkVersion603_605", &RetZero},

    // ThreadManForUser
    {"ThreadManForUser", 0x8125221Du, "sceKernelCreateMbx", &CreateMbx},
    {"ThreadManForUser", 0x86255ADAu, "sceKernelDeleteMbx", &DeleteMbx},
    {"ThreadManForUser", 0xE9B3061Eu, "sceKernelSendMbx", &SendMbx},
    {"ThreadManForUser", 0xF3986382u, "sceKernelReceiveMbxCB", &ReceiveMbxCB},
    {"ThreadManForUser", 0x0D81716Au, "sceKernelPollMbx", &PollMbx},
    {"ThreadManForUser", 0xA8E8C846u, "sceKernelReferMbxStatus", &ReferMbxStatus},
    {"ThreadManForUser", 0x6652B8CAu, "sceKernelSetAlarm", &SetAlarm},
    {"ThreadManForUser", 0x7E65B999u, "sceKernelCancelAlarm", &RetZero},
    {"ThreadManForUser", 0x94416130u, "sceKernelGetThreadmanIdList", &GetThreadmanIdList},
    {"ThreadManForUser", 0xD8199E4Cu, "sceKernelReferFplStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x33BE4024u, "sceKernelReferMsgPipeStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x369EEB6Bu, "sceKernelReferThreadEventHandlerStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x39810265u, "sceKernelReferVplStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x5F32BEAAu, "sceKernelReferVTimerStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x730ED8BCu, "sceKernelReferCallbackStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x8218B4DDu, "sceKernelReferGlobalProfiler", &ReferSystemStatus},
    {"ThreadManForUser", 0x4C145944u, "sceKernelReferMutexStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0x721067F3u, "sceKernelReferLwMutexStatus", &ReferGenericStatus},
    {"ThreadManForUser", 0xA9C2CB9Au, "sceKernelReferSystemStatus", &ReferSystemStatus},

    // UtilsForUser
    {"UtilsForUser", 0x6AD345D7u, "sceKernelSetGPO", &RetZero},
    {"UtilsForUser", 0x37FB5C42u, "sceKernelGetGPI", &RetZero},
};

} // namespace

std::span<const HleFunction> extra_hle_functions() { return kExtraFunctions; }

} // namespace geb
