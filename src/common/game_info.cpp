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
        const app::Settings& cfg = app::Get();
        const bool need_pre_hud = cfg.motion_blur || (cfg.dof && app::IsAdsActive());
        if ((!hdr_active_ && !need_pre_hud) || !s.ps || !s.fetch) return;
        uint32_t target_fmt = (s.Reg(gpu::kRbColorInfo) >> 16) & 0xF;
        uint32_t target_w = std::max(s.Reg(gpu::kRbSurfaceInfo) & 0x3FFF, s.tiled_width);
        if (target_fmt != 0 || target_w < guest_w_) return;
        const gpu::ShaderInfo* ps_info = gpu::GetShaderInfo(s.ps);
        if (!ps_info) return;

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

    void EndDraw() override { t_draw_kind = DrawKind::None; }

    bool NeedsSampled() const override { return hdr_active_ && t_draw_kind != DrawKind::None; }
    bool NeedsConstants() const override { return hdr_active_ && t_draw_kind != DrawKind::None; }
    bool PreHudPostProcess() const override {
        const app::Settings& cfg = app::Get();
        return t_draw_kind == DrawKind::BlitSaturate && (cfg.motion_blur || (cfg.dof && app::IsAdsActive()));
    }

    void Sampled(const xenos::TextureFetch& t, bool resolve, uint8_t, uint8_t& flags) override {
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
