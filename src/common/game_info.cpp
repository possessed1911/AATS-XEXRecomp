#include <algorithm>
#include <cstring>
#include <memory>

#include "app/app.h"
#include "common/input.h"
#include "common/menu.h"
#include "gpu/ext.h"

namespace {
auto& g_in = aarmy::GetInputSettings();

constexpr uint8_t kTexFlagHdrScene = 1;
constexpr uint8_t kTexFlagHdrLum = 2;
constexpr uint8_t kTexFlagHdrBlitSat = 4;
constexpr uint8_t kTexFlagShadowMap = 8;

uint32_t Be32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return __builtin_bswap32(v);
}

void ReadFetch(const gpu::State& s, uint32_t index, uint32_t out[6]) {
    for (uint32_t k = 0; k < 6; k++) out[k] = Be32(s.fetch + (index * 6 + k) * 4);
}

class AatsShaderHooks final : public gpu::ShaderHooks {
public:
    std::string Globals() const override {
        return "static float3 g_aats_hdr_scene = 0;\n"
               "static float g_aats_hdr_lum = 1;\n"
               "static bool g_aats_has_hdr_scene = false;\n"
               "static float4 g_aats_pass_col = 0;\n"
               "static bool g_aats_has_pass_col = false;\n";
    }

    std::string Helpers() const override {
        return "static const float3 kAatsPcfTaps[32] = {\n"
               "    float3(-0.159645,  0.146248, 0.981250),\n"
               "    float3( 0.349802, -0.222516, 0.931250),\n"
               "    float3( 0.179414,  0.572001, 0.856250),\n"
               "    float3(-0.089440, -0.690200, 0.806250),\n"
               "    float3(-0.738878,  0.030555, 0.781250),\n"
               "    float3( 0.812360,  0.109302, 0.731250),\n"
               "    float3(-0.357888,  0.855156, 0.656250),\n"
               "    float3( 0.536596, -0.834530, 0.606250),\n"
               "    float3( 0.125000,  0.000000, 0.993750),\n"
               "    float3( 0.024436, -0.278438, 0.968750),\n"
               "    float3( 0.201222,  0.262459, 0.956250),\n"
               "    float3(-0.369268, -0.065318, 0.943750),\n"
               "    float3(-0.117002,  0.435242, 0.918750),\n"
               "    float3(-0.223136, -0.429634, 0.906250),\n"
               "    float3( 0.484115,  0.176798, 0.893750),\n"
               "    float3(-0.503641,  0.207896, 0.881250),\n"
               "    float3( 0.242788, -0.518824, 0.868750),\n"
               "    float3(-0.540757, -0.313380, 0.843750),\n"
               "    float3( 0.634370, -0.139464, 0.831250),\n"
               "    float3(-0.387146,  0.550675, 0.818750),\n"
               "    float3( 0.549072,  0.462758, 0.793750),\n"
               "    float3( 0.538955, -0.536332, 0.768750),\n"
               "    float3(-0.036058,  0.779792, 0.756250),\n"
               "    float3(-0.512818, -0.614527, 0.743750),\n"
               "    float3(-0.688311,  0.478909, 0.718750),\n"
               "    float3( 0.188086, -0.836061, 0.706250),\n"
               "    float3( 0.435033,  0.759191, 0.693750),\n"
               "    float3(-0.850448, -0.271316, 0.681250),\n"
               "    float3( 0.826102, -0.381680, 0.668750),\n"
               "    float3(-0.319407, -0.888034, 0.643750),\n"
               "    float3( 0.849909,  0.446688, 0.631250),\n"
               "    float3(-0.944035,  0.248845, 0.618750),\n"
               "};\n"
               "float4 AatsShadowPcf(Texture2DArray<float4> tex, SamplerState smp, float3 tc, float ref_z, bool flipped, float2 px) {\n"
               "    float3 sz;\n"
               "    tex.GetDimensions(sz.x, sz.y, sz.z);\n"
               "    float slice = floor(tc.z * sz.z);\n"
               "    float3 dpdx = float3(ddx_fine(tc.x), ddx_fine(tc.y), ddx_fine(ref_z));\n"
               "    float3 dpdy = float3(ddy_fine(tc.x), ddy_fine(tc.y), ddy_fine(ref_z));\n"
               "    float det = dpdx.x * dpdy.y - dpdx.y * dpdy.x;\n"
               "    float2 dz_duv = abs(det) > 1e-10\n"
               "        ? float2(dpdy.y * dpdx.z - dpdx.y * dpdy.z, dpdx.x * dpdy.z - dpdy.x * dpdx.z) / det\n"
               "        : float2(0.0, 0.0);\n"
               "    float ign = frac(52.9829189 * frac(dot(floor(px), float2(0.06711056, 0.00583715))));\n"
               "    float s, c;\n"
               "    sincos(ign * 6.2831853, s, c);\n"
               "    float2 radius = 2.75 / sz.xy;\n"
               "    float2 rx = float2(c, s) * radius;\n"
               "    float2 ry = float2(-s, c) * radius;\n"
               "    float hits = 0.0;\n"
               "    float acc = 0.0;\n"
               "    [unroll] for (uint k = 0; k < 8; k++) {\n"
               "        float3 t = kAatsPcfTaps[k];\n"
               "        float2 off = rx * t.x + ry * t.y;\n"
               "        float d = tex.SampleLevel(smp, float3(tc.xy + off, slice), 0).x;\n"
               "        float tap_z = ref_z + clamp(dot(off, dz_duv), -0.005, 0.005);\n"
               "        float lit = flipped ? (d > tap_z ? 1.0 : 0.0) : (tap_z > d ? 1.0 : 0.0);\n"
               "        hits += lit;\n"
               "        acc += lit * t.z;\n"
               "    }\n"
               "    float v = hits * 0.125;\n"
               "    [branch] if (hits > 0.0 && hits < 8.0) {\n"
               "        [unroll] for (uint k = 8; k < 32; k++) {\n"
               "            float3 t = kAatsPcfTaps[k];\n"
               "            float2 off = rx * t.x + ry * t.y;\n"
               "            float d = tex.SampleLevel(smp, float3(tc.xy + off, slice), 0).x;\n"
               "            float tap_z = ref_z + clamp(dot(off, dz_duv), -0.005, 0.005);\n"
               "            acc += flipped ? (d > tap_z ? t.z : 0.0) : (tap_z > d ? t.z : 0.0);\n"
               "        }\n"
               "        v = acc * 0.0390625;\n"
               "    }\n"
               "    return float4(v, v, v, v);\n"
               "}\n";
    }

