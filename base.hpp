// DriveHUD VI, 2026-12-13. Modified from Suxto/ForzaSpeedoVI v1.0.0 (GPL-3.0-or-later).
// Upstream helpers, telemetry declarations and single dial. Rendering uses
// a shared PARGB surface. Removed the original F7 binding and six-gear simulation.
#define NOMINMAX
#include <atomic>
#include <string>
#include <array>
#include <cassert>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <algorithm>

using namespace Gdiplus;

namespace {

// Verified Xbox Series 1.0.2.1 offsets (read-only + verified ECS telemetry getters)
// Real vehicle telemetry RVAs (velocity, RPM, gear, throttle, brake, handbrake)
// credited to ReVIctory (title_cheats.rs, GPL-3.0-or-later).
constexpr uintptr_t OFF_SIG_CHECK        = 0x030119a0;
constexpr uintptr_t OFF_UI_FRONTEND      = 0x09848c01; // Pause / Map / Frontend
constexpr uintptr_t OFF_USER_PAUSE       = 0x0abbe2e0;
constexpr uintptr_t OFF_MENU_PAUSE       = 0x0abbe2e1;
constexpr uintptr_t OFF_SYS_PAUSE        = 0x07446278;
constexpr uintptr_t OFF_PLAYER_PED       = 0x0ab56e38;
constexpr uintptr_t OFF_PLAYER_VEH       = 0x0ab760c8;
constexpr uintptr_t OFF_ENTITY_TYPE      = 0x30;       // CVehicle == 2
constexpr uintptr_t OFF_ENTITY_FWD       = 0x50;       // float[3]
constexpr uintptr_t OFF_ENTITY_POS       = 0x70;       // float[3]
constexpr uintptr_t OFF_ENTITY_ID        = 0x9c;       // uint32_t ECS entity ID

// Verified 1.0.2.1 read-only telemetry functions (prologues checked at startup)
constexpr uintptr_t RVA_PED_VEH_SEATED   = 0x04dd7510;
constexpr uintptr_t RVA_ECS_DYN_KIND52   = 0x050bb780;
constexpr uintptr_t RVA_ENTITY_GET_VEL   = 0x04e409c0;
constexpr uintptr_t RVA_VEHICLE_PARTS    = 0x050572a0;
constexpr uintptr_t RVA_VEH_TRANSMISSION = 0x05056860;
constexpr uintptr_t RVA_VEH_CONTROLS     = 0x04ec2d10;
constexpr uintptr_t RVA_VEH_GET_THROTTLE = 0x04ec2d60;
constexpr uintptr_t RVA_VEH_GET_BRAKE    = 0x04ec2f00;
constexpr uintptr_t RVA_VEH_IS_HANDBRAKE = 0x04fcf9d0;

struct alignas(16) Vec4f {
    float v[4];
};

using FnEntityToComp = uintptr_t (__stdcall*)(uint32_t);
using FnEntityGetVel = void      (__stdcall*)(uintptr_t, Vec4f*);
using FnCtrlF32      = float     (__stdcall*)(uintptr_t);
using FnCtrlBool     = uint8_t   (__stdcall*)(uintptr_t);

int decode_gear(int cur_idx, int rev_idx, int first_fwd, int top_fwd, int num_fwd, int& max_gear_out) {
    int mg = (first_fwd >= 0 && top_fwd >= first_fwd)
        ? std::clamp(top_fwd - first_fwd + 1, 1, 20)
        : std::clamp(num_fwd, 0, 20);
    max_gear_out = mg;
    if (rev_idx >= 0 && cur_idx == rev_idx) return -1;
    if (first_fwd >= 0 && cur_idx >= first_fwd) return std::clamp(cur_idx - first_fwd + 1, 1, 20);
    return 0;
}

constexpr uint8_t SIG_1021[16] = {
    0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x05, 0x8d,
    0x54, 0xb4, 0x07, 0x48, 0x85, 0xc0, 0x74, 0x26
};

constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;

std::atomic_bool g_running{true};
HMODULE g_module = nullptr;

template <typename T>
bool safe_read(uintptr_t addr, T& out) {
    if (addr < 0x10000) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(addr), &out, sizeof(T), &got) && got == sizeof(T);
}

bool safe_read_bytes(uintptr_t addr, void* out, size_t len) {
    if (addr < 0x10000) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(addr), out, len, &got) && got == len;
}

