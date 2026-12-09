// CarControls.asi - GTA V PC driving controls + extra GTA VI vehicle features (Xbox Series 1.0.2.1).
// Driver seat of land/sea vehicles (cars, bikes, boats) only; on-foot, passengers, and aircraft remain untouched.
// Always active while driving (no toggle hotkey).

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

// Build 1.0.2.1 constants (verified against game_scarlett_master.exe)
#define BUILD_STAMP               0x6AF783D4u
#define BUILD_IMAGE_SIZE          0x0B06D000u

#define RVA_SET_LEFT_STICK_CALL   0x007A4671ull
#define RVA_SET_LEFT_STICK_TARGET 0x001FEC90ull

#define RVA_UI_FRONTEND_ACTIVE    0x09848C01ull
#define RVA_USER_PAUSE            0x0ABBE2E0ull
#define RVA_MENU_PAUSE            0x0ABBE2E1ull
#define RVA_SYS_PAUSE             0x07446278ull
#define RVA_EXTRA_PAUSE           0x07453ED0ull
#define RVA_LOCAL_PLAYER          0x0AB56E38ull

#define RVA_UI_HUD_MGR            0x0999ABD8ull
#define RVA_HUD_STD_STATE_VFN     0x04DF8430ull
#define HUD_QUICK_SELECT          0x2C790E9Cu
#define HUD_PAUSE_MENU            0x01C46AD2u
#define HUD_SHOP_MENU             0x4CE02008u

#define RVA_PED_COMP_STRIDE       0x0ABBEECCull
#define RVA_PED_COMP_MAP          0x0ABBEED8ull
#define RVA_PED_COMP_POOLS        0x0ABBEEE8ull
#define RVA_PED_POOL              0x0ABB6918ull
#define RVA_ENTITY_POOL_PED       0x0ABBE7D8ull
#define RVA_GLOBAL_COMP_REGISTRY  0x0ABBF3B0ull
#define GLOBAL_COMP_REG_STRIDE    0x238ull
#define VEH_SEAT_COMP_SLOT_OFF    0x77ull

#define PED_COMP_VEH_ALT          0x46u
#define PED_COMP_VEHICLE          0x47u
#define PED_IN_VEHICLE_BIT        0x20u
#define ENTITY_TYPE_VEHICLE       2u
#define ENTITY_TYPE_PED           3u
#define INVALID_HANDLE_IDX        0x0001FFFFu
#define MODEL_TYPE_MASK           0x07u
#define MODEL_TYPE_VEHICLE        5u
#define VEH_MODEL_TYPE_OFF        0x1DCull
#define VEH_TYPE_AIRCRAFT_MASK    0x62u // bits 1 (plane), 5 (helicopter), 6 (blimp)

// ioPad state layout (verified in 0x1407A4327..0x1407A468E & 0x14439EEB0)
#define PAD_BTN_MASK_0            0x0030ull
#define PAD_ANALOG_BASE           0x0048ull
#define PAD_RIGHT_Y_NEG           0x04A4ull
#define PAD_BTN_MASK_1            0x04A8ull

#define IDX_LT                    0u
#define IDX_RT                    1u
#define IDX_LB                    2u
#define IDX_RB                    3u
#define IDX_Y                     4u
#define IDX_B                     5u
#define IDX_A                     6u
#define IDX_X                     7u
#define IDX_VIEW                  8u
#define IDX_LS                    9u
#define IDX_RS                    10u
#define IDX_MENU                  11u
#define IDX_DPAD_UP               12u
#define IDX_DPAD_RIGHT            13u
#define IDX_DPAD_DOWN             14u
#define IDX_DPAD_LEFT             15u

#define PULSE_MS                  95u
#define T_MACRO_TOTAL_MS          240u
#define N_MACRO_TOTAL_MS          225u
#define K_STICK_START_MS          260u
#define K_STICK_END_MS            460u