    std::string Compare(const gpu::CompareSite& site) const override {
        if (site.flags != kTexFlagShadowMap || !site.stacked) return {};
        return "AatsShadowPcf(t" + std::to_string(site.texture) + ", " + site.sampler + ", " + site.coords + ", " +
               site.value + ", " + (site.flipped ? "true" : "false") + ", g_pixel)";
    }

    std::string Fetched(uint32_t, uint8_t flags) const override {
        if (flags == kTexFlagHdrScene) return "g_aats_hdr_scene = ft.rgb; g_aats_has_hdr_scene = true;";
        if (flags == kTexFlagHdrLum) return "g_aats_hdr_lum = ft.x;";
        if (flags == kTexFlagHdrBlitSat) return "g_aats_pass_col = ft; g_aats_has_pass_col = true;";
        return {};
    }

    std::string Output() const override {
        return "    if (g_aats_has_hdr_scene && g_ext.x > 0.5) {\n"
               "        float hdr_scale = min(c[10].x / (g_aats_hdr_lum + 0.0001), c[10].w);\n"
               "        float3 exposed = max(g_aats_hdr_scene, 0.0) * hdr_scale;\n"
               "        float3 unclipped = exposed / max(c[11].x, 1e-4);\n"
               "        float3 excess = max(unclipped - 1.0, 0.0);\n"
               "        if (BoolConst(128)) {\n"
               "            float ex_luma = dot(excess, float3(0.299, 0.587, 0.114));\n"
               "            excess = lerp(excess, ex_luma.xxx, c[12].z);\n"
               "        }\n"
               "        oC[0].rgb = max(oC[0].rgb, 0.0) + excess * saturate(oC[0].rgb);\n"
               "    }\n"
               "    if (g_aats_has_pass_col && g_ext.x > 0.5) {\n"
               "        oC[0] = float4(max(g_aats_pass_col.rgb, 0.0), saturate(g_aats_pass_col.a));\n"
               "    }\n";
    }
};

