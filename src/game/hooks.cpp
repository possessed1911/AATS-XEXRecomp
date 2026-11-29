// Hooks for default.xex. A strong definition replaces the recompiled function at that address, for example:
//
// #include "xdk/hle.h"
//
// PPC_EXTERN_FUNC(__imp__sub_82012345);
// PPC_FUNC(sub_82012345) {
//     __imp__sub_82012345(ctx, base);  // the original
// }

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>

#include "app/app.h"
#include "common/input.h"
#include "common/menu.h"
#include "core/log.h"
#include "cpu/ppc_ops.h"
#include "xdk/hle.h"

PPC_HOST_API bool Hook_SuppressLinkAppLaunch(PPCContext& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    LOG_FIRST(1, "hooks: suppressed LinkApp.xex launch");
    return true;
}

#if HAS_Crt_Memcpy
PPC_FUNC(GUEST(Crt_Memcpy)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t src = uint32_t(ctx.r[4]);
    const uint32_t len = uint32_t(ctx.r[5]);
    if (len) std::memmove(base + dst, base + src, len);
    ctx.r[3] = dst;
}
#endif

#if HAS_Crt_Memset
PPC_FUNC(GUEST(Crt_Memset)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const int val = int(uint8_t(ctx.r[4]));
    const uint32_t len = uint32_t(ctx.r[5]);
    if (len) std::memset(base + dst, val, len);
    ctx.r[3] = dst;
}
#endif

#if HAS_Crt_Wcslen
PPC_FUNC(GUEST(Crt_Wcslen)) {
    const auto* s = reinterpret_cast<const char16_t*>(base + uint32_t(ctx.r[3]));
    ctx.r[3] = uint32_t(std::char_traits<char16_t>::length(s));
}
#endif

#if HAS_Crt_Strstr
PPC_FUNC(GUEST(Crt_Strstr)) {
    const uint32_t h_addr = uint32_t(ctx.r[3]);
    const char* h = reinterpret_cast<const char*>(base + h_addr);
    const char* n = reinterpret_cast<const char*>(base + uint32_t(ctx.r[4]));
    const char* found = std::strstr(h, n);
    ctx.r[3] = found ? uint32_t(h_addr + size_t(found - h)) : 0u;
}
#endif

#if HAS_Crt_Stricmp
PPC_FUNC(GUEST(Crt_Stricmp)) {
    const auto* s1 = reinterpret_cast<const uint8_t*>(base + uint32_t(ctx.r[3]));
    const auto* s2 = reinterpret_cast<const uint8_t*>(base + uint32_t(ctx.r[4]));
    for (;;) {
        uint8_t c1 = *s1++;
        uint8_t c2 = *s2++;
        if (c1 >= 'A' && c1 <= 'Z') c1 |= 0x20;
        if (c2 >= 'A' && c2 <= 'Z') c2 |= 0x20;
        const int32_t diff = int32_t(c1) - int32_t(c2);
        if (diff != 0 || c2 == 0) {
            ctx.r[3] = uint64_t(int64_t(diff));
            return;
        }
    }
}
#endif

#if HAS_Crt_Strchr
PPC_FUNC(GUEST(Crt_Strchr)) {
    const uint32_t s_addr = uint32_t(ctx.r[3]);
    const char* s = reinterpret_cast<const char*>(base + s_addr);
    const char* found = std::strchr(s, int(uint8_t(ctx.r[4])));
    ctx.r[3] = found ? uint32_t(s_addr + size_t(found - s)) : 0u;
}
#endif

#if HAS_Crt_Wcscmp
PPC_FUNC(GUEST(Crt_Wcscmp)) {
    const auto* s1 = reinterpret_cast<const uint16_t*>(base + uint32_t(ctx.r[3]));
    const auto* s2 = reinterpret_cast<const uint16_t*>(base + uint32_t(ctx.r[4]));
    for (;;) {
        const uint16_t w1 = *s1++;
        const uint16_t w2 = *s2++;
        if (w1 != w2) {
            const uint16_t b1 = uint16_t((w1 >> 8) | (w1 << 8));
            const uint16_t b2 = uint16_t((w2 >> 8) | (w2 << 8));
            ctx.r[3] = (b1 < b2) ? ~0ull : 1ull;
            return;
        }
        if (w2 == 0) {
            ctx.r[3] = 0;
            return;
        }
    }
}
#endif

