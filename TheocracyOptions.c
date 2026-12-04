#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>
#include "GovernorTraining.h"
#include "ProphecySaveGroups.h"

__declspec(dllexport) void __cdecl TheocracyCompactSave(const char *path)
{
    char full_path[MAX_PATH], temporary[MAX_PATH], *filename;
    DWORD path_length = GetFullPathNameA(path, MAX_PATH, full_path, &filename);
    if (!path_length || path_length >= MAX_PATH || !filename || strlen(filename) != 10 ||
        _strnicmp(filename, "save", 4) != 0 || filename[4] < '0' || filename[4] > '9' ||
        filename[5] < '0' || filename[5] > '9' || _stricmp(filename + 6, ".tsg") != 0)
        return;

    FILE *file = fopen(full_path, "rb");
    if (!file)
        return;
    long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    unsigned char *data = NULL;
    size_t compacted = 0;
    if (length >= 72 && length <= 16 * 1024 * 1024 && fseek(file, 0, SEEK_SET) == 0) {
        data = malloc((size_t)length);
        if (data && fread(data, 1, (size_t)length, file) == (size_t)length)
            compacted = collapse_prophecy_groups(data, (size_t)length);
    }
    fclose(file);
    if (compacted && compacted < (size_t)length) {
        char first = *filename;
        *filename = '\0';
        UINT temporary_created = GetTempFileNameA(full_path, "tgc", 0, temporary);
        *filename = first;
        if (temporary_created) {
            file = fopen(temporary, "wb");
            if (file) {
                int written = fwrite(data, 1, compacted, file) == compacted;
                if (fclose(file) == 0 && written)
                    ReplaceFileA(full_path, temporary, NULL, 0, NULL, NULL);
            }
            DeleteFileA(temporary);
        }
    }
    free(data);
}

typedef struct {
    volatile LONG title_active, mouse_percent, edge_percent;
    volatile LONG mouse_x_remainder, mouse_y_remainder;
    volatile LONG redraw_only;
} SharedOptions;

typedef struct { LONG left, top, width, height; } GameRect;
typedef struct { LONG x, y; } GamePoint;
typedef struct { void *control, *argument; } GameEvent;
typedef void (__thiscall *ButtonCtor)(void *, const GameRect *, void *, const char *,
    int, int, int, int, int, int);
typedef void *(__thiscall *PanelCtor)(void *, int);
typedef void (__thiscall *SkinnedButtonCtor)(void *, const GamePoint *, void *, void *,
    void *, const char *, int, const GamePoint *, int, int, int, int, int);
typedef void *(__thiscall *ChildIterator)(void *);
typedef void (__thiscall *LoadGameArt)(void *, const char *, int);
typedef void (__thiscall *MoveControl)(void *, LONG, LONG, int);
typedef void (__thiscall *SliderCtor)(void *, const GamePoint *, int, void *, void *,
    int, int, int, int, int);
typedef LONG (__thiscall *ReadSlider)(void *);
typedef unsigned char (__thiscall *ReadGem)(void *);
typedef const char *(__thiscall *LocalizedText)(void *);
typedef void (__thiscall *GemCtor)(void *, const GamePoint *, void *, void *,
    int, int, int, int, int);
typedef void (__thiscall *PanelDraw)(void *, void *, const GamePoint *, void *);
typedef void (__cdecl *GameDrawText)(void *, void *, const char *, LONG, LONG, void *, int);
typedef void (__thiscall *SetValue)(void *, int);
typedef void (__thiscall *SetPoint)(void *, const GamePoint *);
typedef void (__thiscall *SetPointer)(void *, const void *);
typedef void (__thiscall *GameMethod)(void *);
typedef void *(__thiscall *PanelDtor)(void *, unsigned);
typedef void (__thiscall *PanelEvent)(void *, const GameEvent *);
typedef unsigned char (__thiscall *PanelInput)(void *, const unsigned *);
typedef void (__thiscall *ShowPanel)(void *, void *, int);
typedef GamePoint *(__cdecl *MeasureText)(GamePoint *, void *, const char *);

enum {
    SKIP_VIDEOS = 1200, MOUSE_SLIDER, SWITCH_SETTINGS_PAGE,
    RESET_BINDS, FRAME_RATE, WIDE_VIEWPORT, PROPHECY_OVERLAY, BINDING_ROW = 1300,
    MUSIC_SLIDER_Y = 112, AMBIENT_SLIDER_Y = 148, SCROLL_SLIDER_Y = 184,
    MOUSE_SLIDER_Y = 218, CD_TRACKS_Y = 245, SKIP_VIDEOS_Y = 269,
    FRAME_RATE_Y = 309, WIDE_VIEWPORT_Y = 328, PROPHECY_OVERLAY_Y = 347,
    PROVINCE_STOCK_WIDTH = 800, PROVINCE_HEIGHT = 600, PROVINCE_MAX_WIDTH = 2048
};

static SharedOptions *const shared = (SharedOptions *)0x006c3f00;
static HINSTANCE module;
static unsigned char options_control[0xe0] __attribute__((aligned(4)));
enum { CONTROLS_ROWS = 15, MAX_BINDINGS = 2 * CONTROLS_ROWS, MAX_CHILDREN = 48 };
static unsigned char page_button[0xe0] __attribute__((aligned(4)));
static BOOL controls_page;
static BOOL controls_art_ready;
static unsigned char controls_art[0x48] __attribute__((aligned(4)));
static struct { void *control; GamePoint position; } game_controls[MAX_CHILDREN];
static size_t game_control_count;
typedef struct {
    char action[64], key[32];
    WCHAR id[64];
    unsigned stock_code, default_code, active_code, draft_code;
    unsigned context;
    BOOL editable;
} Binding;
static Binding bindings[MAX_BINDINGS];
static unsigned char row_buttons[MAX_BINDINGS][0xe0] __attribute__((aligned(4)));
static unsigned char reset_button[0xe0] __attribute__((aligned(4)));
static unsigned char released_as[100];
enum { GAMEPLAY, DIALOG, TITLE_MENU, STARTUP_VIDEO };
enum { TITLE_LEFT_CLICK = 100, CONSUME_KEY = 255 };
static BOOL suppress_title_release;
static const WCHAR *const binding_sections[] = {
    L"Defaults.Gameplay", L"Defaults.Dialog", L"Defaults.TitleMenu", L"Defaults.StartupVideo"
};
static const WCHAR *const override_sections[] = {
    L"Overrides.Gameplay", L"Overrides.Dialog", L"Overrides.TitleMenu", L"Overrides.StartupVideo"
};
static int capture_row = -1;
static BOOL bindings_dirty;
static const char *controls_notice;
static void read_bindings(void);
static const unsigned *const game_key_table = (const unsigned *)0x005e2af8;
static size_t binding_count;
static unsigned char skip_gem[0xe0] __attribute__((aligned(4)));
static unsigned char mouse_slider[0x93] __attribute__((aligned(4)));
static void *options_panel;
static void **const camera_settings = (void **)0x00610664;
// The stock settings code accesses only the scroll-speed field at +0x4e.
static unsigned char title_scroll_settings[0x52] __attribute__((aligned(4)));

static void *use_title_scroll_settings(void) {
    void *previous = *camera_settings;
    if (!previous) *camera_settings = title_scroll_settings;
    return previous;
}
static void *panel_vtable[6];
static LONG draft_mouse;
static unsigned music_volume = 100;
static unsigned draft_music_volume;
static unsigned frame_rate, draft_frame_rate;
static BOOL wide_viewport, draft_wide_viewport;
static BOOL prophecy_overlay_enabled, draft_prophecy_overlay;
static unsigned char prophecy_overlay_button[0xe0] __attribute__((aligned(4)));

static const char *prophecy_overlay_caption(BOOL enabled) {
    return enabled ? "Prophecy Overlay: On" : "Prophecy Overlay: Off";
}
static unsigned char frame_rate_button[0xe0] __attribute__((aligned(4)));
static unsigned char wide_viewport_button[0xe0] __attribute__((aligned(4)));

static const char *wide_viewport_caption(BOOL enabled) {
    return enabled ? "Wide Viewport: On" : "Wide Viewport: Off";
}

static unsigned valid_frame_rate(unsigned value) {
    return value == 30 || value == 60 || value == 144 ? value : 0;
}

static const char *frame_rate_caption(unsigned value) {
    if (value == 30) return "Frame Rate: 30 FPS";
    if (value == 60) return "Frame Rate: 60 FPS";
    if (value == 144) return "Frame Rate: 144 FPS";
    return "Frame Rate: Original";
}
static BOOL save_failed;
static char mouse_label[48];

static BOOL get_mod_path(WCHAR *path, const WCHAR *name) {
    DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return FALSE;
    WCHAR *file = wcsrchr(path, L'\\');
    if (!file || file - path + lstrlenW(name) + 2 > MAX_PATH) return FALSE;
    lstrcpyW(file + 1, name);
    return TRUE;
}

#include "ProvinceHud.h"

static LONG read_percent(const WCHAR *path, const WCHAR *key) {
    UINT value = GetPrivateProfileIntW(L"Options", key, 100, path);
    return value >= 25 && value <= 200 ? (LONG)value : 100;
}

typedef void *(__thiscall *ProvinceModeCtor)(void *, int, int, int);
typedef void (__thiscall *HudControlMove)(void *, int, int, BOOL);

static int viewport_width_for_display(int width, int height) {
    int screen_height = GetSystemMetrics(SM_CYSCREEN);
    int screen_width = GetSystemMetrics(SM_CXSCREEN);
    // The wrapper can switch video modes. Resolve the desktop mode of the
    // screen containing the game window, including when it is not primary.
    HWND window = GetActiveWindow();
    MONITORINFOEXW monitor = {.cbSize = sizeof(monitor)};
    const WCHAR *device = NULL;
    if (window && GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
                                 (MONITORINFO *)&monitor))
        device = monitor.szDevice;
    DEVMODEW desktop_mode = {.dmSize = sizeof(desktop_mode)};
    if (EnumDisplaySettingsW(device, ENUM_REGISTRY_SETTINGS, &desktop_mode)) {
        screen_width = desktop_mode.dmPelsWidth;
        screen_height = desktop_mode.dmPelsHeight;
    }
    // cnc-ddraw can present into an explicitly sized window on any desktop.
    WCHAR wrapper[MAX_PATH], fullscreen[16];
    DWORD config_length = GetEnvironmentVariableW(L"CNC_DDRAW_CONFIG_FILE", wrapper, MAX_PATH);
    BOOL have_config = config_length ? config_length < MAX_PATH :
        get_mod_path(wrapper, L"..\\ddraw.ini");
    if (have_config)
        GetPrivateProfileStringW(L"ddraw", L"fullscreen", L"false", fullscreen, 16, wrapper);
    if (have_config && (lstrcmpiW(fullscreen, L"false") == 0 ||
                        lstrcmpW(fullscreen, L"0") == 0)) {
        UINT output_width = GetPrivateProfileIntW(L"ddraw", L"width", 0, wrapper);
        UINT output_height = GetPrivateProfileIntW(L"ddraw", L"height", 0, wrapper);
        if (output_width >= (UINT)width && output_width <= 32768 &&
            output_height >= (UINT)height && output_height <= 32768) {
            screen_width = output_width;
            screen_height = output_height;
        }
    }
    int wide_width = screen_height > 0 ? (MulDiv(screen_width, height, screen_height) + 3) & ~3 : width;
    return wide_width > width && wide_width <= PROVINCE_MAX_WIDTH ? wide_width : width;
}