enum class DrawKind { None, FinalBlit, BlitSaturate };
thread_local DrawKind t_draw_kind = DrawKind::None;
thread_local bool t_has_3d_tex = false;

class AatsGpuExtension final : public gpu::Extension {
public:
    const gpu::ShaderHooks* Shaders() const override { return &shader_hooks_; }

    bool Settings() override {
        bool active = app::GetHdrInfo().active;
        if (active == hdr_active_) return false;
        hdr_active_ = active;
        return true;
    }

    void Reset(gpu::Context& ctx) override {
        ctx.GuestSize(guest_w_, guest_h_);
        hdr_active_ = app::GetHdrInfo().active;
    }

    void MakeTarget(const gpu::Surface& sf, bool depth, uint32_t gw, uint32_t gh, float& scale,
                    DXGI_FORMAT& fmt) override {
        if (!depth && sf.format == 14 && gw <= 80 && gh <= 64) scale = 1.0f;
        if (!depth && hdr_active_ && sf.format == 0 && gw >= guest_w_ && gh >= guest_h_) {
            fmt = DXGI_FORMAT_R16G16B16A16_FLOAT;
        }
    }

    bool RequiresD3D12() const override { return false; }
    bool SupportsDrawBatch() const override { return true; }
    bool RemapsSamples() const override { return false; }

    void BeginDraw(const gpu::State& s) override {
        t_draw_kind = DrawKind::None;
        t_has_3d_tex = false;
        if (!s.ps || !s.fetch) return;
        const gpu::ShaderInfo* ps_info = gpu::GetShaderInfo(s.ps);
        if (!ps_info) return;
        for (const gpu::TextureBinding& b : ps_info->textures) {
            if (b.dimension == uint8_t(xenos::Dimension::D3)) {
                t_has_3d_tex = true;
                break;
            }
        }
        const app::Settings& cfg = app::Get();
        const bool need_pre_hud = cfg.motion_blur || (cfg.dof && app::IsAdsActive());
        if (!hdr_active_ && !need_pre_hud) return;
        uint32_t target_fmt = (s.Reg(gpu::kRbColorInfo) >> 16) & 0xF;
        uint32_t target_w = std::max(s.Reg(gpu::kRbSurfaceInfo) & 0x3FFF, s.tiled_width);
        if (target_fmt != 0 || target_w < guest_w_) return;

        if (hdr_active_) {
            bool has_0 = false, has_1 = false, has_10 = false, has_11 = false, has_5 = false;
            for (const gpu::TextureBinding& b : ps_info->textures) {
                if (b.fetch == 0) has_0 = true;
                else if (b.fetch == 1) has_1 = true;
                else if (b.fetch == 5) has_5 = true;
                else if (b.fetch == 10) has_10 = true;
                else if (b.fetch == 11) has_11 = true;
            }
            if (has_0 && has_1 && has_10 && has_11 && !has_5) {
                uint32_t f0[6], f10[6];
                ReadFetch(s, 0, f0);
                ReadFetch(s, 10, f10);
                xenos::TextureFetch t0 = xenos::DecodeTextureFetch(f0);
                xenos::TextureFetch t10 = xenos::DecodeTextureFetch(f10);
                if (t0.format == xenos::TexFormat::k_16_16_16_16_EXPAND && t0.width >= guest_w_ &&
                    t0.height >= guest_h_ && t10.format == xenos::TexFormat::k_32_FLOAT && t10.width == 1 &&
                    t10.height == 1) {
                    t_draw_kind = DrawKind::FinalBlit;
                    return;
                }
            }
        }

        if (ps_info->textures.size() == 1 && ps_info->textures[0].fetch == 0 &&
            ps_info->constants[0] == 0 && ps_info->constants[1] == 0 &&
            (s.Reg(gpu::kRbBlendControl0) & 0x1FFF1FFF) == 0x00010001) {
            uint32_t f0[6];
            ReadFetch(s, 0, f0);
            xenos::TextureFetch t0 = xenos::DecodeTextureFetch(f0);
            if (t0.format == xenos::TexFormat::k_8_8_8_8 && t0.width >= guest_w_ && t0.height >= guest_h_) {
                t_draw_kind = DrawKind::BlitSaturate;
            }
        }
    }