uintptr_t find_game_base() {
    MEMORY_BASIC_INFORMATION mbi{};
    uintptr_t addr = 0x10000;
    const uintptr_t max_addr = 0x7FFFFFFFFFFFULL;

    while (addr < max_addr && VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi)) == sizeof(mbi)) {
        uintptr_t region_base = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
        uintptr_t next = region_base + mbi.RegionSize;
        if (next <= addr) break;
        addr = next;

        if (mbi.State != MEM_COMMIT) continue;
        if (mbi.Protect == PAGE_NOACCESS || (mbi.Protect & PAGE_GUARD)) continue;

        uintptr_t alloc = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
        if (alloc == region_base) {
            uint16_t mz = 0;
            if (safe_read(alloc, mz) && mz == 0x5A4D) {
                uint8_t sig[16]{};
                if (safe_read_bytes(alloc + OFF_SIG_CHECK, sig, sizeof(sig)) &&
                    std::memcmp(sig, SIG_1021, sizeof(sig)) == 0) {
                    return alloc;
                }
            }
        }
    }
    return 0;
}

bool is_in_play(uintptr_t base) {
    uint8_t fe = 1, up = 1, mp = 1, sp = 1;
    if (!safe_read(base + OFF_UI_FRONTEND, fe) || fe != 0) return false;
    if (!safe_read(base + OFF_USER_PAUSE, up)  || up != 0) return false;
    if (!safe_read(base + OFF_MENU_PAUSE, mp)  || mp != 0) return false;
    if (!safe_read(base + OFF_SYS_PAUSE, sp)   || sp != 0) return false;
    return true;
}

struct FindWinCtx {
    DWORD pid;
    HWND best;
    int best_area;
};

BOOL CALLBACK enum_game_windows(HWND hwnd, LPARAM lp) {
    auto* ctx = reinterpret_cast<FindWinCtx*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;

    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    if (std::wcscmp(cls, L"DriveHUDVI226") == 0) return TRUE;

    RECT r{};
    if (!GetClientRect(hwnd, &r)) return TRUE;
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w < 400 || h < 300) return TRUE;
    int area = w * h;
    if (area > ctx->best_area) {
        ctx->best_area = area;
        ctx->best = hwnd;
    }
    return TRUE;
}

HWND find_game_window() {
    FindWinCtx ctx{ GetCurrentProcessId(), nullptr, 0 };
    EnumWindows(enum_game_windows, reinterpret_cast<LPARAM>(&ctx));
    return ctx.best;
}

inline Color rgba_f(uint8_t r, uint8_t g, uint8_t b, float a) {
    int ia = static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
    return Color(static_cast<BYTE>(ia), r, g, b);
}

// Draw an anti-aliased arc band (ring sector) between startDeg and endDeg (clockwise)
void draw_arc_band(Graphics& g, float cx, float cy, float r_in, float r_out,
                   float start_deg, float sweep_deg, const Color& col) {
    if (sweep_deg <= 0.1f) return;
    float mid_r = 0.5f * (r_in + r_out);
    float thick = r_out - r_in;
    Pen pen(col, thick);
    pen.SetStartCap(LineCapFlat);
    pen.SetEndCap(LineCapFlat);
    g.DrawArc(&pen, cx - mid_r, cy - mid_r, mid_r * 2.0f, mid_r * 2.0f, start_deg, sweep_deg);
}

// Draw outlined TrueType text using GraphicsPath (razor sharp, zero jaggedness)
void draw_outlined_text(Graphics& g, const FontFamily& fam, INT style, float em_size,
                        const wchar_t* text, float x, float y,
                        StringAlignment align_h, StringAlignment align_v,
                        const Color& fill_col, const Color& outline_col, float outline_w) {
    StringFormat fmt;
    fmt.SetAlignment(align_h);
    fmt.SetLineAlignment(align_v);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);

    GraphicsPath path(FillModeWinding);
    path.AddString(text, -1, &fam, style, em_size, PointF(x, y), &fmt);

    if (outline_w > 0.0f) {
        Pen pen(outline_col, outline_w * 2.0f);
        pen.SetLineJoin(LineJoinRound);
        g.DrawPath(&pen, &path);
    }
    SolidBrush brush(fill_col);
    g.FillPath(&brush, &path);
}