#if HAS_Crt_Memmove
PPC_FUNC(GUEST(Crt_Memmove)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t src = uint32_t(ctx.r[4]);
    const uint32_t len = uint32_t(ctx.r[5]);
    if (len && dst != src) std::memmove(base + dst, base + src, len);
    ctx.r[3] = dst;
}
#endif

#if HAS_Crt_MemcpyFwd
PPC_FUNC(GUEST(Crt_MemcpyFwd)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t src = uint32_t(ctx.r[4]);
    const uint32_t len = uint32_t(ctx.r[5]);
    if (len && dst != src) std::memmove(base + dst, base + src, len);
    ctx.r[3] = dst;
}
#endif

#if HAS_Crt_MemcpyS
PPC_EXTERN_FUNC(GUEST_ORIG(Crt_MemcpyS));
PPC_FUNC(GUEST(Crt_MemcpyS)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t dst_size = uint32_t(ctx.r[4]);
    const uint32_t src = uint32_t(ctx.r[5]);
    const uint32_t count = uint32_t(ctx.r[6]);
    if (count == 0) {
        ctx.r[3] = 0;
        return;
    }
    if (dst != 0 && src != 0 && count <= dst_size) {
        if (dst != src) std::memmove(base + dst, base + src, count);
        ctx.r[3] = 0;
        return;
    }
    GUEST_ORIG(Crt_MemcpyS)(ctx, base);
}
#endif

#if HAS_Crt_StrcpyS
PPC_EXTERN_FUNC(GUEST_ORIG(Crt_StrcpyS));
PPC_FUNC(GUEST(Crt_StrcpyS)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t dst_size = uint32_t(ctx.r[4]);
    const uint32_t src = uint32_t(ctx.r[5]);
    if (dst != 0 && dst_size != 0 && src != 0) {
        const char* s = reinterpret_cast<const char*>(base + src);
        const char* end = static_cast<const char*>(std::memchr(s, '\0', dst_size));
        if (end != nullptr) {
            std::memcpy(base + dst, s, size_t(end - s) + 1);
            ctx.r[3] = 0;
            return;
        }
    }
    GUEST_ORIG(Crt_StrcpyS)(ctx, base);
}
#endif

#if HAS_Crt_StrncpyS
PPC_EXTERN_FUNC(GUEST_ORIG(Crt_StrncpyS));
PPC_FUNC(GUEST(Crt_StrncpyS)) {
    const uint32_t dst = uint32_t(ctx.r[3]);
    const uint32_t dst_size = uint32_t(ctx.r[4]);
    const uint32_t src = uint32_t(ctx.r[5]);
    const uint32_t count = uint32_t(ctx.r[6]);
    if (dst != 0 && dst_size != 0 && src != 0) {
        char* d = reinterpret_cast<char*>(base + dst);
        if (count == 0) {
            *d = '\0';
            ctx.r[3] = 0;
            return;
        }
        const char* s = reinterpret_cast<const char*>(base + src);
        if (count == ~0u) {
            const char* end = static_cast<const char*>(std::memchr(s, '\0', dst_size));
            if (end != nullptr) {
                std::memcpy(d, s, size_t(end - s) + 1);
                ctx.r[3] = 0;
            } else {
                std::memcpy(d, s, dst_size - 1);
                d[dst_size - 1] = '\0';
                ctx.r[3] = 0x50;  // STRUNCATE
            }
            return;
        }
        const uint32_t limit = std::min(dst_size, count);
        const char* end = static_cast<const char*>(std::memchr(s, '\0', limit));
        if (end != nullptr) {
            std::memcpy(d, s, size_t(end - s) + 1);
            ctx.r[3] = 0;
            return;
        }
        if (count < dst_size) {
            std::memcpy(d, s, count);
            d[count] = '\0';
            ctx.r[3] = 0;
            return;
        }
    }
    GUEST_ORIG(Crt_StrncpyS)(ctx, base);
}
#endif