    void EndDraw() override {
        t_draw_kind = DrawKind::None;
        t_has_3d_tex = false;
    }

    bool NeedsSampled() const override { return t_has_3d_tex || (hdr_active_ && t_draw_kind != DrawKind::None); }
    bool NeedsConstants() const override { return hdr_active_ && t_draw_kind != DrawKind::None; }
    bool PreHudPostProcess() const override {
        const app::Settings& cfg = app::Get();
        return t_draw_kind == DrawKind::BlitSaturate && (cfg.motion_blur || (cfg.dof && app::IsAdsActive()));
    }

    void Sampled(const xenos::TextureFetch& t, bool resolve, uint8_t, uint8_t& flags) override {
        if (resolve && t.dimension == xenos::Dimension::D2 && t.depth > 1 &&
            (t.format == xenos::TexFormat::k_24_8 || t.format == xenos::TexFormat::k_24_8_FLOAT ||
             t.format == xenos::TexFormat::k_32_FLOAT)) {
            flags = kTexFlagShadowMap;
            return;
        }
        if (t_draw_kind == DrawKind::FinalBlit) {
            if (resolve && t.format == xenos::TexFormat::k_16_16_16_16_EXPAND && t.width >= guest_w_ &&
                t.height >= guest_h_) {
                flags = kTexFlagHdrScene;
            } else if (resolve && t.format == xenos::TexFormat::k_32_FLOAT && t.width == 1 && t.height == 1) {
                flags = kTexFlagHdrLum;
            }
        } else if (t_draw_kind == DrawKind::BlitSaturate) {
            if (resolve && t.format == xenos::TexFormat::k_8_8_8_8 && t.width >= guest_w_ && t.height >= guest_h_) {
                flags = kTexFlagHdrBlitSat;
            }
        }
    }

    void Constants(float (*)[4], float* ext, const gpu::Target*, uint32_t) override {
        const app::Settings& s = app::Get();
        ext[0] = (hdr_active_ && t_draw_kind != DrawKind::None) ? 1.0f : 0.0f;
        ext[1] = std::max(float(s.hdr_peak_nits) / std::max(float(s.hdr_paper_white), 1.0f), 1.0f);
    }

private:
    AatsShaderHooks shader_hooks_;
    bool hdr_active_ = false;
    uint32_t guest_w_ = 1280;
    uint32_t guest_h_ = 720;
};

void GameInit() { gpu::SetExtension(std::make_unique<AatsGpuExtension>()); }
}  // namespace

// America's Army: True Soldiers (Title ID 0x55530808, Media ID 0x0C63826B)
// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"America's Army: True Soldiers",  // window and splash
    .short_title = L"AA: True Soldiers",        // message boxes
    .name = L"AArmy",                           // window classes, crash dumps, handover event
    .log = "aarmy",                             // log file prefix
    .settings = "settings.toml",                // settings file beside the exe
    .splash = L"splash",                        // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xex with its folders beside it.",
    .images = {{"default.xex", "aa_ts"}},       // each recompiled xex and its exe, for title launches
    .options = {
        {"mouse_sensitivity", nullptr, &g_in.mouse_sensitivity},
        {"mouse_ads_sensitivity", nullptr, &g_in.mouse_ads_sensitivity},
        {"mouse_deadzone", nullptr, &g_in.mouse_deadzone},
        {"mouse_invert_y", &g_in.mouse_invert_y, nullptr},
        {"mouse_capture", &g_in.mouse_capture, nullptr},
    },
    .load = nullptr,                            // reads more from the settings file's toml::table
    .save = nullptr,                            // writes more into it
    .init = GameInit,                           // after the settings load, before the window and boot
    .loaded = aarmy::ImageLoaded,               // image in memory, before its entry point runs
    .window = aarmy::WindowUp,                  // the game window is up
    .message = aarmy::HandleMessage,            // window messages first; true takes one
    .ui = aarmy::DrawUi,                        // ImGui drawing each frame
    .pad = aarmy::GamePad,                      // changes a polled pad
    .rumble = nullptr,                          // changes a rumble before it is set
    .talk_key = aarmy::TalkKey,                 // push-to-talk key state
    .compiler_colours = {},                     // first start compiler window, 0xFFRRGGBB as the F10 menu; 0 the default
};