void draw_rounded_rect(Graphics& g, float x, float y, float w, float h, float r,
                       const Color& fill_col, const Color& stroke_col, float stroke_w) {
    GraphicsPath path;
    float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();

    SolidBrush fill(fill_col);
    g.FillPath(&fill, &path);
    if (stroke_w > 0.0f) {
        Pen pen(stroke_col, stroke_w);
        g.DrawPath(&pen, &path);
    }
}

void render_revi_speedo(Graphics& g,
                        float speed_disp, float rpm_frac, const wchar_t* gear,
                        float throttle, float brake, bool handbrake,
                        bool reversing, bool metric) {
    const wchar_t gear_char = gear[0];

    // Choose crisp built-in Windows modern HUD font (Bahnschrift -> Segoe UI fallback)
    FontFamily fam_ui(L"Bahnschrift");
    FontFamily fam_fallback(L"Segoe UI");
    const FontFamily& fam = (fam_ui.GetLastStatus() == Ok) ? fam_ui : fam_fallback;

    // ReVIctory HUD palette
    const Color hud_outline     = rgba_f(16, 18, 24, 0.95f);
    const Color hud_medallion   = rgba_f(34, 36, 44, 0.92f);
    const Color hud_mint        = rgba_f(104, 240, 212, 1.0f);
    const Color hud_pastel_pink = rgba_f(245, 162, 194, 1.0f);
    const Color hud_hot_pink    = rgba_f(240, 68, 128, 1.0f);
    const Color hud_white       = rgba_f(250, 251, 253, 1.0f);
    const Color hud_white_dim   = rgba_f(220, 224, 234, 0.34f);
    const Color hud_muted       = rgba_f(198, 204, 216, 0.78f);

    // Exact ReVIctory geometry on 226 x 206 logical canvas
    const float cx = 102.0f;
    const float cy = 102.0f;
    const float r_outer    = 84.0f;
    const float r_band_in  = 73.0f;
    const float r_ticks_in = 69.0f;
    const float r_nums     = 57.5f;
    const float r_hub      = 23.0f;

    const float a_start = 130.0f; // bottom-left
    const float a_end   = 356.0f; // right (open bottom-right cutout for speed)
    const float a_span  = a_end - a_start; // 226 deg
    const float redline_frac = 0.84f;
    const float a_red = a_start + a_span * redline_frac;
    const float dial_frac = std::clamp(rpm_frac, 0.0f, 1.0f);
    const float a_cur = a_start + a_span * dial_frac;
    const bool redlining  = dial_frac >= 0.88f;
    const bool shift_warn = dial_frac >= 0.82f;

    // 1. Soft frameless dual-layer dark scrim behind dial (zero box borders)
    {
        SolidBrush scrim1(rgba_f(14, 16, 22, 0.28f));
        float r1 = r_outer + 8.0f;
        g.FillEllipse(&scrim1, cx - r1, cy - r1, r1 * 2.0f, r1 * 2.0f);

        SolidBrush scrim2(rgba_f(14, 16, 22, 0.38f));
        float r2 = r_outer - 2.0f;
        g.FillEllipse(&scrim2, cx - r2, cy - r2, r2 * 2.0f, r2 * 2.0f);
    }

    // 2. Tachometer arc track + Vice Hot Pink redline zone + live sweep fill
    draw_arc_band(g, cx, cy, r_band_in, r_outer, a_start, a_red - a_start, rgba_f(32, 34, 42, 0.76f));
    draw_arc_band(g, cx, cy, r_band_in, r_outer, a_red, a_end - a_red,
                  redlining ? hud_hot_pink : rgba_f(240, 68, 128, 0.58f));

    if (dial_frac > 0.005f) {
        float sweep_norm_end = std::min(a_cur, a_red);
        if (sweep_norm_end > a_start) {
            float a_mid = a_start + (a_red - a_start) * 0.65f;
            float seg1 = std::min(sweep_norm_end, a_mid);
            draw_arc_band(g, cx, cy, r_band_in + 1.0f, r_outer - 1.0f, a_start, seg1 - a_start,
                          rgba_f(232, 238, 244, 0.88f));
            if (sweep_norm_end > a_mid) {
                draw_arc_band(g, cx, cy, r_band_in + 1.0f, r_outer - 1.0f, a_mid, sweep_norm_end - a_mid, hud_mint);
            }
        }
        if (a_cur > a_red) {
            draw_arc_band(g, cx, cy, r_band_in + 1.0f, r_outer - 1.0f, a_red, a_cur - a_red, hud_hot_pink);
        }
    }

    // 3. Major & minor tick marks (0..8, 16 steps) + outlined RPM numbers
    for (int step = 0; step <= 16; ++step) {
        bool is_major = (step % 2 == 0);
        float frac = step / 16.0f;
        float ang = (a_start + a_span * frac) * DEG2RAD;
        float ca = std::cos(ang);
        float sa = std::sin(ang);
        bool in_red = frac >= redline_frac - 0.001f;
        bool lit = frac <= dial_frac + 0.005f;

        float t_in  = is_major ? r_ticks_in : (r_band_in - 1.0f);
        float t_out = r_outer;
        float t_w   = is_major ? 2.0f : 1.1f;
        Color t_col = in_red ? hud_hot_pink : (lit ? hud_white : rgba_f(200, 206, 218, 0.55f));
        Pen tick_pen(t_col, t_w);
        g.DrawLine(&tick_pen, cx + ca * t_in, cy + sa * t_in, cx + ca * t_out, cy + sa * t_out);

        if (is_major) {
            wchar_t num_buf[4];
            std::swprintf(num_buf, 4, L"%d", step / 2);
            Color num_col = in_red ? hud_hot_pink : (lit ? hud_white : hud_muted);
            draw_outlined_text(g, fam, FontStyleBold, 11.5f, num_buf,
                               cx + ca * r_nums, cy + sa * r_nums,
                               StringAlignmentCenter, StringAlignmentCenter,
                               num_col, rgba_f(12, 14, 18, 0.85f), 1.0f);
        }
    }

    // 4. Tapered glowing RPM needle with dark drop shadow
    {
        float ang = a_cur * DEG2RAD;
        float ca = std::cos(ang);
        float sa = std::sin(ang);
        float nx = -sa;
        float ny = ca;
        float r_base = r_ticks_in - 2.f;
        float r_tip  = r_outer + 2.5f;
        float w_base = 3.1f;
        float w_tip  = 0.4f;

        auto draw_needle = [&](float dx, float dy, float inf, const Color& col) {
            float wb = w_base + inf;
            float wt = w_tip + inf * 0.5f;
            PointF pts[4] = {
                PointF(cx + ca * r_base + nx * wb + dx, cy + sa * r_base + ny * wb + dy),
                PointF(cx + ca * r_tip  + nx * wt + dx, cy + sa * r_tip  + ny * wt + dy),
                PointF(cx + ca * r_tip  - nx * wt + dx, cy + sa * r_tip  - ny * wt + dy),
                PointF(cx + ca * r_base - nx * wb + dx, cy + sa * r_base - ny * wb + dy),
            };
            SolidBrush b(col);
            g.FillPolygon(&b, pts, 4);
        };
        draw_needle(0.0f, 1.5f, 0.9f, rgba_f(10, 12, 16, 0.85f));
        draw_needle(0.0f, 0.0f, 0.0f, redlining ? hud_pastel_pink : hud_white);
    }

    // 5. Curved Throttle (right, Vice Mint) & Brake (left, Vice Hot Pink) micro-arcs
    {
        float r_ped = r_hub + 5.5f;
        Pen trk_pen(rgba_f(34, 36, 44, 0.55f), 2.5f);
        g.DrawArc(&trk_pen, cx - r_ped, cy - r_ped, r_ped * 2.0f, r_ped * 2.0f, -58.0f, 116.0f);
        g.DrawArc(&trk_pen, cx - r_ped, cy - r_ped, r_ped * 2.0f, r_ped * 2.0f, 122.0f, 116.0f);

        if (throttle > 0.01f) {
            float sw = 116.0f * std::clamp(throttle, 0.0f, 1.0f);
            Pen t_pen(hud_mint, 2.8f);
            g.DrawArc(&t_pen, cx - r_ped, cy - r_ped, r_ped * 2.0f, r_ped * 2.0f, 58.0f - sw, sw);
        }
        if (brake > 0.01f) {
            float sw = 116.0f * std::clamp(brake, 0.0f, 1.0f);
            Pen b_pen(hud_hot_pink, 2.8f);
            g.DrawArc(&b_pen, cx - r_ped, cy - r_ped, r_ped * 2.0f, r_ped * 2.0f, 122.0f, sw);
        }
    }

    // 6. Center Circular Gear Medallion
    {
        Color ring_col = (reversing || redlining) ? hud_hot_pink : (shift_warn ? hud_pastel_pink : hud_mint);
        SolidBrush halo(rgba_f(14, 16, 22, 0.85f));
        float rh = r_hub + 2.5f;
        g.FillEllipse(&halo, cx - rh, cy - rh, rh * 2.0f, rh * 2.0f);

        SolidBrush disc(hud_medallion);
        g.FillEllipse(&disc, cx - r_hub, cy - r_hub, r_hub * 2.0f, r_hub * 2.0f);

        Pen out_p(hud_outline, 2.0f);
        g.DrawEllipse(&out_p, cx - r_hub, cy - r_hub, r_hub * 2.0f, r_hub * 2.0f);

        Pen in_p(ring_col, 2.0f);
        float ri = r_hub - 4.0f;
        g.DrawEllipse(&in_p, cx - ri, cy - ri, ri * 2.0f, ri * 2.0f);


        Color g_col = (gear_char == 'P' || gear_char == 'N') ? hud_muted : ring_col;
        draw_outlined_text(g, fam, FontStyleBold, gear[1] ? 17.0f : 21.0f, gear, cx, cy + 0.5f,
                           StringAlignmentCenter, StringAlignmentCenter, g_col, hud_outline, 1.2f);
    }

    // 7. Compact HB & BRK pill badges on the left side of the dial
    auto draw_badge = [&](float bx, float by, const wchar_t* label, bool active, const Color& active_col) {
        float bw = 24.0f, bh = 12.5f;
        Color fill = active
            ? Color(static_cast<BYTE>(75), active_col.GetR(), active_col.GetG(), active_col.GetB())
            : rgba_f(22, 24, 30, 0.52f);
        Color stroke = active ? active_col : rgba_f(160, 168, 182, 0.32f);
        Color tcol   = active ? active_col : rgba_f(168, 176, 190, 0.42f);
        draw_rounded_rect(g, bx - bw * 0.5f, by - bh * 0.5f, bw, bh, 3.0f, fill, stroke, 1.0f);
        draw_outlined_text(g, fam, FontStyleBold, 7.8f, label, bx, by + 0.3f,
                           StringAlignmentCenter, StringAlignmentCenter, tcol, Color(0, 0, 0, 0), 0.0f);
    };
    draw_badge(cx - 42.5f, cy - 7.5f, L"HB",  handbrake, hud_hot_pink);
    draw_badge(cx - 42.5f, cy + 8.5f, L"BRK", brake > 0.08f, hud_pastel_pink);

    // 8. Big Bold 3-digit Fixed-Width Digital Speed Readout in bottom-right cutout
    const float canvas_w = 226.0f;
    const wchar_t* unit_str = reversing ? (metric ? L"REV · KM/H" : L"REV · MPH") : (metric ? L"KM/H" : L"MPH");
    draw_outlined_text(g, fam, FontStyleBold, 11.5f, unit_str,
                       canvas_w - 10.0f, cy + 12.0f,
                       StringAlignmentFar, StringAlignmentCenter,
                       reversing ? hud_hot_pink : hud_muted, hud_outline, 1.0f);

    int spd_int = static_cast<int>(std::round(speed_disp));
    if (spd_int>=1000){
        draw_outlined_text(g,fam,FontStyleBold,33.f,std::to_wstring(spd_int).c_str(),canvas_w-10,cy+49.f,
                           StringAlignmentFar,StringAlignmentCenter,hud_white,hud_outline,1.9f);
        return;
    }
    int d[3] = { (spd_int / 100) % 10, (spd_int / 10) % 10, spd_int % 10 };
    bool active_d[3] = { spd_int >= 100, spd_int >= 10, true };
    const float digit_step = 28.0f;
    const float base_x = canvas_w - 22.0f;
    const float speed_y = cy + 49.0f;
    for (int i = 0; i < 3; ++i) {
        float x = base_x - (2 - i) * digit_step;
        wchar_t dbuf[2] = { static_cast<wchar_t>(L'0' + d[i]), 0 };
        Color col = active_d[i] ? hud_white : hud_white_dim;
        Color out = active_d[i] ? hud_outline : rgba_f(14, 16, 22, 0.42f);
        draw_outlined_text(g, fam, FontStyleBold, 44.0f, dbuf, x, speed_y,
                           StringAlignmentCenter, StringAlignmentCenter, col, out, 1.9f);
    }


}


} // namespace