__declspec(dllexport) void *__cdecl TheocracyProvinceMode(void *mode, int width, int height,
                                                        int format) {
    WCHAR path[MAX_PATH];
    wide_viewport = get_mod_path(path, L"Options.ini") &&
        GetPrivateProfileIntW(L"Options", L"WideViewport", 0, path) == 1;
    int wide_width = viewport_width_for_display(width, height);
    if (wide_viewport && width == PROVINCE_STOCK_WIDTH && height == PROVINCE_HEIGHT &&
        wide_width > width && wide_width <= PROVINCE_MAX_WIDTH) {
        int extra = wide_width - width;
        int date_shift = province_hud_shift(1, extra);
        int gold_shift = province_hud_shift(2, extra);
        int right_shift = extra + province_hud_shift(3, extra);
        const struct { void *operand; int stock, shift; } layout[] = {
            {(void *)0x00512394, 800, extra}, // Province root width.
            {(void *)0x004f955c, 800, extra}, // Full-size province control.
            {(void *)0x004fa46a, 800, extra}, // Width used when opening the side panel.
            {(void *)0x004f950d, 640, extra}, // Side panel left edge.
            {(void *)0x004f9532, 640, extra}, // Viewport width with the side panel open.
            {(void *)0x004dd46e, 799, extra}, // Right edge, persistent scroll.
            {(void *)0x004dd4c7, 799, extra}, // Right edge, accelerated scroll.
            {(void *)0x004f952d, 546, 30}, // Extend both world controls into the former top bar.
            {(void *)0x004f9557, 546, 30},
            {(void *)0x004f9537, (int)0x8d006a1e, -30}, // Short push; preserve the following bytes.
            {(void *)0x004f9561, (int)0x8d006a1e, -30},
            {(void *)0x004f95ac, 413, date_shift}, // Date.
            {(void *)0x004f95cf, 525, gold_shift}, // Gold balance.
            {(void *)0x004f9609, 242, -24}, // Main navigation controls.
            {(void *)0x004f964e, 0x244c8d6c, -24},
            {(void *)0x004f9695, 0x244c8d53, -24},
            {(void *)0x004f96c1, 150, -24},
            {(void *)0x004f96f5, 175, -24},
            {(void *)0x004f9729, 200, -24},
            {(void *)0x004f9796, 267, -24},
            {(void *)0x004f97e8, 292, -24},
            {(void *)0x004f93a0, 666, right_shift}, // Mana jars and right-side controls.
            {(void *)0x004f93e2, 690, right_shift},
            {(void *)0x004f9427, 714, right_shift},
            {(void *)0x004f946c, 738, right_shift},
            {(void *)0x004f94b1, 762, right_shift},
            {(void *)0x004f97ae, 610, right_shift},
            {(void *)0x004f9825, 623, right_shift},
            {(void *)0x004fa6ee, 768, extra}, // Bottom-right ornament.
        };
        enum { OPERANDS = sizeof(layout) / sizeof(layout[0]) };
        DWORD protection[OPERANDS];
        size_t writable = 0;
        for (; writable < OPERANDS; ++writable) {
            int stock;
            memcpy(&stock, layout[writable].operand, sizeof(stock));
            if (stock != layout[writable].stock ||
                !VirtualProtect(layout[writable].operand, sizeof(stock),
                                PAGE_EXECUTE_READWRITE, &protection[writable])) break;
        }
        if (writable == OPERANDS && prepare_province_hud(wide_width)) {
            for (size_t i = 0; i < OPERANDS; ++i) {
                int value = layout[i].stock + layout[i].shift;
                memcpy(layout[i].operand, &value, sizeof(value));
                FlushInstructionCache(GetCurrentProcess(), layout[i].operand, sizeof(value));
            }
            select_province_hud();
            width = wide_width;
        }
        // Several operands share a page. Restore in reverse order.
        while (writable > 0) {
            --writable;
            DWORD previous;
            VirtualProtect(layout[writable].operand, sizeof(int), protection[writable], &previous);
        }
    }
    return ((ProvinceModeCtor)0x00494cf0)(mode, width, height, format);
}

static void __thiscall attach_province_caravan_button(void *nav, void *button) {
    const GameRect *bounds = (const void *)((unsigned char *)nav + 0x28);
    int extra = bounds->width - PROVINCE_STOCK_WIDTH;
    int left = button == (void *)0x006a8588 ? 335 : 360;
    if (extra > 0 && bounds->width <= PROVINCE_MAX_WIDTH)
        left += province_hud_shift(0, extra);
    ((HudControlMove)0x00450860)(button, left, 3, FALSE);
    ((void (__thiscall *)(void *, void *))0x0044bed0)(nav, button);
}

typedef struct {
    DWORD vtable;
    LONG width, height;
    unsigned short *pixels;
    DWORD format;
    LONG pitch;
    DWORD auxiliary;
    LONG auxiliary_pitch;
} ProvinceSurface;
static GamePoint *__thiscall capture_drag_anchor(GamePoint *, GamePoint *, const GamePoint *);
static unsigned char __thiscall check_world_pointer_bounds(void *, const GamePoint *);
#include "RealmWide.h"
#include "DisplayBorder.h"
#include "ProphecyMap.h"
#include "CoordinatedAttack.h"
#include "GroupMoveHold.h"
#include "ProphecyVictory.h"

typedef struct {
    unsigned char *unit;
    unsigned next_order;
} OrderHandoff;

static OrderHandoff order_handoffs[65536];
static const void *handoff_province;
static const void *handoff_session;

static void refresh_order_handoff_context(void) {
    const void *province = *(const void **)0x006a42a8;
    const void *session = *(const void **)0x00610664;
    if (province != handoff_province || session != handoff_session) {
        memset(order_handoffs, 0, sizeof order_handoffs);
        handoff_province = province;
        handoff_session = session;
    }
}

/* The unit update reaches this call only at an animation boundary.
   Record replacements while the previous stride is still identifiable. */
static void __thiscall record_order_handoff(unsigned char *unit, unsigned animation) {
    refresh_order_handoff_context();
    OrderHandoff *handoff = &order_handoffs[attack_unit_id(unit)];
    unsigned pending = attack_dword(unit + 0x96);
    if (pending != 0) {
        unsigned previous = attack_dword(unit + 0xfa);
        if (attack_dword(unit + 0x10f) == 1 && (previous == 0 || previous == 4) &&
            (pending == 1 || pending == 7) &&
            !((GovernorPointer)0x00407840)(unit) &&
            (pending == 1 || !((GovernorPointer)0x00429710)(unit))) {
            *handoff = (OrderHandoff){unit, pending == 1 ? 0 : 4};
        } else {
            handoff->unit = NULL;
        }
    }
    ((void (__thiscall *)(void *, unsigned))0x0049a340)(unit, animation);
}

/* A linked walker may still be finishing its own animation when the
   commander receives a new route. Its old facing is needed until then. */
static BOOL align_replacement_walkers(unsigned char *leader, unsigned char direction) {
    GovernorPointer first = (GovernorPointer)0x00429710;
    GovernorPointer next = (GovernorPointer)0x004186f0;
    unsigned char *ready[ATTACK_MEMBERS];
    unsigned count = 0;
    for (unsigned char *walker = first(leader); walker; walker = next(walker)) {
        unsigned state = attack_dword(walker + 0xfe);
        if (attack_dword(walker + 0xfa) != 10 || (state >= 4 && state <= 7) ||
            !((AttackPredicate)0x0049bdc0)(walker))
            continue;
        if (walker[0xef] == direction)
            continue;
        if (count == ATTACK_MEMBERS || attack_dword(walker + 0x96) ||
            attack_dword(walker + 0x10f) != 0 || walker[0xc2] || walker[0xc3])
            return FALSE;
        ready[count++] = walker;
    }
    for (unsigned i = 0; i < count; ++i)
        ready[i][0xef] = direction;
    return TRUE;
}

typedef struct { unsigned char *unit; unsigned short id; } DeferredFormation;
static DeferredFormation deferred_formations[128];
static unsigned deferred_formation_count;
static BOOL collecting_formations;

/* Once the replacement path is ready, face its first direction at the
   boundary. Stock still performs the step, including occupancy checks. */
static unsigned char __thiscall step_replacement_route(unsigned char *unit) {
    OrderHandoff *handoff = &order_handoffs[attack_unit_id(unit)];
    if (handoff->unit == unit) {
        if (attack_dword(unit + 0xfa) != handoff->next_order) {
            handoff->unit = NULL;
        } else if ((unit[0x157] || unit[0x158]) && !unit[0xc2] && !unit[0xc3]) {
            unsigned char direction = unit[0x142];
            if (direction == 8)
                direction = ((AttackPredicate)0x00449550)(unit + 0x149);
            if (direction < 8) {
                if (align_replacement_walkers(unit, direction)) {
                    unit[0xef] = direction;
                    handoff->unit = NULL;
                } else if (collecting_formations && handoff->next_order == 0 &&
                           deferred_formation_count < sizeof deferred_formations /
                                                      sizeof *deferred_formations) {
                    deferred_formations[deferred_formation_count++] =
                        (DeferredFormation){unit, attack_unit_id(unit)};
                    return 0;
                }
            }
        }
    }
    return ((AttackPredicate)0x0049c310)(unit);
}

/* Route polling normally waits another update after discovering a ready
   route. At a replacement boundary, use the ready route on this update. */
static unsigned __thiscall start_ready_replacement_route(unsigned char *cursor) {
    unsigned length = ((unsigned (__thiscall *)(const void *))0x004495b0)(cursor);
    unsigned char *unit = cursor - 0x149;
    OrderHandoff *handoff = &order_handoffs[attack_unit_id(unit)];
    if (length && handoff->unit == unit && attack_dword(unit + 0xfa) == handoff->next_order &&
        attack_dword(unit + 0x13e) == 3)
        step_replacement_route(unit);
    return length;
}

typedef struct { void *bytes; unsigned index, limit; } PreparedRoute;
typedef struct {
    PreparedRoute route;
    unsigned char *unit;
    const void *province, *session;
    GamePoint start, destination;
    unsigned order;
    unsigned char kind;
} RoutePrefetch;

/* Cache only owned buffers. Slots never hold pointers into the path queue. */
static RoutePrefetch route_prefetch[128];

static RoutePrefetch *prefetch_slot(const unsigned char *unit) {
    return &route_prefetch[attack_unit_id(unit) % (sizeof route_prefetch / sizeof *route_prefetch)];
}

static BOOL build_prefetched_route(RoutePrefetch *entry, GamePoint start, const GamePoint *target) {
    const unsigned char *map = *(const void **)0x00610428;
    typedef unsigned char (__thiscall *InBounds)(const void *, const GamePoint *);
    if (!map || !((InBounds)0x00431600)(map + 0x40090, target) ||
        attack_tile_distance(start, *target) > 64)
        return FALSE;

    ((GameMethod)0x004a3af0)(&entry->route);
    typedef GamePoint *(__cdecl *ConvertPoint)(GamePoint *, const GamePoint *);
    typedef unsigned char (__thiscall *Search)(void *, PreparedRoute *, const GamePoint *, const GamePoint *);
    GamePoint a, b;
    ((ConvertPoint)0x00432550)(&a, &start);
    ((ConvertPoint)0x00432550)(&b, target);
    if (!((Search)0x0052ac50)((void *)0x006bc808, &entry->route, &a, &b)) {
        ((GameMethod)0x004a3af0)(&entry->route);
        return FALSE;
    }
    entry->kind = 1;
    if (((unsigned (__thiscall *)(const void *))0x004495b0)(&entry->route) < 16 &&
        ((Search)0x00529160)((void *)0x006bc7a8, &entry->route, &start, target))
        entry->kind = 0;
    return entry->route.bytes != NULL;
}

static void prepare_order_route(unsigned char *unit, const GamePoint *target, unsigned order, BOOL coordinated) {
    RoutePrefetch *entry = prefetch_slot(unit);
    if (entry->unit == unit) {
        ((GameMethod)0x004a3af0)(&entry->route);
        entry->unit = NULL;
    }
    if (attack_dword(unit + 0x10f) != 1 ||
        (!coordinated && ((GovernorPointer)0x00407840)(unit)) ||
        (order != 0 && ((GovernorPointer)0x00429710)(unit)))
        return;
    GamePoint start = attack_unit_point(unit);
    if (!build_prefetched_route(entry, start, target)) return;
    entry->unit = unit;
    entry->start = start;
    entry->destination = *target;
    entry->order = order;
    entry->province = *(const void **)0x006a42a8;
    entry->session = *(const void **)0x00610664;
    if (coordinated) {
        refresh_order_handoff_context();
        order_handoffs[attack_unit_id(unit)] = (OrderHandoff){unit, order};
    }
}