#if HAS_Crt_Strrchr
PPC_FUNC(GUEST(Crt_Strrchr)) {
    const uint32_t s_addr = uint32_t(ctx.r[3]);
    const char* s = reinterpret_cast<const char*>(base + s_addr);
    const char* found = std::strrchr(s, int(uint8_t(ctx.r[4])));
    ctx.r[3] = found ? uint32_t(s_addr + size_t(found - s)) : 0u;
}
#endif

#if HAS_Crt_Tolower
PPC_FUNC(GUEST(Crt_Tolower)) {
    const uint32_t c = uint32_t(ctx.r[3]);
    ctx.r[3] = (c - 0x41u <= 0x19u) ? (c + 0x20u) : c;
}
#endif

#if HAS_Crt_Sin
PPC_FUNC(GUEST(Crt_Sin)) {
    ctx.f[1] = std::sin(ctx.f[1]);
}
#endif

#if HAS_Crt_Cos
PPC_FUNC(GUEST(Crt_Cos)) {
    ctx.f[1] = std::cos(ctx.f[1]);
}
#endif

#if HAS_Crt_Ceil
PPC_FUNC(GUEST(Crt_Ceil)) {
    ctx.f[1] = std::ceil(ctx.f[1]);
}
#endif

#if HAS_Crt_Floor
PPC_FUNC(GUEST(Crt_Floor)) {
    ctx.f[1] = std::floor(ctx.f[1]);
}
#endif

#if HAS_Crt_Log
PPC_FUNC(GUEST(Crt_Log)) {
    ctx.f[1] = std::log(ctx.f[1]);
}
#endif

#if HAS_Crt_Fmod
PPC_FUNC(GUEST(Crt_Fmod)) {
    ctx.f[1] = std::fmod(ctx.f[1], ctx.f[2]);
}
#endif

namespace {

struct AxisAccumState {
    double accum_rx = 0.0;
    double accum_ry = 0.0;
};
std::array<AxisAccumState, 4> g_axis_accum{};
thread_local uint32_t tl_pad_index = ~0u;

}  // namespace

PPC_EXTERN_FUNC(__imp__sub_8253E2B0);
PPC_EXTERN_FUNC(__imp__sub_8253EFC0);
PPC_EXTERN_FUNC(__imp__sub_8215CB98);
PPC_EXTERN_FUNC(__imp__sub_8253FD78);
PPC_EXTERN_FUNC(__imp__sub_821AD118);
PPC_EXTERN_FUNC(__imp__sub_821AF230);

// Red Storm console printf (0x821AD118): enable the 128-line ring buffer and mirror new lines to F2 console.
PPC_FUNC(sub_821AD118) {
    const uint32_t console_va = uint32_t(ctx.r[3]);
    uint32_t before_tail = 0;
    if (console_va) {
        base[console_va + 0x901Cu] = 1u;
        before_tail = ppc_ld32(base + console_va + 0x11024u);
    }
    __imp__sub_821AD118(ctx, base);
    if (console_va) {
        const uint32_t after_tail = ppc_ld32(base + console_va + 0x11024u);
        uint32_t idx = before_tail;
        for (uint32_t n = 0; n < 128u && idx != after_tail; ++n) {
            const char* line = reinterpret_cast<const char*>(base + console_va + 0x901Du + idx * 256u);
            aarmy::AppendConsoleLine(line);
            idx = (idx + 1u) & 127u;
        }
    }
}

// Stage 1 stick axis normalization (0x8253E2B0): bypass the 24% (7864) deadzone for
// Player 1 while mouse aiming is active so physical controllers keep their deadzone.
PPC_FUNC(sub_8253E2B0) {
    if (tl_pad_index == 0 && aarmy::IsMouseCurveActive()) {
        int32_t raw = int16_t(ctx.r[3]);
        ctx.f[1] = double(std::clamp(float(raw) / 32767.0f, -1.0f, 1.0f));
        return;
    }
    __imp__sub_8253E2B0(ctx, base);
}