typedef void (*SetLeftStickFn)(uint64_t pad, float lx, float neg_ly);
typedef void* (*GetGameBaseFn)(void);

static const uint8_t k_call_sig[13] = {
    0xC5, 0xFA, 0x10, 0x96, 0x9C, 0x04, 0x00, 0x00,
    0xE8, 0x1A, 0xA6, 0xA5, 0xFF
};

static const uint8_t k_target_sig[7] = {
    0x56, 0x48, 0x83, 0xEC, 0x60, 0xC5, 0x78
};

static volatile LONG g_started = 0;
static volatile LONG g_stop_thread = 0;

static uint64_t g_base = 0;
static SetLeftStickFn g_orig = NULL;
static uint8_t* g_stub = NULL;
static int32_t g_orig_rel = 0;
static bool g_patched = false;
static HMODULE g_self = NULL;

// Edge & macro state (updated exclusively inside the game input hook / reset)
static uint8_t   g_was_driving       = 0;
static uint8_t   g_h_prev            = 0;
static uint8_t   g_z_prev            = 0;
static uint8_t   g_b_prev            = 0;
static uint8_t   g_dot_prev          = 0;
static uint8_t   g_comma_prev        = 0;
static uint8_t   g_t_prev            = 0;
static uint8_t   g_n_prev            = 0;
static uint8_t   g_k_prev            = 0;

static ULONGLONG g_h_pulse_until     = 0;
static ULONGLONG g_z_pulse_until     = 0;
static ULONGLONG g_b_pulse_until     = 0;
static ULONGLONG g_dot_pulse_until   = 0;
static ULONGLONG g_comma_pulse_until = 0;
static ULONGLONG g_t_macro_start     = 0;
static uint8_t   g_t_macro_active    = 0;
static ULONGLONG g_n_macro_start     = 0;
static uint8_t   g_n_macro_active    = 0;
static ULONGLONG g_k_hold_start      = 0;

static void write_log(const char* msg) {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH - 20) return;
    wchar_t* slash = path + n;
    while (slash > path && *slash != L'\\' && *slash != L'/') --slash;
    if (*slash == L'\\' || *slash == L'/') ++slash;
    lstrcpyW(slash, L"CarControls.log");

    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char buf[512];
    int len = wsprintfA(buf, "[%02u:%02u:%02u] %s\r\n", st.wHour, st.wMinute, st.wSecond, msg);
    if (len > 0) {
        DWORD written = 0;
        WriteFile(h, buf, (DWORD)len, &written, NULL);
    }
    CloseHandle(h);
}

static inline bool ptr_ok(uint64_t at) {
    return at >= 0x10000ull && (at >> 47) == 0 && (at & 3ull) == 0;
}

static inline bool ptr_ok_u16(uint64_t at) {
    return at >= 0x10000ull && (at >> 47) == 0 && (at & 1ull) == 0;
}

static inline uint8_t rd_u8(uint64_t addr) {
    return *(const volatile uint8_t*)(uintptr_t)addr;
}