static void prepare_coordinated_advance(unsigned char *unit, const GamePoint *target) {
    prepare_order_route(unit, target, 0, TRUE);
}

static void __thiscall prepare_move_order(unsigned char *payload, const GamePoint *target, int flags) {
    ((AttackPayload)0x004a4440)(payload, target, flags);
    capture_move_member(payload - 0x96, target);
    prepare_order_route(payload - 0x96, target, 0, FALSE);
}

static void __thiscall prepare_attack_order(unsigned char *payload, const unsigned char *target, int flags) {
    ((AttackPayload)0x004a4530)(payload, target, flags);
    if (attack_live(target)) {
        GamePoint point = attack_unit_point(target);
        prepare_order_route(payload - 0x96, &point, 4, FALSE);
    }
}

/* Native TeamWalk can commit one last cell for a linked warrior after
   the route is prepared. Reuse only when that cell is the first step. */
static BOOL match_prefetch_start(RoutePrefetch *entry, GamePoint start) {
    if (start.x == entry->start.x && start.y == entry->start.y)
        return TRUE;
    unsigned char direction = ((AttackPredicate)0x00449550)(&entry->route);
    if (direction >= 8 || !entry->route.index)
        return FALSE;
    typedef GamePoint *(__cdecl *Neighbor)(GamePoint *, LONG, LONG, unsigned);
    GamePoint first;
    ((Neighbor)0x00431540)(&first, entry->start.x, entry->start.y, direction);
    if (start.x != first.x || start.y != first.y)
        return FALSE;
    ((GameMethod)0x00449570)(&entry->route);
    return TRUE;
}

static void __thiscall adopt_prepared_route(unsigned char *unit, LONG x, LONG y) {
    ((void (__thiscall *)(void *, LONG, LONG))0x0049a870)(unit, x, y);
    RoutePrefetch *entry = prefetch_slot(unit);
    GamePoint start = attack_unit_point(unit);
    GamePoint destination;
    memcpy(&destination, unit + 0x132, sizeof destination);
    if (entry->unit != unit || !entry->route.bytes ||
        entry->province != *(const void **)0x006a42a8 ||
        entry->session != *(const void **)0x00610664 ||
        entry->order != attack_dword(unit + 0xfa) ||
        order_handoffs[attack_unit_id(unit)].unit != unit ||
        attack_dword(unit + 0x13e) != 1)
        return;
    /* The native request has accepted the updated origin and destination.
       Refresh a stale route within the same update before adopting it. */
    if ((destination.x != entry->destination.x || destination.y != entry->destination.y ||
         !match_prefetch_start(entry, start)) &&
        !build_prefetched_route(entry, start, &destination)) {
        ((GameMethod)0x004a3af0)(&entry->route);
        entry->unit = NULL;
        return;
    }
    ((void (__thiscall *)(void *, int))0x0052bee0)(unit + 0x11a, 0);
    ((GameMethod)0x004a3af0)(unit + 0x149);
    memcpy(unit + 0x149, &entry->route, sizeof entry->route);
    memset(&entry->route, 0, sizeof entry->route);
    entry->unit = NULL;
    const unsigned ready = 3;
    memcpy(unit + 0x13e, &ready, sizeof ready);
    unit[0x142] = 8;
    unit[0x143] = 0;
    unit[0x144] = entry->kind;
    if (entry->order != 0) return;
    step_replacement_route(unit);
    if (attack_dword(unit + 0x10f) == 1) {
        const unsigned following = 0;
        memcpy(unit + 0xfe, &following, sizeof following);
    }
}

static void step_deferred_formation(unsigned char *leader) {
    GovernorPointer first = (GovernorPointer)0x00429710;
    GovernorPointer next = (GovernorPointer)0x004186f0;
    struct { unsigned char *walker; GamePoint tile; } previous[ATTACK_MEMBERS];
    unsigned count = 0;
    for (unsigned char *walker = first(leader); walker && count < ATTACK_MEMBERS;
         walker = next(walker)) {
        previous[count].walker = walker;
        previous[count++].tile = attack_unit_point(walker);
    }
    step_replacement_route(leader);
    if (attack_dword(leader + 0x10f) != 1) return;
    const unsigned following = 0;
    memcpy(leader + 0xfe, &following, sizeof following);

    const unsigned *table = *(const unsigned **)leader;
    if (!((AttackPredicate)table[0x90 / 4])(leader)) return;
    for (unsigned i = 0; i < count; ++i) {
        unsigned char *walker = previous[i].walker;
        GamePoint position = attack_unit_point(walker);
        if ((position.x != previous[i].tile.x || position.y != previous[i].tile.y) &&
            attack_dword(walker + 0x10f) == 0 && attack_dword(walker + 0xfa) == 10 &&
            attack_dword(walker + 0xfe) == 14 &&
            ((GovernorPointer)0x00407840)(walker) == leader)
            /* Native linked-follower branch initializes animation without stepping. */
            ((void (__thiscall *)(void *, unsigned))0x0049a340)(walker, 1);
    }
}

/* Retry after the followers get their normal update, before the next
   frame is painted. Native TeamWalk still owns the actual placement. */
static void __thiscall finish_order_handoffs(void *province) {
    if (province == *(void **)0x006a42a8)
        update_move_batches();
    deferred_formation_count = 0;
    collecting_formations = TRUE;
    ((GameMethod)0x004d5bf0)(province);
    collecting_formations = FALSE;
    if (province != *(void **)0x006a42a8) return;
    unsigned char *const *registry = (void *)0x006181d8;
    for (unsigned i = 0; i < deferred_formation_count; ++i) {
        DeferredFormation entry = deferred_formations[i];
        unsigned char *unit = entry.unit;
        if (registry[entry.id] == unit && attack_live(unit) &&
            order_handoffs[entry.id].unit == unit &&
            !attack_dword(unit + 0x96) && attack_dword(unit + 0xfa) == 0 &&
            attack_dword(unit + 0x10f) == 0) {
            step_deferred_formation(unit);
        }
    }
}

static void install_order_handoff(void) {
    if (realm_redirect(0x0049da9f, 0x0049a340, record_order_handoff)) {
        realm_redirect(0x004f9075, 0x004d5bf0, finish_order_handoffs);
        realm_redirect(0x004a195d, 0x004a4440, prepare_move_order);
        realm_redirect(0x004a1b15, 0x004a4530, prepare_attack_order);
        realm_redirect(0x0049dca1, 0x0049a870, adopt_prepared_route);
        realm_redirect(0x0049d0f9, 0x0049a870, adopt_prepared_route);
        realm_redirect(0x0049d18a, 0x0049c310, step_replacement_route);
        realm_redirect(0x0049dc69, 0x004495b0, start_ready_replacement_route);
        realm_redirect(0x0049dcf3, 0x0049c310, step_replacement_route);
        realm_redirect(0x0049dd09, 0x0049c310, step_replacement_route);
        realm_redirect(0x0049e799, 0x004495b0, start_ready_replacement_route);
        realm_redirect(0x0049e7c3, 0x0049c310, step_replacement_route);
        install_group_move_hold();
    }
}

/* The Commander combat event opens its briefing after this automatic
   focus call. Leave the briefing and the bottom-bar focus action intact. */
static void __thiscall skip_automatic_combat_focus(void *province, LONG x, LONG y) {
    (void)province;
    (void)x;
    (void)y;
}

static void __thiscall bound_birds_eye_camera(unsigned char *province) {
    unsigned char *viewport = *(void **)(province + 0x40daf);
    if (!viewport) return;
    GamePoint *span = (void *)(viewport + 0x30);
    const GamePoint original = *span;
    const GamePoint *map = (const void *)(province + 0x40057);
    // Stock rejects a negative camera origin if Bird's Eye sees a map
    // smaller than its viewport. Bound the camera to the map itself.
    if (map->x > 0 && span->x > map->x) span->x = map->x;
    if (map->y > 0 && span->y > map->y) span->y = map->y;
    ((GameMethod)0x004d5040)(province);
    *span = original;
}