// Axis dispatcher (0x8253EFC0): accumulate sub-percent right-stick motion across frames
// when mouse aiming is active so micro-aim steps are not dropped by fctiwz.
PPC_FUNC(sub_8253EFC0) {
    uint32_t pad_struct = uint32_t(ctx.r[4]);
    uint32_t axis_id = uint32_t(ctx.r[5]);
    if ((axis_id == 4 || axis_id == 5) && pad_struct != 0 && aarmy::IsMouseCurveActive()) {
        uint32_t slot = (pad_struct >> 7) & 3u;
        double& accum = (axis_id == 4) ? g_axis_accum[slot].accum_rx : g_axis_accum[slot].accum_ry;
        if (ctx.f[1] == 0.0 && std::abs(accum) < 1e-4) {
            accum = 0.0;
        } else {
            double scaled = ctx.f[1] * 100.0 + accum;
            double step = std::trunc(scaled);
            accum = scaled - step;
            ctx.f[1] = step / 100.0;
        }
    }
    __imp__sub_8253EFC0(ctx, base);
}

// Stage 2 axial deadzone (0x8215CB98): when called from the camera turn calculators
// (0x8215D2C4, 0x8215E5D8) in mouse mode, bypass the secondary (|i| - 23) / 57 clamp.
PPC_FUNC(sub_8215CB98) {
    const uint32_t lr = uint32_t(ctx.lr);
    const bool is_yaw = lr == 0x8215D2C4u;
    const bool is_pitch = lr == 0x8215E5D8u;
    if (is_yaw) {
        const float zoom = float(ctx.f[12]);
        const float hip_threshold = ppc_ldf32(base + 0x82001DE8u);
        app::SetAdsActive(zoom > hip_threshold);
    }
    const int32_t v = int32_t(ctx.r[4]);
    if (aarmy::IsMouseCurveActive() && (is_yaw || is_pitch)) {
        float mag = float(v < 0 ? -v : v) / 100.0f;
        float clamped = std::clamp(mag, 0.0f, 1.0f);
        ctx.f[1] = double(clamped);
        float signed_vel = v < 0 ? -clamped : (v > 0 ? clamped : 0.0f);
        app::AccumCameraVelocity(is_yaw ? signed_vel : 0.0f, is_pitch ? signed_vel : 0.0f);
        return;
    }
    __imp__sub_8215CB98(ctx, base);
    if (is_yaw || is_pitch) {
        float mag = float(ctx.f[1]);
        float signed_vel = v < 0 ? -mag : (v > 0 ? mag : 0.0f);
        app::AccumCameraVelocity(is_yaw ? signed_vel : 0.0f, is_pitch ? signed_vel : 0.0f);
    }
}

// Per-pad input update (0x8253FD78): track the active pad index on this thread and run queued console commands.
PPC_FUNC(sub_8253FD78) {
    uint32_t pad_index = uint32_t(ctx.r[5]);
    struct PadScope {
        uint32_t prev;
        explicit PadScope(uint32_t idx) : prev(tl_pad_index) { tl_pad_index = idx; }
        ~PadScope() { tl_pad_index = prev; }
    } scope(pad_index);
    __imp__sub_8253FD78(ctx, base);
    if (pad_index == 0) {
        auto cmds = aarmy::TakePendingConsoleCommands();
        if (!cmds.empty()) {
            const uint32_t console_va = ppc_ld32(base + 0x82A5C230u);
            if (console_va) {
                base[console_va + 0x901Cu] = 1u;
                const uint32_t sp = uint32_t(ctx.r[1]);
                const uint32_t fmt_va = sp - 0x400u;
                const uint32_t arg_va = sp - 0x380u;
                for (const std::string& cmd : cmds) {
                    PPCContext saved = ctx;
                    std::memcpy(base + fmt_va, "%s", 3);
                    const size_t len = std::min<size_t>(cmd.size(), 511);
                    std::memcpy(base + arg_va, cmd.data(), len);
                    base[arg_va + len] = '\0';
                    ctx.r[1] = sp - 0x480u;
                    ctx.r[3] = console_va;
                    ctx.r[4] = 0;
                    ctx.r[5] = fmt_va;
                    ctx.r[6] = arg_va;
                    __imp__sub_821AF230(ctx, base);
                    ctx = saved;
                }
            }
        }
    }
}