static inline uint16_t rd_u16(uint64_t addr) {
    uint16_t v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline uint32_t rd_u32(uint64_t addr) {
    uint32_t v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline uint64_t rd_u64(uint64_t addr) {
    uint64_t v;
    memcpy(&v, (const void*)(uintptr_t)addr, sizeof(v));
    return v;
}

static inline void wr_u32(uint64_t addr, uint32_t v) {
    memcpy((void*)(uintptr_t)addr, &v, sizeof(v));
}

static inline void wr_f32(uint64_t addr, float v) {
    memcpy((void*)(uintptr_t)addr, &v, sizeof(v));
}

static inline bool key_down(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static inline int pad_get_btn(uint64_t pad, uint32_t idx) {
    uint32_t mask = rd_u32(pad + PAD_BTN_MASK_1);
    return (mask & (1u << idx)) != 0;
}

static inline void pad_set_btn(uint64_t pad, uint32_t idx, int down) {
    uint32_t bit = 1u << idx;
    uint32_t m0 = rd_u32(pad + PAD_BTN_MASK_0);
    uint32_t m1 = rd_u32(pad + PAD_BTN_MASK_1);
    if (down) {
        m0 |= bit;
        m1 |= bit;
    } else {
        m0 &= ~bit;
        m1 &= ~bit;
    }
    wr_u32(pad + PAD_BTN_MASK_0, m0);
    wr_u32(pad + PAD_BTN_MASK_1, m1);
    wr_f32(pad + PAD_ANALOG_BASE + (uint64_t)idx * 4ull, down ? 1.0f : 0.0f);
}

static bool hud_comp_visible(uint64_t base, uint64_t entries, size_t count, uint32_t hash) {
    size_t lo = 0;
    size_t hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint64_t entry = entries + (uint64_t)mid * 16ull;
        uint32_t entry_hash = rd_u32(entry);
        if (entry_hash < hash) {
            lo = mid + 1;
        } else if (entry_hash > hash) {
            hi = mid;
        } else {
            uint64_t comp = rd_u64(entry + 8ull);
            if (!ptr_ok(comp)) return false;
            uint64_t vtbl = rd_u64(comp);
            if (!ptr_ok(vtbl) || rd_u64(vtbl + 0x28ull) != base + RVA_HUD_STD_STATE_VFN) {
                return false;
            }
            if (rd_u8(comp + 0x3Aull) != 2u || rd_u16(comp + 0x38ull) != 0u) {
                return false;
            }
            uint32_t vis = rd_u32(comp + 0x34ull);
            return (vis & 2u) != 0 || (vis & 1u) == 0;
        }
    }
    return false;
}

static bool hud_table(uint64_t base, uint64_t* out_entries, size_t* out_count) {
    uint64_t mgr = rd_u64(base + RVA_UI_HUD_MGR);
    if (!ptr_ok(mgr)) return false;
    uint64_t entries = rd_u64(mgr + 0x20ull);
    size_t count = (size_t)rd_u16(mgr + 0x28ull);
    if (count < 1 || count > 4096 || !ptr_ok(entries)) return false;
    *out_entries = entries;
    *out_count = count;
    return true;
}

static bool is_menu_or_paused(uint64_t base) {
    if (rd_u8(base + RVA_UI_FRONTEND_ACTIVE) != 0) return true;
    if (rd_u8(base + RVA_USER_PAUSE) != 0) return true;
    if (rd_u8(base + RVA_MENU_PAUSE) != 0) return true;
    if (rd_u8(base + RVA_SYS_PAUSE) != 0) return true;
    if (rd_u64(base + RVA_LOCAL_PLAYER) == 0) return true;

    uint64_t entries = 0;
    size_t count = 0;
    if (hud_table(base, &entries, &count)) {
        if (hud_comp_visible(base, entries, count, HUD_PAUSE_MENU) ||
            hud_comp_visible(base, entries, count, HUD_SHOP_MENU)) {
            return true;
        }
        if (hud_comp_visible(base, entries, count, HUD_QUICK_SELECT)) {
            return false;
        }
    }
    if (rd_u32(base + RVA_EXTRA_PAUSE) != 0) return true;
    return false;
}

static bool is_radial_wheel_active(uint64_t base) {
    if (rd_u8(base + RVA_UI_FRONTEND_ACTIVE) != 0) return false;
    if (rd_u8(base + RVA_USER_PAUSE) != 0) return false;
    if (rd_u8(base + RVA_MENU_PAUSE) != 0) return false;
    if (rd_u8(base + RVA_SYS_PAUSE) != 0) return false;
    if (rd_u64(base + RVA_LOCAL_PLAYER) == 0) return false;

    uint64_t entries = 0;
    size_t count = 0;
    if (hud_table(base, &entries, &count)) {
        if (hud_comp_visible(base, entries, count, HUD_PAUSE_MENU) ||
            hud_comp_visible(base, entries, count, HUD_SHOP_MENU)) {
            return false;
        }
        return hud_comp_visible(base, entries, count, HUD_QUICK_SELECT);
    }
    return false;
}

static uint64_t ecs_slot_ptr(size_t ent_idx, size_t stride, uint64_t map, uint64_t pools, size_t comp_id) {
    if (ent_idx == INVALID_HANDLE_IDX || stride < 1 || stride > 512 || comp_id >= stride ||
        !ptr_ok_u16(map) || !ptr_ok(pools)) {
        return 0;
    }
    uint16_t slot = rd_u16(map + ((uint64_t)ent_idx * (uint64_t)stride + (uint64_t)comp_id) * 2ull);
    if (slot == 0xFFFFu) return 0;

    uint64_t pool_base = rd_u64(pools + (uint64_t)comp_id * 16ull);
    uint64_t elem_size = rd_u64(pools + (uint64_t)comp_id * 16ull + 8ull);
    if (!ptr_ok(pool_base) || elem_size < 1 || elem_size > 0x40000ull) return 0;

    uint64_t comp = pool_base + (uint64_t)slot * elem_size;
    return ptr_ok(comp) ? comp : 0;
}

static uint64_t ped_comp(uint64_t base, uint32_t ped_handle, size_t comp_id) {
    if ((ped_handle & 0x003E0000u) != 0x00060000u) return 0;
    uint32_t stride = rd_u32(base + RVA_PED_COMP_STRIDE);
    uint64_t map = rd_u64(base + RVA_PED_COMP_MAP);
    uint64_t pools = rd_u64(base + RVA_PED_COMP_POOLS);
    return ecs_slot_ptr((size_t)(ped_handle & INVALID_HANDLE_IDX), (size_t)stride, map, pools, comp_id);
}

static uint64_t ped_from_pool_ref(uint64_t base, uint32_t ped_ref) {
    uint32_t idx = ped_ref & INVALID_HANDLE_IDX;
    if (idx == INVALID_HANDLE_IDX) return 0;

    uint64_t pool = rd_u64(base + RVA_PED_POOL);
    if (!ptr_ok(pool)) {
        pool = rd_u64(base + RVA_ENTITY_POOL_PED);
    }
    if (!ptr_ok(pool)) return 0;

    uint64_t storage = rd_u64(pool);
    uint64_t elem_size = (uint64_t)rd_u32(pool + 0x08ull);
    uint64_t flags_ptr = rd_u64(pool + 0x28ull);
    uint32_t occ_mask = rd_u32(pool + 0x30ull);
    if (!ptr_ok(storage) || !ptr_ok(flags_ptr) || occ_mask == 0 || elem_size < 1 || elem_size > 0x40000ull) {
        return 0;
    }

    uint32_t flag = rd_u32(flags_ptr + (uint64_t)idx * 4ull);
    if ((flag & occ_mask) != occ_mask || (flag & 0x07FE0000u) != (ped_ref & 0xFFFE0000u)) {
        return 0;
    }

    uint64_t ped = storage + (uint64_t)idx * elem_size;
    if (!ptr_ok(ped) || rd_u8(ped + 0x30ull) != ENTITY_TYPE_PED) return 0;
    return ped;
}

static uint64_t vehicle_ped_is_in(uint64_t base, uint64_t player, uint32_t ped_handle) {
    if (rd_u8(player + 0x30ull) != ENTITY_TYPE_PED) return 0;

    uint64_t comp47 = ped_comp(base, ped_handle, PED_COMP_VEHICLE);
    if (comp47) {
        uint32_t flags = rd_u32(comp47 + 0x10ull);
        uint64_t veh = rd_u64(comp47 + 0x898ull);
        if ((flags & PED_IN_VEHICLE_BIT) != 0 && ptr_ok(veh) && rd_u8(veh + 0x30ull) == ENTITY_TYPE_VEHICLE) {
            return veh;
        }
    }

    uint64_t comp46 = ped_comp(base, ped_handle, PED_COMP_VEH_ALT);
    if (comp46 && (rd_u8(comp46 + 0xDB2ull) & 1u) != 0) {
        uint64_t veh = rd_u64(comp46 + 0xDA0ull);
        if (ptr_ok(veh) && rd_u8(veh + 0x30ull) == ENTITY_TYPE_VEHICLE) {
            return veh;
        }
    }
    return 0;
}

static uint64_t veh_seat_comp(uint64_t base, uint32_t veh_handle) {
    if ((veh_handle & 0x003E0000u) != 0x00040000u) return 0;
    size_t ent_idx = (size_t)(veh_handle & INVALID_HANDLE_IDX);
    size_t type_idx = (size_t)((veh_handle >> 17) & 0x1Fu);

    uint64_t reg = base + RVA_GLOBAL_COMP_REGISTRY + (uint64_t)type_idx * GLOBAL_COMP_REG_STRIDE;
    size_t stride = (size_t)rd_u32(reg + 0x14ull);
    size_t comp_slot = (size_t)rd_u8(reg + VEH_SEAT_COMP_SLOT_OFF);
    if (comp_slot == 0xFFu) return 0;

    uint64_t map = rd_u64(reg + 0x20ull);
    uint64_t pools = rd_u64(reg + 0x30ull);
    return ecs_slot_ptr(ent_idx, stride, map, pools, comp_slot);
}

static bool is_driver_of(uint64_t base, uint64_t veh, uint64_t player) {
    uint32_t veh_handle = rd_u32(veh + 0x9Cull);
    uint64_t seat_comp = veh_seat_comp(base, veh_handle);
    if (!seat_comp) return false;

    uint64_t seat_mgr = seat_comp + 0x40ull;
    uint8_t driver_seat = rd_u8(seat_mgr);
    if (driver_seat > 0x0Fu) return false;

    uint32_t ped_ref = rd_u32(seat_mgr + 0x44ull + (uint64_t)driver_seat * 4ull);
    return ped_from_pool_ref(base, ped_ref) == player;
}

static bool is_aircraft(uint64_t veh) {
    veh &= ~0x0Full;
    if (!ptr_ok(veh)) return false;
    uint64_t model_info = rd_u64(veh + 0x20ull);
    if (!ptr_ok(model_info)) return false;
    if ((rd_u8(model_info + 0x99ull) & MODEL_TYPE_MASK) != MODEL_TYPE_VEHICLE) return false;
    uint32_t veh_type = rd_u32(model_info + VEH_MODEL_TYPE_OFF);
    return veh_type <= 6u && ((VEH_TYPE_AIRCRAFT_MASK >> veh_type) & 1u) != 0;
}

static bool is_surface_driver(uint64_t base) {
    uint64_t player = rd_u64(base + RVA_LOCAL_PLAYER);
    if (!ptr_ok(player)) return false;
    uint32_t handle = rd_u32(player + 0x9Cull);
    uint64_t veh = vehicle_ped_is_in(base, player, handle);
    if (!veh) return false;
    return is_driver_of(base, veh, player) && !is_aircraft(veh);
}

static bool is_game_foreground(void) {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static void reset_transient_inputs(void) {
    g_h_prev = 0;
    g_z_prev = 0;
    g_b_prev = 0;
    g_dot_prev = 0;
    g_comma_prev = 0;
    g_t_prev = 0;
    g_n_prev = 0;
    g_k_prev = 0;
    g_h_pulse_until = 0;
    g_z_pulse_until = 0;
    g_b_pulse_until = 0;
    g_dot_pulse_until = 0;
    g_comma_pulse_until = 0;
    g_n_macro_active = 0;
    g_k_hold_start = 0;
}

static int update_edge_pulse(int vk, uint8_t* prev, ULONGLONG* until, ULONGLONG now) {
    uint8_t down = key_down(vk) ? 1u : 0u;
    if (down && !(*prev)) {
        *until = now + PULSE_MS;
    }
    *prev = down;
    return now < *until;
}

static void hook_set_left_stick(uint64_t pad, float lx, float neg_ly) {
    uint64_t base = g_base;
    ULONGLONG now = GetTickCount64();

    if (!base || !is_game_foreground() || is_menu_or_paused(base)) {
        if (g_was_driving) {
            reset_transient_inputs();
            g_t_macro_active = 0;
            g_was_driving = 0;
        }
        g_orig(pad, lx, neg_ly);
        return;
    }

    if (!is_surface_driver(base)) {
        if (g_was_driving) {
            reset_transient_inputs();
            g_was_driving = 0;
            write_log("left surface vehicle driver seat: default controls restored");
        }
        // Keep T exit double-tap alive briefly while ped steps out after tap 1.
        if (g_t_macro_active) {
            ULONGLONG dt = now - g_t_macro_start;
            if (dt < T_MACRO_TOTAL_MS) {
                int tap_down = (dt < 80ull) || (dt >= 160ull);
                pad_set_btn(pad, IDX_Y, tap_down);
            } else {
                g_t_macro_active = 0;
            }
        }
        g_orig(pad, lx, neg_ly);
        return;
    }

    if (!g_was_driving) {
        g_was_driving = 1;
        write_log("entered surface vehicle driver seat: GTA V car controls active");
    }

    int radial_open = is_radial_wheel_active(base);

    // Edge-triggered pulses (never convert a hold into crouch/duck).
    int h_pulse     = update_edge_pulse('H',           &g_h_prev,     &g_h_pulse_until,     now);
    int z_pulse     = update_edge_pulse('Z',           &g_z_prev,     &g_z_pulse_until,     now);
    int b_pulse     = update_edge_pulse('B',           &g_b_prev,     &g_b_pulse_until,     now);
    int dot_pulse   = update_edge_pulse(VK_OEM_PERIOD, &g_dot_prev,   &g_dot_pulse_until,   now);
    int comma_pulse = update_edge_pulse(VK_OEM_COMMA,  &g_comma_prev, &g_comma_pulse_until, now);

    // T: double-tap Y to exit vehicle leaving engine, lights, and radio ON.
    uint8_t t_down = key_down('T') ? 1u : 0u;
    if (t_down && !g_t_prev) {
        g_t_macro_start = now;
        g_t_macro_active = 1;
    }
    g_t_prev = t_down;

    int t_y_down = 0;
    if (g_t_macro_active) {
        ULONGLONG dt = now - g_t_macro_start;
        if (dt < T_MACRO_TOTAL_MS) {
            t_y_down = (dt < 80ull) || (dt >= 160ull);
        } else {
            g_t_macro_active = 0;
        }
    }

    // N: double-tap D-Pad Left to toggle Radio ON/OFF.
    uint8_t n_down = key_down('N') ? 1u : 0u;
    if (n_down && !g_n_prev) {
        g_n_macro_start = now;
        g_n_macro_active = 1;
    }
    g_n_prev = n_down;

    int n_dpad_left = 0;
    if (g_n_macro_active) {
        ULONGLONG dt = now - g_n_macro_start;
        if (dt < N_MACRO_TOTAL_MS) {
            n_dpad_left = (dt < 75ull) || (dt >= 150ull);
        } else {
            g_n_macro_active = 0;
        }
    }

    // K (hold): Hold D-Pad Left and flick R-Stick UP for Vehicle Controls menu.
    uint8_t k_down = key_down('K') ? 1u : 0u;
    if (k_down && !g_k_prev) {
        g_k_hold_start = now;
    }
    g_k_prev = k_down;

    // Triggers: W = Gas (RT), S = Brake/Reverse (LT). Decoupled from LMB/RMB.
    pad_set_btn(pad, IDX_RT, key_down('W'));
    pad_set_btn(pad, IDX_LT, key_down('S'));

    // Left Stick: A/D steer on X; L-Shift = lean forward (-1), L-Ctrl = lean back (+1).
    float out_lx = 0.0f;
    if (key_down('A')) out_lx -= 1.0f;
    if (key_down('D')) out_lx += 1.0f;

    float out_neg_ly = 0.0f;
    if (key_down(VK_LSHIFT))   out_neg_ly -= 1.0f;
    if (key_down(VK_LCONTROL)) out_neg_ly += 1.0f;

    // Handbrake: Space or Enter -> A
    pad_set_btn(pad, IDX_A, key_down(VK_SPACE) || key_down(VK_RETURN));

    // Horn / Siren / Nitro: E -> LS (Shift no longer triggers LS)
    pad_set_btn(pad, IDX_LS, key_down('E'));

    // Duck (X hold) / Headlights (H edge tap) -> B (Ctrl no longer triggers B)
    pad_set_btn(pad, IDX_B, key_down('X') || h_pulse || key_down(VK_BACK));

    // Door Bash / Bike Kick: G -> X (R/X no longer trigger X)
    pad_set_btn(pad, IDX_X, key_down('G'));

    // Exit Vehicle: F (hold) or T (double-tap engine-on exit) -> Y
    pad_set_btn(pad, IDX_Y, key_down('F') || t_y_down);

    // Drive-by weapons: preserve LMB->RB and RMB->LB only when mouse capture
    // was active in larp, and clear Q's default bindings.ini RB leak.
    int lmb_fire = (!radial_open && pad_get_btn(pad, IDX_RB) && key_down(VK_LBUTTON)) ? 1 : 0;
    int rmb_or_tab_aim = ((pad_get_btn(pad, IDX_LB) && key_down(VK_RBUTTON)) || key_down(VK_TAB)) ? 1 : 0;
    pad_set_btn(pad, IDX_RB, lmb_fire);
    pad_set_btn(pad, IDX_LB, rmb_or_tab_aim);

    // D-Pad mappings
    pad_set_btn(pad, IDX_DPAD_UP, key_down('U') || key_down(VK_UP));
    pad_set_btn(pad, IDX_DPAD_DOWN, key_down('R') || key_down(VK_DOWN));
    pad_set_btn(pad, IDX_DPAD_LEFT,
                key_down('Q') || k_down || key_down(VK_LEFT) ||
                z_pulse || dot_pulse || comma_pulse || n_dpad_left);
    pad_set_btn(pad, IDX_DPAD_RIGHT,
                key_down(VK_RIGHT) || key_down(VK_MENU) || b_pulse);

    // Inject R-Stick UP during K hold window right before ioPad::SetRightStick.
    if (k_down) {
        ULONGLONG k_dt = now - g_k_hold_start;
        if (k_dt >= K_STICK_START_MS && k_dt < K_STICK_END_MS) {
            wr_f32(pad + PAD_RIGHT_Y_NEG, -1.0f);
        }
    }

    g_orig(pad, out_lx, out_neg_ly);
}

static bool is_valid_build_image(uint64_t base) {
    if (!base) return false;
    if (rd_u16(base) != 0x5A4Du) return false; // "MZ"
    uint32_t pe = rd_u32(base + 0x3C);
    if (pe < 0x40 || pe > 0x1000) return false;
    if (rd_u32(base + pe) != 0x00004550u) return false; // "PE\0\0"
    uint32_t stamp = rd_u32(base + pe + 8);
    uint32_t img_size = rd_u32(base + pe + 0x18 + 0x38);
    return (stamp == BUILD_STAMP && img_size == BUILD_IMAGE_SIZE);
}

static uint64_t find_game_base(void) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (vh) {
        GetGameBaseFn fn = (GetGameBaseFn)(void*)GetProcAddress(vh, "getGameBase");
        if (fn) {
            uint64_t b = (uint64_t)(uintptr_t)fn();
            if (is_valid_build_image(b)) return b;
        }
    }
    HMODULE mods[512];
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        DWORD count = needed / sizeof(HMODULE);
        if (count > 512) count = 512;
        for (DWORD i = 0; i < count; ++i) {
            uint64_t b = (uint64_t)(uintptr_t)mods[i];
            if (is_valid_build_image(b)) return b;
        }
    }
    return 0;
}

static uint8_t* alloc_near(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uint64_t gran = si.dwAllocationGranularity ? (uint64_t)si.dwAllocationGranularity : 0x10000ull;
    uint64_t lo = (at > 0x7FF00000ull) ? (at - 0x7FF00000ull) : gran;
    uint64_t hi = at + 0x7FF00000ull;

    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery((LPCVOID)(uintptr_t)a, &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc((LPVOID)(uintptr_t)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return (uint8_t*)p;
        }
    }
    return NULL;
}

static bool write_rel32(uint64_t call_site, int32_t rel) {
    void* at = (void*)(uintptr_t)(call_site + 1);
    DWORD old = 0;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    *(volatile int32_t*)at = rel;
    DWORD tmp = 0;
    VirtualProtect(at, 4, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return true;
}

static bool install_hook(uint64_t base) {
    uint64_t call_site = base + RVA_SET_LEFT_STICK_CALL;
    uint64_t target    = base + RVA_SET_LEFT_STICK_TARGET;

    if (memcmp((const void*)(uintptr_t)(call_site - 8ull), k_call_sig, sizeof(k_call_sig)) != 0 ||
        memcmp((const void*)(uintptr_t)target, k_target_sig, sizeof(k_target_sig)) != 0) {
        write_log("abort: bytes at SetLeftStick hook site do not match build 1.0.2.1 (already hooked?)");
        return false;
    }

    g_stub = alloc_near(call_site);
    if (!g_stub) {
        write_log("abort: failed to allocate near trampoline page");
        return false;
    }

    static const uint8_t jmp_code[6] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00 };
    uint64_t detour = (uint64_t)(uintptr_t)&hook_set_left_stick;
    memcpy(g_stub, jmp_code, sizeof(jmp_code));
    memcpy(g_stub + sizeof(jmp_code), &detour, sizeof(detour));
    FlushInstructionCache(GetCurrentProcess(), g_stub, 16);

    int64_t rel = (int64_t)(uint64_t)(uintptr_t)g_stub - (int64_t)(call_site + 5ull);
    if (rel < INT32_MIN || rel > INT32_MAX) {
        write_log("abort: trampoline out of rel32 range");
        return false;
    }

    g_base = base;
    g_orig = (SetLeftStickFn)(uintptr_t)target;
    g_orig_rel = (int32_t)rd_u32(call_site + 1ull);

    if (!write_rel32(call_site, (int32_t)rel)) {
        write_log("abort: VirtualProtect failed on SetLeftStick call site");
        return false;
    }

    g_patched = true;
    write_log("hook installed: GTA V car controls + GTA VI vehicle shortcuts ON (always active)");
    return true;
}

static DWORD WINAPI worker_thread(LPVOID param) {
    (void)param;
    write_log("CarControls loaded; waiting for GTA VI 1.0.2.1 image...");

    uint64_t base = 0;
    for (int i = 0; i < 1200 && InterlockedCompareExchange(&g_stop_thread, 0, 0) == 0; ++i) {
        base = find_game_base();
        if (base != 0) break;
        Sleep(100);
    }

    if (!base) {
        write_log("timed out waiting for GTA VI 1.0.2.1 image");
        return 0;
    }

    install_hook(base);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hinst;
        DisableThreadLibraryCalls(hinst);
        if (InterlockedCompareExchange(&g_started, 1, 0) == 0) {
            HANDLE t = CreateThread(NULL, 0, worker_thread, NULL, 0, NULL);
            if (t) CloseHandle(t);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_stop_thread, 1);
        if (g_patched && g_base != 0) {
            write_rel32(g_base + RVA_SET_LEFT_STICK_CALL, g_orig_rel);
            g_patched = false;
        }
    }
    return TRUE;
}