static void apply_music_volume(unsigned percent) {
    WCHAR module_path[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, module_path, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    WCHAR *name = wcsrchr(module_path, L'\\');
    if (!name || (size_t)(name - module_path) + 11 > MAX_PATH) return;
    wcscpy(name + 1, L"winmm.dll");
    HMODULE wrapper = GetModuleHandleW(module_path);
    if (!wrapper) return;
    /* Direct-WinMM exposes this alias for CD audio gain. Do not use the
       system auxiliary mixer if the game-local wrapper is unavailable. */
    typedef UINT (WINAPI *SetCdGain)(UINT, DWORD);
    SetCdGain set_gain = (SetCdGain)GetProcAddress(wrapper, "_uxSetVolume");
    if (!set_gain) return;
    DWORD gain = (percent * 65535u + 50u) / 100u;
    set_gain(0, gain | gain << 16);
}

static void __cdecl draw_shifted_ambient(void *surface, void *font, const char *label,
                                      LONG x, LONG y, void *clip, int mode) {
    ((GameDrawText)0x0054c750)(surface, font, label, x, y + AMBIENT_SLIDER_Y - 116, clip, mode);
}

static void __cdecl draw_shifted_scroll(void *surface, void *font, const char *label,
                                     LONG x, LONG y, void *clip, int mode) {
    ((GameDrawText)0x0054c750)(surface, font, label, x, y + SCROLL_SLIDER_Y - 154, clip, mode);
}

static void __cdecl draw_shifted_cd_toggle(void *surface, void *font, const char *label,
                                        LONG x, LONG y, void *clip, int mode) {
    ((GameDrawText)0x0054c750)(surface, font, label, x, y + CD_TRACKS_Y - 228, clip, mode);
}

static void install_music_layout(void) {
    static const unsigned ambient_calls[] = {0x004c74ee, 0x004c75ae, 0x004c766b};
    static const unsigned scroll_calls[] = {0x004c752e, 0x004c75f1, 0x004c76ab};
    for (unsigned i = 0; i < sizeof ambient_calls / sizeof *ambient_calls; ++i) {
        realm_redirect(ambient_calls[i], 0x0054c750, draw_shifted_ambient);
        realm_redirect(scroll_calls[i], 0x0054c750, draw_shifted_scroll);
    }
    realm_redirect(0x004c76eb, 0x0054c750, draw_shifted_cd_toggle);
}

__declspec(dllexport) int __cdecl TheocracyOptions(void) {
    WCHAR path[MAX_PATH];
    if (!get_mod_path(path, L"Options.ini")) return 0;
    shared->mouse_percent = read_percent(path, L"MouseSpeed");
    music_volume = min(100u, GetPrivateProfileIntW(L"Options", L"MusicVolume", 100, path));
    apply_music_volume(music_volume);
    install_music_layout();
    read_bindings();
    frame_rate = valid_frame_rate(GetPrivateProfileIntW(L"Options", L"FrameRate", 0, path));
    prophecy_overlay_enabled = GetPrivateProfileIntW(L"Options", L"ProphecyOverlay", 0, path) == 1;
    install_wide_realm();
    install_display_border();
    install_prophecy_overlay();
    install_coordinated_attack();
    install_order_handoff();
    static const unsigned camera_bounds_calls[] = {0x004d4e3c, 0x004dd34b, 0x004dd591};
    for (size_t i = 0; i < ARRAYSIZE(camera_bounds_calls); ++i)
        realm_redirect(camera_bounds_calls[i], 0x004d5040, bound_birds_eye_camera);
    realm_redirect(0x00460157, 0x004dd170, skip_automatic_combat_focus);
    install_prophecy_victory();

    return GetPrivateProfileIntW(L"Options", L"SkipOpeningVideos", 0, path) == 1;
}

static BOOL save_options(void) {
    WCHAR path[MAX_PATH], values[160];
    if (!get_mod_path(path, L"Options.ini")) return FALSE;
    int next = wsprintfW(values, L"MouseSpeed=%ld", draft_mouse) + 1;

    next += wsprintfW(values + next, L"SkipOpeningVideos=%d", !!((ReadGem)0x00451f90)(skip_gem)) + 1;
    next += wsprintfW(values + next, L"FrameRate=%u", draft_frame_rate) + 1;
    next += wsprintfW(values + next, L"WideViewport=%d", !!draft_wide_viewport) + 1;
    next += wsprintfW(values + next, L"ProphecyOverlay=%d", !!draft_prophecy_overlay) + 1;
    next += wsprintfW(values + next, L"MusicVolume=%u", draft_music_volume) + 1;
    values[next] = 0;
    if (!WritePrivateProfileSectionW(L"Options", values, path)) return FALSE;
    shared->mouse_x_remainder = 0;
    shared->mouse_y_remainder = 0;
    shared->mouse_percent = draft_mouse;
    music_volume = draft_music_volume;
    apply_music_volume(music_volume);
    frame_rate = draft_frame_rate;
    wide_viewport = draft_wide_viewport;
    if (prophecy_overlay_enabled != draft_prophecy_overlay) {
        prophecy_overlay_enabled = draft_prophecy_overlay;
        unsigned char *mode = *(void **)0x00612d84;
        const unsigned char *engine = *(void **)0x006c030c;
        if (mode && engine && *(void *const *)(engine + 0x22) == mode) {
            void *root = *(void **)(mode + 0x14);
            if (root) ((GameMethod)0x0054eec0)(root);
        }
    }

    return TRUE;
}

static void register_button(void *container, void *button, const GameRect *bounds,
                            void *font, const char *label, int command) {
    GamePoint offset = {2, 2};
    ((ButtonCtor)0x00550cd0)(button, bounds, font, label, 0, 0, 0, 1, command, 0);
    ((SetPoint)0x004ae3f0)(button, &offset);
    ((SetValue)0x004ae3e0)(button, 0);
    ((SetPointer)0x00551440)(button, (void *)0x006109c8);
    ((SetPointer)0x00551430)(button, *(void **)0x00616a7c);
    ((SetPointer)0x0044bed0)(container, button);
}

static unsigned game_code(unsigned vk) {
    for (unsigned i = 1; i < 100; ++i) {
        if (game_key_table[i] == vk) return i;
    }
    return 0;
}

static unsigned parse_stock_key(const WCHAR *key) {
    if (lstrcmpiW(key, L"MouseLeft") == 0) return TITLE_LEFT_CLICK;
    if (key[0] && !key[1]) return game_code((unsigned)CharUpperW((WCHAR *)(UINT_PTR)key[0]));
    if (key[0] == L'F' && key[1] >= L'1' && key[1] <= L'9') {
        WCHAR *end;
        unsigned f = wcstoul(key + 1, &end, 10);
        if (!*end && f <= 12) return game_code(VK_F1 + f - 1);
    }
    static const struct { const WCHAR *name; unsigned vk; } named[] = {
        {L"Backspace", VK_BACK}, {L"Space", VK_SPACE}, {L"Escape", VK_ESCAPE},
        {L"Tab", VK_TAB}, {L"Home", VK_HOME}, {L"End", VK_END},
        {L"Page Up", VK_PRIOR}, {L"Page Down", VK_NEXT},
        {L"Up", VK_UP}, {L"Down", VK_DOWN}, {L"Left", VK_LEFT}, {L"Right", VK_RIGHT}
    };
    for (size_t i = 0; i < ARRAYSIZE(named); ++i) {
        if (lstrcmpiW(key, named[i].name) == 0) return game_code(named[i].vk);
    }
    return 0;
}

static unsigned native_action_key(unsigned context, const WCHAR *id) {
    // These keys identify the original executable's dispatch targets.
    // The user's physical keys are supplied by Defaults and Overrides.
    static const struct { const WCHAR *id; unsigned vk; } gameplay[] = {
        {L"OpenSideMenu", VK_SPACE}, {L"PauseGame", VK_BACK},
        {L"OpenTeamHandlerPanel", 'T'}, {L"OpenGameSettings", 'O'},
        {L"NormalView", VK_F1}, {L"BirdsEyeView", VK_F2}, {L"StrategicView", VK_F3},
        {L"OpenProvinceInfoPanel", 'I'}, {L"OpenMissionObjectives", 'M'},
        {L"PlaceCaravanCamp", 'L'}, {L"OpenBuildingPanel", 'B'},
        {L"MoveCameraUp", VK_UP}, {L"MoveCameraDown", VK_DOWN},
        {L"MoveCameraLeft", VK_LEFT}, {L"MoveCameraRight", VK_RIGHT},
        {L"Formation1", VK_F9}, {L"Formation2", VK_F10},
        {L"Formation3", VK_F11}, {L"Formation4", VK_F12},
        {L"Stop", 'S'}, {L"HoldPosition", 'H'}, {L"Patrol", 'P'},
        {L"SaveGame", VK_F5}, {L"OpenStorageInfoPanel", 'P'}, {L"OpenDiplomacyPanel", 'D'}
    };
    if (context == TITLE_MENU && lstrcmpW(id, L"ActivatePointedItem") == 0) {
        return TITLE_LEFT_CLICK;
    }
    if (context == DIALOG && lstrcmpW(id, L"CloseActiveDialog") == 0) return game_code(VK_ESCAPE);
    if (context != GAMEPLAY) return 0;
    for (size_t i = 0; i < ARRAYSIZE(gameplay); ++i) {
        if (lstrcmpW(id, gameplay[i].id) == 0) return game_code(gameplay[i].vk);
    }
    return 0;
}
static BOOL assignable(unsigned code) {
    if (!code || code >= 100) return FALSE;
    unsigned vk = game_key_table[code];
    return (vk >= 'A' && vk <= 'Z') || (vk >= VK_F1 && vk <= VK_F12) ||
        (vk >= VK_LEFT && vk <= VK_DOWN) || vk == VK_SPACE || vk == VK_BACK ||
        vk == VK_TAB || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT;
}

static BOOL available_key(size_t row, unsigned code, BOOL use_draft) {
    for (size_t i = 0; i < binding_count; ++i) {
        if (i == row || bindings[i].context != bindings[row].context) continue;
        const Binding *other = &bindings[i];
        unsigned used = use_draft ? other->draft_code : other->active_code;
        if (used == code) return FALSE;
    }
    return TRUE;
}

static void resolve_loaded_bindings(BOOL use_defaults) {
    // All overrides are loaded before checking conflicts so a reassignment
    // can use a stock key freed by another action later in the file.
    BOOL changed;
    do {
        changed = FALSE;
        for (size_t i = 0; i < binding_count; ++i) {
            Binding *binding = &bindings[i];
            unsigned fallback = use_defaults ? binding->stock_code : binding->default_code;
            if (binding->active_code != fallback &&
                !available_key(i, binding->active_code, FALSE)) {
                binding->active_code = fallback;
                changed = TRUE;
            }
        }
    } while (changed);
    for (size_t i = 0; i < binding_count; ++i) {
        if (use_defaults) bindings[i].default_code = bindings[i].active_code;
        bindings[i].draft_code = bindings[i].active_code;
    }
}

static void key_caption(unsigned code, char *caption, size_t size) {
    if (code == TITLE_LEFT_CLICK) {
        snprintf(caption, size, "Left click");
        return;
    }
    unsigned vk = game_key_table[code];
    if (vk >= 'A' && vk <= 'Z') {
        snprintf(caption, size, "%c", (char)vk);
    } else if (vk >= VK_F1 && vk <= VK_F12) {
        snprintf(caption, size, "F%u", vk - VK_F1 + 1);
    } else {
        unsigned scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
        LONG parameter = (LONG)((scan & 0xff) << 16);
        if (scan & 0xff00) parameter |= 1 << 24;
        if (!GetKeyNameTextA(parameter, caption, (int)size)) {
            snprintf(caption, size, "Key %u", code);
        }
    }
}

static BOOL save_bindings(void) {
    if (!bindings_dirty) return TRUE;
    WCHAR path[MAX_PATH];
    if (!get_mod_path(path, L"keybinds.cfg")) return FALSE;
    for (unsigned context = GAMEPLAY; context <= TITLE_MENU; ++context) {
        WCHAR values[2048] = {0};
        size_t used = 0;
        for (size_t i = 0; i < binding_count; ++i) {
            const Binding *binding = &bindings[i];
            if (binding->context == context && binding->editable &&
                binding->draft_code != binding->default_code) {
                used += wsprintfW(values + used, L"%s=%u", binding->id, binding->draft_code) + 1;
            }
        }
        if (!WritePrivateProfileSectionW(override_sections[context], values, path)) return FALSE;
    }    for (size_t i = 0; i < binding_count; ++i) bindings[i].active_code = bindings[i].draft_code;
    bindings_dirty = FALSE;
    return TRUE;
}

static BOOL has_modal(const void *engine) {
    const unsigned char *state = engine;
    void *manager = *(void * const *)(state + 0x22);
    if (!manager) return FALSE;
    const unsigned char *top = ((ChildIterator)0x005507c0)(manager);
    return options_panel || (top && top[0x68]);
}

static BOOL has_active_text_input(const unsigned char *control) {
    if (!control) return FALSE;
    const void *const *vtable = *(const void *const *const *)control;
    // Match the native editable-row input handler, including derived rows.
    if (vtable[2] == ((const void *const *)0x00585b70)[2] &&
        (*(const unsigned short *)(control + 0x4e) & 8) &&
        (control[0x7d] & 1) && !*(const unsigned *)(control + 0x81) &&
        (!(control[0x7d] & 4) ||
         ((unsigned char (__thiscall *)(const void *))0x0054f1a0)(control))) return TRUE;

    // Follow the native dispatch order, stopping behind a modal child.
    typedef const unsigned char *(__thiscall *ControlIterator)(const void *);
    const unsigned char *child = ((ControlIterator)0x005507c0)(control);
    while (child) {
        if (has_active_text_input(child)) return TRUE;
        if (child[0x68]) break;
        child = ((ControlIterator)0x005507b0)(child);
    }
    return FALSE;
}

enum { GROUP_FIRST_KEY = 2, GROUP_COUNT = 10, GROUP_DOUBLE_TAP_MS = 350 };
static void *group_province;
static unsigned group_last_key;
static unsigned group_pending_key;
static DWORD group_last_press;
static unsigned group_held;

static void track_group_key(const unsigned *event, const void *engine) {
    unsigned key = event[1];
    if (event[0] != 8 && event[0] != 16) return;
    if (key == 0 || key >= 100) return;
    void *province = *(void **)0x006a42a8;
    if (!province || shared->title_active || !*camera_settings ||
        has_modal(engine) || group_province != province) {
        group_province = province;
        group_last_key = group_pending_key = group_held = 0;
        if (!province || shared->title_active || !*camera_settings || has_modal(engine)) return;
    }
    if (key < GROUP_FIRST_KEY || key >= GROUP_FIRST_KEY + GROUP_COUNT) {
        if (event[0] == 8) group_last_key = group_pending_key = 0;
        return;
    }
    unsigned mask = 1u << (key - GROUP_FIRST_KEY);
    if (event[0] == 16) {
        group_held &= ~mask;
        return;
    }
    if (group_held & mask) return;
    group_held |= mask;
    typedef unsigned char (__thiscall *KeyHeld)(const void *, unsigned);
    KeyHeld held = (KeyHeld)0x0044f330;
    if (held(engine, 0x39) || held(engine, 0x3a)) {
        group_last_key = group_pending_key = 0;
        return;
    }
    DWORD now = GetTickCount();
    group_pending_key = 0;
    if (group_last_key == key && now - group_last_press <= GROUP_DOUBLE_TAP_MS) {
        group_pending_key = key;
        group_last_key = 0;
    } else {
        group_last_key = key;
    }
    group_last_press = now;
}

__declspec(dllexport) void __cdecl TheocracyFocusLocation(void *province, LONG x, LONG y) {
    typedef void (__thiscall *FocusLocation)(void *, LONG, LONG);
    ((FocusLocation)0x004dd170)(province, x, y);
}

__declspec(dllexport) void __cdecl TheocracyRecallGroup(
        unsigned char *groups, unsigned slot, unsigned char *province) {
    typedef void (__thiscall *Recall)(void *, unsigned, void *);
    typedef unsigned (__thiscall *Count)(const void *);
    typedef void *(__thiscall *Entry)(void *, unsigned);
    typedef void *(__thiscall *Resolve)(void *);
    typedef unsigned char (__thiscall *ByteProperty)(const void *);
    typedef void (__thiscall *WorldBounds)(void *, GameRect *);
    ((Recall)0x004c8c70)(groups, slot, province);
    if (slot >= GROUP_COUNT || !group_pending_key ||
        group_pending_key != slot + GROUP_FIRST_KEY || province != group_province ||
        GetTickCount() - group_last_press > GROUP_DOUBLE_TAP_MS || !*camera_settings) return;
    unsigned player = ((ByteProperty)0x004348b0)(*camera_settings);
    if (groups != province + 0x400f1 + player * 200) return;
    group_pending_key = 0;

    void *members = groups + slot * 20;
    unsigned count = ((Count)0x00567d90)(members);
    void *target = NULL;
    for (unsigned i = 0; i < count; ++i) {
        void *entry = ((Entry)0x004e2fe0)(members, i);
        void *unit = ((Resolve)0x00401c40)(entry);
        if (!unit) continue;
        if (((ByteProperty)0x00407860)(unit)) {
            target = unit;
            break;
        }
        if (!target) target = unit;
    }
    if (target) {
        GameRect bounds;
        ((WorldBounds)0x00498b70)(target, &bounds);
        TheocracyFocusLocation(province, bounds.left + bounds.width / 2,
                              bounds.top + bounds.height / 2);
    }
}

static void remap_title_click(unsigned *event, const void *engine) {
    if (event[1] == 1 && suppress_title_release) {
        suppress_title_release = FALSE;
        event[0] = 0;
        return;
    }
    if (!shared->title_active || event[1] != 0 || has_modal(engine)) return;
    for (size_t i = 0; i < binding_count; ++i) {
        const Binding *binding = &bindings[i];
        if (binding->context == TITLE_MENU && binding->stock_code == TITLE_LEFT_CLICK &&
            binding->active_code != TITLE_LEFT_CLICK) {
            suppress_title_release = TRUE;
            event[0] = 0;
            return;
        }
    }
}
__declspec(dllexport) void __cdecl TheocracyKeyEvent(unsigned *event, const void *engine) {
    track_group_key(event, engine);
    if (event[0] == 4) {
        remap_title_click(event, engine);
        return;
    }
    const unsigned key = event[1];
    if ((event[0] != 8 && event[0] != 16) || key == 0 || key >= 100) return;
    BOOL pressed = event[0] == 8;
    if (!pressed && released_as[key]) {
        unsigned mapped = released_as[key];
        released_as[key] = 0;
        if (mapped == CONSUME_KEY) event[0] = 0;
        else if (mapped == TITLE_LEFT_CLICK) {
            event[0] = 4;
            event[1] = 1;
        } else event[1] = mapped;
        return;
    }
    if (options_panel && controls_page && capture_row >= 0) {
        if (!pressed) return;
        // Modifier transitions must still reach the game. Capturing them
        // would leave its held-key state stale across focus changes.
        const unsigned vk = game_key_table[key];
        if (vk >= VK_LSHIFT && vk <= VK_RMENU) return;
        if (vk == VK_ESCAPE) {
            capture_row = -1;
            controls_notice = NULL;
        } else if (!assignable(key)) {
            controls_notice = "Choose a single letter, function, or navigation key";
        } else if (!available_key((size_t)capture_row, key, TRUE)) {
            controls_notice = "That key is already assigned";
        } else {
            bindings[capture_row].draft_code = key;
            bindings_dirty = TRUE;
            capture_row = -1;
            controls_notice = "Press OK to save changes";
        }
        released_as[key] = CONSUME_KEY;
        event[0] = 0;
        ((GameMethod)0x0054eec0)(options_panel);
        return;
    }
    if (!pressed) return;
    const unsigned char *state = engine;
    void *manager = *(void * const *)(state + 0x22);
    if (!manager || (state[0xaa] & 7)) return;
    // Input dispatch starts at the manager's active UI root. Some editors
    // use a separate screen, so the gameplay modal flag alone misses them.
    if (has_active_text_input(*(const unsigned char *const *)
                              ((const unsigned char *)manager + 0x14))) return;
    unsigned context = has_modal(engine) ? DIALOG :
                       (shared->title_active ? TITLE_MENU : GAMEPLAY);
    // Province modes also carry a palette pointer here. That must not
    // suppress gameplay remapping while the province palette is active.
    if (context == DIALOG && !options_panel &&
        *(void **)((unsigned char *)manager + 0x24)) return;
    if (context == GAMEPLAY && !*camera_settings) return;
    BOOL suppress_stock = FALSE;
    for (size_t i = 0; i < binding_count; ++i) {
        const Binding *binding = &bindings[i];
        if (binding->context != context || !binding->editable ||
            binding->active_code == binding->stock_code) continue;
        if (binding->active_code == key) {
            released_as[key] = (unsigned char)binding->stock_code;
            if (binding->stock_code == TITLE_LEFT_CLICK) {
                event[0] = 4;
                event[1] = 0;
            } else event[1] = binding->stock_code;
            return;
        }
        if (binding->stock_code == key) suppress_stock = TRUE;
    }
    if (suppress_stock) {
        released_as[key] = CONSUME_KEY;
        event[0] = 0;
    }
}
__declspec(dllexport) int __cdecl TheocracyCameraHeld(unsigned stock_code, void *engine) {
    for (size_t i = 0; i < binding_count; ++i) {
        const Binding *binding = &bindings[i];
        if (binding->context != GAMEPLAY || binding->stock_code != stock_code) continue;
        if (binding->active_code != stock_code) {
            void *keyboard = *(void **)0x006c0420;
            if (!keyboard || options_panel) return 0;
            // The Windows keyboard adapter retains the original physical
            // state even when the event dispatcher translates a key.
            return ((unsigned char (__thiscall *)(void *, unsigned))0x00566590)(
                keyboard, binding->active_code);
        }
        break;
    }
    return ((unsigned char (__thiscall *)(void *, unsigned))0x0044f330)(engine, stock_code);
}
static void read_bindings(void) {
    WCHAR path[MAX_PATH];
    binding_count = 0;
    if (!get_mod_path(path, L"keybinds.cfg")) return;
    for (size_t section = 0; section < ARRAYSIZE(binding_sections); ++section) {
        WCHAR entries[4096];
        DWORD length = GetPrivateProfileSectionW(binding_sections[section], entries,
                                                  ARRAYSIZE(entries), path);
        if (!length || length >= ARRAYSIZE(entries) - 2) continue;
        for (WCHAR *line = entries; *line && binding_count < MAX_BINDINGS;
             line += lstrlenW(line) + 1) {
            const WCHAR *equals = wcschr(line, L'=');
            if (!equals || !equals[1]) continue;
            Binding *binding = &bindings[binding_count];
            size_t id_length = (size_t)(equals - line);
            if (id_length >= ARRAYSIZE(binding->id)) continue;
            wmemcpy(binding->id, line, id_length);
            binding->id[id_length] = 0;
            binding->context = (unsigned)section;
            binding->stock_code = native_action_key(binding->context, binding->id);
            unsigned configured = parse_stock_key(equals + 1);
            binding->default_code = assignable(configured) ? configured : binding->stock_code;
            binding->active_code = binding->stock_code;
            binding->draft_code = binding->stock_code;
            char *action = binding->action;
            size_t written = 0;
            for (const WCHAR *p = line; p < equals && written < 60; ++p) {
                BOOL upper = *p >= L'A' && *p <= L'Z';
                BOOL digit = *p >= L'0' && *p <= L'9';
                BOOL previous_word = p != line &&
                    ((p[-1] >= L'a' && p[-1] <= L'z') || (p[-1] >= L'0' && p[-1] <= L'9'));
                if ((upper || digit) && previous_word) action[written++] = ' ';
                action[written++] = *p <= 127 ? (char)*p : '?';
            }
            action[written] = '\0';
            const WCHAR *key = equals + 1;
            if (lstrcmpW(key, L"MouseLeft") == 0) key = L"Left click";
            if (lstrcmpW(key, L"Ctrl+Number") == 0) key = L"Ctrl + #";
            if (WideCharToMultiByte(CP_ACP, 0, key, -1, bindings[binding_count].key,
                                    sizeof bindings[binding_count].key, NULL, NULL)) {
                ++binding_count;
            }
        }
    }
    for (size_t i = 0; i < binding_count; ++i) {
        Binding *binding = &bindings[i];
        binding->editable = binding->stock_code && available_key(i, binding->stock_code, FALSE);
    }
    for (size_t i = 0; i < binding_count; ++i) {
        Binding *binding = &bindings[i];
        binding->active_code = binding->editable ? binding->default_code : binding->stock_code;
    }
    resolve_loaded_bindings(TRUE);
    for (size_t i = 0; i < binding_count; ++i) {
        Binding *binding = &bindings[i];
        WCHAR setting[32];
        GetPrivateProfileStringW(override_sections[binding->context], binding->id, L"",
                                 setting, ARRAYSIZE(setting), path);
        WCHAR *end;
        unsigned code = wcstoul(setting, &end, 10);
        if (end == setting || *end) code = parse_stock_key(setting);
        if (binding->editable && (assignable(code) ||
            (binding->context == TITLE_MENU && code == TITLE_LEFT_CLICK))) {
            binding->active_code = code;
        }
    }
    resolve_loaded_bindings(FALSE);
}

static GamePoint binding_position(size_t index) {
    return (GamePoint){37 + (LONG)(index / CONTROLS_ROWS) * 263,
                       53 + (LONG)(index % CONTROLS_ROWS) * 19};
}
static void change_page(void *panel) {
    MoveControl move = (MoveControl)0x00450860;
    controls_page = !controls_page;
    capture_row = -1;
    controls_notice = NULL;
    if (controls_page) {
        if (!controls_art_ready) {
            WCHAR path[MAX_PATH];
            if (get_mod_path(path, L"ControlsBackground.raw") &&
                GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
                ((LoadGameArt)0x00546cf0)(controls_art,
                    "Theocracy Improvements Mod/ControlsBackground.raw", 1);
                controls_art_ready = TRUE;
            }
        }
        game_control_count = 0;
        ChildIterator first = (ChildIterator)0x00429800;
        ChildIterator next = (ChildIterator)0x00418eb0;
        for (void *child = first(panel); child; child = next(child)) {
            if (child == page_button || child == (unsigned char *)panel + 0x482 ||
                child == reset_button) continue;
            unsigned id = *(unsigned short *)((unsigned char *)child + 0x38);
            if (id >= BINDING_ROW && id < BINDING_ROW + MAX_BINDINGS) continue;
            if (game_control_count == MAX_CHILDREN) break;
            GameRect *bounds = (GameRect *)((unsigned char *)child + 0x28);
            game_controls[game_control_count].control = child;
            game_controls[game_control_count].position = (GamePoint){bounds->left, bounds->top};
            ++game_control_count;
            move(child, bounds->left, -800, 0);
        }
    } else {
        for (size_t i = 0; i < game_control_count; ++i) {
            GamePoint position = game_controls[i].position;
            move(game_controls[i].control, position.x, position.y, 0);
        }
    }
    for (size_t i = 0; i < binding_count; ++i) {
        GamePoint position = binding_position(i);
        move(row_buttons[i], position.x, controls_page ? position.y : -800, 0);
    }
    move(reset_button, 42, controls_page ? 365 : -800, 0);
    ((SetPointer)0x00456c20)(page_button, controls_page ? "Game" : "Controls");
    ((GameMethod)0x0054eec0)(panel);
}

static void draw_controls(void *panel, void *surface, const GamePoint *origin, void *clip) {
    void **background = (void **)((unsigned char *)panel + 0x69);
    void *stock = *background;
    if (controls_art_ready) *background = controls_art;
    ((PanelDraw)0x0044c520)(panel, surface, origin, clip);
    *background = stock;
    GameDrawText draw = (GameDrawText)0x0054c750;
    void *font = (void *)0x00612a88;
    GamePoint title_size;
    void *title_font = (void *)0x006125a0;
    ((MeasureText)0x004ad680)(&title_size, title_font, "Controls");
    const GameRect *frame = (const GameRect *)((unsigned char *)panel + 0x28);
    draw(surface, title_font, "Controls",
         origin->x + (frame->width - title_size.x) / 2, origin->y + 13, clip, 0);
    if (!binding_count) {
        draw(surface, font, "No bindings found in keybinds.cfg",
             origin->x + 40, origin->y + 55, clip, 0);
    }
    for (size_t i = 0; i < binding_count; ++i) {
        GamePoint position = binding_position(i);
        LONG left = origin->x + position.x;
        LONG top = origin->y + position.y;
        const Binding *binding = &bindings[i];
        const char *key = binding->key;
        char caption[32];
        if ((int)i == capture_row) key = "Press a key";
        else if (binding->editable) {
            key_caption(binding->draft_code, caption, sizeof caption);
            key = caption;
        }
        draw(surface, font, binding->action, left, top, clip, 0);
        draw(surface, font, key, left + 168, top, clip, 0);
    }
    if (controls_notice) draw(surface, font, controls_notice,
        origin->x + 39, origin->y + 343, clip, 0);
}
static void __thiscall options_draw(void *panel, void *surface,
                                    const GamePoint *origin, void *clip) {
    if (controls_page) {
        draw_controls(panel, surface, origin, clip);
        return;
    }
    ((PanelDraw)0x004c7420)(panel, surface, origin, clip);
    GameDrawText draw = (GameDrawText)0x0054c750;
    void *font = (void *)0x00612a88;
    char music_label[32];
    snprintf(music_label, sizeof music_label, "Music Volume: %u%%", draft_music_volume);
    draw(surface, font, music_label, origin->x + 39, origin->y + MUSIC_SLIDER_Y - 15, clip, 0);
    const char *low = ((LocalizedText)0x00401cc0)((void *)0x006a3988);
    const char *high = ((LocalizedText)0x00401cc0)((void *)0x006a3880);
    draw(surface, font, low, origin->x + 39, origin->y + MUSIC_SLIDER_Y, clip, 0);
    draw(surface, font, high, origin->x + 177, origin->y + MUSIC_SLIDER_Y, clip, 0);
    LONG value = ((ReadSlider)0x00486630)(mouse_slider);
    snprintf(mouse_label, sizeof mouse_label, "Mouse Speed: %ld%%", value);
    draw(surface, font, mouse_label, origin->x + 39, origin->y + MOUSE_SLIDER_Y - 15, clip, 0);
    draw(surface, font, ((LocalizedText)0x00401cc0)((void *)0x006a3988),
         origin->x + 39, origin->y + MOUSE_SLIDER_Y, clip, 0);
    draw(surface, font, ((LocalizedText)0x00401cc0)((void *)0x006a3880),
         origin->x + 177, origin->y + MOUSE_SLIDER_Y, clip, 0);
    draw(surface, font, save_failed ? "Could not save Options.ini" : "Skip opening videos",
         origin->x + 64, origin->y + SKIP_VIDEOS_Y, clip, 0);
}
static void * __thiscall destroy_options(void *panel, unsigned flags) {
    for (size_t i = 0; i < binding_count; ++i) ((GameMethod)0x005511a0)(row_buttons[i]);
    ((GameMethod)0x005511a0)(reset_button);
    ((GameMethod)0x005511a0)(frame_rate_button);
    ((GameMethod)0x005511a0)(wide_viewport_button);
    ((GameMethod)0x005511a0)(prophecy_overlay_button);
    ((GameMethod)0x005511a0)(page_button);
    ((GameMethod)0x00450a50)(mouse_slider);
    ((GameMethod)0x005511a0)(skip_gem);
    *(void **)panel = (void *)0x0058796c;
    apply_music_volume(music_volume);
    options_panel = NULL;
    return ((PanelDtor)0x004c7dd0)(panel, flags);
}

static unsigned read_music_slider(void *panel) {
    unsigned value = ((ReadSlider)0x00486630)((unsigned char *)panel + 0x3ef);
    return (value * 100u + 127u) / 255u;
}

static BOOL commit_options(void *panel) {
    draft_music_volume = read_music_slider(panel);
    draft_mouse = ((ReadSlider)0x00486630)(mouse_slider);
    if (save_options() && save_bindings()) return TRUE;
    controls_notice = "Could not save settings";
    save_failed = TRUE;
    ((GameMethod)0x0054eec0)(panel);
    return FALSE;
}

static unsigned char __thiscall options_input(void *panel, const unsigned *event) {
    if (event[0] == 8 && (event[1] == 0x1a || event[1] == 1 || event[1] == 0x48)
        && !commit_options(panel)) return 0;
    void *previous = use_title_scroll_settings();
    unsigned char result = ((PanelInput)0x004c6f90)(panel, event);
    *camera_settings = previous;
    return result;
}

static void __thiscall options_event(void *panel, const GameEvent *event) {
    if (!event || !event->control) return;
    const unsigned command = *(unsigned short *)((unsigned char *)event->control + 0x38);
    if (command == SWITCH_SETTINGS_PAGE) {
        change_page(panel);
        return;
    }
    if (!controls_page && command == FRAME_RATE) {
        draft_frame_rate = draft_frame_rate == 0 ? 30 : draft_frame_rate == 30 ? 60 : draft_frame_rate == 60 ? 144 : 0;
        ((SetPointer)0x00456c20)(frame_rate_button, frame_rate_caption(draft_frame_rate));
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (!controls_page && command == WIDE_VIEWPORT) {
        draft_wide_viewport = !draft_wide_viewport;
        ((SetPointer)0x00456c20)(wide_viewport_button, wide_viewport_caption(draft_wide_viewport));
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (!controls_page && command == PROPHECY_OVERLAY) {
        draft_prophecy_overlay = !draft_prophecy_overlay;
        ((SetPointer)0x00456c20)(prophecy_overlay_button, prophecy_overlay_caption(draft_prophecy_overlay));
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (controls_page && command == RESET_BINDS) {
        for (size_t i = 0; i < binding_count; ++i) bindings[i].draft_code = bindings[i].default_code;
        bindings_dirty = TRUE;
        capture_row = -1;
        controls_notice = "Defaults restored. Press OK to save.";
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (controls_page && command >= BINDING_ROW && command < BINDING_ROW + binding_count) {
        size_t row = command - BINDING_ROW;
        capture_row = bindings[row].editable ? (int)row : -1;
        controls_notice = capture_row >= 0 ? "Press a new key or Escape to cancel" :
            "This binding cannot be edited yet";
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (!controls_page && event->control == (unsigned char *)panel + 0x3ef) {
        unsigned value = (unsigned)(UINT_PTR)event->argument & 0xffffu;
        draft_music_volume = (min(value, 255u) * 100u + 127u) / 255u;
        apply_music_volume(draft_music_volume);
        ((GameMethod)0x0054eec0)(panel);
        return;
    }
    if (command <= 6) {
        if (command == 0 && !commit_options(panel)) return;
        void *previous = use_title_scroll_settings();
        ((PanelEvent)0x004c7010)(panel, event);
        if (command == 6) apply_music_volume(draft_music_volume);
        *camera_settings = previous;
        return;
    }
    if (command == MOUSE_SLIDER || command == SKIP_VIDEOS) {
        ((GameMethod)0x0054eec0)(panel);
    }
}

static void attach_options(void *panel) {
    if (options_panel) return;
    options_panel = panel;
    WCHAR path[MAX_PATH];
    draft_mouse = shared->mouse_percent;
    draft_music_volume = music_volume;
    draft_frame_rate = frame_rate;
    draft_wide_viewport = wide_viewport;
    draft_prophecy_overlay = prophecy_overlay_enabled;
    BOOL skip = get_mod_path(path, L"Options.ini") &&
        GetPrivateProfileIntW(L"Options", L"SkipOpeningVideos", 0, path) == 1;
    save_failed = FALSE;
    controls_page = FALSE;
    capture_row = -1;
    controls_notice = NULL;
    bindings_dirty = FALSE;
    read_bindings();

    for (int i = 0; i < 6; ++i) panel_vtable[i] = ((void **)0x0058796c)[i];
    panel_vtable[0] = (void *)destroy_options;
    panel_vtable[1] = (void *)options_draw;
    panel_vtable[2] = (void *)options_input;
    panel_vtable[3] = (void *)options_event;
    *(void ***)panel = panel_vtable;

    GameRect *cd_tracks = (GameRect *)((unsigned char *)panel + 0x156 + 0x28);
    cd_tracks->top = CD_TRACKS_Y;
    unsigned char *stock = panel;
    GameRect *ambient_bounds = (GameRect *)(stock + 0x35c + 0x28);
    GameRect *scroll_bounds = (GameRect *)(stock + 0x236 + 0x28);
    unsigned char *music_slider = stock + 0x3ef;
    GameRect *music_bounds = (GameRect *)(music_slider + 0x28);
    ambient_bounds->top = AMBIENT_SLIDER_Y;
    scroll_bounds->top = SCROLL_SLIDER_Y;
    music_bounds->top = MUSIC_SLIDER_Y;
    ((SetValue)0x00450e00)(music_slider, (draft_music_volume * 255u + 50u) / 100u);
    ((SetPointer)0x0044bed0)(panel, music_slider);
    GamePoint gem_position = {38, SKIP_VIDEOS_Y};
    ((GemCtor)0x005509a0)(skip_gem, &gem_position,
        (void *)0x006a3af0, (void *)0x006a38c8, 1, 0, 1, SKIP_VIDEOS, 0);
    ((SetPointer)0x00551430)(skip_gem, *(void **)0x00616a7c);
    ((SetPointer)0x00551440)(skip_gem, (void *)0x006109c8);
    ((SetPointer)0x0044bed0)(panel, skip_gem);
    ((SetValue)0x00451d00)(skip_gem, 1);
    if (skip) ((GameMethod)0x005514d0)(skip_gem);

    GamePoint slider_position = {88, MOUSE_SLIDER_Y};
    ((SliderCtor)0x00450410)(mouse_slider, &slider_position, 0,
        (void *)0x006a3a30, (void *)0x006a39d0, 25, 200, 0, MOUSE_SLIDER, 0);
    ((SetPointer)0x004c7740)(mouse_slider, *(void **)0x00616a7c);
    ((SetPointer)0x004c7750)(mouse_slider, (void *)0x00612be8);
    ((SetValue)0x00450e00)(mouse_slider, draft_mouse);
    ((SetPointer)0x0044bed0)(panel, mouse_slider);

    const GamePoint button_position = {324, 367};
    const GamePoint button_offset = {1, 1};
    ((SkinnedButtonCtor)0x00551000)(page_button, &button_position,
        (void *)0x00612420, (void *)0x006123d8, (void *)0x006b6a18,
        "Controls", 0, &button_offset, 0, 0, 1, SWITCH_SETTINGS_PAGE, 0);
    ((SetPointer)0x00551430)(page_button, *(void **)0x00616a7c);
    ((SetPointer)0x00551440)(page_button, (void *)0x006109c8);
    ((SetPointer)0x0044bed0)(panel, page_button);
    void *font = (void *)0x00612a88;
    const GameRect frame_rate_bounds = {39, FRAME_RATE_Y, 172, 19};
    register_button(panel, frame_rate_button, &frame_rate_bounds, font,
                    frame_rate_caption(draft_frame_rate), FRAME_RATE);
    const GameRect wide_viewport_bounds = {39, WIDE_VIEWPORT_Y, 197, 19};
    register_button(panel, wide_viewport_button, &wide_viewport_bounds, font,
                    wide_viewport_caption(draft_wide_viewport), WIDE_VIEWPORT);
    const GameRect prophecy_overlay_bounds = {39, PROPHECY_OVERLAY_Y, 197, 19};
    register_button(panel, prophecy_overlay_button, &prophecy_overlay_bounds, font,
                    prophecy_overlay_caption(draft_prophecy_overlay), PROPHECY_OVERLAY);
    const GameRect reset_bounds = {42, -800, 158, 22};
    register_button(panel, reset_button, &reset_bounds, font, "Revert to Default", RESET_BINDS);
    for (size_t i = 0; i < binding_count; ++i) {
        const GameRect row = {0, -800, 246, 19};
        register_button(panel, row_buttons[i], &row, font, "", BINDING_ROW + (int)i);
    }
}

static void open_options(void) {
    if (options_panel) return;
    void *allocation = ((void *(__cdecl *)(unsigned))0x0056cf10)(0x642);
    if (!allocation) return;
    void *previous = use_title_scroll_settings();
    if (!previous) ((GameMethod)0x0047e430)(title_scroll_settings);
    void *panel = ((PanelCtor)0x004c6a50)(allocation, 0);
    *camera_settings = previous;
    ((ShowPanel)0x00471fb0)(*(void **)0x006c030c, panel, 1);
}
__declspec(dllexport) void __cdecl TheocracyMenuAction(
    int action, void *screen, void *help, void *credits) {
    if (action == 1) { open_options(); return; }
    if (action == 3) { attach_options(screen); return; }
    if (action == 2) {
        if (shared->title_active) {
            shared->title_active = 0;
            ((GameMethod)0x005511a0)(options_control);
        }
        return;
    }
    const GameRect *help_rect = (const GameRect *)((unsigned char *)help + 0x28);
    const GameRect *credits_rect = (const GameRect *)((unsigned char *)credits + 0x28);
    GameRect bounds = *help_rect;
    bounds.top = (help_rect->top + credits_rect->top) / 2;
    GamePoint size;
    void *font = (void *)0x0069bc78;
    ((MeasureText)0x004ad680)(&size, font, "Options");
    bounds.width = size.x;
    register_button(screen, options_control, &bounds, font, "Options", 12);
    /* Apply saved audio on entry, even if the player never opens Options. */
    if (*(void **)0x006c0458 && *(void **)0x006bd8c0) {
        void *previous = use_title_scroll_settings();
        ((GameMethod)0x0047e430)(*camera_settings);
        *camera_settings = previous;
    }
    shared->title_active = 1;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) module = instance;
    return TRUE;
}




















/* Province zoom uses the stock software surface and leaves the HUD draw at 1:1. */
typedef void (__thiscall *WorldDraw)(void *, ProvinceSurface *, const GamePoint *);
typedef GamePoint *(__thiscall *LocalPoint)(void *, GamePoint *);

static void *zoom_province;
static void *zoom_viewport;
static int zoom_distance = 100;
static int zoom_wheel_remainder;
static int zoom_left, zoom_top, zoom_width, zoom_height;
static void *probe_visible_province;
static GamePoint probe_visible_camera;
static BOOL probe_rendering;
static void probe_align_point(void *viewport, GamePoint *point);
static int zoom_view_width, zoom_view_height;
static unsigned short *zoom_pixels;
static SIZE_T zoom_capacity;

typedef struct { int pixel, next; unsigned weight; } ZoomSample;

static ZoomSample zoom_sample(int output, int source_size, int output_size) {
    /* Map pixel centers. When enlarging, blend only at source pixel edges. */
    int position = ((2 * output + 1) * source_size * 16) / output_size - 16;
    if (position <= 0) return (ZoomSample){0, 0, 0};
    int pixel = position / 32;
    if (pixel >= source_size - 1)
        return (ZoomSample){source_size - 1, source_size - 1, 0};
    int weight = position % 32;
    if (source_size < output_size) {
        weight = 16 + (weight - 16) * output_size / source_size;
        if (weight < 0) weight = 0;
        if (weight > 32) weight = 32;
    }
    return (ZoomSample){pixel, pixel + 1, (unsigned)weight};
}

static unsigned short blend_rgb565(unsigned a, unsigned b, unsigned weight) {
    const unsigned lanes = 0x07e0f81f;
    a = (a | (a << 16)) & lanes;
    b = (b | (b << 16)) & lanes;
    unsigned color = ((a * (32 - weight) + b * weight + 0x02008010) >> 5) & lanes;
    return (unsigned short)(color | (color >> 16));
}

static const unsigned short *zoom_filter_row(int row, const unsigned short *source,
        const ZoomSample *horizontal, int width, unsigned short *filtered,
        int *cached_row) {
    if (row == *cached_row) return filtered;
    for (int x = 0; x < width; ++x) {
        ZoomSample sample = horizontal[x];
        filtered[x] = blend_rgb565(source[sample.pixel], source[sample.next], sample.weight);
    }
    *cached_row = row;
    return filtered;
}

__declspec(dllexport) void __cdecl TheocracyZoomWheel(int delta) {
    void *engine = *(void **)0x006c030c;
    if (!zoom_viewport || shared->title_active || !engine || has_modal(engine) ||
        zoom_province != *(void **)0x006a42a8)
        return;

    zoom_wheel_remainder += delta;
    int steps = zoom_wheel_remainder / WHEEL_DELTA;
    zoom_wheel_remainder %= WHEEL_DELTA;
    int distance = zoom_distance - steps * 5;
    zoom_distance = distance < 70 ? 70 : distance > 150 ? 150 : distance;
}

static void map_viewport_point(void *viewport, GamePoint *point) {
    if (viewport == zoom_viewport && zoom_width && zoom_height) {
        point->x = point->x * zoom_width / zoom_view_width + zoom_left;
        point->y = point->y * zoom_height / zoom_view_height + zoom_top;
    }
    probe_align_point(viewport, point);
}

static unsigned char __thiscall check_world_pointer_bounds(void *province, const GamePoint *point) {
    typedef unsigned char (__thiscall *CheckBounds)(void *, const GamePoint *);
    void *viewport = *(void **)((unsigned char *)province + 0x40daf);
    GamePoint screen;
    // The viewport projects its pointer before dispatching it to both the
    // button handlers and the tick. Test acceptance against the widget.
    if (viewport && viewport == zoom_viewport) {
        ((LocalPoint)0x0054f160)(viewport, &screen);
        point = &screen;
    }
    return ((CheckBounds)0x004dd360)(province, point);
}

typedef GamePoint *(__thiscall *AddPoints)(GamePoint *, GamePoint *, const GamePoint *);

static void *drag_province;
static GamePoint drag_start;

static GamePoint *__thiscall capture_drag_anchor(GamePoint *camera, GamePoint *output,
                                                const GamePoint *point) {
    unsigned char *province = (unsigned char *)camera - 0x40da7;
    void *viewport = *(void **)(province + 0x40daf);
    drag_province = viewport ? province : NULL;
    if (viewport)
        ((LocalPoint)0x0054f160)(viewport, &drag_start);
    return ((AddPoints)0x00430610)(camera, output, point);
}

static LONG clamp_drag_coordinate(LONG value, LONG size) {
    return value < 0 ? 0 : value >= size ? size - 1 : value;
}

static void paint_zoom_drag(ProvinceSurface *surface, const GameRect *viewport, GamePoint end) {
    LONG x0 = clamp_drag_coordinate(drag_start.x, viewport->width);
    LONG x1 = clamp_drag_coordinate(end.x, viewport->width);
    LONG y0 = clamp_drag_coordinate(drag_start.y, viewport->height);
    LONG y1 = clamp_drag_coordinate(end.y, viewport->height);
    LONG left = viewport->left + min(x0, x1), right = viewport->left + max(x0, x1);
    LONG top = viewport->top + min(y0, y1), bottom = viewport->top + max(y0, y1);
    for (LONG y = top; y <= bottom; ++y) {
        unsigned short *row = (void *)((unsigned char *)surface->pixels + y * surface->pitch);
        if (y == top || y == bottom)
            for (LONG x = left; x <= right; ++x)
                row[x] = 0xffe0;
        else
            row[left] = row[right] = 0xffe0;
    }
}

static void refresh_wide_province_hud(void *viewport, ProvinceSurface *surface) {
    typedef void (__thiscall *PaintControl)(void *, void *);
    unsigned char *root = *(void **)((unsigned char *)viewport + 0xc);
    if (!root || root + 0x1103b != viewport)
        return;
    void *hud = root + 0x11277;
    ((GameMethod)0x0054eec0)(hud);
    ((PaintControl)0x0054eef0)(hud, surface);
}

__declspec(dllexport) GamePoint *__cdecl TheocracyZoomPoint(void *viewport, GamePoint *point) {
    ((LocalPoint)0x0054f160)(viewport, point);
    map_viewport_point(viewport, point);
    return point;
}

__declspec(dllexport) ULONGLONG __cdecl TheocracyDragPoint(void *province, LONG x, LONG y) {
    void *viewport = *(void **)((unsigned char *)province + 0x40daf);
    GamePoint point = {x, y};
    if (viewport && viewport == zoom_viewport) {
        const GameRect *bounds = (const void *)((unsigned char *)viewport + 0x28);
        // The tick clamps its projected point to screen bounds before calling
        // us. Recover the actual screen point and project it exactly once.
        ((LocalPoint)0x0054f160)(viewport, &point);
        point.x = clamp_drag_coordinate(point.x, bounds->width);
        point.y = clamp_drag_coordinate(point.y, bounds->height);
        map_viewport_point(viewport, &point);
    }
    return (ULONGLONG)(DWORD)point.x | ((ULONGLONG)(DWORD)point.y << 32);
}

__declspec(dllexport) void __cdecl TheocracyZoomDraw(
        void *province, ProvinceSurface *surface, const GamePoint *origin) {
    const WorldDraw draw = (WorldDraw)0x004d5240;
    unsigned char *state = province;
    void *viewport = *(void **)(state + 0x40daf);
    int mode = *(int *)(state + 0x40b17);
    zoom_viewport = NULL;
    zoom_width = 0;
    zoom_height = 0;
    if (province != zoom_province) {
        zoom_province = province;
        zoom_distance = 100;
        zoom_wheel_remainder = 0;
    }
    if (mode != 0 && viewport && surface && surface->width > PROVINCE_STOCK_WIDTH) {
        if (mode == 1) {
            // Bird's Eye caches stationary terrain in an 800-pixel surface.
            const GamePoint *camera = (const GamePoint *)(state + 0x40da7);
            GamePoint *cached_camera = (GamePoint *)0x006a40b8;
            cached_camera->x = camera->x ^ 1;
        }
        draw(province, surface, origin);
        refresh_wide_province_hud(viewport, surface);
        return;
    }
    if (!viewport || !surface || surface->vtable != 0x005898e8 ||
        surface->format != 5 || !surface->pixels || mode != 0) {
        draw(province, surface, origin);
        return;
    }

    GameRect *rect = (GameRect *)((unsigned char *)viewport + 0x28);
    const GameRect original = *rect;
    enum { MAX_ZOOM_VIEW_WIDTH = PROVINCE_MAX_WIDTH };
    ZoomSample horizontal[MAX_ZOOM_VIEW_WIDTH];
    if (original.left < 0 || original.top < 0 ||
        original.width <= 0 || original.height <= 0 ||
        original.width > MAX_ZOOM_VIEW_WIDTH ||
        original.width > surface->width - original.left ||
        original.height > surface->height - original.top) {
        draw(province, surface, origin);
        return;
    }
    zoom_viewport = viewport;
    if (zoom_distance == 100) {
        draw(province, surface, origin);
        if (surface->width > PROVINCE_STOCK_WIDTH)
            refresh_wide_province_hud(viewport, surface);
        return;
    }

    const int width = (original.width * zoom_distance + 50) / 100;
    const int height = (original.height * zoom_distance + 50) / 100;
    const int scratch_width = original.left + width;
    const int scratch_height = original.top + height;
    const SIZE_T count = (SIZE_T)scratch_width * scratch_height;
    if (count > zoom_capacity) {
        HANDLE heap = GetProcessHeap();
        unsigned short *pixels = zoom_pixels
            ? HeapReAlloc(heap, 0, zoom_pixels, count * sizeof(*pixels))
            : HeapAlloc(heap, 0, count * sizeof(*pixels));
        if (!pixels) {
            draw(province, surface, origin);
            return;
        }
        zoom_pixels = pixels;
        zoom_capacity = count;
    }
    memset(zoom_pixels, 0, count * sizeof(*zoom_pixels));

    const ProvinceSurface original_surface = *surface;
    GamePoint *camera = (GamePoint *)(state + 0x40da7);
    const GamePoint original_camera = *camera;
    zoom_left = (original.width - width) / 2;
    zoom_top = (original.height - height) / 2;
    rect->width = width;
    rect->height = height;
    camera->x += zoom_left;
    camera->y += zoom_top;
    surface->width = scratch_width;
    surface->height = scratch_height;
    surface->pixels = zoom_pixels;
    surface->pitch = scratch_width * sizeof(*zoom_pixels);
    surface->auxiliary_pitch = surface->pitch;
    GameRect *native_drag = (void *)(state + 0x40e36);
    GameRect saved_drag = *native_drag;
    void *engine = *(void **)0x006c030c;
    BOOL drawing_drag = drag_province == province && engine &&
        (((unsigned (__thiscall *)(void *))0x0054fd10)(engine) & 1) &&
        saved_drag.width > 0 && saved_drag.height > 0;
    if (drawing_drag)
        native_drag->width = 0;
    draw(province, surface, origin);
    if (drawing_drag)
        *native_drag = saved_drag;
    *surface = original_surface;
    *camera = original_camera;
    *rect = original;

    for (int x = 0; x < original.width; ++x)
        horizontal[x] = zoom_sample(x, width, original.width);
    unsigned short filtered[2][MAX_ZOOM_VIEW_WIDTH];
    int cached_rows[2] = {-1, -1};
    const unsigned short *sample_origin =
        zoom_pixels + original.top * scratch_width + original.left;
    for (int y = 0; y < original.height; ++y) {
        unsigned short *destination = (unsigned short *)(
            (unsigned char *)surface->pixels + (original.top + y) * surface->pitch)
            + original.left;
        ZoomSample sample_y = zoom_sample(y, height, original.height);
        int upper_slot = sample_y.pixel % 2;
        const unsigned short *upper = zoom_filter_row(sample_y.pixel,
            sample_origin + sample_y.pixel * scratch_width, horizontal, original.width,
            filtered[upper_slot], &cached_rows[upper_slot]);
        if (sample_y.weight == 0) {
            memcpy(destination, upper, original.width * sizeof(*upper));
            continue;
        }
        int lower_slot = sample_y.next % 2;
        const unsigned short *lower = zoom_filter_row(sample_y.next,
            sample_origin + sample_y.next * scratch_width, horizontal, original.width,
            filtered[lower_slot], &cached_rows[lower_slot]);
        for (int x = 0; x < original.width; ++x)
            destination[x] = blend_rgb565(upper[x], lower[x], sample_y.weight);
    }
    zoom_width = width;
    zoom_height = height;
    zoom_view_width = original.width;
    zoom_view_height = original.height;
    if (drawing_drag) {
        GamePoint end;
        ((LocalPoint)0x0054f160)(viewport, &end);
        paint_zoom_drag(surface, &original, end);
    }
    if (surface->width > PROVINCE_STOCK_WIDTH)
        refresh_wide_province_hud(viewport, surface);
}


/* Isolated 30 Hz presentation probe. Only the province main thread uses these. */
static unsigned char *probe_ui;
static unsigned char *probe_province;
static BOOL probe_skip_stock_present;
static BOOL probe_presented_since_stock;
static volatile BOOL frame_cursor_owned;
static GamePoint probe_previous, probe_current;
static LONGLONG probe_snapshot_time, probe_next_present, probe_render_budget;

typedef struct {
    volatile unsigned char submitted;
    unsigned char padding[3];
    volatile LONG x, y;
    volatile LONG pointer_delta_x, pointer_delta_y;
    volatile LONG pointer_samples;
} ProbePresentation;

static ProbePresentation *const probe_metrics = (ProbePresentation *)0x006c3f80;

static void probe_align_point(void *viewport, GamePoint *point) {
    unsigned char *province = *(void **)0x006a42a8;
    if (!province || probe_visible_province != province || probe_rendering ||
        *(void **)(province + 0x40daf) != viewport || *(int *)(province + 0x40b17) != 0)
        return;
    const GamePoint *camera = (const GamePoint *)(province + 0x40da7);
    LONG dx = probe_visible_camera.x - camera->x;
    LONG dy = probe_visible_camera.y - camera->y;
    point->x += dx;
    point->y += dy;
    probe_metrics->pointer_delta_x = dx;
    probe_metrics->pointer_delta_y = dy;
    ++probe_metrics->pointer_samples;
}

static LONGLONG probe_clock(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

__declspec(dllexport) void __cdecl TheocracyProbeFlip(void *graphics) {
    if (!probe_skip_stock_present) ((GameMethod)0x0054b4a0)(graphics);
}

__declspec(dllexport) void __cdecl TheocracyFrameDrawCursor(void *cursor) {
    if (!probe_skip_stock_present) ((GameMethod)0x00563590)(cursor);
}

__declspec(dllexport) void __cdecl TheocracyFrameRestoreCursor(void *cursor) {
    if (!probe_skip_stock_present) ((GameMethod)0x005635d0)(cursor);
}

static void present_with_cursor(void *engine, void *graphics) {
    typedef void *(__thiscall *GetObject)(void *);
    void *manager = ((GetObject)0x004bd0a0)(engine);
    void *cursor = manager ? ((GetObject)0x00550620)(manager) : NULL;
    if (cursor) TheocracyFrameDrawCursor(cursor);
    ((GameMethod)0x0054b4a0)(graphics);
    if (cursor) TheocracyFrameRestoreCursor(cursor);
}

static BOOL probe_active(unsigned char *province) {
    void *engine = *(void **)0x006c030c;
    return frame_rate && province && engine && *(void **)(province + 0x40daf) &&
           *(void **)((unsigned char *)engine + 0x22) == *(void **)0x006b9e70 &&
           *(int *)(province + 0x40b17) == 0 && !shared->title_active && !has_modal(engine);
}

__declspec(dllexport) void __cdecl TheocracyFrameRefreshCursor(void *cursor) {
    if (!frame_cursor_owned) ((GameMethod)0x00563670)(cursor);
}

__declspec(dllexport) void __cdecl TheocracyProbePresent(unsigned char *ui) {
    unsigned char *province = *(void **)0x006a42a8;
    BOOL active = probe_active(province);
    if (!active || probe_province != province || probe_ui != ui) {
        frame_cursor_owned = FALSE;
        probe_next_present = 0;
        probe_render_budget = 0;
        probe_presented_since_stock = FALSE;
        probe_province = active ? province : NULL;
        probe_ui = active ? ui : NULL;
        if (active) probe_current = *(GamePoint *)(province + 0x40da7);
    }
    if (active) {
        probe_previous = probe_current;
        probe_current = *(GamePoint *)(province + 0x40da7);
        probe_snapshot_time = probe_clock();
    }
    /* Suppress the stock flip only if an extra frame was actually presented. */
    probe_skip_stock_present = active && probe_presented_since_stock;
    probe_presented_since_stock = FALSE;
    if (!probe_skip_stock_present) probe_visible_province = NULL;
    ((GameMethod)0x0054f3e0)(ui);
    probe_skip_stock_present = FALSE;
}

static LONG probe_interpolate(LONG from, LONG to, LONGLONG elapsed, LONGLONG interval) {
    return from + (LONG)((to - from) * elapsed / interval);
}

__declspec(dllexport) void __cdecl TheocracyProbeWait(unsigned microseconds) {
    typedef void (__cdecl *Wait)(unsigned);
    typedef void *(__thiscall *GetSurface)(void *);
    typedef void (__thiscall *Paint)(void *, void *);
    typedef void *(__cdecl *GetGraphics)(void);
    Wait native_wait = (Wait)0x0055b9e0;
    unsigned char *province = *(void **)0x006a42a8;
    if (!probe_ui || probe_province != province || !probe_active(province)) {
        frame_cursor_owned = FALSE;
        probe_next_present = 0;
        probe_visible_province = NULL;
        native_wait(microseconds);
        return;
    }
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    LONGLONG now = probe_clock();
    LONGLONG deadline = now + microseconds * frequency.QuadPart / 1000000;
    LONGLONG interval = frequency.QuadPart / frame_rate;
    LONGLONG tick_interval = frequency.QuadPart / 12;
    LONGLONG minimum_guard = frequency.QuadPart / (frame_rate == 144 ? 500 : 250);
    void *root = *(void **)(probe_ui + 0x14);
    void *graphics = ((GetGraphics)0x00485c10)();
    if (!root || !graphics) {
        frame_cursor_owned = FALSE;
        probe_next_present = 0;
        probe_visible_province = NULL;
        native_wait(microseconds);
        return;
    }
    if (!probe_next_present)
        probe_next_present = now + interval;
    else if (now > probe_next_present)
        probe_next_present += (now - probe_next_present) / interval * interval;
    frame_cursor_owned = TRUE;
    while (probe_next_present + max(minimum_guard, probe_render_budget) < deadline) {
        LONGLONG remaining = probe_next_present - probe_clock();
        if (remaining > 0) native_wait((unsigned)(remaining * 1000000 / frequency.QuadPart));
        now = probe_clock();
        if (deadline - now < max(minimum_guard, probe_render_budget)) break;
        void *surface = ((GetSurface)0x005527b0)(graphics);
        if (!surface) {
            frame_cursor_owned = FALSE;
            probe_next_present = 0;
            break;
        }
        LONGLONG elapsed = now - probe_snapshot_time;
        if (elapsed < 0) elapsed = 0;
        if (elapsed > tick_interval) elapsed = tick_interval;
        GamePoint *camera = (GamePoint *)(province + 0x40da7);
        GamePoint original = *camera;
        volatile unsigned char *const drawing_frame = (volatile unsigned char *)0x006c0311;
        const unsigned char previous_drawing_frame = *drawing_frame;
        *drawing_frame = 1;
        // Sample the software cursor and enqueue device input. The stock
        // game loop still dispatches the queued gameplay events.
        if (*(const int *)0x006c0318 == 0)
            ((void (__cdecl *)(void))0x005500c0)();
        camera->x = probe_interpolate(probe_previous.x, probe_current.x, elapsed, tick_interval);
        camera->y = probe_interpolate(probe_previous.y, probe_current.y, elapsed, tick_interval);
        probe_rendering = TRUE;
        shared->redraw_only = TRUE;
        ((GameMethod)0x0054eec0)(root);
        ((Paint)0x0054eef0)(root, surface);
        shared->redraw_only = FALSE;
        probe_metrics->x = camera->x;
        probe_metrics->y = camera->y;
        probe_visible_camera = *camera;
        *camera = original;
        probe_rendering = FALSE;
        present_with_cursor(*(void **)0x006c030c, graphics);
        probe_presented_since_stock = TRUE;
        *drawing_frame = previous_drawing_frame;
        probe_visible_province = province;
        ++probe_metrics->submitted;
        LONGLONG finished = probe_clock();
        LONGLONG cost = finished - now + frequency.QuadPart / 2000;
        // Keep recent frame costs in the wait budget, with gradual decay
        // so one expensive frame cannot permanently suppress rendering.
        probe_render_budget = max(cost, probe_render_budget * 7 / 8);
        probe_next_present += interval;
        if (finished > probe_next_present)
            probe_next_present += (finished - probe_next_present) / interval * interval;
    }
    LONGLONG remaining = deadline - probe_clock();
    if (remaining > 0) native_wait((unsigned)(remaining * 1000000 / frequency.QuadPart));
}
