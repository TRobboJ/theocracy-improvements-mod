#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <wchar.h>

#include "ProphecySaveGroups.h"

static const char *campaign_slot_alias(const char *path);
static const char *publish_campaign_slot_write(const char *path);
static BOOL campaign_is_staged_save(const char *path);

static void compact_save(const char *path, BOOL staged)
{
    char full_path[MAX_PATH], temporary[MAX_PATH], *filename;
    DWORD path_length = GetFullPathNameA(path, MAX_PATH, full_path, &filename);
    if (!path_length || path_length >= MAX_PATH || !filename) return;
    if (!staged && (strlen(filename) != 10 ||
        _strnicmp(filename, "save", 4) != 0 || filename[4] < '0' || filename[4] > '9' ||
        filename[5] < '0' || filename[5] > '9' || _stricmp(filename + 6, ".tsg") != 0))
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

__declspec(dllexport) void __cdecl TheocracyCompactSave(const char *path)
{
    if (campaign_is_staged_save(path)) {
        compact_save(path, TRUE);
        publish_campaign_slot_write(path);
        return;
    }
    const char *mapped = campaign_slot_alias(path);
    if (mapped) compact_save(mapped, FALSE);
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
    RESET_BINDS, FRAME_RATE, WIDE_VIEWPORT, GOVERNOR_TRAINING, PROPHECY_OVERLAY, BINDING_ROW = 1300,
    MUSIC_SLIDER_Y = 112, AMBIENT_SLIDER_Y = 148, SCROLL_SLIDER_Y = 184,
    MOUSE_SLIDER_Y = 218, CD_TRACKS_Y = 245, SKIP_VIDEOS_Y = 269,
    FRAME_RATE_Y = 309, WIDE_VIEWPORT_Y = 328, GOVERNOR_TRAINING_Y = 347, PROPHECY_OVERLAY_Y = 365, EXTRA_SETTING_HEIGHT = 18,
    PROVINCE_STOCK_WIDTH = 800, PROVINCE_HEIGHT = 600, PROVINCE_MAX_WIDTH = 2048
};

static SharedOptions *const shared = (SharedOptions *)0x006c3f00;
static HINSTANCE module;
static unsigned char options_control[0xe0] __attribute__((aligned(4)));
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogSelection(
    const char *, const char *, const char *, int, unsigned);
__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogStart(const char *, const char *);
__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogProgress(
    const char *, const char *, const char *, int);

static void probe_queue_catalog_selection(void) {
    char root[MAX_PATH], campaign[33], revision[33], slot[3];
    DWORD length = GetEnvironmentVariableA("THEOCRACY_PREVIEW_CATALOG", root, sizeof(root));
    if (!length || length >= sizeof(root)) return;
    SetEnvironmentVariableA("THEOCRACY_PREVIEW_CATALOG", NULL);
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_CAMPAIGN", campaign, sizeof(campaign)) != 32
        || GetEnvironmentVariableA("THEOCRACY_PREVIEW_REVISION", revision, sizeof(revision)) != 32)
        return;
    length = GetEnvironmentVariableA("THEOCRACY_PREVIEW_SLOT", slot, sizeof(slot));
    if (length && (length != 1 || slot[0] < '0' || slot[0] > '9')) return;
    if (length)
        TheocracyQueueCatalogProgress(root, campaign, revision, slot[0] - '0');
    else
        TheocracyQueueCatalogStart(root, campaign);
}

static void probe_positioned_archer(BOOL create) {
    typedef void *(__thiscall *EntityAtPoint)(void *, unsigned short *, const GamePoint *);
    typedef GamePoint *(__cdecl *ProjectPoint)(GamePoint *, const GamePoint *);
    typedef void *(__thiscall *AuxiliaryCell)(void *, const GamePoint *);
    typedef int (__thiscall *CellAllowsPlacement)(void *);
    typedef void *(__thiscall *CreateUnit)(void *, const GamePoint *, unsigned, unsigned);
    if (!GetEnvironmentVariableA("THEOCRACY_CAMPAIGN_PREVIEW_PLACE_UNIT", NULL, 0)) return;
    unsigned char *province = *(void **)0x006a42a8;
    if (!province || province[0x40a96] != 2 || *(void **)0x00610428 != province + 8)
        return;
    SetEnvironmentVariableA("THEOCRACY_CAMPAIGN_PREVIEW_PLACE_UNIT", NULL);
    FILE *trace = fopen("campaign-archer-placement.txt", "w");
    if (!create) {
        const GamePoint point = {150, 255};
        unsigned short entity_id = 0;
        ((EntityAtPoint)0x00431590)(province + 8 + 0x40090, &entity_id, &point);
        if (trace) {
            fprintf(trace, "loaded occupant %u\n", entity_id);
            fclose(trace);
        }
        return;
    }
    const GamePoint candidates[] = {{150, 255}, {153, 255}, {147, 255},
                                    {150, 258}, {150, 252}};
    for (unsigned i = 0; i < sizeof candidates / sizeof candidates[0]; ++i) {
        const GamePoint *point = &candidates[i];
        unsigned short entity_id = 0;
        ((EntityAtPoint)0x00431590)(province + 8 + 0x40090, &entity_id, point);
        GamePoint terrain;
        ((ProjectPoint)0x00432550)(&terrain, point);
        void *cell = ((AuxiliaryCell)0x00417d50)(province + 8, &terrain);
        BOOL allowed = cell && ((CellAllowsPlacement)0x004354a0)(cell);
        if (trace)
            fprintf(trace, "%ld %ld %u %d\n", point->x, point->y, entity_id, allowed);
        if (entity_id || !allowed) continue;
        void *unit = ((CreateUnit)0x004d3fd0)(province, point, 6, 2);
        if (trace) {
            GamePoint actual = {-1, -1};
            short grid[2] = {-1, -1};
            if (unit) {
                memcpy(&actual, (unsigned char *)unit + 0x12a, sizeof actual);
                memcpy(grid, (unsigned char *)unit + 0xe3, sizeof grid);
                ((EntityAtPoint)0x00431590)(province + 8 + 0x40090, &entity_id, point);
            }
            fprintf(trace, "created %p %ld %ld grid %hd %hd real %u occupant %u\n",
                    unit, actual.x, actual.y, grid[0], grid[1],
                    unit ? ((unsigned char *)unit)[0x92] : 0, entity_id);
        }
        break;
    }
    if (trace) fclose(trace);
}

static unsigned char custom_campaigns_control[0xe0] __attribute__((aligned(4)));
#endif
enum { CONTROLS_ROWS = 15, MAX_STANDARD_BINDINGS = 2 * CONTROLS_ROWS, MAX_CHILDREN = 48 };
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
#define MAX_BINDINGS (2 * MAX_STANDARD_BINDINGS)
#else
#define MAX_BINDINGS MAX_STANDARD_BINDINGS
#endif
static unsigned char page_button[0xe0] __attribute__((aligned(4)));
static unsigned controls_page;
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
enum { GAMEPLAY, DIALOG, TITLE_MENU, STARTUP_VIDEO, CAMPAIGN_REALM, CAMPAIGN_PROVINCE };
enum { TITLE_LEFT_CLICK = 100, CONSUME_KEY = 255 };
static BOOL suppress_title_release;
static const WCHAR *const binding_sections[] = {
    L"Defaults.Gameplay", L"Defaults.Dialog", L"Defaults.TitleMenu", L"Defaults.StartupVideo"
};
static const WCHAR *const override_sections[] = {
    L"Overrides.Gameplay", L"Overrides.Dialog", L"Overrides.TitleMenu", L"Overrides.StartupVideo",
    L"Overrides.CampaignRealm", L"Overrides.CampaignProvince"
};
static int capture_row = -1;
static BOOL bindings_dirty;
static const char *controls_notice;
static void read_bindings(void);
static BOOL has_modal(const void *engine);
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static unsigned campaign_native_modal_depth;
static BOOL campaign_invasion_dialog_active, campaign_modal_input_changed;
enum { CAMPAIGN_REALM_BINDING_COUNT = 16, CAMPAIGN_MANA_COMMAND = VK_F13,
       CAMPAIGN_INVASION_COMMAND = VK_F14, CAMPAIGN_TRIBES_COMMAND = VK_F15,
       CAMPAIGN_CLEAR_UNITS_COMMAND = VK_F16 };
#endif
static const unsigned *const game_key_table = (const unsigned *)0x005e2af8;
static size_t binding_count, standard_binding_count;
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
static unsigned char governor_training_button[0xe0] __attribute__((aligned(4)));
static BOOL governor_training_only(void);
#include "GovernorTraining.h"
static BOOL draft_governor_training_only;
static const char *governor_training_caption(BOOL enabled) {
    return enabled ? "Governor: Training Only" : "Governor: Regular";
}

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

static BOOL governor_training_only(void) {
    WCHAR path[MAX_PATH];
    return get_mod_path(path, L"Options.ini") &&
        GetPrivateProfileIntW(L"Options", L"GovernorTrainingOnly", 0, path) == 1;
}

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

static void __thiscall submit_visible_cursor_region(ProvinceSurface *surface, const GameRect *dirty) {
    typedef GameRect *(__thiscall *Intersect)(const GameRect *, GameRect *, const GameRect *);
    typedef void (__thiscall *PresentRegion)(ProvinceSurface *, const GameRect *);
    const GameRect bounds = {0, 0, surface->width, surface->height};
    GameRect clipped;
    ((Intersect)0x0045cc50)(dirty, &clipped, &bounds);
    if (clipped.width <= 0 || clipped.height <= 0) return;
    const void *const *methods = (const void *const *)(uintptr_t)surface->vtable;
    ((PresentRegion)methods[0x1c / 4])(surface, &clipped);
}
/* Prophecy handler slots 1–11 are player-facing. Slot 12 is internal. */
#define PLAYER_FACING_MISSION_BITS 0x0ffeu
static unsigned campaign_disabled_missions;
static BOOL custom_campaign_active;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL campaign_pending_draft, campaign_editing;
static BOOL campaign_pending_fresh_draft, campaign_fresh_draft;
static BOOL campaign_pending_fresh_reset, campaign_fresh_reset;
static unsigned campaign_draft_missions;
static unsigned campaign_draft_victory, campaign_pending_victory;
static unsigned campaign_active_victory;
static unsigned campaign_draft_starts[6], campaign_pending_starts[6];
static unsigned campaign_draft_excluded_tribes, campaign_pending_excluded_tribes;
static unsigned campaign_active_starts[6];
static BOOL campaign_start_hook_ready;
static BOOL campaign_ai_tick_ready;
static BOOL campaign_open_hook_ready, campaign_pending_new_game, campaign_open_player_start;
static BOOL campaign_seed_starting_rosters;
static BOOL campaign_province_input_hook_ready;
static BOOL campaign_editor_exit_hook_ready;
static BOOL campaign_editor_battle_hooks_ready;
static BOOL enter_campaign_start(unsigned province_id);
static BOOL enter_campaign_province(unsigned province_id, BOOL editing);
static BOOL campaign_pending_victory_awarded, campaign_victory_awarded;
static int campaign_hovered_province = -1;
static int campaign_requested_province = -1;
static int campaign_selected_province = -1;
static int campaign_right_click_province = -1;
static BOOL campaign_save_hover, campaign_save_pressed, campaign_save_requested;
static BOOL campaign_tribes_hover, campaign_tribes_pressed;
static int campaign_road_start = -1;
static BOOL campaign_new_road_hook_ready;
static unsigned char __thiscall reconcile_campaign_road(unsigned char *road);
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
static void __thiscall trace_campaign_road_tick(unsigned char *road);
#endif
static int campaign_next_player_tribe = -1;
static int campaign_claim_tribe = -1;
static char campaign_assignment_notice[160];
static unsigned campaign_dialog_key;
static unsigned campaign_pending_dialog_command;
static void *campaign_dialog_province;
enum { CAMPAIGN_NEUTRAL = 7 };
static DWORD campaign_hover_time, campaign_stockpile_confirmation;
static const char *campaign_editor_notice;
static const char *campaign_province_notice;
static char campaign_draft_save_notice[72];
static unsigned campaign_draft_slot;
typedef struct {
    unsigned type;
    const char *selected;
    const char *placed;
    const char *sites_trace;
    const char *placement_trace;
} CampaignBuildingTool;
static const CampaignBuildingTool campaign_building_tools[] = {
    {0, "Building: Small Farm", "Small farm placed",
     "campaign-farm-sites.txt", "campaign-farm-state.txt"},
    {9, "Building: Small Barracks", "Small barracks placed",
     "campaign-barracks-sites.txt", "campaign-barracks-state.txt"},
    {23, "Building: Farmer School", "Farmer school placed",
     "campaign-school-sites.txt", "campaign-school-state.txt"}
};
static const CampaignBuildingTool campaign_deposit_tools[] = {
    {15, "Deposit: Gold", "Gold mine placed",
     "campaign-gold-sites.txt", "campaign-gold-state.txt"},
    {14, "Deposit: Jade", "Jade mine placed",
     "campaign-jade-sites.txt", "campaign-jade-state.txt"},
    {3, "Deposit: Stone", "Stone quarry placed",
     "campaign-stone-sites.txt", "campaign-stone-state.txt"}
};
static unsigned campaign_deposit_selection, campaign_building_selection;
static const unsigned campaign_barracks_types[] = {26, 1, 6};
static const char *const campaign_barracks_names[] = {"Swordsman", "Spearman", "Archer"};
static unsigned campaign_barracks_selection;
static char campaign_barracks_caption[64];
static const CampaignBuildingTool *campaign_footprint_tool;
static BOOL campaign_remove_tool_active;
static void *campaign_placement_mouse_province;
typedef struct {
    unsigned type;
    const char *selected;
    const char *placed;
} CampaignUnitTool;
static const CampaignUnitTool campaign_unit_tools[] = {
    {6, "Unit: Archer", "Archer placed"},
    {1, "Unit: Spearman", "Spearman placed"},
    {26, "Unit: Swordsman", "Swordsman placed"},
    {15, "Unit: Farmer", "Farmer placed"},
    {25, "Unit: Slave", "Slave placed"},
    {20, "Unit: Stonemason", "Stonemason placed"}
};
static unsigned campaign_unit_selection;
static BOOL campaign_unit_tool_active;
static BOOL campaign_editor_key(unsigned command);
static unsigned campaign_command_for_key(unsigned key, unsigned context);
static void campaign_binding_caption(unsigned context, unsigned command, char *text, size_t size);
static const char *edit_campaign_jewels(unsigned province_id);
static const char *edit_campaign_mana(int province_id);
static const char *edit_campaign_invasion(void);
static const char *edit_campaign_tribes(void);
static const char *choose_campaign_claim_tribe(void);
static const char *assign_campaign_province(unsigned province_id);
static const char *edit_campaign_missions(void);
static const char *edit_campaign_victory(void);
static void check_campaign_victory(unsigned char *realm);
static const char *campaign_tribe_name(unsigned tribe);
static const char *campaign_assignment_owner(void);
static int choose_campaign_option(const char *title, const char *help,
                                  const char *const *labels, unsigned count);
static int choose_campaign_participant(const char *title, const char *help, int exclude, int current);
static const char *edit_campaign_building_stock(unsigned char *province);
static const char *campaign_place_unit(unsigned char *province, const CampaignUnitTool *tool);
static const char *campaign_place_building(unsigned char *province, const CampaignBuildingTool *tool);
static const char *campaign_province_cursor(unsigned char *province, GamePoint *world, unsigned *owner);
static const char *campaign_queue_building_removal(unsigned char *province);
static void campaign_finish_building_removals(BOOL apply);
static BOOL campaign_finish_building_edits(BOOL returning, BOOL discard);
static void campaign_publish_on_realm(const unsigned char *realm);
static BOOL step_campaign_import_realm(void);
static BOOL step_campaign_import_province(unsigned char *province);
static void cancel_campaign_import(void);
static void probe_campaign_restriction(unsigned slot);
static BOOL reset_fresh_campaign(void);
static BOOL provision_campaign_province(unsigned char *province, unsigned owner);
static void position_campaign_starters(unsigned char *province);
static BOOL campaign_starter_map_hook_ready;
static void __thiscall prepare_campaign_starters(unsigned char *province) {
    position_campaign_starters(province);
    ((GameMethod)0x004cd7c0)(province);
}

static void __thiscall prepare_campaign_starters_small(unsigned char *province) {
    position_campaign_starters(province);
    ((GameMethod)0x004cd660)(province);
}
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
static void probe_campaign_road_route(const unsigned char *realm);
#endif
static BOOL campaign_player_owns_province(unsigned tribe);
static BOOL campaign_start_owners_valid(const unsigned starts[6]);
static BOOL campaign_discard_province_edits;
static void *campaign_clear_units_province;
static BOOL campaign_apply_clear_units;
static BOOL clear_campaign_province_units(void *province);
typedef struct CampaignPlacement {
    struct CampaignPlacement *next;
    void *province;
    unsigned char *unit;
    GamePoint point;
    unsigned short id;
    BOOL moved;
} CampaignPlacement;
static CampaignPlacement *campaign_placements;

static BOOL campaign_placement_alive(const CampaignPlacement *placement) {
    void *const *registry = (void **)0x006181d8;
    return placement->id && placement->id < 0xfffa
        && registry[placement->id] == placement->unit
        && ((unsigned char (__thiscall *)(void *))0x00407760)(placement->unit);
}

static void campaign_remove_placement(CampaignPlacement **entry) {
    CampaignPlacement *current = *entry;
    *entry = current->next;
    HeapFree(GetProcessHeap(), 0, current);
}

static void campaign_check_placements(void *province) {
    CampaignPlacement **entry = &campaign_placements;
    while (*entry) {
        CampaignPlacement *current = *entry;
        short grid[2];
        if (current->province != province || !campaign_placement_alive(current)) {
            campaign_remove_placement(entry);
            continue;
        }
        memcpy(grid, current->unit + 0xe3, sizeof(grid));
        if (grid[0] != current->point.x || grid[1] != current->point.y)
            current->moved = TRUE;
        entry = &current->next;
    }
}

static BOOL campaign_finish_placements(BOOL returning, BOOL discard) {
    typedef void (__thiscall *SetPosition)(void *, const GamePoint *);
    typedef void (__thiscall *DeleteUnit)(void *, unsigned);
    BOOL ok = TRUE;
    while (campaign_placements) {
        CampaignPlacement *current = campaign_placements;
        if (returning && campaign_placement_alive(current)) {
            if (current->unit[0x92]) {
                if (discard) ok = FALSE;
            } else if (discard) {
                ((GameMethod)0x004a5800)(current->unit);
                ((DeleteUnit)(*(void ***)current->unit)[0])(current->unit, 1);
            } else if (!current->moved) {
                ((SetPosition)0x004127d0)(current->unit, &current->point);
            }
        }
        campaign_remove_placement(&campaign_placements);
    }
    return ok;
}
#endif
static GamePoint *__thiscall capture_drag_anchor(GamePoint *, GamePoint *, const GamePoint *);
static unsigned char __thiscall check_world_pointer_bounds(void *, const GamePoint *);
#include "RealmWide.h"
#include "JewelryProduction.h"

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
// SetupFormation can have neither of its requested templates after a roster transfer.
// In a custom world leave the team in place when formation 3 has no layout.
static const void *const campaign_formation_stock = (void *)0x004446a2;
static const void *const campaign_formation_done = (void *)0x00444bbc;
__attribute__((naked)) static void campaign_missing_formation(void) {
    __asm__ volatile(
        "cmpl $0, %[custom]\n\t"
        "jne 1f\n\t"
        "xorl %%eax, %%eax\n\t"
        "leal 0x880(%%esp), %%ecx\n\t"
        "jmp *%[resume]\n"
        "1: jmp *%[done]\n"
        : : [custom] "m" (custom_campaign_active),
            [resume] "m" (campaign_formation_stock), [done] "m" (campaign_formation_done));
}

static BOOL campaign_initial_stock_hook_ready;

// GetFreeStorage normally subtracts total goods from capacity using unsigned
// arithmetic. Starting stock can exceed capacity in an imported custom campaign.
__attribute__((naked)) static void campaign_free_storage(void) {
    __asm__ volatile(
        "subl %%esi, %%eax\n\t"
        "jae 1f\n\t"
        "cmpl $0, %[custom]\n\t"
        "je 1f\n\t"
        "xorl %%eax, %%eax\n"
        "1: popl %%edi\n\t"
        "popl %%esi\n\t"
        "ret\n"
        : : [custom] "m" (custom_campaign_active));
}

static void install_campaign_initial_stock_hook(void) {
    unsigned char *site = (void *)0x0047071b;
    const unsigned char stock[] = {0x2b, 0xc6, 0x5f, 0x5e, 0xc3};
    unsigned char jump[] = {0xe9, 0, 0, 0, 0};
    DWORD offset = (DWORD)(uintptr_t)campaign_free_storage - ((DWORD)(uintptr_t)site + 5);
    memcpy(jump + 1, &offset, sizeof offset);
    campaign_initial_stock_hook_ready =
        !memcmp(site, stock, sizeof stock) && realm_patch(site, jump, sizeof jump);
}

static void install_campaign_formation_fallback(void) {
    unsigned char *site = (void *)0x00444699;
    const unsigned char stock[] = {0x33, 0xc0, 0x8d, 0x8c, 0x24, 0x80, 0x08, 0, 0};
    unsigned char jump[] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    DWORD offset = (DWORD)(uintptr_t)campaign_missing_formation - ((DWORD)(uintptr_t)site + 5);
    memcpy(jump + 1, &offset, sizeof offset);
    if (!memcmp(site, stock, sizeof stock)) realm_patch(site, jump, sizeof jump);
}
#endif

static void install_cursor_region_clip(void) {
    // Stock intersects here before it submits to the selected surface backend.
    unsigned char *entry = (void *)0x00563730;
    const unsigned char stock[] = {0x83, 0xec, 0x28, 0x56, 0x8b, 0xf1};
    unsigned char jump[] = {0xe9, 0, 0, 0, 0, 0x90};
    DWORD offset = (DWORD)(uintptr_t)submit_visible_cursor_region - ((DWORD)(uintptr_t)entry + 5);
    memcpy(jump + 1, &offset, sizeof offset);
    if (!memcmp(entry, stock, sizeof stock))
        realm_patch(entry, jump, sizeof jump);
}
#include "CampaignInvasion.h"
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
#include "CampaignMissions.h"
#endif
#include "ProphecyMap.h"
#include "CoordinatedAttack.h"
#include "ProphecyVictory.h"

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static void __thiscall load_campaign_empire_settings(unsigned char *empire, unsigned mode) {
    typedef void (__thiscall *LoadSettings)(void *, unsigned);
    ((LoadSettings)0x0043fe30)(empire, mode);
    unsigned tribe = empire[1];
#ifdef THEOCRACY_CAMPAIGN_START_TRACE
    unsigned stock_start = empire[2];
#endif
    if (tribe < ARRAYSIZE(campaign_active_starts) && campaign_active_starts[tribe])
        empire[2] = (unsigned char)(campaign_active_starts[tribe] - 1);
#ifdef THEOCRACY_CAMPAIGN_START_TRACE
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_STARTS", NULL, 0)) {
        FILE *trace = fopen("campaign-starts.txt", "a");
        if (trace) {
            fprintf(trace, "load %u %u %u\n", tribe, stock_start, (unsigned)empire[2]);
            fclose(trace);
        }
    }
#endif
}

static void run_campaign_editor_dialog(void *province) {
    unsigned command = campaign_pending_dialog_command;
    if (!command || province != campaign_dialog_province)
        return;
    campaign_pending_dialog_command = 0;
    const void *engine = *(void **)0x006c030c;
    if (campaign_editing && engine && !shared->title_active && !has_modal(engine))
        campaign_editor_key(command);
}

static void __thiscall update_campaign_province_input(void *manager) {
    ((GameMethod)0x0054f3b0)(manager);
    void *province = *(void **)0x006a42a8;
    if (province && step_campaign_import_province(province)) return;
    if (province)
        run_campaign_editor_dialog(province);
}

static void __thiscall update_campaign_realm_input(void *manager) {
    ((GameMethod)0x0054f3b0)(manager);
    if (step_campaign_import_realm()) return;
    schedule_campaign_invasion(*(const void **)0x006115e8);
    if (campaign_save_requested) {
        campaign_save_requested = FALSE;
        const void *engine = *(void **)0x006c030c;
        if (campaign_editing && engine && !has_modal(engine) && !*(void **)0x006a42a8)
            ((unsigned char (__cdecl *)(const char *))0x00492860)(NULL);
    }
    if (!*(void **)0x006a42a8)
        run_campaign_editor_dialog(NULL);
    if (campaign_editing && campaign_requested_province >= 0) {
        unsigned province = (unsigned)campaign_requested_province;
        campaign_requested_province = -1;
        const void *engine = *(void **)0x006c030c;
        if (engine && !has_modal(engine) && realm_stock_prophecy() && !*(void **)0x006a42a8
            && !enter_campaign_province(province, TRUE))
            campaign_editor_notice = "This province is unavailable for editing";
        return;
    }
    if (!campaign_open_player_start || !custom_campaign_active || campaign_editing
        || !realm_stock_prophecy() || !*(void **)0x00612d8c)
        return;
    const void *engine = *(void **)0x006c030c;
    if (!engine || has_modal(engine))
        return;
    const unsigned char *realm = *(const void **)0x006115e8;
    if (campaign_starter_map_hook_ready &&
        *(const unsigned *)(realm + 0x141b) == PROPHECY_PROVINCE_COUNT) {
        campaign_seed_starting_rosters = FALSE;
        unsigned char *const *provinces = *(unsigned char *const **)(realm + 0x1417);
        for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
            unsigned char *province = provinces[i];
            if (!province || prophecy_mission_slots[i]) continue;
            unsigned owner = province[0x40a96];
            if (owner < 6 || owner == CAMPAIGN_NEUTRAL)
                provision_campaign_province(province, owner);
        }
    }
    campaign_open_player_start = FALSE;
    if (*(void **)0x006a42a8)
        return;
    const unsigned char *session = *(const void **)0x00610664;
    unsigned tribe = session[0x2d];
    if (tribe < ARRAYSIZE(campaign_active_starts) && campaign_active_starts[tribe])
        enter_campaign_start(campaign_active_starts[tribe] - 1);
}

static void __thiscall show_prophecy_opening(void *scenario) {
    if (campaign_editing) return;
    const unsigned char *session = *(const void **)0x00610664;
    if (custom_campaign_active && campaign_open_player_start && session) {
        unsigned tribe = session[0x2d];
        if (tribe < ARRAYSIZE(campaign_active_starts) && campaign_active_starts[tribe]) return;
    }
    ((GameMethod)0x00471280)(scenario);
}

static void __thiscall finish_campaign_province_battle(void *province) {
    if (!campaign_editing)
        ((GameMethod)0x004d47a0)(province);
}

static void __thiscall update_campaign_province_battle(void *province, unsigned entering) {
    typedef void (__thiscall *BattleUpdate)(void *, unsigned);
    if (!campaign_editing)
        ((BattleUpdate)0x004d42d0)(province, entering);
}

static void __thiscall update_campaign_tribe_ai(unsigned char *record) {
    if (custom_campaign_active && !*(void **)(record + 0x45)) {
        unsigned tribe = record[0];
        if (tribe >= 6 || !campaign_player_owns_province(tribe))
            return;
        typedef void (__thiscall *CreateEmpire)(void *, unsigned);
        ((CreateEmpire)0x00543eb0)(record, tribe);
        if (!*(void **)(record + 0x45))
            return;
    }
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    const unsigned char *empire = *(const void **)(record + 0x45);
    if (empire && GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_ROAD_TICKS", NULL, 0)) {
        FILE *trace = fopen("campaign-road-ticks.txt", "a");
        if (trace) {
            unsigned diplomacy;
            memcpy(&diplomacy, empire + 9, sizeof(diplomacy));
            fprintf(trace, "AI %u %u begin diplomacy=%u\n",
                    (unsigned)record[0], (unsigned)empire[0], diplomacy);
            fclose(trace);
        }
    }
#endif
    ((GameMethod)0x00543f30)(record);
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    if (empire && GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_ROAD_TICKS", NULL, 0)) {
        FILE *trace = fopen("campaign-road-ticks.txt", "a");
        if (trace) {
            fprintf(trace, "AI %u %u end\n", (unsigned)record[0], (unsigned)empire[0]);
            fclose(trace);
        }
    }
#endif
}

#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
static void __cdecl trace_campaign_diplomacy_error(const char *message) {
    FILE *trace = fopen("campaign-road-ticks.txt", "a");
    if (trace) {
        fprintf(trace, "%s\n", message);
        fclose(trace);
    }
    ((void (__cdecl *)(const char *))0x005493f0)(message);
}
#endif

static void __thiscall initialize_campaign_route_force(void *node, unsigned distance,
                                                      unsigned scale, unsigned range) {
    typedef void (__thiscall *InitializeForce)(void *, unsigned, unsigned, unsigned);
    // A descriptor with a zero range has no distance-based scaling.
    if (custom_campaign_active && !(range & 0xffff))
        distance = 0;
    ((InitializeForce)0x004421c0)(node, distance, scale, range);
}

static unsigned __thiscall grow_campaign_province_force(void *node, unsigned elapsed,
                                                        unsigned divisor, unsigned carry) {
    typedef unsigned (__thiscall *GrowForce)(void *, unsigned, unsigned, unsigned);
    // The original player's descriptor can omit AI force growth.
    if (custom_campaign_active && !divisor)
        return carry;
    return ((GrowForce)0x0043f840)(node, elapsed, divisor, carry);
}

static void __thiscall update_campaign_empire_diplomacy(unsigned char *empire) {
    unsigned mode;
    memcpy(&mode, empire + 9, sizeof(mode));
    // The stock human profile uses mode 3. It has no autonomous diplomacy.
    if (custom_campaign_active && mode == 3)
        return;
    ((GameMethod)0x00441880)(empire);
}

#ifdef THEOCRACY_CAMPAIGN_START_TRACE
static LONG CALLBACK trace_campaign_arithmetic_fault(EXCEPTION_POINTERS *fault) {
    if (fault->ExceptionRecord->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO) {
        FILE *trace = fopen("campaign-starts.txt", "a");
        if (trace) {
            fprintf(trace, "divide %08lx %08lx %08lx\n", (unsigned long)fault->ContextRecord->Eip,
                (unsigned long)fault->ContextRecord->Eax, (unsigned long)fault->ContextRecord->Ecx);
            fclose(trace);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void __thiscall trace_campaign_empire_route(unsigned char *empire, unsigned province) {
    typedef void (__thiscall *ConstructRoutes)(void *, unsigned);
    ((ConstructRoutes)0x00440460)(empire, province);
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_STARTS", NULL, 0)) {
        FILE *trace = fopen("campaign-starts.txt", "a");
        if (trace) {
            fprintf(trace, "route %u %u %u\n", (unsigned)empire[1], (unsigned)empire[2], province & 0xff);
            fclose(trace);
        }
    }
}
#endif
#endif

static GamePoint *__thiscall capture_drag_anchor(GamePoint *, GamePoint *, const GamePoint *);
static unsigned char __thiscall check_world_pointer_bounds(void *, const GamePoint *);
#include "DisplayBorder.h"
#include "GroupMoveHold.h"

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
    install_order_handoff();
    static const unsigned camera_bounds_calls[] = {0x004d4e3c, 0x004dd34b, 0x004dd591};
    for (size_t i = 0; i < ARRAYSIZE(camera_bounds_calls); ++i)
        realm_redirect(camera_bounds_calls[i], 0x004d5040, bound_birds_eye_camera);
    realm_redirect(0x00460157, 0x004dd170, skip_automatic_combat_focus);
    install_prophecy_overlay();
    install_coordinated_attack();
    install_prophecy_victory();
    install_jewelry_production();
    install_cursor_region_clip();
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    install_campaign_mission_hooks();
    install_campaign_formation_fallback();
    install_campaign_initial_stock_hook();
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    install_campaign_invasion();
#endif
    void **prophecy_opening = (void **)0x0058657c;
    if (*prophecy_opening == (void *)0x00471280) {
        void *opening = show_prophecy_opening;
        realm_patch(prophecy_opening, &opening, sizeof(opening));
    }
    if (!campaign_start_hook_ready) {
        if (realm_redirect(0x0043fca1, 0x0043fe30, load_campaign_empire_settings)) {
            campaign_start_hook_ready = realm_redirect(0x0043fbf7, 0x0043fe30, load_campaign_empire_settings);
            if (!campaign_start_hook_ready)
                realm_redirect(0x0043fca1, (unsigned)load_campaign_empire_settings, (void *)0x0043fe30);
        }
#ifdef THEOCRACY_CAMPAIGN_START_TRACE
        realm_redirect(0x0043fdaa, 0x00440460, trace_campaign_empire_route);
        if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_STARTS", NULL, 0))
            AddVectoredExceptionHandler(1, trace_campaign_arithmetic_fault);
#endif
    }
    if (!campaign_ai_tick_ready) {
        const struct { unsigned site, stock; const void *wrapper; } hooks[] = {
            {0x00440529, 0x004421c0, initialize_campaign_route_force},
            {0x004405b9, 0x0043f840, grow_campaign_province_force},
            {0x004405f6, 0x0043f840, grow_campaign_province_force},
            {0x0043fdeb, 0x00441880, update_campaign_empire_diplomacy},
            {0x00518138, 0x00543f30, update_campaign_tribe_ai},
        };
        unsigned installed = 0;
        while (installed < ARRAYSIZE(hooks) && realm_redirect(hooks[installed].site,
                hooks[installed].stock, hooks[installed].wrapper))
            ++installed;
        campaign_ai_tick_ready = installed == ARRAYSIZE(hooks);
        if (!campaign_ai_tick_ready) {
            while (installed) {
                --installed;
                realm_redirect(hooks[installed].site, (unsigned)hooks[installed].wrapper,
                               (void *)hooks[installed].stock);
            }
        }
    }
    if (!campaign_open_hook_ready)
        campaign_open_hook_ready = realm_redirect(0x0051fbc8, 0x0054f3b0, update_campaign_realm_input);
    if (!campaign_province_input_hook_ready)
        campaign_province_input_hook_ready = realm_redirect(0x004f8ff2, 0x0054f3b0,
                                                            update_campaign_province_input);
    if (!campaign_starter_map_hook_ready && realm_redirect(0x004ccdef, 0x004cd7c0, prepare_campaign_starters)) {
        campaign_starter_map_hook_ready = realm_redirect(0x004cd09b, 0x004cd660, prepare_campaign_starters_small);
        if (!campaign_starter_map_hook_ready)
            realm_redirect(0x004ccdef, (unsigned)prepare_campaign_starters, (void *)0x004cd7c0);
    }
    if (!campaign_editor_exit_hook_ready)
        campaign_editor_exit_hook_ready = realm_redirect(0x004f91d7, 0x004d47a0,
                                                         finish_campaign_province_battle);
    if (!campaign_editor_battle_hooks_ready
        && realm_redirect(0x004cc90c, 0x004d42d0, update_campaign_province_battle)) {
        campaign_editor_battle_hooks_ready = realm_redirect(0x004d5d16, 0x004d42d0,
                                                             update_campaign_province_battle);
        if (!campaign_editor_battle_hooks_ready)
            realm_redirect(0x004cc90c, (unsigned)update_campaign_province_battle, (void *)0x004d42d0);
    }
    if (!campaign_new_road_hook_ready)
        campaign_new_road_hook_ready = realm_redirect(0x00519caa, 0x00527700, reconcile_campaign_road);
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_ROAD_TICKS", NULL, 0)) {
        realm_redirect(0x005181d3, 0x005274f0, trace_campaign_road_tick);
        realm_redirect(0x004418b0, 0x005493f0, trace_campaign_diplomacy_error);
    }
#endif
#endif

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
    next += wsprintfW(values + next, L"GovernorTrainingOnly=%d", !!draft_governor_training_only) + 1;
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
    for (unsigned context = GAMEPLAY; context < ARRAYSIZE(override_sections); ++context) {
        if (context == STARTUP_VIDEO || (context >= CAMPAIGN_REALM && binding_count == standard_binding_count)) continue;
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (campaign_native_modal_depth) return TRUE;
#endif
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        void *active_province = *(void **)0x006a42a8;
        if (event[1] == 0) {
            campaign_placement_mouse_province = NULL;
            if (campaign_editing && active_province
                && (campaign_footprint_tool || campaign_unit_tool_active || campaign_remove_tool_active)
                && !shared->title_active && !has_modal(engine)) {
                GamePoint world;
                unsigned owner;
                if (!campaign_province_cursor(active_province, &world, &owner)) {
                    campaign_placement_mouse_province = active_province;
                    event[0] = 0;
                    return;
                }
            }
        } else if (event[1] == 1 && campaign_placement_mouse_province) {
            if (campaign_editing && active_province == campaign_placement_mouse_province
                && !shared->title_active && !has_modal(engine)) {
                if (campaign_remove_tool_active)
                    campaign_province_notice = campaign_queue_building_removal(active_province);
                else if (campaign_footprint_tool)
                    campaign_province_notice = campaign_place_building(active_province, campaign_footprint_tool);
                else if (campaign_unit_tool_active)
                    campaign_province_notice = campaign_place_unit(active_province,
                        &campaign_unit_tools[campaign_unit_selection]);
            }
            campaign_placement_mouse_province = NULL;
            event[0] = 0;
            return;
        }
        if (campaign_editing && !shared->title_active && !*(void **)0x006a42a8 && !has_modal(engine)) {
            if (event[1] == 0 && campaign_tribes_hover && GetTickCount() - campaign_hover_time <= 500) {
                campaign_tribes_pressed = TRUE;
                event[0] = 0;
                return;
            }
            if (event[1] == 1 && campaign_tribes_pressed) {
                campaign_tribes_pressed = FALSE;
                if (campaign_tribes_hover && GetTickCount() - campaign_hover_time <= 500) {
                    campaign_pending_dialog_command = CAMPAIGN_TRIBES_COMMAND;
                    campaign_dialog_province = NULL;
                }
                event[0] = 0;
                return;
            }
            if (event[1] == 0 && campaign_save_hover && GetTickCount() - campaign_hover_time <= 500) {
                campaign_save_pressed = TRUE;
                event[0] = 0;
                return;
            }
            if (event[1] == 1 && campaign_save_pressed) {
                campaign_save_pressed = FALSE;
                campaign_save_requested = campaign_save_hover && GetTickCount() - campaign_hover_time <= 500;
                event[0] = 0;
                return;
            }
            int hovered = GetTickCount() - campaign_hover_time <= 500 ? campaign_hovered_province : -1;
            if (event[1] == 1 && hovered >= 0) {
                campaign_selected_province = hovered;
            }
            if (event[1] == 2 && hovered >= 0) {
                campaign_right_click_province = hovered;
                event[0] = 0;
                return;
            }
            if (event[1] == 3 && campaign_right_click_province >= 0) {
                campaign_selected_province = campaign_right_click_province;
                campaign_requested_province = campaign_right_click_province;
                campaign_right_click_province = -1;
                event[0] = 0;
                return;
            }
        }
#endif
        remap_title_click(event, engine);
        return;
    }
    const unsigned key = event[1];
    if ((event[0] != 8 && event[0] != 16) || key == 0 || key >= 100) return;
    BOOL pressed = event[0] == 8;
    if (!pressed && released_as[key]) {
        unsigned mapped = released_as[key];
        released_as[key] = 0;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        if (campaign_dialog_key == key) {
            campaign_dialog_key = 0;
            if (campaign_editing && !shared->title_active && !has_modal(engine)) {
                void *province = *(void **)0x006a42a8;
                unsigned command = campaign_command_for_key(key,
                    province ? CAMPAIGN_PROVINCE : CAMPAIGN_REALM);
                BOOL opens_dialog = province ? (command == VK_F6 || command == VK_F4 ||
                                                 command == CAMPAIGN_CLEAR_UNITS_COMMAND || command == VK_F5)
                    : command == VK_F3 || command == VK_F4 || command == VK_F6 ||
                      command == VK_F7 || command == VK_F8 || command == VK_F9 ||
                      command == VK_F11 || command == VK_F12 ||
                      command == CAMPAIGN_MANA_COMMAND || command == CAMPAIGN_INVASION_COMMAND
                      || command == CAMPAIGN_TRIBES_COMMAND || command == CAMPAIGN_CLEAR_UNITS_COMMAND;
                if (opens_dialog && (province ? campaign_province_input_hook_ready : campaign_open_hook_ready)) {
                    campaign_pending_dialog_command = command;
                    campaign_dialog_province = province;
                } else {
                    campaign_editor_key(command);
                }
            }
        }
#endif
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (campaign_editing && !shared->title_active && !has_modal(engine)) {
        unsigned context = *(void **)0x006a42a8 ? CAMPAIGN_PROVINCE : CAMPAIGN_REALM;
        unsigned command = campaign_command_for_key(key, context);
        if (command) {
            if (context == CAMPAIGN_REALM && command == VK_F5) {
                unsigned save = parse_stock_key(L"F5");
                if (save) {
                    event[1] = save;
                    released_as[key] = save;
                }
            } else {
                campaign_dialog_key = key;
                released_as[key] = CONSUME_KEY;
                event[0] = 0;
            }
            return;
        }
    }
#endif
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static const struct {
    unsigned context, command;
    const WCHAR *id, *key;
    const char *caption;
} campaign_binding_defaults[] = {
    {CAMPAIGN_REALM, VK_F1, L"OpenProvince", L"E", "Open province"},
    {CAMPAIGN_REALM, VK_F2, L"SetTribeStart", L"T", "Set or clear tribe start"},
    {CAMPAIGN_REALM, VK_F3, L"Victory", L"V", "Victory condition"},
    {CAMPAIGN_REALM, VK_F4, L"ChooseOwner", L"O", "Choose owner"},
    {CAMPAIGN_REALM, VK_F5, L"SaveDraft", L"G", "Save draft"},
    {CAMPAIGN_REALM, VK_F6, L"TribeJewels", L"J", "Tribe jewels"},
    {CAMPAIGN_REALM, VK_F7, L"Missions", L"M", "Province missions"},
    {CAMPAIGN_REALM, VK_F8, L"Diplomacy", L"D", "Tribe relations"},
    {CAMPAIGN_REALM, VK_F9, L"Road", L"R", "Edit road"},
    {CAMPAIGN_REALM, VK_F10, L"ClearStores", L"X", "Clear stored goods"},
    {CAMPAIGN_REALM, VK_F11, L"SelectPlayer", L"P", "Select player tribe"},
    {CAMPAIGN_REALM, VK_F12, L"AssignOwner", L"Y", "Assign province owner"},
    {CAMPAIGN_REALM, CAMPAIGN_MANA_COMMAND, L"StartingMana", L"H", "Starting mana"},
    {CAMPAIGN_REALM, CAMPAIGN_INVASION_COMMAND, L"SpanishInvasion", L"L", "Spanish invasion"},
    {CAMPAIGN_REALM, CAMPAIGN_TRIBES_COMMAND, L"Tribes", L"K", "Tribe participation"},
    {CAMPAIGN_REALM, CAMPAIGN_CLEAR_UNITS_COMMAND, L"ClearUnits", L"C", "Clear province units"},
    {CAMPAIGN_PROVINCE, VK_F4, L"CycleBuilding", L"B", "Cycle building"},
    {CAMPAIGN_PROVINCE, VK_F11, L"PlaceBuilding", L"P", "Place building"},
    {CAMPAIGN_PROVINCE, VK_F6, L"BuildingStock", L"J", "Building stockpile"},
    {CAMPAIGN_PROVINCE, VK_F7, L"CycleUnit", L"U", "Cycle unit"},
    {CAMPAIGN_PROVINCE, VK_F12, L"PlaceUnit", L"I", "Place unit"},
    {CAMPAIGN_PROVINCE, VK_F8, L"CycleDeposit", L"R", "Cycle deposit"},
    {CAMPAIGN_PROVINCE, VK_F10, L"PlaceDeposit", L"T", "Place deposit"},
    {CAMPAIGN_PROVINCE, VK_F9, L"RemoveBuilding", L"X", "Remove building"},
    {CAMPAIGN_PROVINCE, CAMPAIGN_CLEAR_UNITS_COMMAND, L"ClearUnits", L"C", "Clear province units"},
    {CAMPAIGN_PROVINCE, VK_F5, L"ApplyProvince", L"G", "Apply province edits"},
    {CAMPAIGN_PROVINCE, VK_BACK, L"CancelProvince", L"N", "Cancel province edits"},
};

static void read_campaign_bindings(const WCHAR *path) {
    for (size_t i = 0; i < ARRAYSIZE(campaign_binding_defaults); ++i) {
        unsigned context = campaign_binding_defaults[i].context;
        const WCHAR *section = context == CAMPAIGN_REALM ? L"Defaults.CampaignRealm" : L"Defaults.CampaignProvince";
        WCHAR configured[32];
        GetPrivateProfileStringW(section, campaign_binding_defaults[i].id, campaign_binding_defaults[i].key,
                                 configured, ARRAYSIZE(configured), path);
        unsigned stock = parse_stock_key(campaign_binding_defaults[i].key);
        unsigned key = parse_stock_key(configured);
        Binding *binding = &bindings[binding_count++];
        *binding = (Binding){.context = context, .stock_code = stock,
            .default_code = assignable(key) ? key : stock, .active_code = stock, .draft_code = stock};
        lstrcpyW(binding->id, campaign_binding_defaults[i].id);
        lstrcpyA(binding->action, campaign_binding_defaults[i].caption);
    }
}

static unsigned campaign_command_for_key(unsigned key, unsigned context) {
    if (options_panel) return 0;
    for (size_t i = standard_binding_count; i < binding_count; ++i)
        if (bindings[i].context == context && bindings[i].active_code == key)
            return campaign_binding_defaults[i - standard_binding_count].command;
    return 0;
}

static void campaign_binding_caption(unsigned context, unsigned command, char *text, size_t size) {
    for (size_t i = standard_binding_count; i < binding_count; ++i) {
        if (bindings[i].context == context && campaign_binding_defaults[i - standard_binding_count].command == command) {
            key_caption(bindings[i].active_code, text, size);
            return;
        }
    }
    snprintf(text, size, "-");
}
#endif

static void read_bindings(void) {
    WCHAR path[MAX_PATH];
    binding_count = standard_binding_count = 0;
    if (!get_mod_path(path, L"keybinds.cfg")) return;
    for (size_t section = 0; section < ARRAYSIZE(binding_sections); ++section) {
        WCHAR entries[4096];
        DWORD length = GetPrivateProfileSectionW(binding_sections[section], entries,
                                                  ARRAYSIZE(entries), path);
        if (!length || length >= ARRAYSIZE(entries) - 2) continue;
        for (WCHAR *line = entries; *line && binding_count < MAX_STANDARD_BINDINGS;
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
    standard_binding_count = binding_count;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    read_campaign_bindings(path);
#endif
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
    if (index >= standard_binding_count) {
        size_t row = index - standard_binding_count;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        if (bindings[index].context == CAMPAIGN_PROVINCE)
            return (GamePoint){300, 53 + (LONG)(row - CAMPAIGN_REALM_BINDING_COUNT) * 19};
        return (GamePoint){37, 53 + (LONG)row * 19};
#endif
        index = row;
    }
    return (GamePoint){37 + (LONG)(index / CONTROLS_ROWS) * 263,
                       53 + (LONG)(index % CONTROLS_ROWS) * 19};
}
static void change_page(void *panel) {
    MoveControl move = (MoveControl)0x00450860;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    controls_page = (controls_page + 1) % 3;
#else
    controls_page = !controls_page;
#endif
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
        if (controls_page == 1) {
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
        }
    } else {
        for (size_t i = 0; i < game_control_count; ++i) {
            GamePoint position = game_controls[i].position;
            move(game_controls[i].control, position.x, position.y, 0);
        }
    }
    for (size_t i = 0; i < binding_count; ++i) {
        GamePoint position = binding_position(i);
        BOOL show = controls_page == (i < standard_binding_count ? 1u : 2u);
        move(row_buttons[i], position.x, show ? position.y : -800, 0);
    }
    move(reset_button, 42, controls_page ? 365 : -800, 0);
    ((SetPointer)0x00456c20)(page_button, controls_page == 2 ? "Game" :
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        controls_page == 1 ? "Editor Keys" :
#else
        controls_page == 1 ? "Game" :
#endif
        "Controls");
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
    const char *title = controls_page == 2 ? "Campaign Editor Keys" : "Controls";
    ((MeasureText)0x004ad680)(&title_size, title_font, title);
    const GameRect *frame = (const GameRect *)((unsigned char *)panel + 0x28);
    draw(surface, title_font, title,
         origin->x + (frame->width - title_size.x) / 2, origin->y + 13, clip, 0);
    if (!binding_count) {
        draw(surface, font, "No bindings found in keybinds.cfg",
             origin->x + 40, origin->y + 55, clip, 0);
    }
    if (controls_page == 2) {
        draw(surface, font, "Realm View", origin->x + 37, origin->y + 34, clip, 0);
        draw(surface, font, "Province View", origin->x + 300, origin->y + 34, clip, 0);
    }
    for (size_t i = 0; i < binding_count; ++i) {
        if (controls_page != (i < standard_binding_count ? 1u : 2u)) continue;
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
    ((GameMethod)0x005511a0)(governor_training_button);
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
    if (!controls_page && command == GOVERNOR_TRAINING) {
        draft_governor_training_only = !draft_governor_training_only;
        ((SetPointer)0x00456c20)(governor_training_button,
            governor_training_caption(draft_governor_training_only));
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
        for (size_t i = 0; i < binding_count; ++i)
            if (controls_page == (i < standard_binding_count ? 1u : 2u))
                bindings[i].draft_code = bindings[i].default_code;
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

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL constructing_campaign_panel;
#endif

static void attach_options(void *panel) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (constructing_campaign_panel) return;
#endif
    if (options_panel) return;
    options_panel = panel;
    WCHAR path[MAX_PATH];
    draft_mouse = shared->mouse_percent;
    draft_music_volume = music_volume;
    draft_frame_rate = frame_rate;
    draft_wide_viewport = wide_viewport;
    draft_prophecy_overlay = prophecy_overlay_enabled;
    draft_governor_training_only = governor_training_only();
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
    const GameRect frame_rate_bounds = {39, FRAME_RATE_Y, 172, EXTRA_SETTING_HEIGHT};
    register_button(panel, frame_rate_button, &frame_rate_bounds, font,
                    frame_rate_caption(draft_frame_rate), FRAME_RATE);
    const GameRect wide_viewport_bounds = {39, WIDE_VIEWPORT_Y, 197, EXTRA_SETTING_HEIGHT};
    register_button(panel, wide_viewport_button, &wide_viewport_bounds, font,
                    wide_viewport_caption(draft_wide_viewport), WIDE_VIEWPORT);
    const GameRect governor_bounds = {39, GOVERNOR_TRAINING_Y, 197, EXTRA_SETTING_HEIGHT};
    register_button(panel, governor_training_button, &governor_bounds, font,
                    governor_training_caption(draft_governor_training_only), GOVERNOR_TRAINING);
    const GameRect prophecy_overlay_bounds = {39, PROPHECY_OVERLAY_Y, 197, EXTRA_SETTING_HEIGHT};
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
static char custom_campaign_load_path[MAX_PATH];
static char custom_campaign_pending_save_directory[MAX_PATH];
static char custom_campaign_save_directory[MAX_PATH];
static char custom_campaign_slot_paths[10][MAX_PATH];
static char custom_campaign_staged_save[MAX_PATH];
static const char *custom_campaign_final_save;
static BOOL custom_campaign_publish_failed;
static BOOL custom_campaign_load_pending;
static unsigned custom_campaign_pending_missions;

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL campaign_readable_save(const char *path) {
    FILE *save = fopen(path, "rb");
    if (!save) return FALSE;
    unsigned char prefix[13];
    BOOL valid = fseek(save, 0x40, SEEK_SET) == 0
        && fread(prefix, 1, sizeof(prefix), save) == sizeof(prefix)
        && !memcmp(prefix, "theosg42\0\0\0\0", 12) && prefix[12] < 11;
    fclose(save);
    return valid;
}
#endif

/* The title picker supplies an already validated absolute catalog path. */
__declspec(dllexport) BOOL __cdecl TheocracyQueueCampaignRevision(
    const char *path, unsigned disabled_missions) {
    if (!path || !*path || custom_campaign_load_pending ||
        (disabled_missions & ~PLAYER_FACING_MISSION_BITS)) return FALSE;
    size_t length = strlen(path);
    if (length >= sizeof(custom_campaign_load_path)) return FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (!campaign_readable_save(path)) return FALSE;
#endif
    memcpy(custom_campaign_load_path, path, length + 1);
    custom_campaign_pending_save_directory[0] = '\0';
    custom_campaign_pending_missions = disabled_missions;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    campaign_pending_draft = FALSE;
    campaign_pending_fresh_draft = FALSE;
    campaign_pending_fresh_reset = FALSE;
    campaign_pending_victory = 0;
    campaign_pending_invasion = (CampaignInvasion){0};
    campaign_pending_victory_awarded = FALSE;
    campaign_pending_new_game = FALSE;
    campaign_pending_sources.present = FALSE;
    memset(campaign_pending_starts, 0, sizeof campaign_pending_starts);
    campaign_pending_excluded_tribes = 0;
#endif
    custom_campaign_load_pending = TRUE;
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl TheocracyQueueCampaignLoad(const char *path) {
    return TheocracyQueueCampaignRevision(path, 0);
}

static BOOL campaign_identity(const char *value) {
    if (!value || strlen(value) != 32) return FALSE;
    for (unsigned i = 0; i < 32; ++i) {
        if (!strchr("0123456789abcdef", value[i])) return FALSE;
    }
    return TRUE;
}

#include "CampaignCatalog.h"

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
#include "CampaignCopy.h"
#include "CampaignExchange.h"
#include "CampaignImportStage.h"
#include "CampaignImportRules.h"
static BOOL queue_campaign_import(const char *root, char *source, char *error, size_t capacity);
static char *read_campaign_import_file(const WCHAR *path, const char **error);
static BOOL queue_campaign_export(const CampaignEntry *entry, int slot, const WCHAR *path, BOOL full);
static void finish_campaign_export(void);
enum {
    CAMPAIGN_ROW_COUNT = 5, CAMPAIGN_ROW_COMMAND = 32,
    CAMPAIGN_NEW_GAME = 37, CAMPAIGN_BACK = 38, CAMPAIGN_COPY = 39, CAMPAIGN_LOAD_ROW = 40,
    CAMPAIGN_PREVIOUS = 45, CAMPAIGN_NEXT = 46, CAMPAIGN_PUBLISH = 47, CAMPAIGN_FRESH = 48,
    CAMPAIGN_DELETE = 49, CAMPAIGN_IMPORT = 50, CAMPAIGN_EXPORT = 51,
    CAMPAIGN_BUTTON_WIDTH = 149, CAMPAIGN_BUTTON_GAP = 6,
    CAMPAIGN_LEFT = 56,
    CAMPAIGN_MIDDLE = CAMPAIGN_LEFT + CAMPAIGN_BUTTON_WIDTH + CAMPAIGN_BUTTON_GAP,
    CAMPAIGN_RIGHT = CAMPAIGN_MIDDLE + CAMPAIGN_BUTTON_WIDTH + CAMPAIGN_BUTTON_GAP
};
typedef struct {
    char revision[33];
    int slot;
    char label[80];
} CampaignProgressRow;
static char campaign_browser_root[MAX_PATH];
static CampaignEntry campaign_browser_entries[CAMPAIGN_ROW_COUNT];
static unsigned campaign_browser_count;
static BOOL campaign_browser_visible;
static BOOL campaign_creator_visible;
static BOOL campaign_choose_publish, campaign_choose_export, campaign_publish_loading;
static BOOL campaign_confirm_delete;
static CampaignPublication campaign_publication;
static unsigned campaign_publication_slot;
static char campaign_publication_notice[160];
static int campaign_browser_selected;
static unsigned campaign_browser_page, campaign_progress_page;
static BOOL campaign_browser_next, campaign_progress_next;
static char campaign_row_labels[CAMPAIGN_ROW_COUNT][80];
static void *campaign_browser_dialog;
static const char *campaign_browser_notice, *campaign_browser_help;
static char campaign_exchange_notice[128];
static BOOL campaign_show_import_error;
static unsigned campaign_browser_result;
static int campaign_browser_focus = -1;
static unsigned char campaign_browser_controls[CAMPAIGN_EXPORT - CAMPAIGN_ROW_COMMAND + 2][0xe0]
    __attribute__((aligned(4)));

static void *campaign_browser_control(unsigned action) {
    return campaign_browser_controls[action == 13 ? 0 : action - CAMPAIGN_ROW_COMMAND + 1];
}

static void position_campaign_action(unsigned action, const char *label, LONG x, LONG y, BOOL visible) {
    void *button = campaign_browser_control(action);
    ((SetPointer)0x00456c20)(button, label);
    ((MoveControl)0x00450860)(button, x, visible ? y : -800, 0);
}
static BOOL campaign_title_control_attached;
static CampaignProgressRow campaign_progress_rows[CAMPAIGN_ROW_COUNT];
static unsigned campaign_progress_count;

static void read_campaign_progress(const CampaignEntry *entry) {
    campaign_progress_count = 0;
    campaign_progress_next = FALSE;
    unsigned skip = campaign_progress_page * CAMPAIGN_ROW_COUNT;
    char base[MAX_PATH], pattern[MAX_PATH];
    int length = snprintf(base, sizeof(base), "%s\\%s\\%s", campaign_browser_root, entry->id,
                          campaign_creator_visible ? "drafts" : "saves");
    if (length < 0 || (size_t)length + sizeof("\\*") > sizeof(base)) return;
    snprintf(pattern, sizeof(pattern), "%s\\*", base);
    WIN32_FIND_DATAA file;
    HANDLE search = FindFirstFileA(pattern, &file);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (!(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            || (file.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            || !campaign_identity(file.cFileName))
            continue;
        if (campaign_creator_visible && strcmp(file.cFileName, entry->revision)) continue;
        for (int slot = 0; slot < 10; ++slot) {
            char path[MAX_PATH];
            length = snprintf(path, sizeof(path), "%s\\%s\\save%02d.tsg",
                              base, file.cFileName, slot);
            if (length < 0 || (size_t)length >= sizeof(path)) continue;
            FILE *save = fopen(path, "rb");
            if (!save) continue;
            unsigned char header[0x4c];
            size_t bytes = fread(header, 1, sizeof(header), save);
            fclose(save);
            if (bytes != sizeof(header) || memcmp(header + 0x40, "theosg42", 8)
                || memcmp(header + 0x48, "\0\0\0\0", 4))
                continue;
            if (skip) { --skip; continue; }
            if (campaign_progress_count == CAMPAIGN_ROW_COUNT) {
                campaign_progress_next = TRUE;
                break;
            }
            CampaignProgressRow *row = &campaign_progress_rows[campaign_progress_count++];
            memcpy(row->revision, file.cFileName, sizeof(row->revision));
            row->slot = slot;
            for (unsigned j = 0; j < 0x40 && header[j]; ++j)
                if (header[j] < 32 || header[j] == 127) header[j] = ' ';
            snprintf(row->label, sizeof(row->label), "%s %d  %.25s",
                     campaign_creator_visible ? (campaign_choose_export ? "Export draft"
                         : campaign_choose_publish ? "Publish draft" : "Resume draft")
                                              : "Slot", slot + 1, (const char *)header);
        }
    } while (!campaign_progress_next && FindNextFileA(search, &file));
    FindClose(search);
}

static void position_campaign_browser(void) {
    if (!campaign_browser_dialog) return;
    BOOL details = campaign_browser_selected >= 0;
    const char *new_label = campaign_creator_visible ? "Edit published version" : "New Game";
    if (details && campaign_creator_visible && campaign_browser_entries[campaign_browser_selected].draft_only)
        new_label = "Initialize Draft";
    if (campaign_choose_export) new_label = "Export published";
    campaign_browser_help = campaign_confirm_delete ? "Remove this campaign, its drafts and playthrough saves?"
        : campaign_choose_export ? "Choose a revision to export as JSON"
        : campaign_choose_publish ? "Select a draft checkpoint to publish"
        : details && campaign_creator_visible && !campaign_progress_count && !campaign_progress_page
            ? "No drafts saved. Press G in the Realm editor to save one."
        : details ? (campaign_creator_visible ? "Resume a draft below or edit the published version"
                                             : "Start a new game or select a save")
        : campaign_creator_visible ? "Select a campaign to edit" : "Select a published campaign";
    for (unsigned i = 0; i < CAMPAIGN_ROW_COUNT; ++i) {
        position_campaign_action(CAMPAIGN_ROW_COMMAND + i, campaign_row_labels[i], 56, 80 + 29 * i,
                                 !details && i < campaign_browser_count);
        position_campaign_action(CAMPAIGN_LOAD_ROW + i, campaign_progress_rows[i].label, 56, 80 + 29 * i,
                                 details && !campaign_confirm_delete && i < campaign_progress_count);
    }
    position_campaign_action(CAMPAIGN_NEW_GAME, new_label, CAMPAIGN_LEFT, 277,
                             details && !campaign_choose_publish && !campaign_confirm_delete
                             && (!campaign_choose_export || !campaign_browser_entries[campaign_browser_selected].draft_only));
    position_campaign_action(CAMPAIGN_COPY, "Copy Prophecy", CAMPAIGN_LEFT, 277, !details);
    position_campaign_action(CAMPAIGN_FRESH, "Start Fresh", CAMPAIGN_MIDDLE, 277, !details);
    position_campaign_action(13, campaign_creator_visible ? "Play campaigns" : "Edit campaigns",
                             CAMPAIGN_RIGHT, 277, !details);
    position_campaign_action(CAMPAIGN_PUBLISH, campaign_choose_publish ? "Cancel publishing" : "Publish a draft",
                             CAMPAIGN_MIDDLE, 277, details && campaign_creator_visible && campaign_progress_count
                             && !campaign_confirm_delete && !campaign_choose_export);
    position_campaign_action(CAMPAIGN_DELETE, campaign_confirm_delete ? "Confirm delete" : "Delete campaign",
                             campaign_confirm_delete ? CAMPAIGN_LEFT : CAMPAIGN_RIGHT, 277,
                             details && campaign_creator_visible && !campaign_choose_publish && !campaign_choose_export);
    position_campaign_action(CAMPAIGN_BACK, campaign_confirm_delete || campaign_choose_export ? "Cancel" : details ? "Back" : "Close",
                             CAMPAIGN_RIGHT, 324, TRUE);
    position_campaign_action(CAMPAIGN_IMPORT, "Import Campaign", CAMPAIGN_LEFT, 324, !details);
    position_campaign_action(CAMPAIGN_EXPORT, "Export Campaign", CAMPAIGN_MIDDLE, 324,
        details && campaign_creator_visible && !campaign_choose_export && !campaign_confirm_delete
        && !campaign_choose_publish && (campaign_progress_count || campaign_progress_page
            || !campaign_browser_entries[campaign_browser_selected].draft_only));
    unsigned page = details ? campaign_progress_page : campaign_browser_page;
    BOOL next = details ? campaign_progress_next : campaign_browser_next;
    position_campaign_action(CAMPAIGN_PREVIOUS, "Previous page", CAMPAIGN_LEFT, 224, page != 0 && !campaign_confirm_delete);
    position_campaign_action(CAMPAIGN_NEXT, "Next page", CAMPAIGN_MIDDLE, 224, next && !campaign_confirm_delete);
    ((GameMethod)0x0054eec0)(campaign_browser_dialog);
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen("campaign-browser-state.txt", "w");
        if (trace) {
            fprintf(trace, "%d %d %u\n", campaign_browser_visible, campaign_browser_selected,
                    campaign_progress_count);
            fprintf(trace, "%u %u %u %d\n", campaign_browser_page, campaign_progress_page,
                    campaign_browser_count, next);
            if (campaign_choose_publish) fputs("publish\n", trace);
            fclose(trace);
        }
    }
}

static void read_campaign_page(void) {
    campaign_browser_count = 0;
    campaign_browser_next = FALSE;
    unsigned skip = campaign_browser_page * CAMPAIGN_ROW_COUNT;
    char pattern[MAX_PATH];
    int size = snprintf(pattern, sizeof(pattern), "%s\\*", campaign_browser_root);
    if (size < 0 || (size_t)size >= sizeof(pattern)) return;

    WIN32_FIND_DATAA file;
    HANDLE search = FindFirstFileA(pattern, &file);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (!(file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            || (file.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        CampaignEntry entry;
        if (!read_campaign_entry(campaign_browser_root, file.cFileName, &entry))
            continue;
        if (entry.draft_only && !campaign_creator_visible) continue;
        WCHAR name[257];
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, entry.name, -1,
                                 name, sizeof(name) / sizeof(name[0])))
            continue;
        if (skip) { --skip; continue; }
        if (campaign_browser_count == CAMPAIGN_ROW_COUNT) {
            campaign_browser_next = TRUE;
            break;
        }
        unsigned index = campaign_browser_count;
        name[48] = L'\0';
        if (!WideCharToMultiByte(CP_ACP, 0, name, -1, campaign_row_labels[index],
                                 sizeof campaign_row_labels[index], NULL, NULL))
            continue;
        campaign_browser_entries[index] = entry;
        ++campaign_browser_count;
    } while (FindNextFileA(search, &file));
    FindClose(search);
}

static BOOL remove_campaign_from_catalog(const CampaignEntry *entry) {
    char source[MAX_PATH], deleted[MAX_PATH];
    if (!campaign_identity(entry->id)) return FALSE;
    int a = snprintf(source, sizeof source, "%s\\%s", campaign_browser_root, entry->id);
    int b = snprintf(deleted, sizeof deleted, "%s\\.deleted-%s", campaign_browser_root, entry->id);
    if (a < 0 || a >= sizeof source || b < 0 || b >= sizeof deleted) return FALSE;
    DWORD attributes = GetFileAttributesA(source);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)
        && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT) && MoveFileExA(source, deleted, 0);
}

#endif

static BOOL queue_campaign_workspace(
    const char *root, const char *campaign, const char *revision, int slot,
    unsigned disabled_missions, const char *workspace) {
    if (!root || !*root || !campaign_identity(campaign) || !campaign_identity(revision)
        || slot < -1 || slot >= 10 || (disabled_missions & ~PLAYER_FACING_MISSION_BITS))
        return FALSE;
    char directory[MAX_PATH], path[MAX_PATH];
    DWORD length = GetFullPathNameA(root, sizeof(directory), directory, NULL);
    if (!length || length >= sizeof(directory)) return FALSE;
    int written;
    if (slot < 0)
        written = snprintf(path, sizeof(path), "%s\\%s\\revisions\\%s\\starting-world.tsg",
                           directory, campaign, revision);
    else
        written = snprintf(path, sizeof(path), "%s\\%s\\%s\\%s\\save%02d.tsg",
                           directory, campaign, workspace, revision, slot);
    if (written < 0 || (size_t)written >= sizeof(path)) return FALSE;

    unsigned char header[0x4c];
    FILE *save = fopen(path, "rb");
    if (!save) return FALSE;
    size_t size = fread(header, 1, sizeof(header), save);
    fclose(save);
    const unsigned char prophecy_id[4] = {0};
    if (size != sizeof(header) || memcmp(header + 0x40, "theosg42", 8)
        || memcmp(header + 0x48, prophecy_id, sizeof(prophecy_id)))
        return FALSE;
    char saves[MAX_PATH];
    written = snprintf(saves, sizeof(saves), "%s\\%s\\%s\\%s",
                       directory, campaign, workspace, revision);
    if (written < 0 || (size_t)written + sizeof("\\save00.tsg") > sizeof(saves)
        || !TheocracyQueueCampaignRevision(path, disabled_missions))
        return FALSE;
    memcpy(custom_campaign_pending_save_directory, saves, (size_t)written + 1);
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogSelection(
    const char *root, const char *campaign, const char *revision, int slot,
    unsigned disabled_missions) {
    return queue_campaign_workspace(root, campaign, revision, slot, disabled_missions, "saves");
}

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL queue_campaign_draft(const CampaignEntry *entry, int slot) {
    CampaignRules rules;
    if (!read_campaign_rules(campaign_browser_root, entry, &rules)) return FALSE;
    if (slot >= 0) {
        char path[MAX_PATH], digest[65];
        int length = snprintf(path, sizeof(path), "%s\\%s\\drafts\\%s\\save%02d.tsg",
                              campaign_browser_root, entry->id, entry->revision, slot);
        if (length < 0 || (size_t)length >= sizeof(path) || !campaign_rules_checksum(path, digest)
            || !campaign_read_draft_rules(path, digest, &rules) || rules.victory_awarded)
            return FALSE;
    }
    if (!queue_campaign_workspace(campaign_browser_root, entry->id, entry->revision, slot,
                                  rules.missions, "drafts"))
        return FALSE;
    campaign_pending_draft = TRUE;
    campaign_pending_fresh_draft = entry->draft_only && (!entry->template_known || entry->fresh_template);
    campaign_pending_fresh_reset = campaign_pending_fresh_draft && slot < 0;
    campaign_pending_victory = rules.victory_provinces;
    campaign_pending_invasion = rules.invasion;
    memcpy(campaign_pending_starts, rules.starts, sizeof rules.starts);
    campaign_pending_excluded_tribes = rules.excluded_tribes;
    return TRUE;
}

static BOOL queue_campaign_publication(const CampaignEntry *entry, int slot) {
    if (!campaign_stage_publication(&campaign_publication, campaign_browser_root, entry, slot))
        return FALSE;
    if (!queue_campaign_draft(entry, slot)) {
        campaign_discard_publication(&campaign_publication);
        return FALSE;
    }
    strcpy(custom_campaign_load_path, campaign_publication.snapshot);
    custom_campaign_pending_missions = campaign_publication.rules.missions;
    campaign_pending_victory = campaign_publication.rules.victory_provinces;
    campaign_pending_invasion = campaign_publication.rules.invasion;
    memcpy(campaign_pending_starts, campaign_publication.rules.starts, sizeof campaign_pending_starts);
    campaign_pending_excluded_tribes = campaign_publication.rules.excluded_tribes;
    campaign_publication_slot = (unsigned)slot + 1;
    return TRUE;
}

static void initialize_fresh_campaign(void) {
    if (campaign_fresh_reset) {
        campaign_fresh_reset = FALSE;
        if (reset_fresh_campaign()) {
            typedef unsigned char (__cdecl *SaveDraft)(const char *);
            BOOL has_checkpoint = GetFileAttributesA(custom_campaign_slot_paths[0]) != INVALID_FILE_ATTRIBUTES;
            BOOL saved = has_checkpoint || (((SaveDraft)0x00492860)("save/save00.tsg")
                && GetFileAttributesA(custom_campaign_slot_paths[0]) != INVALID_FILE_ATTRIBUTES);
            campaign_editor_notice = saved ? "Fresh draft initialized. Draft 1 available."
                                           : "Fresh draft initialized. Checkpoint write failed.";
        } else {
            campaign_editor_notice = "Start Fresh could not identify the campaign map";
        }
        if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
            FILE *trace = fopen("campaign-fresh-state.txt", "a");
            if (trace) {
                fprintf(trace, "%s\n", campaign_editor_notice);
                fclose(trace);
            }
        }
    }
}

static void campaign_publish_on_realm(const unsigned char *realm) {
    initialize_fresh_campaign();
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    probe_campaign_road_route(realm);
#endif
    char probe[2];
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_RESTRICTION_SLOT", probe, sizeof(probe)) == 1) {
        SetEnvironmentVariableA("THEOCRACY_PREVIEW_RESTRICTION_SLOT", NULL);
        if (probe[0] == '1' || probe[0] == '8') probe_campaign_restriction((unsigned)(probe[0] - '0'));
    }
    if (!campaign_publish_loading) return;
    campaign_publish_loading = FALSE;
    BOOL ok = campaign_start_owners_valid(campaign_publication.rules.starts)
        && campaign_finish_publication(&campaign_publication, campaign_browser_root, realm);
    campaign_discard_publication(&campaign_publication);
    if (ok) {
        snprintf(campaign_publication_notice, sizeof campaign_publication_notice,
                 "Draft %u published. Play it in Custom Campaigns > Play campaigns.", campaign_publication_slot);
        campaign_editor_notice = campaign_publication_notice;
    } else {
        campaign_editor_notice = "Publication failed";
    }
}
#endif

__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogStart(const char *root, const char *campaign) {
    CampaignEntry entry;
    CampaignRules rules;
    if (!root || !*root || !read_campaign_entry(root, campaign, &entry) || entry.draft_only
        || !read_campaign_rules(root, &entry, &rules)
        || !TheocracyQueueCatalogSelection(root, entry.id, entry.revision, -1, rules.missions))
        return FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    campaign_pending_victory = rules.victory_provinces;
    memcpy(campaign_pending_starts, rules.starts, sizeof rules.starts);
    campaign_pending_excluded_tribes = rules.excluded_tribes;
    campaign_pending_new_game = TRUE;
    campaign_pending_invasion = rules.invasion;
    campaign_pending_sources = rules.sources;
#endif
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl TheocracyQueueCatalogProgress(
    const char *root, const char *campaign, const char *revision, int slot) {
    CampaignEntry entry;
    CampaignRules rules;
    if (!root || !*root || !campaign_identity(revision) || slot < 0 || slot >= 10
        || !read_campaign_entry(root, campaign, &entry) || entry.draft_only)
        return FALSE;
    memcpy(entry.revision, revision, sizeof(entry.revision));
    if (!read_campaign_rules(root, &entry, &rules)) return FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (rules.victory_provinces) {
        char path[MAX_PATH], digest[65];
        int length = snprintf(path, sizeof(path), "%s\\%s\\saves\\%s\\save%02d.tsg",
                              root, entry.id, revision, slot);
        CampaignRules saved = rules;
        if (length < 0 || (size_t)length >= sizeof(path) || !campaign_rules_checksum(path, digest)
            || !campaign_read_draft_rules(path, digest, &saved)
            || saved.victory_provinces != rules.victory_provinces || saved.missions != rules.missions)
            return FALSE;
        rules.victory_awarded = saved.victory_awarded;
    }
#endif
    if (!TheocracyQueueCatalogSelection(root, entry.id, entry.revision, slot, rules.missions)) return FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    campaign_pending_victory = rules.victory_provinces;
    campaign_pending_victory_awarded = rules.victory_awarded;
    campaign_pending_invasion = rules.invasion;
    campaign_pending_sources = rules.sources;
    memcpy(campaign_pending_starts, rules.starts, sizeof rules.starts);
    campaign_pending_excluded_tribes = rules.excluded_tribes;
#endif
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl TheocracyCampaignSlotPath(int slot, char *path, size_t capacity) {
    if (!custom_campaign_save_directory[0] || !path || !capacity || slot < 0 || slot >= 10)
        return FALSE;
    int written = snprintf(path, capacity, "%s\\save%02d.tsg",
                           custom_campaign_save_directory, slot);
    return written >= 0 && (size_t)written < capacity;
}

static const char *campaign_slot_alias(const char *path) {
    if (!path || !custom_campaign_save_directory[0] || strlen(path) != 15
        || strncmp(path, "save", 4) || (path[4] != '/' && path[4] != '\\')
        || strncmp(path + 5, "save0", 5) || path[10] < '0' || path[10] > '9'
        || strcmp(path + 11, ".tsg"))
        return path;
    int slot = path[10] - '0';
    return custom_campaign_slot_paths[slot];
}

static const char *prepare_campaign_slot_write(const char *path) {
    if (path == custom_campaign_staged_save) return path;
    const char *mapped = campaign_slot_alias(path);
    if (mapped == path) return path;
    char parent[MAX_PATH];
    memcpy(parent, custom_campaign_save_directory, strlen(custom_campaign_save_directory) + 1);
    char *revision = strrchr(parent, '\\');
    if (revision) {
        *revision = '\0';
        CreateDirectoryA(parent, NULL);
        CreateDirectoryA(custom_campaign_save_directory, NULL);
    }
    if (custom_campaign_staged_save[0])
        DeleteFileA(custom_campaign_staged_save);
    custom_campaign_staged_save[0] = '\0';
    custom_campaign_final_save = mapped;
    custom_campaign_publish_failed = FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (campaign_editing)
        campaign_draft_slot = (unsigned)(path[10] - '0') + 1;
#endif
    if (!GetTempFileNameA(custom_campaign_save_directory, "tcs", 0,
                          custom_campaign_staged_save)) {
        custom_campaign_staged_save[0] = '\0';
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        if (campaign_editing)
            campaign_editor_notice = "Draft could not be saved";
#endif
        return "";
    }
    return custom_campaign_staged_save;
}

static const char *publish_campaign_slot_write(const char *path) {
    if (path != custom_campaign_staged_save) return campaign_slot_alias(path);
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (campaign_editing && campaign_next_player_tribe >= 0) {
        /* The native writer snapshots the current player. Alter only the
           staged draft, so the live session keeps coherent faction state. */
        FILE *save = campaign_ai_tick_ready && campaign_player_owns_province((unsigned)campaign_next_player_tribe)
            ? fopen(custom_campaign_staged_save, "r+b") : NULL;
        unsigned char signature[12];
        BOOL edited = save && fseek(save, 0x40, SEEK_SET) == 0
            && fread(signature, 1, sizeof(signature), save) == sizeof(signature)
            && !memcmp(signature, "theosg42\0\0\0\0", sizeof(signature))
            && fseek(save, 0x4c, SEEK_SET) == 0
            && fputc(campaign_next_player_tribe, save) == campaign_next_player_tribe;
        if (save && fclose(save) != 0) edited = FALSE;
        if (!edited) {
            custom_campaign_publish_failed = TRUE;
            DeleteFileA(custom_campaign_staged_save);
            custom_campaign_staged_save[0] = '\0';
            return NULL;
        }
    }
    if (campaign_editing || campaign_active_victory) {
        CampaignRules rules = campaign_editing
            ? (CampaignRules){campaign_draft_missions, campaign_draft_victory, FALSE}
            : (CampaignRules){campaign_disabled_missions, campaign_active_victory, campaign_victory_awarded};
        memcpy(rules.starts, campaign_editing ? campaign_draft_starts : campaign_active_starts,
               sizeof rules.starts);
        if (campaign_editing) rules.excluded_tribes = campaign_draft_excluded_tribes;
        rules.invasion = campaign_editing ? campaign_draft_invasion : campaign_active_invasion;
        char digest[65], original[65];
        if ((campaign_editing && !campaign_start_owners_valid(rules.starts))
            || !campaign_rules_checksum(custom_campaign_staged_save, digest)
            || !campaign_write_draft_rules(custom_campaign_save_directory,
                                           custom_campaign_final_save, digest, rules)) {
            custom_campaign_publish_failed = TRUE;
            DeleteFileA(custom_campaign_staged_save);
            custom_campaign_staged_save[0] = '\0';
            return NULL;
        }
        /* If the save bytes are identical, the atomic rules write itself
           is the update. An alias or locked slot never sees a partial edit. */
        if (campaign_rules_checksum(custom_campaign_final_save, original) && !strcmp(digest, original)) {
            DeleteFileA(custom_campaign_staged_save);
            custom_campaign_staged_save[0] = '\0';
            return custom_campaign_final_save;
        }
    }
#endif
    if (!MoveFileExA(custom_campaign_staged_save, custom_campaign_final_save,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        custom_campaign_publish_failed = TRUE;
        return NULL;
    }
    custom_campaign_staged_save[0] = '\0';
    return custom_campaign_final_save;
}

static BOOL campaign_is_staged_save(const char *path) {
    return path == custom_campaign_staged_save;
}

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL enter_campaign_province(unsigned province_id, BOOL editing) {
    typedef void *(__thiscall *InitEntry)(void *, unsigned);
    typedef void (__thiscall *EnterProvince)(void *, void *, unsigned, unsigned, unsigned);
    unsigned char *realm = *(void **)0x006115e8;
    void *session = *(void **)0x00610664;
    if (!realm || !session || *(unsigned *)(realm + 0x141b) != PROPHECY_PROVINCE_COUNT
        || province_id >= PROPHECY_PROVINCE_COUNT) return FALSE;
    unsigned char *province = (*(void ***)(realm + 0x1417))[province_id];
    if (!province || province[0x400ef]) return FALSE;
    unsigned owner = province[0x40a96];
    if (editing) {
        if (!campaign_editor_exit_hook_ready || !campaign_editor_battle_hooks_ready
            || !campaign_mission_hooks_ready || !set_campaign_mission_entry_dormant(TRUE)
            || province[0x40a3b] || (owner >= 6 && owner != CAMPAIGN_NEUTRAL)) return FALSE;
        campaign_footprint_tool = NULL;
        campaign_unit_tool_active = FALSE;
        campaign_remove_tool_active = FALSE;
        campaign_placement_mouse_province = NULL;
        campaign_clear_units_province = NULL;
        campaign_apply_clear_units = FALSE;
        campaign_province_notice = NULL;
    } else if (owner != ((unsigned char *)session)[0x2d]) {
        return FALSE;
    }
    unsigned entry[3];
    ((InitEntry)0x0045f600)(entry, 1);
    ((EnterProvince)0x00518fa0)(realm, province, entry[0], entry[1], entry[2]);
    return TRUE;
}

static BOOL enter_campaign_start(unsigned province_id) {
    return enter_campaign_province(province_id, FALSE);
}

static const char *remove_campaign_gold(unsigned province_id, BOOL trace_enabled) {
    typedef unsigned (__thiscall *ReferenceCount)(void *, unsigned);
    typedef void (__thiscall *RemoveBuilding)(void *, void *);
    unsigned char *realm = *(void **)0x006115e8;
    if (!realm || *(unsigned *)(realm + 0x141b) != 44 || province_id >= 44)
        return "Province unavailable";
    unsigned char *province = (*(void ***)(realm + 0x1417))[province_id];
    if (!province) return "Province unavailable";
    void *collection = province + 0x40b1b;
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    unsigned char *mine = first(collection);
    while (mine && *(unsigned *)mine != 0x00581a44)
        mine = next(mine);
    if (!mine) return "No gold mine found";
    for (unsigned char *other = next(mine); other; other = next(other)) {
        if (*(unsigned *)other == 0x00581a44) return "Province has multiple gold mines";
    }
    unsigned short id;
    unsigned capacity;
    void **workers;
    memcpy(&id, mine + 0x17, sizeof id);
    memcpy(&capacity, mine + 0x86, sizeof capacity);
    memcpy(&workers, mine + 0x8a, sizeof workers);
    if (capacity > 256 || (capacity && !workers)) return "Cannot check mine workers";
    unsigned occupied = 0;
    for (unsigned slot = 0; slot < capacity; ++slot)
        occupied += workers[slot] != NULL;
    unsigned references = ((ReferenceCount)0x00470830)((void *)0x005fb4d0, id);
    if (!occupied && !references)
        ((RemoveBuilding)0x00470cd0)(collection, mine);
    FILE *trace = trace_enabled ? fopen("campaign-gold-removal.txt", "w") : NULL;
    if (trace) {
        fprintf(trace, "%u %u\n", occupied, references);
        fclose(trace);
    }
    return occupied || references ? "Mine has workers or references" : "Gold mine removed";
}

static const char *reset_campaign_stockpiles(void) {
    typedef unsigned (__thiscall *ReadResource)(void *, unsigned);
    typedef unsigned (__thiscall *TakeResource)(void *, unsigned, unsigned);
    typedef void *(__thiscall *GetTribe)(void *, unsigned);
    typedef unsigned (__thiscall *ReadJewels)(void *);
    typedef void (__thiscall *TakeJewels)(void *, unsigned);
    unsigned char *realm = *(void **)0x006115e8;
    unsigned char *session = *(void **)0x00610664;
    unsigned **scenario = session ? (unsigned **)(session + 0x45) : NULL;
    if (!realm || !scenario || !*scenario || **scenario != 0x00586578
        || *(unsigned *)(realm + 0x141b) != PROPHECY_PROVINCE_COUNT)
        return "Campaign state unavailable";
    unsigned char **provinces = *(unsigned char ***)(realm + 0x1417);
    if (!provinces) return "Campaign state unavailable";
    void *tribes[11];
    for (unsigned i = 0; i < 11; ++i) {
        tribes[i] = ((GetTribe)0x004acff0)(session, i);
        if (!tribes[i]) return "Campaign tribe unavailable";
    }
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i)
        if (!provinces[i]) return "Campaign province unavailable";
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        for (void *building = first(provinces[i] + 0x40b1b); building; building = next(building)) {
            for (unsigned resource = 0; resource < 6; ++resource) {
                unsigned amount = ((ReadResource)0x00408580)(building, resource);
                if (amount) ((TakeResource)0x0046b9f0)(building, resource, amount);
            }
        }
    }
    for (unsigned i = 0; i < 11; ++i) {
        unsigned jewels = ((ReadJewels)0x005440f0)(tribes[i]);
        if (jewels) ((TakeJewels)0x00544110)(tribes[i], jewels);
    }
    return "Building stockpiles and tribe jewels cleared";
}

static const unsigned char *const *campaign_provinces(void) {
    const unsigned char *realm = *(void **)0x006115e8;
    if (!realm || *(const unsigned *)(realm + 0x141b) != PROPHECY_PROVINCE_COUNT) return NULL;
    return *(const void **)(realm + 0x1417);
}

static BOOL reset_fresh_campaign(void) {
    typedef void (__thiscall *TransferOwner)(void *, unsigned, unsigned);
    const unsigned char *const *provinces = campaign_provinces();
    void *session = *(void **)0x00610664;
    if (!provinces || !session || !prophecy_overlay_data_ready || !campaign_starter_map_hook_ready)
        return FALSE;
    unsigned starts[6] = {0};
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        const unsigned char *province = provinces[i];
        if (!province || province[0x40a96] > 10) return FALSE;
        unsigned tribe = province[0x40a96];
        if (tribe < ARRAYSIZE(starts) && !starts[tribe]
            && !province[0x400ef] && !prophecy_mission_slots[i])
            starts[tribe] = i + 1;
    }
    // Atlan's normal entrance is Halls of Freedom. Preserve it when present.
    enum { HALLS_OF_FREEDOM = 25 };
    if (provinces[HALLS_OF_FREEDOM][0x40a96] == 0
        && !provinces[HALLS_OF_FREEDOM][0x400ef] && !prophecy_mission_slots[HALLS_OF_FREEDOM])
        starts[0] = HALLS_OF_FREEDOM + 1;
    for (unsigned tribe = 0; tribe < ARRAYSIZE(starts); ++tribe)
        if (!starts[tribe]) return FALSE;

    reset_campaign_stockpiles();
    /* Leave scenario-owned rosters in place where an existing mission can
       reference them. Use the native two-list teardown for playable tribes. */
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        unsigned char *province = (unsigned char *)provinces[i];
        unsigned previous = province[0x40a96];
        BOOL starting = previous < ARRAYSIZE(starts) && starts[previous] == i + 1;
        unsigned owner = starting ? previous : CAMPAIGN_NEUTRAL;
        if (!prophecy_mission_slots[i]) {
            for (unsigned tribe = 0; tribe < 6; ++tribe)
                ((GameMethod)0x004a50f0)(province + 0x40b7f + 0x30 * tribe);
        }
        if (previous != owner)
            ((TransferOwner)0x004d2fd0)(province, owner, 1);
        if (province[0x40a96] != owner || (!prophecy_mission_slots[i] &&
            !provision_campaign_province(province, owner)))
            return FALSE;
    }
    // The native transfer can move jewels between tribe records.
    reset_campaign_stockpiles();
    memcpy(campaign_draft_starts, starts, sizeof starts);
    return TRUE;
}

static BOOL campaign_player_owns_province(unsigned tribe) {
    const unsigned char *const *provinces = campaign_provinces();
    if (!provinces || tribe >= 6) return FALSE;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id)
        if (provinces[id] && provinces[id][0x40a96] == tribe) return TRUE;
    return FALSE;
}

static const char *select_campaign_player(void) {
    void *session = *(void **)0x00610664;
    if (!session) return "Campaign tribes unavailable";
    int current = campaign_next_player_tribe >= 0 ? campaign_next_player_tribe
        : (int)((RealmPlayerFaction)0x004348b0)(session);
    int tribe = choose_campaign_participant("Player tribe", "Choose a participating tribe.", -1, current);
    if (tribe < 0 || tribe == current) return "Player tribe unchanged";
    const char *name = campaign_tribe_name((unsigned)tribe);
    const char *choices[] = {"Confirm player tribe", "Cancel"};
    if (choose_campaign_option("Confirm player tribe", name && *name ? name : NULL,
                               choices, ARRAYSIZE(choices)) != 0)
        return "Player tribe unchanged";
    campaign_next_player_tribe = tribe;
    return "Player tribe selected. Save and reload draft.";
}

static BOOL campaign_start_owners_valid(const unsigned starts[6]) {
    const unsigned char *const *provinces = campaign_provinces();
    if (!campaign_valid_starts(starts)) return FALSE;
    for (unsigned tribe = 0; tribe < 6; ++tribe) {
        if (!starts[tribe]) continue;
        unsigned province = starts[tribe] - 1;
        if (!campaign_start_hook_ready || !campaign_open_hook_ready || !provinces || !provinces[province]
            || provinces[province][0x400ef] || provinces[province][0x40a96] != tribe) return FALSE;
    }
    return TRUE;
}

static const char *edit_campaign_start(unsigned province_id) {
    if (!campaign_start_hook_ready || !campaign_open_hook_ready)
        return "Starting province editing unavailable";
    const unsigned char *const *provinces = campaign_provinces();
    if (!provinces || province_id >= PROPHECY_PROVINCE_COUNT || !provinces[province_id])
        return "Point at a province owned by a playable tribe";
    unsigned tribe = provinces[province_id][0x40a96];
    if (tribe >= ARRAYSIZE(campaign_draft_starts))
        return "Point at a province owned by a playable tribe";
    if (provinces[province_id][0x400ef])
        return "This province is currently closed to entry";
    unsigned *start = &campaign_draft_starts[tribe];
    if (*start != province_id + 1 && !provision_campaign_province((unsigned char *)provinces[province_id], tribe))
        return "Could not place the starting workers";
    *start = *start == province_id + 1 ? 0 : province_id + 1;
    return *start ? "Tribe starting province set" : "Tribe start reset to stock";
}

static BOOL campaign_roster_empty(const unsigned char *province, unsigned tribe) {
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    const unsigned char *roster = province + 0x40b7f + 0x30 * tribe;
    return !first((void *)roster) && !first((void *)(roster + 0x18));
}

static void update_campaign_ownership_palette(void) {
    void *realm = *(void **)0x006115e8;
    if (!campaign_editing || !realm) return;
    // Rebuild the native map palette from province owners and invalidate
    // the cached Realm bitmap so the next draw uses those colors.
    ((GameMethod)0x00518650)(realm);
    ((GameMethod)0x005186e0)(realm);
}

static BOOL campaign_province_has_enabled_mission(unsigned province_id) {
    return (prophecy_mission_slots[province_id] & ~campaign_draft_missions) != 0;
}

static const char *transfer_campaign_province_staged(unsigned province_id, BOOL batch) {
    typedef void (__thiscall *TransferOwner)(void *, unsigned, unsigned);
    typedef void *(__thiscall *GetTribe)(void *, unsigned);
    typedef unsigned (__thiscall *GetJewels)(void *);
    typedef void (__thiscall *ChangeJewels)(void *, unsigned);
    const unsigned char *const *provinces = campaign_provinces();
    void *session = *(void **)0x00610664;
    if (!session || !provinces || province_id >= PROPHECY_PROVINCE_COUNT || !provinces[province_id])
        return "Province unavailable";
    if (!prophecy_overlay_data_ready || campaign_province_has_enabled_mission(province_id))
        return "Disable this province's missions before assigning ownership";
    const unsigned char *province = provinces[province_id];
    unsigned old_owner = province[0x40a96];
    unsigned recipient = campaign_claim_tribe >= 0 ? (unsigned)campaign_claim_tribe
        : campaign_next_player_tribe >= 0 ? (unsigned)campaign_next_player_tribe
        : ((RealmPlayerFaction)0x004348b0)(session);
    if ((recipient >= 6 && recipient != 7) || (old_owner >= 6 && old_owner != 7))
        return "Unsupported province owner";
    if (campaign_draft_excluded_tribes & (1u << recipient)) return "This tribe was removed";
    if (old_owner == recipient)
        return provision_campaign_province((unsigned char *)province, recipient)
            ? "Starting roster ready" : "Could not place the starting roster";
    if (old_owner < 6 && !batch) {
        if (recipient != CAMPAIGN_NEUTRAL && campaign_draft_starts[old_owner] == province_id + 1)
            return "Move or clear this tribe's start before transfer";
        unsigned territory = 0;
        for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i)
            if (provinces[i] && provinces[i][0x40a96] == old_owner) ++territory;
        unsigned player = campaign_next_player_tribe >= 0 ? (unsigned)campaign_next_player_tribe
            : ((RealmPlayerFaction)0x004348b0)(session);
        if (territory < 2 && (old_owner == player || recipient != CAMPAIGN_NEUTRAL))
            return "This is the owner's last province";
    }
    for (unsigned i = 0; i < 11; ++i) {
        if (i == old_owner || i == recipient) continue;
        if (!campaign_roster_empty(province, i))
            return "A third tribe has units here. Move them out before assigning ownership.";
    }
    void *tribes[] = {((GetTribe)0x004acff0)(session, old_owner),
                      ((GetTribe)0x004acff0)(session, recipient)};
    if (!tribes[0] || !tribes[1]) return "Campaign tribe unavailable";
    GetJewels get = (GetJewels)0x005440f0;
    unsigned jewels[] = {get(tribes[0]), get(tribes[1])};
    // Mode zero transfers ordinary roster members without the setup mode's forced retraining.
    // A disabled mission's neutral llama masters remain neutral after transfer.
    unsigned char *neutral_masters[32];
    unsigned neutral_master_count = 0;
    if (old_owner == CAMPAIGN_NEUTRAL && prophecy_mission_slots[province_id]) {
        GovernorPointer first = (GovernorPointer)0x00418eb0;
        GovernorPointer next = (GovernorPointer)0x00418ec0;
        void *roster = (unsigned char *)province + 0x40b7f + 0x30 * CAMPAIGN_NEUTRAL;
        for (unsigned char *unit = first(roster); unit; unit = next(unit)) {
            if (unit[0xaf] != 30) continue;
            if (neutral_master_count == ARRAYSIZE(neutral_masters))
                return "This mission has too many neutral llama masters to transfer";
            neutral_masters[neutral_master_count++] = unit;
        }
    }
    ((TransferOwner)0x004d2fd0)((void *)province, recipient, 0);
    typedef void (__thiscall *TransferLooseUnit)(void *, void *, unsigned, unsigned);
    TransferLooseUnit transfer_unit = (TransferLooseUnit)(*(void ***)province)[0xbc / 4];
    for (unsigned i = 0; i < neutral_master_count; ++i)
        if (neutral_masters[i][0xae] != CAMPAIGN_NEUTRAL)
            transfer_unit((void *)province, neutral_masters[i], CAMPAIGN_NEUTRAL, 1);
    for (unsigned i = 0; i < 2; ++i) {
        unsigned after = get(tribes[i]);
        if (after < jewels[i]) ((ChangeJewels)0x00544100)(tribes[i], jewels[i] - after);
        if (after > jewels[i]) ((ChangeJewels)0x00544110)(tribes[i], after - jewels[i]);
    }
    if (province[0x40a96] != recipient) return "Ownership transfer failed";
    if (!batch) update_campaign_ownership_palette();
    if (old_owner < 6 && campaign_draft_starts[old_owner] == province_id + 1)
        campaign_draft_starts[old_owner] = 0;
    return provision_campaign_province((unsigned char *)province, recipient)
        ? "Province owner and starting roster updated" : "Owner changed. Repeat assignment to retry the roster.";
}

static const char *transfer_campaign_province(unsigned province_id) {
    return transfer_campaign_province_staged(province_id, FALSE);
}

static int choose_campaign_participant(const char *title, const char *help, int exclude, int current) {
    char names[6][50];
    const char *labels[7];
    unsigned ids[6], count = 0;
    for (unsigned tribe = 0; tribe < 6; ++tribe) {
        if ((int)tribe == exclude || (campaign_draft_excluded_tribes & (1u << tribe))
            || !campaign_player_owns_province(tribe)) continue;
        const char *name = campaign_tribe_name(tribe);
        if (name && *name)
            snprintf(names[count], sizeof names[count], "%.37s%s", name,
                (int)tribe == current ? " (current)" : "");
        else
            snprintf(names[count], sizeof names[count], "Tribe %u%s", tribe + 1,
                (int)tribe == current ? " (current)" : "");
        labels[count] = names[count];
        ids[count++] = tribe;
    }
    if (!count) return -1;
    labels[count] = "Cancel";
    int row = choose_campaign_option(title, help, labels, count + 1);
    return row >= 0 && (unsigned)row < count ? (int)ids[row] : -1;
}

static const char *edit_campaign_diplomacy(void) {
    typedef unsigned char *(__thiscall *GetTribe)(void *, unsigned);
    typedef void (__thiscall *RecordModification)(void *, unsigned);
    void *session = *(void **)0x00610664;
    if (!session) return "Campaign tribes unavailable";
    int first = choose_campaign_participant("Tribe relations", "Choose the first tribe.", -1, -1);
    if (first < 0) return "Tribe relations unchanged";
    int second = choose_campaign_participant("Tribe relations", "Choose the second tribe.", first, -1);
    if (second < 0) return "Tribe relations unchanged";
    GetTribe get = (GetTribe)0x004acff0;
    unsigned char *left = get(session, first);
    unsigned char *right = get(session, second);
    if (!left || !right || left[0] != first || right[0] != second)
        return "Campaign tribe unavailable";
    static const char *const names[] = {"Unspecified", "Hostile", "Closed borders", "Open borders",
        "Trade treaty", "Alliance", "Cancel"};
    unsigned from_left, from_right;
    memcpy(&from_left, left + 5 + 4 * second, sizeof from_left);
    memcpy(&from_right, right + 5 + 4 * first, sizeof from_right);
    char title[85], help[90];
    const char *left_name = campaign_tribe_name(first), *right_name = campaign_tribe_name(second);
    snprintf(title, sizeof title, "%.31s and %.31s",
        left_name && *left_name ? left_name : "First tribe", right_name && *right_name ? right_name : "Second tribe");
    const char *current_left = from_left <= 5 ? names[from_left] : "Unknown";
    const char *current_right = from_right <= 5 ? names[from_right] : "Unknown";
    if (from_left == from_right)
        snprintf(help, sizeof help, "Current relationship is %s.", current_left);
    else
        snprintf(help, sizeof help, "Current relations differ. %s / %s", current_left, current_right);
    int selected = choose_campaign_option(title, help, names + 1, 6);
    if (selected < 0 || selected == 5) return "Tribe relations unchanged";

    /* Set a starting relationship on both records. Negotiation callbacks
       would send offers and change resources in the editor session. */
    unsigned next = (unsigned)selected + 1;
    RecordModification record = (RecordModification)0x00542f30;
    record(left, second);
    record(right, first);
    memcpy(left + 5 + 4 * second, &next, sizeof next);
    memcpy(right + 5 + 4 * first, &next, sizeof next);
    return "Tribe relationship updated";
}

static unsigned campaign_road_word(const unsigned char *address) {
    unsigned value;
    memcpy(&value, address, sizeof(value));
    return value;
}

static const void *campaign_neutralizing_province;
static unsigned campaign_neutralizing_tribe;

static void __thiscall transfer_campaign_neutralizing_roster(void *province, unsigned from,
                                                            unsigned to, unsigned mode) {
    // The stock ownership update visits every faction roster. During tribe
    // removal only the outgoing owner's roster should be reassigned.
    if (province == campaign_neutralizing_province && (unsigned char)from != campaign_neutralizing_tribe)
        return;
    ((void (__thiscall *)(void *, unsigned, unsigned, unsigned))0x004d2e00)(province, from, to, mode);
}

static const char *exclude_campaign_tribe(unsigned tribe) {
    typedef unsigned char *(__thiscall *GetTribe)(void *, unsigned);
    typedef void (__thiscall *TransferOwner)(void *, unsigned, unsigned);
    typedef unsigned (__thiscall *ReadJewels)(void *);
    typedef void (__thiscall *TakeJewels)(void *, unsigned);
    const unsigned char *const *provinces = campaign_provinces();
    const unsigned char *realm = *(void **)0x006115e8;
    void *session = *(void **)0x00610664;
    if (!campaign_fresh_draft || !provinces || !realm || !session || !prophecy_overlay_data_ready)
        return "Tribe removal is only available in Start Fresh";
    unsigned current = ((RealmPlayerFaction)0x004348b0)(session);
    if (tribe >= 6 || tribe == current || (int)tribe == campaign_next_player_tribe)
        return "Choose a non-player tribe to remove";

    const unsigned char *holdings[PROPHECY_PROVINCE_COUNT];
    unsigned count = 0;
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        const unsigned char *province = provinces[i];
        if (!province) return "Campaign province unavailable";
        if (province[0x40a96] != tribe) {
            if (!campaign_roster_empty(province, tribe))
                return "This tribe has units outside its own provinces";
            continue;
        }
        if (prophecy_mission_slots[i]) return "This tribe owns a protected mission province";
        holdings[count++] = province;
    }
    unsigned travelling = campaign_road_word(realm + 0x1f34b);
    const unsigned char *const *units;
    memcpy(&units, realm + 0x1f347, sizeof(units));
    if (travelling > 4096 || (travelling && !units)) return "Campaign caravans unavailable";
    for (unsigned i = 0; i < travelling; ++i)
        if (units[i] && units[i][0x20] == tribe) return "This tribe still has a caravan";

    GetTribe get = (GetTribe)0x004acff0;
    unsigned char *tribes[6];
    for (unsigned i = 0; i < ARRAYSIZE(tribes); ++i) {
        tribes[i] = get(session, i);
        if (!tribes[i] || tribes[i][0] != i) return "Campaign tribe unavailable";
    }
    static BOOL roster_hook_ready;
    if (count && !roster_hook_ready) {
        roster_hook_ready = realm_redirect(0x004d31f4, 0x004d2e00, transfer_campaign_neutralizing_roster);
        if (!roster_hook_ready) return "Could not preserve the other tribes' units";
    }
    BOOL neutral_rosters_ready = TRUE;
    for (unsigned i = 0; i < count; ++i) {
        campaign_neutralizing_province = holdings[i];
        campaign_neutralizing_tribe = tribe;
        ((TransferOwner)0x004d2fd0)((void *)holdings[i], CAMPAIGN_NEUTRAL, 0);
        campaign_neutralizing_province = NULL;
        if (!provision_campaign_province((unsigned char *)holdings[i], CAMPAIGN_NEUTRAL))
            neutral_rosters_ready = FALSE;
    }
    const unsigned empty = 0;
    for (unsigned i = 0; i < ARRAYSIZE(tribes); ++i) {
        if (i == tribe) continue;
        memcpy(tribes[tribe] + 5 + 4 * i, &empty, sizeof(empty));
        memcpy(tribes[i] + 5 + 4 * tribe, &empty, sizeof(empty));
        memcpy(tribes[tribe] + 0x53 + 4 * i, &empty, sizeof(empty));
        memcpy(tribes[i] + 0x53 + 4 * tribe, &empty, sizeof(empty));
    }
    unsigned jewels = ((ReadJewels)0x005440f0)(tribes[tribe]);
    if (jewels) ((TakeJewels)0x00544110)(tribes[tribe], jewels);
    if (campaign_claim_tribe == (int)tribe) campaign_claim_tribe = -1;
    campaign_draft_starts[tribe] = 0;
    campaign_draft_excluded_tribes |= 1u << tribe;
    if (count) update_campaign_ownership_palette();
    return neutral_rosters_ready ? "Tribe removed. Its provinces are now neutral."
        : "Tribe removed. Some neutral rosters could not be placed.";
}

#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
static void __thiscall trace_campaign_road_tick(unsigned char *road) {
    unsigned count = campaign_road_word(road + 0x20);
    if (count) {
        FILE *trace = fopen("campaign-road-ticks.txt", "a");
        if (trace) {
            unsigned char *const *items = *(void **)(road + 0x1c);
            for (unsigned i = 0; items && i < count; ++i) {
                const unsigned char *item = items[i];
                const unsigned char *unit = item ? *(const void **)(item + 4) : NULL;
                if (unit)
                    fprintf(trace, "%u %u %u %u %d\n", campaign_road_word(road + 8),
                        campaign_road_word(road + 0x10), (unsigned)(uintptr_t)unit,
                        campaign_road_word(item + 8), *(const short *)(unit + 0x3c));
            }
            fclose(trace);
        }
    }
    ((GameMethod)0x005274f0)(road);
}

static void trace_campaign_road_route(const unsigned char *realm, unsigned first, unsigned last) {
    typedef unsigned char *(__thiscall *FindRoute)(const void *, unsigned char *, void *, void *,
                                                    unsigned, unsigned);
    const unsigned char *const *provinces = campaign_provinces();
    void *session = *(void **)0x00610664;
    if (!provinces || !session || first >= PROPHECY_PROVINCE_COUNT || last >= PROPHECY_PROVINCE_COUNT
        || !provinces[first] || !provinces[last])
        return;
    void *origin, *destination;
    memcpy(&origin, provinces[first] + 0x40a97, sizeof(origin));
    memcpy(&destination, provinces[last] + 0x40a97, sizeof(destination));
    if (!origin || !destination) return;
    FILE *trace = fopen("campaign-road-route.txt", "a");
    if (!trace) return;
    unsigned player = ((RealmPlayerFaction)0x004348b0)(session);
    for (unsigned mode = 0; mode < 3; ++mode) {
        unsigned char result[9] = {0};
        ((FindRoute)0x00518870)(realm, result, origin, destination, player, mode);
        unsigned address = campaign_road_word(result);
        int hop = -1;
        if (address)
            for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i)
                if (provinces[i] && campaign_road_word(provinces[i] + 0x40a97) == address) {
                    hop = (int)i;
                    break;
                }
        fprintf(trace, "%u %u %u %d %u\n", first, last, mode, hop, campaign_road_word(result + 5));
    }
    fclose(trace);
}

static void probe_campaign_road_route(const unsigned char *realm) {
    char pair[24];
    DWORD length = GetEnvironmentVariableA("THEOCRACY_PREVIEW_ROUTE_PAIR", pair, sizeof(pair));
    unsigned first, last;
    if (length && length < sizeof(pair)) {
        SetEnvironmentVariableA("THEOCRACY_PREVIEW_ROUTE_PAIR", NULL);
        if (sscanf(pair, "%u %u", &first, &last) == 2) trace_campaign_road_route(realm, first, last);
    }
    length = GetEnvironmentVariableA("THEOCRACY_PREVIEW_ROAD_CARAVAN", pair, sizeof(pair));
    if (!length || length >= sizeof(pair)) return;
    SetEnvironmentVariableA("THEOCRACY_PREVIEW_ROAD_CARAVAN", NULL);
    if (sscanf(pair, "%u %u", &first, &last) != 2 || first == last
        || first >= PROPHECY_PROVINCE_COUNT || last >= PROPHECY_PROVINCE_COUNT)
        return;
    const unsigned char *const *provinces = campaign_provinces();
    void *session = *(void **)0x00610664;
    if (!provinces || !session || !provinces[first] || !provinces[last]) return;
    unsigned player = ((RealmPlayerFaction)0x004348b0)(session);
    if (player >= 6 || provinces[first][0x40a96] != player || provinces[last][0x40a96] != player)
        return;
    void *origin = *(void **)(provinces[first] + 0x40a97);
    void *destination = *(void **)(provinces[last] + 0x40a97);
    if (!origin || !destination) return;

    typedef void *(__cdecl *Allocate)(unsigned);
    typedef void *(__thiscall *CreateCaravan)(void *, unsigned, void *);
    typedef void *(__thiscall *Recruit)(void *, unsigned, unsigned);
    typedef void *(__thiscall *MoveAction)(void *, void *);
    typedef void (__thiscall *Bind)(void *, void *);
    Allocate allocate = (Allocate)0x0056cf10;
    void *memory = allocate(0xc9);
    void *action_memory = allocate(0x15);
    if (!memory || !action_memory) {
        typedef void (__cdecl *Release)(void *);
        if (memory) ((Release)0x0056cdd0)(memory);
        if (action_memory) ((Release)0x0056cdd0)(action_memory);
        return;
    }
    void *caravan = ((CreateCaravan)0x005247a0)(memory, player, NULL);
    if (!((Recruit)0x00525650)(caravan, 25, player)) {
        typedef void (__thiscall *Destroy)(void *, unsigned);
        typedef void (__cdecl *Release)(void *);
        ((Destroy)0x00481b90)(caravan, 1);
        ((Release)0x0056cdd0)(action_memory);
        return;
    }
    ((GameMethod)0x00525570)(caravan);
    typedef void (__thiscall *AddCargo)(void *, unsigned, unsigned);
    AddCargo provision = (AddCargo)0x005239c0;
    provision((unsigned char *)caravan + 0x9c, 0, 48);
    provision((unsigned char *)caravan + 0x9c, 1, 48);
    ((Bind)0x0053f480)(origin, caravan);
    ((Bind)0x00526270)(caravan, ((MoveAction)0x00524270)(action_memory, destination));
    FILE *trace = fopen("campaign-road-caravan.txt", "w");
    if (trace) {
        fprintf(trace, "%u %u %u\n", (unsigned)(uintptr_t)caravan, first, last);
        fclose(trace);
    }
}
#endif

#define CAMPAIGN_CLOSED_ROAD UINT32_MAX
#define CAMPAIGN_REOPEN_ROAD (UINT32_MAX - 1u)
#define CAMPAIGN_CLOSED_AUTHORED_ROAD (UINT32_MAX - 2u)

#include "CampaignRoadPlan.h"

static CampaignRoadPlan plan_campaign_town_connection_with_style(const unsigned char *realm,
    const unsigned char *start, const unsigned char *end, unsigned first, unsigned last, BOOL steer) {
    GamePoint start_point, end_point;
    memcpy(&start_point, start + 4, sizeof(start_point));
    memcpy(&end_point, end + 4, sizeof(end_point));
    CampaignRoadPlan plan = plan_campaign_road(realm + 0x144f, start_point, end_point,
        first, last, steer, FALSE);
    if (!plan.points && campaign_road_allows_transit(first, last))
        plan = plan_campaign_road(realm + 0x144f, start_point, end_point, first, last, steer, TRUE);
    return plan;
}

static CampaignRoadPlan plan_campaign_town_connection(const unsigned char *realm,
    const unsigned char *start, const unsigned char *end, unsigned first, unsigned last) {
    return plan_campaign_town_connection_with_style(realm, start, end, first, last, TRUE);
}

static BOOL campaign_road_matches_plan(const unsigned char *road, CampaignRoadPlan plan) {
    const void *actual = *(const void **)(road + 0x40);
    return actual && plan.points && plan.count == campaign_road_word(road + 0x34)
        && !memcmp(actual, plan.points, plan.count * sizeof(*plan.points));
}

static BOOL campaign_is_authored_road(const unsigned char *road, const unsigned char *realm,
    const unsigned char *start, const unsigned char *end, unsigned first, unsigned last) {
    // Imported routes can use authored geometry beyond the generated styles.
    // Only appended records qualify for the general native path validation.
    const unsigned char *const *roads = *(const void **)(realm + 0x142b);
    unsigned count = campaign_road_word(realm + 0x142f);
    for (unsigned i = 67; roads && count <= 1024 && i < count; ++i) {
        if (roads[i] != road) continue;
        GamePoint a, b, *points;
        memcpy(&a, start + 4, sizeof a);
        memcpy(&b, end + 4, sizeof b);
        memcpy(&points, road + 0x40, sizeof points);
        return valid_campaign_road_points(realm + 0x144f, a, b, first, last,
            (CampaignRoadPlan){points, campaign_road_word(road + 0x34)});
    }
    for (unsigned version = 0; version < 2; ++version) {
        CampaignRoadPlan plan = plan_campaign_town_connection_with_style(
            realm, start, end, first, last, version == 0);
        if (!plan.points) return FALSE;
        BOOL matches = campaign_road_matches_plan(road, plan);
        HeapFree(GetProcessHeap(), 0, plan.points);
        if (matches) return TRUE;
    }
    return FALSE;
}

static void fill_campaign_road(unsigned char *road, unsigned start, unsigned end, CampaignRoadPlan plan) {
    typedef unsigned (__thiscall *AppendValue)(void *, const void *);
    typedef void (__thiscall *SetEndpoint)(void *, unsigned);
    ((GameMethod)0x0053fc80)(road + 0x30);
    for (unsigned i = 0; i < plan.count; ++i)
        ((AppendValue)0x0051b360)(road + 0x30, &plan.points[i]);
    ((SetEndpoint)0x00526e40)(road, start);
    ((SetEndpoint)0x00526e90)(road, end);
    const unsigned boundary = 0;
    memcpy(road + 0x2c, &boundary, sizeof(boundary));
    ((GameMethod)0x00527170)(road);
}

static void link_campaign_road(unsigned char *start, unsigned char *end, unsigned id) {
    typedef unsigned (__thiscall *AppendIndex)(void *, const void *);
    ((AppendIndex)0x0051b420)(start + 0x35, &id);
    ((AppendIndex)0x0051b420)(end + 0x35, &id);
}

static unsigned char __thiscall reconcile_campaign_road(unsigned char *road) {
    typedef unsigned char (__thiscall *CorrectRoad)(void *);
    if (((CorrectRoad)0x00527700)(road))
        return TRUE;
    if (!custom_campaign_active)
        return FALSE;
    const unsigned char *realm = *(const void **)0x006115e8;
    const unsigned char *const *provinces = campaign_provinces();
    if (!realm || !provinces) return FALSE;
    unsigned town_count = campaign_road_word(realm + 0x1443);
    unsigned a = campaign_road_word(road + 8), b = campaign_road_word(road + 0x10);
    if (a >= town_count || b >= town_count || a == b || town_count != PROPHECY_PROVINCE_COUNT)
        return FALSE;
    const unsigned char *const *towns = *(const void **)(realm + 0x143f);
    if (!towns || !towns[a] || !towns[b]) return FALSE;
    const void *first_province, *last_province;
    memcpy(&first_province, towns[a] + 0x1d, sizeof(first_province));
    memcpy(&last_province, towns[b] + 0x1d, sizeof(last_province));
    unsigned first = PROPHECY_PROVINCE_COUNT, last = PROPHECY_PROVINCE_COUNT;
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        if (provinces[i] && provinces[i] == first_province) first = i;
        if (provinces[i] && provinces[i] == last_province) last = i;
    }
    if (first >= PROPHECY_PROVINCE_COUNT || last >= PROPHECY_PROVINCE_COUNT)
        return FALSE;
    return campaign_is_authored_road(road, realm, towns[a], towns[b], first, last);
}

static const char *add_campaign_road(unsigned char *realm, unsigned char *const *towns,
    unsigned start, unsigned end, unsigned first, unsigned last, CampaignRoadPlan supplied) {
    typedef void *(__cdecl *AllocateRoad)(unsigned);
    typedef unsigned char *(__thiscall *ConstructRoad)(void *, void *);
    typedef unsigned (__thiscall *AppendRoad)(void *, void *);
    if (!campaign_new_road_hook_ready) return "New roads are unavailable";
    CampaignRoadPlan plan = supplied.points ? supplied
        : plan_campaign_town_connection(realm, towns[start], towns[end], first, last);
    if (!plan.points) return "No valid route between these provinces";
    void *allocation = ((AllocateRoad)0x0056cf10)(0x44);
    if (!allocation) {
        if (!supplied.points) HeapFree(GetProcessHeap(), 0, plan.points);
        return "Could not allocate road";
    }
    unsigned char *road = ((ConstructRoad)0x0051acc0)(allocation, realm);
    fill_campaign_road(road, start, end, plan);
    if (!supplied.points) HeapFree(GetProcessHeap(), 0, plan.points);
    unsigned id = ((AppendRoad)0x0051b620)(realm + 0x1427, road);
    link_campaign_road(towns[start], towns[end], id);
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    trace_campaign_road_route(realm, first, last);
#endif
    return "Road added to draft";
}

static BOOL restore_campaign_road(unsigned char *realm, unsigned char *road,
                                   unsigned road_id, const unsigned char *candidate) {
    unsigned first = campaign_road_word(candidate + 4);
    unsigned last = campaign_road_word(candidate + 8);
    unsigned count = campaign_road_word(candidate + 0x10);
    unsigned town_count = campaign_road_word(realm + 0x1443);
    unsigned char **towns;
    GamePoint *points;
    memcpy(&towns, realm + 0x143f, sizeof(towns));
    memcpy(&points, candidate + 0x1c, sizeof(points));
    if (!towns || first >= town_count || last >= town_count || first == last
        || !towns[first] || !towns[last] || !points || !count || count > 65536)
        return FALSE;
    fill_campaign_road(road, first, last, (CampaignRoadPlan){points, count});
    link_campaign_road(towns[first], towns[last], road_id);
    return TRUE;
}

static BOOL skip_campaign_road_rebuild(unsigned temporary_index) {
    unsigned char *realm = *(void **)0x006115e8;
    const unsigned char *temporary = *(void **)0x006ba790;
    if (!custom_campaign_active || !realm || !temporary) return FALSE;
    unsigned temporary_count = campaign_road_word(temporary + 8);
    unsigned road_count = campaign_road_word(realm + 0x142f);
    if (temporary_index >= temporary_count || road_count > 1024) return FALSE;
    const unsigned char *const *candidates;
    unsigned char *const *roads;
    memcpy(&candidates, temporary + 4, sizeof(candidates));
    memcpy(&roads, realm + 0x142b, sizeof(roads));
    if (!candidates || !candidates[temporary_index] || !roads) return FALSE;
    unsigned first = campaign_road_word(candidates[temporary_index] + 4);
    unsigned last = campaign_road_word(candidates[temporary_index] + 8);
    for (unsigned i = 0; i < road_count; ++i) {
        unsigned char *road = roads[i];
        if (!road || campaign_road_word(road + 0x34) || campaign_road_word(road + 0x20))
            continue;
        unsigned state = campaign_road_word(road + 0x2c);
        if (state != CAMPAIGN_CLOSED_ROAD && state != CAMPAIGN_REOPEN_ROAD
            && state != CAMPAIGN_CLOSED_AUTHORED_ROAD) continue;
        unsigned a = campaign_road_word(road + 8), b = campaign_road_word(road + 0x10);
        if ((a == first && b == last) || (a == last && b == first)) {
            if (state == CAMPAIGN_REOPEN_ROAD)
                restore_campaign_road(realm, road, i, candidates[temporary_index]);
            return TRUE;
        }
    }
    return FALSE;
}

static const char *set_campaign_road_path(unsigned first, unsigned last, int desired_open,
                                         CampaignRoadPlan supplied) {
    typedef void (__thiscall *RemoveIndex)(void *, unsigned);
    unsigned char *realm = *(void **)0x006115e8;
    const unsigned char *const *provinces = campaign_provinces();
    if (!realm || !provinces || first >= PROPHECY_PROVINCE_COUNT || last >= PROPHECY_PROVINCE_COUNT)
        return "Campaign roads unavailable";
    unsigned road_count = campaign_road_word(realm + 0x142f);
    unsigned town_count = campaign_road_word(realm + 0x1443);
    unsigned char **roads, **towns;
    memcpy(&roads, realm + 0x142b, sizeof(roads));
    memcpy(&towns, realm + 0x143f, sizeof(towns));
    if (!roads || !towns || road_count > 1024 || town_count != PROPHECY_PROVINCE_COUNT)
        return "Unsupported campaign road network";
    unsigned start = town_count, end = town_count;
    for (unsigned i = 0; i < town_count; ++i) {
        const unsigned char *province;
        if (!towns[i]) return "A road endpoint is missing";
        memcpy(&province, towns[i] + 0x1d, sizeof(province));
        if (province == provinces[first]) start = i;
        if (province == provinces[last]) end = i;
    }
    if (start == town_count || end == town_count || start == end)
        return "Choose two different road endpoints";
    unsigned selected = road_count, closed_slot = road_count;
    BOOL edges[PROPHECY_PROVINCE_COUNT][PROPHECY_PROVINCE_COUNT] = {0};
    for (unsigned i = 0; i < road_count; ++i) {
        unsigned char *road = roads[i];
        if (!road || campaign_road_word(road) != 0x00588678)
            return "Invalid road record";
        unsigned a = campaign_road_word(road + 8), b = campaign_road_word(road + 0x10);
        if (a >= town_count || b >= town_count) return "Invalid road endpoints";
        BOOL matches = (a == start && b == end) || (a == end && b == start);
        if (!campaign_road_word(road + 0x34)) {
            unsigned state = campaign_road_word(road + 0x2c);
            if (matches && (state == CAMPAIGN_CLOSED_ROAD || state == CAMPAIGN_REOPEN_ROAD
                            || state == CAMPAIGN_CLOSED_AUTHORED_ROAD))
                closed_slot = i;
            continue;
        }
        if (matches) {
            if (selected != road_count) return "Multiple roads connect these provinces";
            selected = i;
        } else {
            edges[a][b] = edges[b][a] = TRUE;
        }
    }
    if (supplied.points) {
        GamePoint a, b;
        memcpy(&a, towns[start] + 4, sizeof a);
        memcpy(&b, towns[end] + 4, sizeof b);
        if (!valid_campaign_road_points(realm + 0x144f, a, b, first, last, supplied))
            return "Invalid authored road points";
        if (selected != road_count) {
            if (selected < 67 || campaign_road_word(roads[selected] + 0x20))
                return "Existing road geometry is protected";
            fill_campaign_road(roads[selected], start, end, supplied);
            return "Authored road updated";
        }
        if (closed_slot != road_count) {
            if (closed_slot < 67) return "Existing road geometry is protected";
            fill_campaign_road(roads[closed_slot], start, end, supplied);
            link_campaign_road(towns[start], towns[end], closed_slot);
            return "Authored road reopened";
        }
    }
    if (desired_open == 1 && selected != road_count) return "Road already open";
    if (desired_open == 0 && selected == road_count) return "Road already closed";
    if (selected == road_count) {
        if (closed_slot == road_count) {
            if (road_count >= 254) return "The Realm road list is full";
            return add_campaign_road(realm, towns, start, end, first, last, supplied);
        }
        unsigned state = campaign_road_word(roads[closed_slot] + 0x2c);
        if (state == CAMPAIGN_CLOSED_AUTHORED_ROAD) {
            unsigned a = campaign_road_word(roads[closed_slot] + 8);
            unsigned b = campaign_road_word(roads[closed_slot] + 0x10);
            CampaignRoadPlan plan = plan_campaign_town_connection(realm, towns[a], towns[b],
                a == start ? first : last, a == start ? last : first);
            if (!plan.points) return "Could not reopen the authored road";
            fill_campaign_road(roads[closed_slot], a, b, plan);
            link_campaign_road(towns[a], towns[b], closed_slot);
            HeapFree(GetProcessHeap(), 0, plan.points);
            return "Authored road reopened";
        }
        unsigned next = state == CAMPAIGN_CLOSED_ROAD ? CAMPAIGN_REOPEN_ROAD : CAMPAIGN_CLOSED_ROAD;
        memcpy(roads[closed_slot] + 0x2c, &next, sizeof(next));
        return next == CAMPAIGN_REOPEN_ROAD ? "Save and reload to reopen the road" : "Road remains closed";
    }
    if (campaign_road_word(roads[selected] + 0x20)) return "Road still has travellers";

    unsigned queue[PROPHECY_PROVINCE_COUNT] = {start}, count = 1;
    BOOL visited[PROPHECY_PROVINCE_COUNT] = {0};
    visited[start] = TRUE;
    for (unsigned i = 0; i < count && !visited[end]; ++i) {
        for (unsigned j = 0; j < town_count; ++j) {
            if (!edges[queue[i]][j] || visited[j]) continue;
            visited[j] = TRUE;
            queue[count++] = j;
        }
    }
    if (!visited[end]) return "Closing this road would disconnect provinces";

    unsigned char *incident[] = {towns[start] + 0x35, towns[end] + 0x35};
    for (unsigned side = 0; side < ARRAYSIZE(incident); ++side) {
        unsigned entries = campaign_road_word(incident[side] + 4);
        unsigned table = campaign_road_word(incident[side] + 0x10);
        if (!table || entries > road_count) return "Invalid incident road list";
        BOOL found = FALSE;
        for (unsigned i = 0; i < entries; ++i)
            if (campaign_road_word((const unsigned char *)table + i * 4) == selected) found = TRUE;
        if (!found) return "Road is missing from an endpoint";
    }
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    trace_campaign_road_route(realm, first, last);
#endif
    for (unsigned side = 0; side < ARRAYSIZE(incident); ++side) {
        const unsigned char *table = (const unsigned char *)campaign_road_word(incident[side] + 0x10);
        for (unsigned i = campaign_road_word(incident[side] + 4); i > 0; --i)
            if (campaign_road_word(table + (i - 1) * 4) == selected)
                ((RemoveIndex)0x0051b3e0)(incident[side], i - 1);
    }
    /* Keep the native slot and owned allocation. Existing road indices
       stay stable, and the writer serializes this road with zero points. */
    const unsigned empty = 0;
    unsigned a = campaign_road_word(roads[selected] + 8), b = campaign_road_word(roads[selected] + 0x10);
    unsigned closed = campaign_is_authored_road(roads[selected], realm, towns[a], towns[b],
        a == start ? first : last, a == start ? last : first)
        ? CAMPAIGN_CLOSED_AUTHORED_ROAD : CAMPAIGN_CLOSED_ROAD;
    memcpy(roads[selected] + 0x34, &empty, sizeof(empty));
    memcpy(roads[selected] + 0x2c, &closed, sizeof(closed));
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
    trace_campaign_road_route(realm, first, last);
#endif
    return "Road closed. Save the draft to keep it.";
}

static const char *set_campaign_road(unsigned first, unsigned last, int desired_open) {
    return set_campaign_road_path(first, last, desired_open, (CampaignRoadPlan){0});
}

static const char *edit_campaign_road(unsigned first, unsigned last) {
    return set_campaign_road(first, last, -1);
}

static BOOL prepare_campaign_unit_removal(void *province, unsigned char *unit, BOOL apply) {
    if (unit[0x92]) return FALSE;
    for (void *child = ((ChildIterator)0x00429810)(unit); child;
         child = ((ChildIterator)0x00418ec0)(child))
        if (!prepare_campaign_unit_removal(province, child, apply)) return FALSE;
    if (apply && unit[0x93])
        ((void (__thiscall *)(void *, void *))0x004d04f0)(province, unit);
    return TRUE;
}

static BOOL clear_campaign_province_units(void *province) {
    typedef void (__thiscall *DestroyUnit)(void *, unsigned);
    unsigned char *rosters = (unsigned char *)province + 0x40b7f;
    // Validate the entire province before unlinking any units.
    for (unsigned slot = 0; slot < 22; ++slot) {
        void *list = rosters + slot * 0x18;
        for (void *unit = ((ChildIterator)0x00418eb0)(list); unit;
             unit = ((ChildIterator)0x00418ec0)(unit))
            if (!prepare_campaign_unit_removal(province, unit, FALSE)) return FALSE;
    }
    for (unsigned slot = 0; slot < 22; ++slot) {
        void *list = rosters + slot * 0x18;
        void *unit;
        while ((unit = ((ChildIterator)0x00418eb0)(list))) {
            prepare_campaign_unit_removal(province, unit, TRUE);
            ((GameMethod)0x004a5800)(unit);
            ((DestroyUnit)(*(void ***)unit)[0])(unit, 1);
        }
    }
    return TRUE;
}

static const char *confirm_campaign_clear_units(void *province, BOOL in_province) {
    const unsigned char *const *provinces = campaign_provinces();
    const void *realm = *(const void **)0x006115e8;
    if (!realm || !provinces || !prophecy_overlay_data_ready) return "Province data unavailable";
    unsigned id = 0;
    while (id < PROPHECY_PROVINCE_COUNT && provinces[id] != province) ++id;
    if (id == PROPHECY_PROVINCE_COUNT) return "Province unavailable";
    if (campaign_province_has_enabled_mission(id)) return "Disable this province's missions before clearing units";
    const char *name = ((RealmProvinceName)0x0051aa00)(realm, province);
    char confirmation[80];
    snprintf(confirmation, sizeof confirmation, "Remove all units from %.48s?", name ? name : "this province");
    const char *choices[] = {in_province ? "Queue unit removal" : "Clear units", "Cancel"};
    const char *help = in_province ? "All tribes' units here will be removed when you apply." : confirmation;
    if (choose_campaign_option("Clear province units", help,
                               choices, ARRAYSIZE(choices)) != 0)
        return campaign_clear_units_province == province ? "Unit removal is still queued" : "Unit removal cancelled";
    if (!in_province)
        return clear_campaign_province_units(province)
            ? "Province units cleared. Save the draft." : "Unit removal blocked by a live unit";
    campaign_clear_units_province = province;
    return "Unit removal queued. Apply to clear all units.";
}

static BOOL campaign_editor_key(unsigned command) {
    unsigned char *active_province = *(void **)0x006a42a8;
    if (!campaign_editing) return FALSE;
    if (active_province) {
        if (command == VK_F5 || command == VK_BACK) {
            campaign_apply_clear_units = command == VK_F5 && campaign_clear_units_province == active_province;
            if (!campaign_apply_clear_units) campaign_clear_units_province = NULL;
            campaign_discard_province_edits = command == VK_BACK;
            campaign_province_notice = campaign_discard_province_edits
                ? "Returning to Realm will cancel changes" : "Returning to Realm will apply changes";
            void *session = *(void **)0x00610664;
            if (session && active_province[0x40a96] != ((RealmPlayerFaction)0x004348b0)(session))
                active_province[0x40a95] = 1;
        }
        else if (command == CAMPAIGN_CLEAR_UNITS_COMMAND)
            campaign_province_notice = confirm_campaign_clear_units(active_province, TRUE);
        else if (command == VK_F6)
            campaign_province_notice = edit_campaign_building_stock(active_province);
        else if (command == VK_F12)
            campaign_province_notice = campaign_place_unit(active_province,
                &campaign_unit_tools[campaign_unit_selection]);
        else if (command == VK_F7) {
            campaign_remove_tool_active = FALSE;
            campaign_footprint_tool = NULL;
            if (campaign_unit_tool_active)
                campaign_unit_selection = (campaign_unit_selection + 1) % ARRAYSIZE(campaign_unit_tools);
            campaign_unit_tool_active = TRUE;
            campaign_province_notice = campaign_unit_tools[campaign_unit_selection].selected;
        }
        else if (command == VK_F11)
            campaign_province_notice = campaign_place_building(active_province,
                &campaign_building_tools[campaign_building_selection]);
        else if (command == VK_F4) {
            campaign_remove_tool_active = FALSE;
            campaign_unit_tool_active = FALSE;
            campaign_building_selection = (campaign_building_selection + 1) % ARRAYSIZE(campaign_building_tools);
            campaign_footprint_tool = &campaign_building_tools[campaign_building_selection];
            if (campaign_footprint_tool->type == 9) {
                const char *choices[ARRAYSIZE(campaign_barracks_types) + 1];
                for (unsigned i = 0; i < ARRAYSIZE(campaign_barracks_types); ++i)
                    choices[i] = campaign_barracks_names[i];
                choices[ARRAYSIZE(campaign_barracks_types)] = "Skip barracks";
                int choice = choose_campaign_option("Barracks training", "Choose the unit this barracks will train.",
                    choices, ARRAYSIZE(choices));
                if (choice >= 0 && (unsigned)choice < ARRAYSIZE(campaign_barracks_types)) {
                    campaign_barracks_selection = (unsigned)choice;
                    snprintf(campaign_barracks_caption, sizeof campaign_barracks_caption,
                        "Small Barracks trains %s", campaign_barracks_names[choice]);
                    campaign_province_notice = campaign_barracks_caption;
                    return TRUE;
                }
                campaign_building_selection = (campaign_building_selection + 1) % ARRAYSIZE(campaign_building_tools);
                campaign_footprint_tool = &campaign_building_tools[campaign_building_selection];
            }
            campaign_province_notice = campaign_footprint_tool->selected;
        }
        else if (command == VK_F10)
            campaign_province_notice = campaign_place_building(active_province,
                &campaign_deposit_tools[campaign_deposit_selection]);
        else if (command == VK_F8) {
            campaign_remove_tool_active = FALSE;
            campaign_unit_tool_active = FALSE;
            campaign_deposit_selection = (campaign_deposit_selection + 1)
                % (sizeof(campaign_deposit_tools) / sizeof(campaign_deposit_tools[0]));
            campaign_footprint_tool = &campaign_deposit_tools[campaign_deposit_selection];
            campaign_province_notice = campaign_deposit_tools[campaign_deposit_selection].selected;
        }
        else if (command == VK_F9) {
            campaign_remove_tool_active = !campaign_remove_tool_active;
            campaign_footprint_tool = NULL;
            campaign_unit_tool_active = FALSE;
            campaign_province_notice = campaign_remove_tool_active ? "Remove mode" : "Remove mode off";
        }
        else
            return FALSE;
        return TRUE;
    }
    DWORD now = GetTickCount();
    int province = now - campaign_hover_time <= 500 && campaign_hovered_province >= 0
        ? campaign_hovered_province : campaign_selected_province;
    if (command == CAMPAIGN_CLEAR_UNITS_COMMAND) {
        const unsigned char *const *provinces = campaign_provinces();
        campaign_editor_notice = provinces && province >= 0 && province < PROPHECY_PROVINCE_COUNT && provinces[province]
            ? confirm_campaign_clear_units((void *)provinces[province], FALSE) : "Point at a province marker";
        return TRUE;
    }
    if (command == VK_F1) {
        if (province >= 0)
            campaign_requested_province = province;
        else
            campaign_editor_notice = "Point at a province marker";
        return TRUE;
    }
    if (command == VK_F2) {
        campaign_editor_notice = province >= 0
            ? edit_campaign_start((unsigned)province)
            : "Point at a province owned by a playable tribe";
        return TRUE;
    }
    if (command == VK_F3) {
        campaign_editor_notice = edit_campaign_victory();
        return TRUE;
    }
    if (command == CAMPAIGN_MANA_COMMAND) {
        campaign_editor_notice = edit_campaign_mana(province);
        return TRUE;
    }
    if (command == CAMPAIGN_TRIBES_COMMAND) {
        campaign_editor_notice = edit_campaign_tribes();
        return TRUE;
    }
    if (command == CAMPAIGN_INVASION_COMMAND) {
        campaign_editor_notice = edit_campaign_invasion();
        return TRUE;
    }
    if (command == VK_F4) {
        campaign_editor_notice = choose_campaign_claim_tribe();
        return TRUE;
    }
    if (command == VK_F6) {
        campaign_editor_notice = province >= 0
            ? edit_campaign_jewels((unsigned)province)
            : "Point at a province owned by a playable tribe";
        return TRUE;
    }
    if (command == VK_F7) {
        campaign_editor_notice = edit_campaign_missions();
        return TRUE;
    }
    if (command == VK_F8) {
        campaign_editor_notice = edit_campaign_diplomacy();
        return TRUE;
    }
    if (command == VK_F11) {
        campaign_editor_notice = select_campaign_player();
        return TRUE;
    }
    if (command == VK_F10) {
        if (campaign_stockpile_confirmation && now - campaign_stockpile_confirmation < 4000) {
            campaign_editor_notice = reset_campaign_stockpiles();
            campaign_stockpile_confirmation = 0;
        } else {
            char key[20];
            campaign_binding_caption(CAMPAIGN_REALM, VK_F10, key, sizeof key);
            snprintf(campaign_assignment_notice, sizeof campaign_assignment_notice,
                     "Clear stored goods across the campaign? Press %s again.", key);
            campaign_editor_notice = campaign_assignment_notice;
            campaign_stockpile_confirmation = now;
        }
        return TRUE;
    }
    campaign_stockpile_confirmation = 0;
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen("campaign-editor-state.txt", "a");
        if (trace) {
            fprintf(trace, "%d %lu %d\n", province, (unsigned long)(now - campaign_hover_time),
                    campaign_road_start);
            fclose(trace);
        }
    }
    if (command == VK_F9) {
        if (province < 0) {
            campaign_editor_notice = "Point at a road endpoint province";
        } else if (province == campaign_road_start) {
            campaign_road_start = -1;
            campaign_editor_notice = "Road selection cancelled";
        } else if (campaign_road_start < 0) {
            campaign_road_start = province;
            char shortcut[20];
            campaign_binding_caption(CAMPAIGN_REALM, VK_F9, shortcut, sizeof shortcut);
            snprintf(campaign_assignment_notice, sizeof campaign_assignment_notice,
                "First endpoint selected. Point at the other province and press %s.", shortcut);
            campaign_editor_notice = campaign_assignment_notice;
        } else {
            const void *realm = *(const void **)0x006115e8;
            const unsigned char *const *provinces = campaign_provinces();
            unsigned first = (unsigned)campaign_road_start, second = (unsigned)province;
            campaign_road_start = -1;
            if (!realm || !provinces || !provinces[first] || !provinces[second]) {
                campaign_editor_notice = "Road endpoints unavailable";
                return TRUE;
            }
            const char *from = ((RealmProvinceName)0x0051aa00)(realm, provinces[first]);
            const char *to = ((RealmProvinceName)0x0051aa00)(realm, provinces[second]);
            char endpoints[100];
            snprintf(endpoints, sizeof endpoints, "%.42s and %.42s",
                     from ? from : "First province", to ? to : "Second province");
            const char *choices[] = {"Apply road edit", "Cancel"};
            campaign_editor_notice = choose_campaign_option("Edit road", endpoints,
                choices, ARRAYSIZE(choices)) == 0 ? edit_campaign_road(first, second) : "Road edit cancelled";
        }
        return TRUE;
    }
    if (command == VK_F12) {
        campaign_editor_notice = province < 0 ? "Point at a province marker"
            : assign_campaign_province((unsigned)province);
    }
    return TRUE;
}

static void probe_starting_roster(unsigned template_id, BOOL positioned) {
    typedef void *(__thiscall *CreateUnit)(void *, const GamePoint *, unsigned, unsigned);
    typedef unsigned (__thiscall *CountRoster)(void *);
    unsigned char *realm = *(void **)0x006115e8;
    if (!realm || *(unsigned *)(realm + 0x141b) != 44) return;
    unsigned char *province = (*(void ***)(realm + 0x1417))[27];
    const unsigned tribe = 2;
    if (!province || province[0x40a96] != tribe) return;
    void *roster = province + 0x40b7f + 0x30 * tribe;
    unsigned before = ((CountRoster)0x004a52d0)(roster);
    const GamePoint point = positioned ? (GamePoint){150, 255} : (GamePoint){-1, -1};
    void *unit = template_id ? ((CreateUnit)0x004d3fd0)(province, &point, template_id, tribe) : NULL;
    unsigned after = ((CountRoster)0x004a52d0)(roster);
    FILE *trace = fopen("campaign-starting-roster.txt", "w");
    if (trace) {
        fprintf(trace, "%u %u %d\n", before, after, unit != NULL);
        fclose(trace);
    }
}

static void probe_campaign_restriction(unsigned slot) {
    typedef void *(__thiscall *RestrictionProvider)(void *, void *);
    typedef void *(__thiscall *RestrictionDelete)(void *, unsigned);
    unsigned char *realm = *(void **)0x006115e8;
    if (!realm || *(unsigned *)(realm + 0x141b) != 44) return;
    void **provinces = *(void ***)(realm + 0x1417);
    unsigned char *handler = *(void **)(realm + 0x1f33f);
    if (!handler || *(uintptr_t *)handler != 0x00586f3c) return;
    unsigned char *mission = (*(void ***)(handler + 4))[slot];
#ifdef THEOCRACY_CAMPAIGN_MISSION_TRACE
    char result_mode[2];
    if (slot == 1 && GetEnvironmentVariableA("THEOCRACY_PREVIEW_MISSION_RESULT",
                                           result_mode, sizeof(result_mode)) == 1) {
        typedef void (__thiscall *Result)(void *);
        unsigned char before[2] = {mission[0x2c], mission[0x2d]};
        unsigned char display[2] = {mission[0x38], mission[0x39]};
        mission[0x2c] = 0;
        mission[0x2d] = 1;
        mission[0x38] = 0;
        unsigned offset = result_mode[0] == 'F' ? 0x28 : 0x24;
        Result result = *(Result *)(*(unsigned char **)mission + offset);
        result(mission);
        FILE *outcome = fopen("campaign-mission-result.txt", "w");
        if (outcome) {
            fprintf(outcome, "%u %u %u\n", campaign_disabled_missions & 2u,
                    mission[0x2c], mission[0x2d]);
            fclose(outcome);
        }
        mission[0x2c] = before[0];
        mission[0x2d] = before[1];
        mission[0x38] = display[0];
        mission[0x39] = display[1];
    }
#endif
    unsigned char status = mission[0x2c], active = mission[0x2d];
    /* Exercise both outcomes with a qualifying mission entry. */
    if (slot == 8) {
        mission[0x2c] = 0;
        mission[0x2d] = 1;
    }
    unsigned char *list = ((RestrictionProvider)0x004b0290)(handler, provinces[slot == 1 ? 19 : 11]);
    mission[0x2c] = status;
    mission[0x2d] = active;
    if (!list) return;
    BOOL attached = *(void **)(list + 0x14) == mission;
    ((RestrictionDelete)0x0043fac0)(list, 1);
    FILE *trace = fopen(slot == 1 ? "campaign-nine-hills-restriction.txt"
                                 : "campaign-fields-of-life-restriction.txt", "w");
    if (trace) {
        fprintf(trace, "%u %d\n", (campaign_disabled_missions >> slot) & 1u, attached);
        fclose(trace);
    }
}
#endif

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
enum { CAMPAIGN_NAME_LIMIT = 64 };

typedef struct {
    char value[sizeof(((CampaignEntry *)0)->name)];
    WCHAR initial[CAMPAIGN_NAME_LIMIT + 1];
    BOOL amount;
    BOOL victory;
    unsigned quantity;
} CampaignPrompt;

static BOOL parse_campaign_quantity(const WCHAR *text, unsigned *value) {
    while (*text == L' ') ++text;
    if (*text < L'0' || *text > L'9') return FALSE;
    unsigned amount = 0;
    while (*text >= L'0' && *text <= L'9') {
        if (amount > 99999) return FALSE;
        amount = amount * 10 + (unsigned)(*text++ - L'0');
    }
    while (*text == L' ') ++text;
    if (*text) return FALSE;
    *value = amount;
    return TRUE;
}

enum { CAMPAIGN_STOCK_COUNT = 6 };

typedef struct {
    unsigned goods[CAMPAIGN_STOCK_COUNT];
    unsigned capacity;
} CampaignStock;

static const char *campaign_tribe_name(unsigned tribe) {
    typedef void *(__thiscall *GetTribe)(void *, unsigned);
    typedef const char *(__thiscall *GetName)(void *);
    void *session = *(void **)0x00610664;
    if (tribe >= 6 || !session) return NULL;
    void *record = ((GetTribe)0x004acff0)(session, tribe);
    return record ? ((GetName)0x00543030)(record) : NULL;
}

static unsigned campaign_text_result;
static const char *campaign_text_caption;
static const char *campaign_text_help;

static void __thiscall draw_campaign_text(void *panel, void *surface, const GamePoint *origin, void *clip) {
    typedef void (__thiscall *DrawPanelArt)(void *, void *, const GamePoint *, void *, unsigned);
    ((DrawPanelArt)0x00431690)(surface, (void *)0x006164e0, origin, clip, 0);
    void *font = (void *)0x00612a88;
    GamePoint text;
    ((MeasureText)0x004ad680)(&text, font, campaign_text_caption);
    const GameRect *bounds = (const GameRect *)((unsigned char *)panel + 0x28);
    ((GameDrawText)0x0054c750)(surface, font, campaign_text_caption,
        origin->x + (bounds->width - text.x) / 2, origin->y + (campaign_text_help ? 12 : 22), clip, 0);
    if (campaign_text_help) {
        ((MeasureText)0x004ad680)(&text, font, campaign_text_help);
        ((GameDrawText)0x0054c750)(surface, font, campaign_text_help,
            origin->x + (bounds->width - text.x) / 2, origin->y + 28, clip, 0);
    }
}

static void __thiscall campaign_text_event(void *panel, const GameEvent *event) {
    if (!event || !event->control) return;
    const unsigned char *base = panel;
    if (event->control == base + 0x102 ||
        (event->control == base + 0x69 && (uintptr_t)event->argument == 0xff))
        campaign_text_result = IDOK;
    else if (event->control == base + 0x1e2)
        campaign_text_result = IDCANCEL;
}

static PanelInput campaign_text_stock_input;

static unsigned char __thiscall campaign_text_input(void *panel, const unsigned *event) {
    if (campaign_invasion_dialog_active && (event[0] == 4 || event[0] == 8 || event[0] == 16))
        campaign_modal_input_changed = TRUE;
    if (event[0] == 8 && event[1] == parse_stock_key(L"Escape")) {
        campaign_text_result = IDCANCEL;
        return 1;
    }
    return campaign_text_stock_input(panel, event);
}

static void draw_campaign_browser_frame(ProvinceSurface *surface, GamePoint origin, const GameRect *clip,
                                        const GameRect *bounds);

static BOOL campaign_picker_used_in_event_batch;

static void pump_campaign_modal(void *mode, void *panel, unsigned *result,
                                void (__thiscall *handle)(void *, const GameEvent *)) {
    typedef void *(__thiscall *PopDisplayEvent)(void *, GameEvent *);
    const BOOL text_panel = handle == campaign_text_event;
    const BOOL stable_frame = campaign_invasion_dialog_active;
    const DWORD repaint_interval = stable_frame || text_panel ? 16 : 1;
    POINT previous_cursor = {0};
    HWND previous_focus = NULL;
    DWORD last_paint = GetTickCount();
    BOOL painted = FALSE;
    ++campaign_native_modal_depth;
    while (!*result && !*((volatile unsigned char *)panel + 0x48)) {
        campaign_picker_used_in_event_batch = FALSE;
        ((GameMethod)0x0054f3b0)(mode);
        GameEvent event;
        while (!*result && (((PopDisplayEvent)0x0044db20)(mode, &event), event.control)) {
            unsigned id = *(const unsigned short *)((unsigned char *)event.control + 0x38);
            if (id == 0xffff)
                ((void (__cdecl *)(void *))0x0056cdd0)(event.argument);
            else
                handle(panel, &event);
        }
        if (!*result && stable_frame) {
            POINT cursor = previous_cursor;
            GetCursorPos(&cursor);
            HWND focus = GetForegroundWindow();
            DWORD now = GetTickCount();
            if (!painted || campaign_modal_input_changed || focus != previous_focus
                || cursor.x != previous_cursor.x || cursor.y != previous_cursor.y
                || (text_panel && now - last_paint >= 500)) {
                campaign_modal_input_changed = FALSE;
                ((GameMethod)0x0054f3e0)(mode);
                previous_cursor = cursor;
                previous_focus = focus;
                last_paint = now;
                painted = TRUE;
            }
            Sleep(repaint_interval);
        } else if (!*result) {
            ((GameMethod)0x0054f3e0)(mode);
            Sleep(repaint_interval);
        }
    }
    --campaign_native_modal_depth;
}

static BOOL campaign_native_text(const char *title, const char *help,
                                 const WCHAR *initial, WCHAR *output, unsigned capacity) {
    typedef void *(__thiscall *ConstructNamePanel)(void *, const GamePoint *);
    typedef const char *(__thiscall *ReadName)(void *);
    unsigned char *engine = *(void **)0x006c030c;
    void *mode = engine ? *(void **)(engine + 0x22) : NULL;
    char start[CAMPAIGN_NAME_LIMIT + 1];
    if (!mode || !WideCharToMultiByte(CP_ACP, 0, initial, -1, start, sizeof start, NULL, NULL)) return FALSE;
    unsigned char storage[0x2c2] __attribute__((aligned(4)));
    const GamePoint center = {realm_wide_width ? realm_wide_width / 2 : 400, 300};
    void *panel = ((ConstructNamePanel)0x00492fe0)(storage, &center);
    const void *const *stock_table = *(const void *const **)panel;
    void *table[6];
    memcpy(table, stock_table, sizeof table);
    table[1] = draw_campaign_text;
    campaign_text_stock_input = (PanelInput)stock_table[2];
    table[2] = campaign_text_input;
    table[3] = campaign_text_event;
    *(void ***)panel = table;
    ((SetPointer)0x00493b20)(panel, start);
    campaign_text_caption = title;
    campaign_text_help = help;
    campaign_text_result = 0;
    ((ShowPanel)0x00471fb0)(engine, panel, 1);
    pump_campaign_modal(mode, panel, &campaign_text_result, campaign_text_event);
    const char *entered = campaign_text_result == IDOK ? ((ReadName)0x00493b40)(panel) : NULL;
    BOOL ok = entered && MultiByteToWideChar(CP_ACP, 0, entered, -1, output, capacity);
    *(const void *const **)panel = stock_table;
    ((PanelDtor)stock_table[0])(panel, 0);
    if (!campaign_invasion_dialog_active) ((GameMethod)0x0054f3e0)(mode);
    return ok;
}

static INT_PTR prompt_campaign_value(CampaignPrompt *prompt) {
    const char *title = prompt->victory ? "Victory target"
        : prompt->amount ? "Starting tribe jewels" : "Name your campaign";
    const char *help = prompt->victory ? "0 uses stock rules. 1-44 sets provinces to control." : NULL;
    WCHAR value[CAMPAIGN_NAME_LIMIT + 1];
    while (campaign_native_text(title, help, prompt->initial, value, ARRAYSIZE(value))) {
        WCHAR *start = value;
        while (*start == L' ') ++start;
        size_t length = wcslen(start);
        while (length && start[length - 1] == L' ') start[--length] = 0;
        BOOL valid = length != 0;
        for (const WCHAR *p = start; *p; ++p)
            if (*p < 32 || *p == 127) valid = FALSE;
        if (prompt->amount || prompt->victory)
            valid = parse_campaign_quantity(start, &prompt->quantity)
                && (!prompt->victory || prompt->quantity <= PROPHECY_PROVINCE_COUNT);
        else if (valid)
            valid = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, start, -1, prompt->value,
                                       sizeof prompt->value, NULL, NULL) != 0;
        if (valid) return IDOK;
        lstrcpynW(prompt->initial, value, ARRAYSIZE(prompt->initial));
        title = prompt->victory ? "Enter a whole number from 0 to 44"
            : prompt->amount ? "Enter a whole number from 0 to 999999" : "Enter a valid campaign name";
    }
    return IDCANCEL;
}

static void *construct_campaign_panel(void *storage) {
    constructing_campaign_panel = TRUE;
    void *previous = use_title_scroll_settings();
    if (!previous) ((GameMethod)0x0047e430)(title_scroll_settings);
    void *panel = ((PanelCtor)0x004c6a50)(storage, 0);
    *camera_settings = previous;
    constructing_campaign_panel = FALSE;
    if (!panel) return NULL;
    for (void *child = ((ChildIterator)0x00429800)(panel); child;
         child = ((ChildIterator)0x00418eb0)(child))
        ((MoveControl)0x00450860)(child, 0, -800, 0);
    if (!controls_art_ready) {
        WCHAR path[MAX_PATH];
        if (get_mod_path(path, L"ControlsBackground.raw") && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            ((LoadGameArt)0x00546cf0)(controls_art, "Theocracy Improvements Mod/ControlsBackground.raw", 1);
            controls_art_ready = TRUE;
        }
    }
    return panel;
}

static void draw_campaign_panel(void *panel, void *surface, const GamePoint *origin, void *clip,
                                const char *caption, const char *help) {
    void **art = (void **)((unsigned char *)panel + 0x69);
    void *stock = *art;
    if (controls_art_ready) *art = controls_art;
    ((PanelDraw)0x0044c520)(panel, surface, origin, clip);
    *art = stock;
    GameDrawText draw = (GameDrawText)0x0054c750;
    void *title_font = (void *)0x006125a0;
    GamePoint text;
    ((MeasureText)0x004ad680)(&text, title_font, caption);
    const GameRect *bounds = (const GameRect *)((unsigned char *)panel + 0x28);
    draw(surface, title_font, caption, origin->x + (bounds->width - text.x) / 2, origin->y + 13, clip, 0);
    if (help) draw(surface, (void *)0x00612a88, help, origin->x + 50, origin->y + 49, clip, 0);
}

enum { CAMPAIGN_CHOICE_FIRST = 0xb00, CAMPAIGN_CHOICES_MAX = 12 };
static const char *campaign_choice_title, *campaign_choice_help;
static unsigned campaign_choice_result, campaign_choice_count;
static BOOL campaign_choice_has_cancel;
static const GameRect campaign_choice_footer = {220, 340, 123, 24};
static void draw_campaign_button_frame(ProvinceSurface *surface, GameRect box,
                                       const GameRect *clip, BOOL hovered);

static void __thiscall draw_campaign_choices(void *panel, void *surface, const GamePoint *origin, void *clip) {
    draw_campaign_panel(panel, surface, origin, clip, campaign_choice_title, campaign_choice_help);
    draw_campaign_browser_frame(surface, *origin, clip, (const GameRect *)((unsigned char *)panel + 0x28));
    if (campaign_choice_has_cancel) {
        GameRect button = campaign_choice_footer;
        button.left += origin->x;
        button.top += origin->y;
        draw_campaign_button_frame(surface, button, clip, FALSE);
    }
}

static void __thiscall campaign_choice_event(void *panel, const GameEvent *event) {
    (void)panel;
    if (!event || !event->control) return;
    unsigned id = *(const unsigned short *)((unsigned char *)event->control + 0x38);
    if (id >= CAMPAIGN_CHOICE_FIRST && id < CAMPAIGN_CHOICE_FIRST + campaign_choice_count)
        campaign_choice_result = id;
}

static unsigned char __thiscall campaign_choice_input(void *panel, const unsigned *event) {
    if (campaign_invasion_dialog_active && (event[0] == 4 || event[0] == 8 || event[0] == 16))
        campaign_modal_input_changed = TRUE;
    if (event[0] == 8 && game_key_table[event[1] < 100 ? event[1] : 0] == VK_ESCAPE) {
        campaign_choice_result = 1;
        return 1;
    }
    void *previous = use_title_scroll_settings();
    unsigned char result = ((PanelInput)0x004c6f90)(panel, event);
    *camera_settings = previous;
    return result;
}

static int choose_campaign_option(const char *title, const char *help, const char *const *labels, unsigned count) {
    unsigned char *engine = *(void **)0x006c030c;
    void *mode = engine ? *(void **)(engine + 0x22) : NULL;
    if (!mode || !count || count > CAMPAIGN_CHOICES_MAX) return -1;
    unsigned char storage[0x642] __attribute__((aligned(4)));
    unsigned char buttons[CAMPAIGN_CHOICES_MAX][0xe0] __attribute__((aligned(4)));
    void *panel = construct_campaign_panel(storage);
    if (!panel) return -1;
    const void *const *stock_table = *(const void *const **)panel;
    void *table[6];
    memcpy(table, stock_table, sizeof table);
    table[1] = draw_campaign_choices;
    table[2] = campaign_choice_input;
    table[3] = campaign_choice_event;
    *(void ***)panel = table;
    campaign_choice_has_cancel = !strcmp(labels[count - 1], "Cancel");
    for (unsigned i = 0; i < count; ++i) {
        BOOL footer = i + 1 == count && campaign_choice_has_cancel;
        const GameRect row = footer ? campaign_choice_footer : (GameRect){50, 77 + 24 * (LONG)i, 430, 21};
        register_button(panel, buttons[i], &row, (void *)0x00612a88, labels[i], CAMPAIGN_CHOICE_FIRST + i);
    }
    campaign_choice_title = title;
    campaign_choice_help = help;
    campaign_choice_result = 0;
    campaign_choice_count = count;
    ((ShowPanel)0x00471fb0)(engine, panel, 1);
    pump_campaign_modal(mode, panel, &campaign_choice_result, campaign_choice_event);
    for (unsigned i = count; i > 0; --i) ((GameMethod)0x005511a0)(buttons[i - 1]);
    *(const void *const **)panel = stock_table;
    ((PanelDtor)stock_table[0])(panel, 0);
    if (!campaign_invasion_dialog_active) ((GameMethod)0x0054f3e0)(mode);
    return campaign_choice_result >= CAMPAIGN_CHOICE_FIRST
        ? (int)(campaign_choice_result - CAMPAIGN_CHOICE_FIRST) : -1;
}

static int pick_campaign_owner(const char *title, const char *help) {
    const char *labels[10];
    char names[8][55];
    unsigned ids[8], count = 0;
    for (unsigned tribe = 0; tribe < 8; ++tribe) {
        if (campaign_draft_excluded_tribes & (1u << tribe)) continue;
        const char *name = tribe == 6 ? "Selected player tribe"
            : tribe == CAMPAIGN_NEUTRAL ? "Neutral" : campaign_tribe_name(tribe);
        BOOL selected = (tribe == 6 && campaign_claim_tribe < 0) || (int)tribe == campaign_claim_tribe;
        const char *suffix = selected ? " (current choice)" : "";
        if (name && *name)
            snprintf(names[count], sizeof names[count], "%.37s%s", name, suffix);
        else
            snprintf(names[count], sizeof names[count], "Tribe %u%s", tribe + 1, suffix);
        labels[count] = names[count];
        ids[count++] = tribe;
    }
    unsigned cancel = count;
    labels[cancel] = "Cancel";
    int row = choose_campaign_option(title, help, labels, count + 1);
    return row < 0 || (unsigned)row == cancel ? -1 : (int)ids[row];
}

static const char *choose_campaign_claim_tribe(void) {
    int tribe = pick_campaign_owner("Choose province owner", "Choose a default for province assignments.");
    if (tribe < 0) return "Assignment owner unchanged";
    if (campaign_fresh_draft && tribe < 6) {
        const char *choices[] = {"Use this tribe for assignments", "Remove this tribe", "Cancel"};
        int row = choose_campaign_option("Province owner", campaign_tribe_name((unsigned)tribe),
                                         choices, ARRAYSIZE(choices));
        if (row < 0 || row == 2) return "Assignment owner unchanged";
        if (row == 1) {
            const char *confirm[] = {"Remove tribe and neutralize its territory", "Cancel"};
            if (choose_campaign_option("Remove tribe", "Confirm this change to the draft.", confirm, 2) == 0)
                return exclude_campaign_tribe(tribe);
            return "Assignment owner unchanged";
        }
    }
    campaign_claim_tribe = tribe == 6 ? -1 : (int)tribe;
    return "Point at a province and use Assign Owner";
}

static const char *campaign_assignment_owner(void) {
    const void *session = *(const void **)0x00610664;
    int tribe = campaign_claim_tribe >= 0 ? campaign_claim_tribe : campaign_next_player_tribe;
    if (tribe < 0 && session) tribe = ((RealmPlayerFaction)0x004348b0)(session);
    if (tribe == CAMPAIGN_NEUTRAL) return "Neutral";
    const char *name = tribe >= 0 && tribe < 6 ? campaign_tribe_name((unsigned)tribe) : NULL;
    return name && *name ? name : "the player tribe";
}

static const char *assign_campaign_province(unsigned province_id) {
    const void *realm = *(const void **)0x006115e8;
    const unsigned char *const *provinces = campaign_provinces();
    if (!realm || !provinces || province_id >= PROPHECY_PROVINCE_COUNT || !provinces[province_id])
        return "Province unavailable";
    if (!prophecy_overlay_data_ready || campaign_province_has_enabled_mission(province_id))
        return "Disable this province's missions before assigning ownership";
    const char *name = ((RealmProvinceName)0x0051aa00)(realm, provinces[province_id]);
    if (!name || !*name) name = "this province";
    int tribe = pick_campaign_owner("Assign province", name);
    if (tribe < 0) return "Province owner unchanged";
    int previous = campaign_claim_tribe;
    campaign_claim_tribe = tribe == 6 ? -1 : tribe;
    snprintf(campaign_assignment_notice, sizeof campaign_assignment_notice,
        "Assign %.45s to %.30s?", name, campaign_assignment_owner());
    const char *choices[] = {"Assign province", "Cancel"};
    if (choose_campaign_option("Confirm assignment", campaign_assignment_notice,
                               choices, ARRAYSIZE(choices)) != 0) {
        campaign_claim_tribe = previous;
        return "Province owner unchanged";
    }
    return transfer_campaign_province(province_id);
}

enum { CAMPAIGN_MISSION_ROWS = 11, CAMPAIGN_MISSION_ROW_Y = 73, CAMPAIGN_MISSION_ROW_STEP = 24 };
static char campaign_mission_province_names[CAMPAIGN_MISSION_ROWS][48];
static char campaign_mission_names[CAMPAIGN_MISSION_ROWS][64];
static unsigned campaign_mission_row_count;
static unsigned char (*campaign_mission_gems)[0xe0];
static int campaign_mission_pressed_row = -1;

static unsigned char __thiscall campaign_mission_input(void *panel, const unsigned *event) {
    if (event[0] == 4 && event[1] <= 1) {
        GamePoint cursor;
        ((RealmCursor)0x0054f160)(panel, &cursor);
        LONG offset = cursor.y - CAMPAIGN_MISSION_ROW_Y;
        int row = cursor.x >= 74 && cursor.x < 533 && offset >= 0 &&
            offset < CAMPAIGN_MISSION_ROW_STEP * (LONG)campaign_mission_row_count
            ? offset / CAMPAIGN_MISSION_ROW_STEP : -1;
        if (event[1] == 0) {
            campaign_mission_pressed_row = row;
            if (row >= 0) return 1;
        } else if (campaign_mission_pressed_row >= 0) {
            int pressed = campaign_mission_pressed_row;
            campaign_mission_pressed_row = -1;
            if (row == pressed) {
                void *gem = campaign_mission_gems[row];
                ((GameMethod)(((ReadGem)0x00451f90)(gem) ? 0x00551510 : 0x005514d0))(gem);
                ((GameMethod)0x0054eec0)(panel);
            }
            return 1;
        }
    }
    unsigned char handled = campaign_choice_input(panel, event);
    if (event[0] == 4 && event[1] == 1)
        ((GameMethod)0x0054eec0)(panel);
    return handled;
}

static void __thiscall draw_campaign_missions(void *panel, void *surface, const GamePoint *origin, void *clip) {
    draw_campaign_panel(panel, surface, origin, clip, "Campaign missions", "Click any row to switch a mission on or off.");
    for (unsigned i = 0; i < campaign_mission_row_count; ++i) {
        LONG y = origin->y + CAMPAIGN_MISSION_ROW_Y + CAMPAIGN_MISSION_ROW_STEP * i;
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88,
            campaign_mission_province_names[i], origin->x + 77, y + 2, clip, 0);
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88,
            campaign_mission_names[i], origin->x + 264, y + 2, clip, 0);
        const char *state = ((ReadGem)0x00451f90)(campaign_mission_gems[i]) ? "On" : "Off";
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88,
            state, origin->x + 493, y + 2, clip, 0);
    }
}

static const char *edit_campaign_missions(void) {
    unsigned char *engine = *(void **)0x006c030c;
    void *mode = engine ? *(void **)(engine + 0x22) : NULL;
    const unsigned char *realm = *(const void **)0x006115e8;
    const unsigned char *const *provinces = campaign_provinces();
    if (!mode || !realm || !provinces || !prophecy_overlay_data_ready)
        return "Campaign missions unavailable";

    unsigned slots[CAMPAIGN_MISSION_ROWS], count = 0, seen = 0;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        if (!provinces[id]) continue;
        unsigned associated = editable_campaign_missions(prophecy_mission_slots[id]) & ~seen;
        for (unsigned slot = 1; slot <= CAMPAIGN_MISSION_ROWS; ++slot) {
            unsigned bit = 1u << slot;
            if (!(associated & bit)) continue;
            const char *name = ((RealmProvinceName)0x0051aa00)(realm, provinces[id]);
            const char *mission = prophecy_mission_title(slot);
            snprintf(campaign_mission_province_names[count], sizeof campaign_mission_province_names[count],
                "%.40s", name && *name ? name : "Province");
            snprintf(campaign_mission_names[count], sizeof campaign_mission_names[count],
                "%.45s", mission && *mission ? mission : "Mission");
            slots[count++] = bit;
        }
        seen |= associated;
    }
    if (!count) return "No editable campaign missions";

    unsigned char storage[0x642] __attribute__((aligned(4)));
    unsigned char gems[CAMPAIGN_MISSION_ROWS][0xe0] __attribute__((aligned(4)));
    unsigned char buttons[2][0xe0] __attribute__((aligned(4)));
    void *panel = construct_campaign_panel(storage);
    if (!panel) return "Campaign missions unavailable";
    const void *const *stock_table = *(const void *const **)panel;
    void *table[6];
    memcpy(table, stock_table, sizeof table);
    table[1] = draw_campaign_missions;
    table[2] = campaign_mission_input;
    table[3] = campaign_choice_event;
    *(void ***)panel = table;
    for (unsigned i = 0; i < count; ++i) {
        GamePoint position = {49, CAMPAIGN_MISSION_ROW_Y + CAMPAIGN_MISSION_ROW_STEP * (LONG)i};
        ((GemCtor)0x005509a0)(gems[i], &position, (void *)0x006a3af0, (void *)0x006a38c8,
            1, 0, 1, 0xc00 + i, 0);
        ((SetPointer)0x00551430)(gems[i], *(void **)0x00616a7c);
        ((SetPointer)0x00551440)(gems[i], (void *)0x006109c8);
        ((SetPointer)0x0044bed0)(panel, gems[i]);
        ((SetValue)0x00451d00)(gems[i], 1);
        if (!(campaign_draft_missions & slots[i]))
            ((GameMethod)0x005514d0)(gems[i]);
    }
    const GameRect apply = {174, 350, 104, 24}, cancel = {303, 350, 104, 24};
    register_button(panel, buttons[0], &apply, (void *)0x00612a88, "Apply", CAMPAIGN_CHOICE_FIRST);
    register_button(panel, buttons[1], &cancel, (void *)0x00612a88, "Cancel", CAMPAIGN_CHOICE_FIRST + 1);
    campaign_mission_row_count = count;
    campaign_mission_gems = gems;
    campaign_mission_pressed_row = -1;
    campaign_choice_count = ARRAYSIZE(buttons);
    campaign_choice_result = 0;
    ((ShowPanel)0x00471fb0)(engine, panel, 1);
    pump_campaign_modal(mode, panel, &campaign_choice_result, campaign_choice_event);
    BOOL applied = campaign_choice_result == CAMPAIGN_CHOICE_FIRST;
    if (applied) {
        unsigned disabled = campaign_draft_missions & ~seen;
        for (unsigned i = 0; i < count; ++i)
            if (!((ReadGem)0x00451f90)(gems[i])) disabled |= slots[i];
        campaign_draft_missions = disabled;
    }
    for (unsigned i = ARRAYSIZE(buttons); i > 0; --i) ((GameMethod)0x005511a0)(buttons[i - 1]);
    for (unsigned i = count; i > 0; --i) ((GameMethod)0x005511a0)(gems[i - 1]);
    *(const void *const **)panel = stock_table;
    ((PanelDtor)stock_table[0])(panel, 0);
    campaign_mission_gems = NULL;
    return applied ? "Campaign missions updated" : "Campaign missions unchanged";
}

static INT_PTR prompt_campaign_stock(CampaignStock *stock) {
    static const char *const resources[] = {"Corn", "Meat", "Wood", "Stone", "Gold", "Jade"};
    CampaignStock edited = *stock;
    for (;;) {
        char values[CAMPAIGN_STOCK_COUNT][32], help[90];
        const char *labels[CAMPAIGN_STOCK_COUNT + 2];
        unsigned total = 0;
        for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i) {
            snprintf(values[i], sizeof values[i], "%s  %u", resources[i], edited.goods[i]);
            labels[i] = values[i];
            total += edited.goods[i];
        }
        snprintf(help, sizeof help, "Shared storage: %u / %u%s",
                 total, stock->capacity, total > stock->capacity ? "   Over capacity" : "");
        labels[CAMPAIGN_STOCK_COUNT] = "Apply";
        labels[CAMPAIGN_STOCK_COUNT + 1] = "Cancel";
        int selected = choose_campaign_option("Building stockpile", help, labels, ARRAYSIZE(labels));
        if (selected < 0 || selected == CAMPAIGN_STOCK_COUNT + 1) return IDCANCEL;
        if (selected == CAMPAIGN_STOCK_COUNT) {
            if (total > stock->capacity) continue;
            *stock = edited;
            return IDOK;
        }
        WCHAR initial[17], input[CAMPAIGN_NAME_LIMIT + 1];
        _snwprintf(initial, ARRAYSIZE(initial), L"%u", edited.goods[selected]);
        const char *caption = resources[selected];
        while (campaign_native_text(caption, NULL, initial, input, ARRAYSIZE(input))) {
            if (parse_campaign_quantity(input, &edited.goods[selected])) break;
            caption = "Enter a whole number from 0 to 999999";
        }
    }
}

static const char *edit_campaign_mana(int province_id) {
    typedef void *(__thiscall *GetTribe)(void *, unsigned);
    typedef unsigned (__thiscall *ReadMana)(void *, unsigned);
    typedef void (__thiscall *SetMana)(void *, unsigned, unsigned);
    void *session = *(void **)0x00610664;
    const unsigned char *const *provinces = campaign_provinces();
    if (!session || !provinces) return "Campaign tribe unavailable";
    unsigned tribe = campaign_next_player_tribe >= 0 ? (unsigned)campaign_next_player_tribe
        : ((RealmPlayerFaction)0x004348b0)(session);
    if (province_id >= 0 && province_id < PROPHECY_PROVINCE_COUNT && provinces[province_id])
        tribe = provinces[province_id][0x40a96];
    if (tribe >= 6) return "Choose a province owned by a playable tribe";
    void *record = ((GetTribe)0x004acff0)(session, tribe);
    if (!record || *(unsigned char *)record != tribe) return "Campaign tribe unavailable";

    static const char *const schools[] = {"Sun", "Moon", "Stars", "Nature", "Spirit"};
    char values[ARRAYSIZE(schools)][32];
    const char *choices[ARRAYSIZE(schools) + 1];
    for (unsigned i = 0; i < ARRAYSIZE(schools); ++i) {
        snprintf(values[i], sizeof values[i], "%s  %u", schools[i], ((ReadMana)0x005430d0)(record, i));
        choices[i] = values[i];
    }
    choices[ARRAYSIZE(schools)] = "Cancel";
    int school = choose_campaign_option("Starting mana", campaign_tribe_name(tribe), choices, ARRAYSIZE(choices));
    if (school < 0 || school >= (int)ARRAYSIZE(schools)) return "Starting mana unchanged";
    WCHAR initial[17], input[CAMPAIGN_NAME_LIMIT + 1];
    _snwprintf(initial, ARRAYSIZE(initial), L"%u", ((ReadMana)0x005430d0)(record, school));
    unsigned limit = *(const unsigned *)0x005d86f0;
    char label[64];
    snprintf(label, sizeof label, "%s mana (0 to %u)", schools[school], limit);
    while (campaign_native_text(label, NULL, initial, input, ARRAYSIZE(input))) {
        unsigned amount;
        if (parse_campaign_quantity(input, &amount) && amount <= limit) {
            ((SetMana)0x005431b0)(record, amount, school);
            return "Starting mana updated. Save the draft.";
        }
        lstrcpynW(initial, input, ARRAYSIZE(initial));
    }
    return "Starting mana unchanged";
}

static const char *edit_campaign_jewels(unsigned province_id) {
    typedef unsigned char *(__thiscall *GetTribe)(void *, unsigned);
    typedef unsigned (__thiscall *ReadJewels)(void *);
    typedef void (__thiscall *ChangeJewels)(void *, unsigned);
    const unsigned char *const *provinces = campaign_provinces();
    void *session = *(void **)0x00610664;
    if (!session || !provinces || province_id >= PROPHECY_PROVINCE_COUNT || !provinces[province_id])
        return "Province unavailable";
    unsigned owner = provinces[province_id][0x40a96];
    if (owner >= 6) return "Point at a province owned by a playable tribe";
    unsigned char *tribe = ((GetTribe)0x004acff0)(session, owner);
    if (!tribe || tribe[0] != owner) return "Campaign tribe unavailable";
    ReadJewels read = (ReadJewels)0x005440f0;
    unsigned current = read(tribe);
    CampaignPrompt prompt = {.amount = TRUE};
    _snwprintf(prompt.initial, ARRAYSIZE(prompt.initial), L"%u", current);
    if (prompt_campaign_value(&prompt) != IDOK)
        return "Starting jewels unchanged";
    if (prompt.quantity > current)
        ((ChangeJewels)0x00544100)(tribe, prompt.quantity - current);
    if (prompt.quantity < current)
        ((ChangeJewels)0x00544110)(tribe, current - prompt.quantity);
    return read(tribe) == prompt.quantity ? "Starting jewels updated" : "Jewel balance could not be set";
}

static const char *edit_campaign_tribes(void) {
    if (!campaign_fresh_draft) return "Tribe participation is available in Start Fresh";
    void *session = *(void **)0x00610664;
    if (!session) return "Campaign tribe unavailable";
    unsigned current = ((RealmPlayerFaction)0x004348b0)(session);
    char rows[6][64];
    const char *labels[7];
    for (unsigned tribe = 0; tribe < ARRAYSIZE(rows); ++tribe) {
        const char *name = campaign_tribe_name(tribe);
        const char *state = tribe == current || (int)tribe == campaign_next_player_tribe ? "Player"
            : campaign_draft_excluded_tribes & (1u << tribe) ? "Off" : "On";
        snprintf(rows[tribe], sizeof rows[tribe], "%.42s  [%s]", name ? name : "Tribe", state);
        labels[tribe] = rows[tribe];
    }
    labels[6] = "Cancel";
    int tribe = choose_campaign_option("Tribe participation", "Choose a tribe to turn it on or off.",
                                      labels, ARRAYSIZE(labels));
    if (tribe < 0 || tribe >= 6) return "Tribe participation unchanged";
    if ((unsigned)tribe == current || tribe == campaign_next_player_tribe)
        return "The player tribe must stay enabled";
    unsigned bit = 1u << tribe;
    if (campaign_draft_excluded_tribes & bit) {
        campaign_draft_excluded_tribes &= ~bit;
        return "Tribe enabled. Assign provinces with Owner and Assign.";
    }
    const char *confirm[] = {"Turn off and neutralize its provinces", "Cancel"};
    if (choose_campaign_option("Turn tribe off", "Its provinces and local units become neutral.",
                               confirm, ARRAYSIZE(confirm)) != 0)
        return "Tribe participation unchanged";
    return exclude_campaign_tribe((unsigned)tribe);
}

static int choose_campaign_landfall(const char *title, const char *const *coasts, unsigned choices) {
    enum { PAGE_SIZE = 8 };
    unsigned first = 0;
    for (;;) {
        const char *labels[PAGE_SIZE + 3];
        unsigned count = min(choices - first, PAGE_SIZE);
        for (unsigned i = 0; i < count; ++i) labels[i] = coasts[first + i];
        unsigned previous = UINT32_MAX, next = UINT32_MAX, total = count;
        if (first) {
            previous = total;
            labels[total++] = "Previous coast page";
        }
        if (first + count < choices) {
            next = total;
            labels[total++] = "Next coast page";
        }
        labels[total++] = "Cancel";
        int row = choose_campaign_option(title, "Choose where this army will land.", labels, total);
        if (row < 0 || (unsigned)row == total - 1) return -1;
        if ((unsigned)row == previous) first -= PAGE_SIZE;
        else if ((unsigned)row == next) first += PAGE_SIZE;
        else return (int)first + row;
    }
}

static const char *run_campaign_invasion_dialog(void) {
    const unsigned char *realm = *(const void **)0x006115e8;
    const unsigned char *const *provinces = campaign_provinces();
    if (!realm || !provinces || !campaign_invasion_hooks_ready)
        return "Spanish invasion settings unavailable";
    char status[92];
    if (campaign_draft_invasion.landfall_count)
        snprintf(status, sizeof status, "%u scheduled landfalls. Edit their dates and coasts in campaign JSON.",
                 campaign_draft_invasion.landfall_count);
    else if (campaign_draft_invasion.year)
        snprintf(status, sizeof status, "Arrival %u/%02u/%02u with %u simultaneous landfalls.",
            campaign_draft_invasion.year, campaign_draft_invasion.month,
            campaign_draft_invasion.day, campaign_draft_invasion.count);
    else
        strcpy(status, "Using the original Prophecy schedule and coastal selection.");
    const char *actions[] = {"Choose landing provinces", "Use original invasion", "Random coastal landfalls", "Cancel"};
    int action = choose_campaign_option("Spanish invasion", status, actions, ARRAYSIZE(actions));
    if (action == 1) {
        campaign_draft_invasion = (CampaignInvasion){0};
        return "Original Spanish invasion selected";
    }
    if (action != 0 && action != 2) return "Spanish invasion unchanged";

    CampaignInvasion options = campaign_draft_invasion;
    if (options.landfall_count) options = (CampaignInvasion){0};
    WCHAR initial[32] = L"1520/01/01", value[32];
    if (options.year)
        _snwprintf(initial, ARRAYSIZE(initial), L"%u/%02u/%02u", options.year, options.month, options.day);
    const char *help = "Enter a future game date as YYYY/MM/DD.";
    unsigned today = ((unsigned (__thiscall *)(const void *))0x004420a0)(realm);
    for (;;) {
        if (!campaign_native_text("First Spanish arrival", help, initial, value, ARRAYSIZE(value)))
            return "Spanish invasion unchanged";
        int consumed = 0;
        if (swscanf(value, L"%u/%u/%u%n", &options.year, &options.month, &options.day, &consumed) == 3 &&
            !value[consumed] && options.year) {
            options.count = 1;
            if (valid_campaign_invasion(options) && campaign_invasion_day(options) > today)
                break;
        }
        help = "Use a future date on the game calendar.";
        lstrcpynW(initial, value, ARRAYSIZE(initial));
    }
    const char *counts[] = {"One province", "Two provinces", "Three provinces", "Cancel"};
    int count = choose_campaign_option("Simultaneous landfalls", "Choose how many armies arrive on this date.",
                                       counts, ARRAYSIZE(counts));
    if (count < 0 || (unsigned)count >= ARRAYSIZE(counts) - 1) return "Spanish invasion unchanged";
    if (action == 2) {
        options.count = (unsigned)count + 1;
        options.province = 0;
        campaign_draft_invasion = options;
        return "Spanish invasion updated. Save the draft to keep it.";
    }

    CampaignInvasion schedule = {0};
    uint64_t used = 0;
    for (unsigned wave = 0; wave <= (unsigned)count; ++wave) {
        const char *coasts[ARRAYSIZE(campaign_landing_coasts)];
        unsigned ids[ARRAYSIZE(campaign_landing_coasts)], choices = 0;
        for (unsigned i = 0; i < ARRAYSIZE(campaign_landing_coasts); ++i) {
            unsigned id = campaign_landing_coasts[i];
            if (used & (UINT64_C(1) << id)) continue;
            const char *name = ((RealmProvinceName)0x0051aa00)(realm, provinces[id]);
            if (!name) return "Coastal province names unavailable";
            ids[choices] = id;
            coasts[choices++] = name;
        }
        char title[40];
        snprintf(title, sizeof title, "Spanish landfall %u of %u", wave + 1, (unsigned)count + 1);
        int coast = choose_campaign_landfall(title, coasts, choices);
        if (coast < 0) return "Spanish invasion unchanged";
        unsigned province = ids[coast];
        used |= UINT64_C(1) << province;
        schedule.landfalls[schedule.landfall_count++] =
            (CampaignLandfall){options.year, options.month, options.day, province + 1};
    }
    campaign_draft_invasion = schedule;
    return "Spanish invasion updated. Save the draft to keep it.";
}

static const char *edit_campaign_invasion(void) {
    // Keep the last composed frame on screen when switching between steps.
    // The next panel replaces it on the next present.
    campaign_invasion_dialog_active = TRUE;
    const char *notice = run_campaign_invasion_dialog();
    campaign_invasion_dialog_active = FALSE;
    campaign_modal_input_changed = FALSE;
    return notice;
}

static const char *edit_campaign_victory(void) {
    CampaignPrompt prompt = {.victory = TRUE};
    _snwprintf(prompt.initial, ARRAYSIZE(prompt.initial), L"%u", campaign_draft_victory);
    if (prompt_campaign_value(&prompt) != IDOK) return "Victory condition unchanged";
    campaign_draft_victory = prompt.quantity;
    return campaign_draft_victory ? "Province victory goal set. Save the draft." : "Stock victory rules selected";
}

static void check_campaign_victory(unsigned char *realm) {
    if (!campaign_active_victory || campaign_victory_awarded || shared->title_active
        || *(void **)0x006115e8 != realm || *(void **)0x006a42a8)
        return;
    void *engine = *(void **)0x006c030c;
    void *session = *(void **)0x00610664;
    const unsigned char *const *provinces = campaign_provinces();
    if (!engine || has_modal(engine) || !session || !provinces) return;
    unsigned player = ((RealmPlayerFaction)0x004348b0)(session);
    if (player >= 6) return;
    unsigned owned = 0;
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i)
        if (provinces[i] && provinces[i][0x40a96] == player) ++owned;
    if (owned < campaign_active_victory) return;
    campaign_victory_awarded = TRUE;
    BOOL tracing = GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0) != 0;
    if (tracing) {
        FILE *trace = fopen("campaign-victory-state.txt", "a");
        if (trace) {
            fprintf(trace, "%u %u\n", owned, campaign_active_victory);
            fclose(trace);
        }
    }
    unsigned choice = show_realm_ending_prompt("Victory! You control the required provinces.");
    if (tracing) {
        FILE *trace = fopen("campaign-victory-state.txt", "a");
        if (trace) {
            fprintf(trace, "choice %u\n", choice);
            fclose(trace);
        }
    }
    if (!choice) campaign_victory_awarded = FALSE;
    if (choice == VICTORY_EXIT) ((void (__cdecl *)(void))0x00494900)();
}
#endif

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
__declspec(dllexport) int __cdecl TheocracyMenuAction(
    int action, void *screen, void *help, void *credits);

static void draw_campaign_browser_frame(ProvinceSurface *surface, GamePoint origin, const GameRect *clip,
                                        const GameRect *bounds) {
    if (!surface->pixels || (surface->format != 4 && surface->format != 5)
        || surface->pitch / 2 < surface->width || bounds->width != 563 || bounds->height != 397)
        return;
    // The Settings art leaves a notch for its stock OK button. Continue the
    // stone band across the unused notch using the adjacent part of the frame.
    const LONG left = max(origin.x + 247, max(clip->left, 0));
    const LONG right = min(origin.x + 305, min(clip->left + clip->width, surface->width - 63));
    const LONG top = max(origin.y + 365, max(clip->top, 0));
    const LONG bottom = min(origin.y + 392, min(clip->top + clip->height, surface->height));
    for (LONG y = top; left < right && y < bottom; ++y) {
        unsigned short *row = (void *)((unsigned char *)surface->pixels + y * surface->pitch);
        memcpy(row + left, row + left + 63, (right - left) * sizeof *row);
    }
}

static void draw_campaign_button_frame(ProvinceSurface *surface, GameRect box, const GameRect *clip,
                                       BOOL hovered) {
    if (!surface->pixels || (surface->format != 4 && surface->format != 5)
        || surface->pitch / 2 < surface->width)
        return;
    const LONG left = max(box.left, max(clip->left, 0));
    const LONG right = min(box.left + box.width, min(clip->left + clip->width, surface->width));
    const LONG top = max(box.top, max(clip->top, 0));
    const LONG bottom = min(box.top + box.height, min(clip->top + clip->height, surface->height));
    const unsigned short shadow = surface->format == 5 ? 0x4227 : 0x2107;
    const unsigned short highlight = hovered ? (surface->format == 5 ? 0xff74 : 0x7fb4)
        : (surface->format == 5 ? 0xb570 : 0x5ab0);
    for (LONG y = top; y < bottom; ++y) {
        unsigned short *row = (void *)((unsigned char *)surface->pixels + y * surface->pitch);
        for (LONG x = left; x < right; ++x) {
            if (x == box.left || y == box.top) row[x] = highlight;
            else if (x == box.left + box.width - 1 || y == box.top + box.height - 1) row[x] = shadow;
        }
    }
}

static void __thiscall draw_campaign_browser(void *panel, void *surface, const GamePoint *origin, void *clip) {
    draw_campaign_panel(panel, surface, origin, clip, "Custom Campaigns", campaign_browser_help);
    const GameRect *panel_bounds = (const GameRect *)((unsigned char *)panel + 0x28);
    draw_campaign_browser_frame(surface, *origin, clip, panel_bounds);
    GamePoint cursor;
    ((RealmCursor)0x0054f160)(panel, &cursor);
    for (unsigned i = 0; i < ARRAYSIZE(campaign_browser_controls); ++i) {
        const unsigned char *button = campaign_browser_controls[i];
        GameRect box = *(const GameRect *)(button + 0x28);
        if (box.top < 0) continue;
        BOOL hovered = cursor.x >= box.left && cursor.x < box.left + box.width
            && cursor.y >= box.top && cursor.y < box.top + box.height;
        box.left += origin->x;
        box.top += origin->y;
        draw_campaign_button_frame(surface, box, clip, hovered || campaign_browser_focus == (int)i);
    }
    GameDrawText draw = (GameDrawText)0x0054c750;
    void *font = (void *)0x00612a88;
    if (campaign_browser_selected < 0)
        draw(surface, font, "Create or edit a campaign", origin->x + 56, origin->y + 253, clip, 0);
    else if (campaign_confirm_delete)
        draw(surface, font, campaign_row_labels[campaign_browser_selected],
             origin->x + 56, origin->y + 84, clip, 0);
    if (campaign_browser_notice)
        draw(surface, font, campaign_browser_notice, origin->x + 56, origin->y + 306, clip, 0);
}

static void __thiscall campaign_browser_event(void *panel, const GameEvent *event);

static void move_campaign_browser_focus(BOOL backwards) {
    unsigned order[ARRAYSIZE(campaign_browser_controls)], count = 0;
    for (unsigned i = 0; i < ARRAYSIZE(campaign_browser_controls); ++i) {
        const GameRect *box = (const void *)(campaign_browser_controls[i] + 0x28);
        if (box->top < 0) continue;
        unsigned previous = count++;
        while (previous) {
            const GameRect *before = (const void *)(campaign_browser_controls[order[previous - 1]] + 0x28);
            if (before->top < box->top || (before->top == box->top && before->left <= box->left)) break;
            order[previous] = order[previous - 1];
            --previous;
        }
        order[previous] = i;
    }
    if (!count) return;
    unsigned current = 0;
    while (current < count && (int)order[current] != campaign_browser_focus) ++current;
    unsigned next = backwards ? (current && current < count ? current - 1 : count - 1)
                              : (current + 1 < count ? current + 1 : 0);
    campaign_browser_focus = (int)order[next];
}

static unsigned char __thiscall campaign_browser_input(void *panel, const unsigned *event) {
    if (event[0] == 8 && event[1] == parse_stock_key(L"Escape")) {
        if (campaign_choose_export) {
            TheocracyMenuAction(CAMPAIGN_BACK, NULL, NULL, NULL);
            return 1;
        }
        if (campaign_confirm_delete) {
            campaign_confirm_delete = FALSE;
            position_campaign_browser();
            return 1;
        }
        campaign_browser_result = 1;
        return 1;
    }
    if (event[0] == 8 && event[1] < 100) {
        unsigned key = game_key_table[event[1]];
        if (key == VK_TAB || key == VK_UP || key == VK_DOWN) {
            move_campaign_browser_focus(key == VK_UP || (key == VK_TAB && GetKeyState(VK_SHIFT) < 0));
            ((GameMethod)0x0054eec0)(panel);
            return 1;
        }
        if ((key == VK_RETURN || key == VK_SPACE) && campaign_browser_focus >= 0) {
            void *button = campaign_browser_controls[campaign_browser_focus];
            if (((const GameRect *)((const unsigned char *)button + 0x28))->top >= 0) {
                GameEvent click = {.control = button};
                campaign_browser_event(panel, &click);
                return 1;
            }
        }
    }
    void *previous = use_title_scroll_settings();
    unsigned char result = ((PanelInput)0x004c6f90)(panel, event);
    *camera_settings = previous;
    return result;
}

static void __thiscall campaign_browser_event(void *panel, const GameEvent *event) {
    if (!event || !event->control) return;
    const unsigned action = *(unsigned short *)((unsigned char *)event->control + 0x38);
    BOOL opens_picker = action == CAMPAIGN_IMPORT
        || (campaign_choose_export && (action == CAMPAIGN_NEW_GAME
            || (action >= CAMPAIGN_LOAD_ROW && action < CAMPAIGN_LOAD_ROW + CAMPAIGN_ROW_COUNT)));
    if (opens_picker && campaign_picker_used_in_event_batch) return;
    if (action == CAMPAIGN_BACK && campaign_browser_selected < 0)
        campaign_browser_result = 1;
    else if (action == 13 || (action >= CAMPAIGN_ROW_COMMAND && action <= CAMPAIGN_EXPORT)) {
        BOOL redraw_before_prompt = campaign_browser_notice && campaign_browser_selected < 0
            && (action == CAMPAIGN_COPY || action == CAMPAIGN_FRESH || action == CAMPAIGN_IMPORT);
        campaign_browser_notice = NULL;
        if (redraw_before_prompt) {
            // Replace the old notice in the backing frame before the nested
            // name dialog takes its background from the catalog.
            ((GameMethod)0x0054eec0)(panel);
            unsigned char *engine = *(void **)0x006c030c;
            void *mode = engine ? *(void **)(engine + 0x22) : NULL;
            if (mode) ((GameMethod)0x0054f3e0)(mode);
        }
        if (TheocracyMenuAction(action, NULL, NULL, NULL) == 4) campaign_browser_result = 4;
        ((GameMethod)0x0054eec0)(panel);
    }
}

typedef struct {
    WCHAR *path;
    DWORD capacity;
    BOOL failed, saving;
    HWND owner;
    const WCHAR *initial_directory;
} CampaignImportPicker;

static BOOL run_campaign_file_picker(CampaignImportPicker *picker) {
    typedef BOOL (WINAPI *OpenFileDialog)(LPOPENFILENAMEW);
    typedef DWORD (WINAPI *DialogError)(void);
    HMODULE library = LoadLibraryExW(L"comdlg32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    OpenFileDialog open_file = library ? (OpenFileDialog)GetProcAddress(library, picker->saving ? "GetSaveFileNameW" : "GetOpenFileNameW") : NULL;
    DialogError dialog_error = library ? (DialogError)GetProcAddress(library, "CommDlgExtendedError") : NULL;
    OPENFILENAMEW dialog = {
        .lStructSize = sizeof dialog,
        .lpstrFilter = L"Campaign JSON (*.json)\0*.json\0",
        .nFilterIndex = 1,
        .lpstrFile = picker->path,
        .nMaxFile = picker->capacity,
        .hwndOwner = picker->owner,
        .lpstrInitialDir = picker->initial_directory,
        .lpstrTitle = picker->saving ? L"Export Campaign" : L"Import Campaign",
        .Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY
            | (picker->saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST),
        .lpstrDefExt = L"json",
    };
    BOOL selected = open_file && open_file(&dialog);
    picker->failed = !selected && (!open_file || !dialog_error || dialog_error());
    if (library) FreeLibrary(library);
    return selected;
}

static BOOL pick_campaign_exchange_path(WCHAR *path, DWORD capacity, BOOL saving) {
    if (campaign_picker_used_in_event_batch) return FALSE;
    campaign_picker_used_in_event_batch = TRUE;
    lstrcpynW(path, saving ? L"campaign-export.json" : L"", capacity);
    WCHAR catalog_directory[MAX_PATH];
    BOOL has_catalog = MultiByteToWideChar(CP_ACP, 0, campaign_browser_root, -1,
                                           catalog_directory, ARRAYSIZE(catalog_directory)) != 0;
    WCHAR game_directory[MAX_PATH];
    DWORD length = GetCurrentDirectoryW(ARRAYSIZE(game_directory), game_directory);
    if (!length || length >= ARRAYSIZE(game_directory)) {
        campaign_browser_notice = "Could not read the game's working directory.";
        return FALSE;
    }
    CampaignImportPicker picker = {
        .path = path, .capacity = capacity, .saving = saving,
        .owner = GetActiveWindow(),
        .initial_directory = has_catalog ? catalog_directory : NULL,
    };
    // The owner and its Windows modal dialog must share the same message queue.
    BOOL selected = run_campaign_file_picker(&picker);
    // The engine uses relative data paths even after the Shell dialog closes.
    if (!SetCurrentDirectoryW(game_directory)) {
        campaign_browser_notice = "Could not restore the game's working directory.";
        return FALSE;
    }
    if (picker.failed) campaign_browser_notice = "Could not open the Windows file picker.";
    return selected != FALSE;
}

static int open_campaign_browser(void) {
    unsigned char *engine = *(void **)0x006c030c;
    void *mode = engine ? *(void **)(engine + 0x22) : NULL;
    if (!mode || campaign_browser_dialog) return 0;
    DWORD length = GetEnvironmentVariableA("THEOCRACY_CAMPAIGN_CATALOG_ROOT",
        campaign_browser_root, sizeof campaign_browser_root);
    if (length >= sizeof campaign_browser_root ||
        (!length && !TheocracyDefaultCampaignRoot(campaign_browser_root, sizeof campaign_browser_root))) return 0;

    unsigned char storage[0x642] __attribute__((aligned(4)));
    void *panel = construct_campaign_panel(storage);
    if (!panel) return 0;

    const void *const *stock_table = *(const void *const **)panel;
    void *table[6];
    memcpy(table, stock_table, sizeof table);
    table[1] = draw_campaign_browser;
    table[2] = campaign_browser_input;
    table[3] = campaign_browser_event;
    *(void ***)panel = table;
    void *font = (void *)0x00612a88;
    const GameRect bounds = {0, -800, CAMPAIGN_BUTTON_WIDTH, 22};
    register_button(panel, campaign_browser_control(13), &bounds, font, "", 13);
    for (unsigned action = CAMPAIGN_ROW_COMMAND; action <= CAMPAIGN_EXPORT; ++action) {
        GameRect button = bounds;
        if ((action >= CAMPAIGN_ROW_COMMAND && action < CAMPAIGN_NEW_GAME)
            || (action >= CAMPAIGN_LOAD_ROW && action < CAMPAIGN_PREVIOUS)) button.width = 458;
        register_button(panel, campaign_browser_control(action), &button, font, "", action);
    }
    campaign_browser_dialog = panel;
    campaign_browser_visible = TRUE;
    campaign_creator_visible = FALSE;
    campaign_choose_publish = FALSE;
    campaign_choose_export = FALSE;
    campaign_confirm_delete = FALSE;
    campaign_browser_selected = -1;
    campaign_browser_page = campaign_progress_page = campaign_progress_count = 0;
    campaign_progress_next = FALSE;
    campaign_browser_result = 0;
    campaign_browser_focus = -1;
    campaign_browser_notice = campaign_show_import_error ? campaign_exchange_notice : NULL;
    campaign_show_import_error = FALSE;
    read_campaign_page();
    position_campaign_browser();
    ((ShowPanel)0x00471fb0)(engine, panel, 1);
    pump_campaign_modal(mode, panel, &campaign_browser_result, campaign_browser_event);
    for (unsigned action = CAMPAIGN_EXPORT; action >= CAMPAIGN_ROW_COMMAND; --action)
        ((GameMethod)0x005511a0)(campaign_browser_control(action));
    ((GameMethod)0x005511a0)(campaign_browser_control(13));
    *(const void *const **)panel = stock_table;
    ((PanelDtor)stock_table[0])(panel, 0);
    campaign_browser_dialog = NULL;
    campaign_browser_visible = FALSE;
    return campaign_browser_result == 4 ? 4 : 0;
}
#endif

__declspec(dllexport) int __cdecl TheocracyMenuAction(
    int action, void *screen, void *help, void *credits) {
    if (action == 23) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        return skip_campaign_road_rebuild((unsigned)(uintptr_t)screen);
#else
        return 0;
#endif
    }
    if (action == 24) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
#ifdef THEOCRACY_CAMPAIGN_ROUTE_TRACE
        if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_ROAD_SKIP_MOVIES", NULL, 0))
            return 1;
#endif
        if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
            FILE *trace = fopen("campaign-fresh-state.txt", "a");
            if (trace) {
                fprintf(trace, "movie %d\n", campaign_editing);
                fclose(trace);
            }
        }
        return campaign_editing;
#else
        return 0;
#endif
    }
    if (action == 25) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        initialize_fresh_campaign();
        finish_campaign_export();
#endif
        return 0;
    }
    if (action == 26) {
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        return campaign_editing && screen && screen == *(void **)0x006a42a8;
#else
        return 0;
#endif
    }
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (action == 7) { probe_campaign_restriction(1); return 0; }
    if (action == 13 && campaign_browser_dialog) {
        campaign_creator_visible = !campaign_creator_visible;
        campaign_choose_publish = FALSE;
        campaign_browser_selected = -1;
        campaign_browser_page = campaign_progress_page = 0;
        campaign_progress_count = 0;
        campaign_progress_next = FALSE;
        read_campaign_page();
        position_campaign_browser();
        return 0;
    }
    if ((action == CAMPAIGN_COPY || action == CAMPAIGN_FRESH) && campaign_browser_dialog && campaign_browser_selected < 0) {
        CampaignPrompt prompt = {.initial = L"Copy of Prophecy"};
        BOOL fresh = action == CAMPAIGN_FRESH;
        if (fresh) wcscpy(prompt.initial, L"New Campaign");
        INT_PTR choice = prompt_campaign_value(&prompt);
        if (choice == IDCANCEL) return 0;
        if (choice == IDOK && copy_prophecy_campaign(campaign_browser_root, prompt.value, fresh)) {
            campaign_creator_visible = TRUE;
            campaign_browser_page = 0;
            read_campaign_page();
            position_campaign_browser();
        } else
            campaign_browser_notice = "Could not copy the campaign. Check the Prophecy files.";
        return 0;
    }
    if (action == 14) return open_campaign_browser();
    if (action == CAMPAIGN_IMPORT && campaign_browser_dialog && campaign_browser_selected < 0) {
        WCHAR path[1024];
        if (!pick_campaign_exchange_path(path, ARRAYSIZE(path), FALSE)) return 0;
        char *source = read_campaign_import_file(path, &campaign_browser_notice);
        if (!source) return 0;
        if (queue_campaign_import(campaign_browser_root, source, campaign_exchange_notice,
                                  sizeof campaign_exchange_notice)) return 4;
        campaign_browser_notice = campaign_exchange_notice;
        free(source);
        return 0;
    }
    if (campaign_browser_visible && (action == CAMPAIGN_PREVIOUS || action == CAMPAIGN_NEXT)) {
        BOOL details = campaign_browser_selected >= 0;
        unsigned *page = details ? &campaign_progress_page : &campaign_browser_page;
        if (action == CAMPAIGN_PREVIOUS && *page)
            --*page;
        else if (action == CAMPAIGN_NEXT && (details ? campaign_progress_next : campaign_browser_next))
            ++*page;
        else
            return 0;
        if (details)
            read_campaign_progress(&campaign_browser_entries[campaign_browser_selected]);
        else
            read_campaign_page();
        position_campaign_browser();
        return 0;
    }
    if (action >= CAMPAIGN_ROW_COMMAND && action < CAMPAIGN_ROW_COMMAND + (int)campaign_browser_count) {
        if (campaign_browser_visible && campaign_browser_selected < 0) {
            campaign_browser_selected = action - CAMPAIGN_ROW_COMMAND;
            campaign_progress_page = 0;
            read_campaign_progress(&campaign_browser_entries[campaign_browser_selected]);
            position_campaign_browser();
        }
        return 0;
    }
    if (campaign_browser_visible && campaign_browser_selected >= 0) {
        const CampaignEntry *entry = &campaign_browser_entries[campaign_browser_selected];
        if (action == CAMPAIGN_EXPORT && campaign_creator_visible && !campaign_choose_publish
            && !campaign_confirm_delete && (!entry->draft_only || campaign_progress_count || campaign_progress_page)) {
            campaign_choose_export = TRUE;
            campaign_progress_page = 0;
            read_campaign_progress(entry);
            position_campaign_browser();
            return 0;
        }
        if (campaign_choose_export) {
            if (action == CAMPAIGN_BACK) {
                campaign_choose_export = FALSE;
                read_campaign_progress(entry);
                position_campaign_browser();
                return 0;
            }
            int slot;
            if (action == CAMPAIGN_NEW_GAME && !entry->draft_only) {
                slot = -1;
            } else if (action >= CAMPAIGN_LOAD_ROW && action < CAMPAIGN_LOAD_ROW + (int)campaign_progress_count) {
                slot = campaign_progress_rows[action - CAMPAIGN_LOAD_ROW].slot;
            } else {
                return 0;
            }
            WCHAR path[MAX_PATH];
            if (pick_campaign_exchange_path(path, ARRAYSIZE(path), TRUE)) {
                if (queue_campaign_export(entry, slot, path, TRUE)) return 4;
                campaign_browser_notice = "Could not open the selected campaign for export.";
            }
            return 0;
        }
        if (action == CAMPAIGN_DELETE && campaign_creator_visible && !campaign_choose_publish) {
            if (!campaign_confirm_delete) {
                campaign_confirm_delete = TRUE;
            } else {
                campaign_confirm_delete = FALSE;
                if (remove_campaign_from_catalog(entry)) {
                    campaign_browser_selected = -1;
                    read_campaign_page();
                    if (!campaign_browser_count && campaign_browser_page) {
                        --campaign_browser_page;
                        read_campaign_page();
                    }
                    campaign_browser_notice = "Campaign deleted from the catalog.";
                } else {
                    campaign_browser_notice = "Could not delete the campaign.";
                }
            }
            position_campaign_browser();
            return 0;
        }
        if (campaign_confirm_delete) {
            if (action == CAMPAIGN_BACK) {
                campaign_confirm_delete = FALSE;
                position_campaign_browser();
            }
            return 0;
        }
        if (action == CAMPAIGN_BACK) {
            campaign_browser_selected = -1;
            campaign_choose_publish = FALSE;
            position_campaign_browser();
            return 0;
        }
        if (action == CAMPAIGN_PUBLISH && campaign_creator_visible && campaign_progress_count) {
            campaign_choose_publish = !campaign_choose_publish;
            read_campaign_progress(entry);
            position_campaign_browser();
            return 0;
        }
        if (action == CAMPAIGN_NEW_GAME) {
            BOOL queued = campaign_creator_visible ? queue_campaign_draft(entry, -1)
                : TheocracyQueueCatalogStart(campaign_browser_root, entry->id);
            if (queued) return 4;
            campaign_browser_notice = "Could not open the revision. Check its game files.";
            return 0;
        }
        if (action >= CAMPAIGN_LOAD_ROW && action < CAMPAIGN_LOAD_ROW + (int)campaign_progress_count) {
            const CampaignProgressRow *row = &campaign_progress_rows[action - CAMPAIGN_LOAD_ROW];
            if (campaign_creator_visible && campaign_choose_publish) {
                if (queue_campaign_publication(entry, row->slot)) return 4;
                campaign_browser_notice = "The draft could not be staged for publication.";
                return 0;
            }
            BOOL queued = campaign_creator_visible ? queue_campaign_draft(entry, row->slot)
                : TheocracyQueueCatalogProgress(campaign_browser_root, entry->id, row->revision, row->slot);
            if (queued) return 4;
            campaign_browser_notice = "Could not open the save. Check the revision and its game files.";
            return 0;
        }
    }
    if (action == 11) { remove_campaign_gold(0, TRUE); return 0; }
    if (action == 15) { enter_campaign_start(27); return 0; }
    if (action == 16 || action == 18) { probe_positioned_archer(action == 16); return 0; }
    if (action == 8 || action == 9 || action == 10 || action == 17) {
        probe_starting_roster(action == 8 ? 0x19 : action == 9 ? 0 : 6, action == 17);
        return 0;
    }
#endif
    if (action == 6) {
        unsigned slot = (unsigned)(uintptr_t)screen;
        return slot < 32 && (campaign_disabled_missions & (1u << slot)) != 0;
    }
    if (action == 20) return (int)(uintptr_t)campaign_slot_alias(screen);
    if (action == 21) return (int)(uintptr_t)prepare_campaign_slot_write(screen);
    if (action == 22) {
        if (screen != custom_campaign_staged_save) return FALSE;
        BOOL failed = custom_campaign_publish_failed || custom_campaign_staged_save[0];
        if (custom_campaign_staged_save[0]) DeleteFileA(custom_campaign_staged_save);
        custom_campaign_staged_save[0] = '\0';
        custom_campaign_publish_failed = FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        if (campaign_editing) {
            snprintf(campaign_draft_save_notice, sizeof campaign_draft_save_notice,
                failed ? "Draft %u could not be saved" : "Draft %u saved", campaign_draft_slot);
            campaign_editor_notice = campaign_draft_save_notice;
        }
#endif
        return failed;
    }
    if (action == 4) {
        custom_campaign_active = custom_campaign_load_pending;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        campaign_editing = custom_campaign_load_pending && campaign_pending_draft;
        campaign_active_sources = campaign_pending_sources;
        if (!custom_campaign_load_pending || campaign_editing)
            campaign_active_sources.present = FALSE;
        campaign_open_player_start = custom_campaign_load_pending && campaign_pending_new_game;
        campaign_seed_starting_rosters = campaign_open_player_start;
        campaign_draft_invasion = custom_campaign_load_pending ? campaign_pending_invasion : (CampaignInvasion){0};
        campaign_active_invasion = campaign_editing ? (CampaignInvasion){0} : campaign_draft_invasion;
        campaign_schedule_invasion = campaign_open_player_start
            && (campaign_active_invasion.year || campaign_active_invasion.landfall_count);
        campaign_pending_new_game = FALSE;
        campaign_fresh_draft = campaign_editing && campaign_pending_fresh_draft;
        campaign_pending_fresh_draft = FALSE;
        campaign_fresh_reset = campaign_editing && campaign_pending_fresh_reset;
        if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
            FILE *trace = fopen("campaign-fresh-state.txt", "a");
            if (trace) {
                fprintf(trace, "load %d %d\n", campaign_editing, campaign_fresh_reset);
                fclose(trace);
            }
        }
        campaign_pending_fresh_reset = FALSE;
        campaign_publish_loading = campaign_editing && campaign_publication.staged_owned;
        campaign_hovered_province = campaign_selected_province = -1;
        campaign_right_click_province = -1;
        campaign_save_hover = campaign_save_pressed = campaign_save_requested = FALSE;
        campaign_tribes_hover = campaign_tribes_pressed = FALSE;
        campaign_requested_province = -1;
        campaign_road_start = -1;
        campaign_stockpile_confirmation = 0;
        campaign_next_player_tribe = -1;
        campaign_claim_tribe = -1;
        campaign_dialog_key = 0;
        campaign_pending_dialog_command = 0;
        campaign_dialog_province = NULL;
        campaign_editor_notice = NULL;
        campaign_province_notice = NULL;
        campaign_deposit_selection = 0;
        campaign_footprint_tool = NULL;
        campaign_unit_tool_active = FALSE;
        campaign_remove_tool_active = FALSE;
        campaign_building_selection = 0;
        campaign_unit_selection = 0;
        campaign_draft_missions = custom_campaign_pending_missions;
        campaign_draft_victory = campaign_pending_victory;
        memcpy(campaign_draft_starts, campaign_pending_starts, sizeof campaign_draft_starts);
        campaign_draft_excluded_tribes = campaign_pending_excluded_tribes;
        if (custom_campaign_load_pending)
            memcpy(campaign_active_starts, campaign_pending_starts, sizeof campaign_active_starts);
        else
            memset(campaign_active_starts, 0, sizeof campaign_active_starts);
        campaign_active_victory = custom_campaign_load_pending && !campaign_editing
            ? campaign_pending_victory : 0;
        campaign_victory_awarded = campaign_pending_victory_awarded;
#endif
        campaign_disabled_missions = custom_campaign_load_pending ? custom_campaign_pending_missions : 0;
        if (custom_campaign_load_pending)
            memcpy(custom_campaign_save_directory, custom_campaign_pending_save_directory,
                   sizeof custom_campaign_save_directory);
        else
            custom_campaign_save_directory[0] = '\0';
        if (custom_campaign_save_directory[0]) {
            for (int slot = 0; slot < 10; ++slot) {
                TheocracyCampaignSlotPath(slot, custom_campaign_slot_paths[slot], MAX_PATH);
            }
        }
        if (!custom_campaign_load_pending) return 0;
        custom_campaign_load_pending = FALSE;
        return (int)(uintptr_t)custom_campaign_load_path;
    }
    if (action == 12) { open_options(); return 0; }
    if (action == 3) { attach_options(screen); return 0; }
    if (action == 2) {
        if (shared->title_active) {
            shared->title_active = 0;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
            if (campaign_title_control_attached) {
                ((GameMethod)0x005511a0)(custom_campaigns_control);
                campaign_title_control_attached = FALSE;
            }
#endif
            ((GameMethod)0x005511a0)(options_control);
        }
        return 0;
    }
    if (action != 0) return 0;
    custom_campaign_active = FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    cancel_campaign_import();
    if (campaign_editing)
        set_campaign_mission_entry_dormant(FALSE);
    campaign_editing = FALSE;
    campaign_active_invasion = (CampaignInvasion){0};
    campaign_schedule_invasion = FALSE;
    campaign_open_player_start = FALSE;
    campaign_seed_starting_rosters = FALSE;
    campaign_active_victory = 0;
    memset(campaign_active_starts, 0, sizeof campaign_active_starts);
    campaign_victory_awarded = FALSE;
    campaign_publish_loading = FALSE;
    campaign_finish_placements(FALSE, FALSE);
    campaign_finish_building_removals(FALSE);
    campaign_finish_building_edits(FALSE, FALSE);
    campaign_discard_province_edits = FALSE;
    campaign_clear_units_province = NULL;
    campaign_apply_clear_units = FALSE;
    campaign_discard_publication(&campaign_publication);
#endif
    custom_campaign_save_directory[0] = '\0';
    campaign_disabled_missions = 0;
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    static const char custom_caption[] = "Custom Campaigns";
    probe_queue_catalog_selection();
    char probe_campaign[MAX_PATH];
    DWORD probe_length = GetEnvironmentVariableA("THEOCRACY_CAMPAIGN_PREVIEW_SAVE",
                                                probe_campaign, sizeof(probe_campaign));
    if (probe_length > 0 && probe_length < sizeof(probe_campaign)) {
        char disable_nine_hills[2];
        BOOL disabled = GetEnvironmentVariableA("THEOCRACY_CAMPAIGN_PREVIEW_DISABLE_NINE_HILLS",
                                                disable_nine_hills, sizeof(disable_nine_hills)) == 1
                        && disable_nine_hills[0] == '1';
        SetEnvironmentVariableA("THEOCRACY_CAMPAIGN_PREVIEW_SAVE", NULL);
        TheocracyQueueCampaignRevision(probe_campaign, disabled ? 1u << 1 : 0);
    }
    ((MeasureText)0x004ad680)(&size, font, custom_caption);
    GameRect campaign_bounds = {bounds.left, 321, size.x, bounds.height};
    register_button(screen, custom_campaigns_control, &campaign_bounds, font, custom_caption, 14);
    campaign_title_control_attached = TRUE;
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen("campaign-title-preview.txt", "w");
        if (trace) {
            fprintf(trace, "14 %ld %ld %ld %ld\n", campaign_bounds.left, campaign_bounds.top,
                    campaign_bounds.width, campaign_bounds.height);
            fclose(trace);
        }
    }
#endif
    shared->title_active = 1;
    return 0;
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

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
typedef GamePoint *(__cdecl *CampaignProjectPoint)(GamePoint *, const GamePoint *);

static const char *campaign_province_cursor(unsigned char *province, GamePoint *world,
                                            unsigned *owner) {
    typedef BOOL (__thiscall *PointInView)(void *, const GamePoint *);
    void *session = *(void **)0x00610664;
    void *viewport = *(void **)(province + 0x40daf);
    unsigned mode = *(const unsigned *)(province + 0x40b17);
    if (!session || !viewport || mode > 1
        || *(void **)0x00610428 != province + 8)
        return "Open Normal or Bird's Eye View to place objects";
    *owner = province[0x40a96];
    if (*owner >= 6 && *owner != CAMPAIGN_NEUTRAL)
        return "This province's owner is reserved by the campaign";
    GamePoint local;
    ((LocalPoint)0x0054f160)(viewport, &local);
    const GameRect *view = (const void *)((unsigned char *)viewport + 0x28);
    if (view->top + local.y < 30)
        return "Point below the province controls";
    if (!((PointInView)0x004dd360)(province, &local))
        return "Point inside the province map";
    if (!mode)
        map_viewport_point(viewport, &local);
    GamePoint camera;
    memcpy(&camera, province + 0x40da7, sizeof(camera));
    *world = (GamePoint){camera.x + local.x, camera.y + local.y};
    if (world->x < 0 || world->y < 0) return "Point inside the province map";
    if (mode == 1) {
        GamePoint normal, overview;
        memcpy(&normal, province + 8 + 0x4005f, sizeof normal);
        memcpy(&overview, province + 8 + 0x40067, sizeof overview);
        if (normal.x <= 0 || normal.y <= 0 || overview.x <= 0 || overview.y <= 0)
            return "Bird's Eye View is unavailable";
        world->x = (LONG)((int64_t)world->x * normal.x / overview.x);
        world->y = (LONG)((int64_t)world->y * normal.y / overview.y);
    }
    return NULL;
}

typedef struct CampaignBuildingRemoval {
    struct CampaignBuildingRemoval *next;
    unsigned char *province;
    unsigned char *building;
    unsigned short id;
} CampaignBuildingRemoval;

static CampaignBuildingRemoval *campaign_building_removals;
static unsigned short campaign_confirm_building;
static DWORD campaign_building_confirmation_time;

typedef struct CampaignBuildingUndo {
    struct CampaignBuildingUndo *next;
    unsigned char *province, *building;
    unsigned short id;
    BOOL created;
    unsigned goods[CAMPAIGN_STOCK_COUNT];
} CampaignBuildingUndo;

static CampaignBuildingUndo *campaign_building_undo;
static BOOL campaign_building_is_removable(const unsigned char *building, unsigned short id);

static void set_campaign_building_goods(void *building, const unsigned *goods) {
    typedef unsigned (__thiscall *ReadGoods)(void *, unsigned);
    typedef unsigned (__thiscall *ChangeGoods)(void *, unsigned, unsigned);
    ReadGoods read = (ReadGoods)0x00408580;
    ChangeGoods take = (ChangeGoods)0x0046b9f0;
    ChangeGoods add = (ChangeGoods)0x0046b990;
    unsigned before[CAMPAIGN_STOCK_COUNT];
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i) {
        before[i] = read(building, i);
        if (before[i] > goods[i]) take(building, i, before[i] - goods[i]);
    }
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i)
        if (before[i] < goods[i]) add(building, i, goods[i] - before[i]);
}

static BOOL campaign_finish_building_edits(BOOL returning, BOOL discard) {
    typedef void (__thiscall *RemoveBuilding)(void *, void *);
    void *const *registry = (void **)0x005fb4d0;
    BOOL ok = TRUE;
    while (campaign_building_undo) {
        CampaignBuildingUndo *entry = campaign_building_undo;
        if (returning && discard && entry->id < 0x2000 && registry[entry->id] == entry->building) {
            if (!entry->created) {
                set_campaign_building_goods(entry->building, entry->goods);
            } else if (campaign_building_is_removable(entry->building, entry->id)) {
                ((RemoveBuilding)0x00470cd0)(entry->province + 0x40b1b, entry->building);
            } else {
                ok = FALSE;
            }
        }
        campaign_building_undo = entry->next;
        HeapFree(GetProcessHeap(), 0, entry);
    }
    return ok;
}

static unsigned char *campaign_building_at(unsigned char *province, const GamePoint *world) {
    typedef unsigned char *(__thiscall *BuildingAtPoint)(void *, const GamePoint *);
    GamePoint tile;
    ((CampaignProjectPoint)0x004323f0)(&tile, world);
    return ((BuildingAtPoint)0x00470d60)(province + 0x40b1b, &tile);
}

static unsigned campaign_registered_building_type(const unsigned char *building) {
    const void *const *methods = *(const void *const *const *)building;
    return ((unsigned (__thiscall *)(const void *))methods[3])(building);
}

static const char *edit_campaign_building_stock(unsigned char *province) {
    typedef unsigned (__thiscall *ReadGoods)(void *, unsigned);
    typedef unsigned (__thiscall *StorageCapacity)(void *);
    GamePoint world;
    unsigned tribe;
    const char *error = campaign_province_cursor(province, &world, &tribe);
    if (error) return error;
    unsigned char *building = campaign_building_at(province, &world);
    if (!building) return "Point at a building footprint";
    unsigned short owner;
    memcpy(&owner, building + 0x3a, sizeof(owner));
    if (owner != tribe) return "Select a building owned by the player tribe";
    CampaignStock stock = {.capacity = ((StorageCapacity)0x00470720)(building)};
    if (!stock.capacity) return "This building has no storage";
    ReadGoods read = (ReadGoods)0x00408580;
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i)
        stock.goods[i] = read(building, i);
    CampaignStock original = stock;
    if (prompt_campaign_stock(&stock) != IDOK
        || !memcmp(stock.goods, original.goods, sizeof(stock.goods))) return "Starting stockpile unchanged";
    CampaignBuildingUndo *entry = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*entry));
    if (!entry) return "Could not record stockpile change";
    entry->next = campaign_building_undo;
    entry->province = province;
    entry->building = building;
    memcpy(&entry->id, building + 0x17, sizeof(entry->id));
    memcpy(entry->goods, original.goods, sizeof(entry->goods));
    campaign_building_undo = entry;
    set_campaign_building_goods(building, stock.goods);
    return "Starting stockpile updated";
}

static BOOL campaign_building_is_removable(const unsigned char *building, unsigned short id) {
    typedef unsigned (__thiscall *CountReferences)(void *, unsigned);
    unsigned slots;
    void **workers;
    unsigned short occupants;
    memcpy(&slots, building + 0x86, sizeof(slots));
    memcpy(&workers, building + 0x8a, sizeof(workers));
    memcpy(&occupants, building + 0xa2, sizeof(occupants));
    if (occupants || slots > 256 || (slots && !workers)
        || ((CountReferences)0x00470830)((void *)0x005fb4d0, id))
        return FALSE;
    for (unsigned i = 0; i < slots; ++i)
        if (workers[i]) return FALSE;
    return TRUE;
}

static BOOL campaign_editor_can_remove_building(const unsigned char *building, unsigned tribe,
                                                unsigned short *id) {
    unsigned vtable, flags;
    unsigned short owner;
    memcpy(&vtable, building, sizeof vtable);
    memcpy(&flags, building + 0xc, sizeof flags);
    memcpy(id, building + 0x17, sizeof *id);
    memcpy(&owner, building + 0x3a, sizeof owner);
    // Scripts can keep separate handles to protected structures.
    unsigned type = campaign_registered_building_type(building);
    BOOL neutral_deposit = owner == 10 && (type == 3 || type == 14 || type == 15);
    return *id && *id < 0x2000 && (owner == tribe || neutral_deposit) && !(flags & 2)
        && (vtable == 0x00581720 || vtable == 0x00583c7c || vtable == 0x0058238c
            || vtable == 0x00581a44 || vtable == 0x005811d8 || vtable == 0x00584600);
}

static void campaign_finish_building_removals(BOOL apply) {
    typedef void (__thiscall *RemoveBuilding)(void *, void *);
    void *const *registry = (void **)0x005fb4d0;
    unsigned removed = 0, skipped = 0;
    while (campaign_building_removals) {
        CampaignBuildingRemoval *entry = campaign_building_removals;
        unsigned char *building = entry->building;
        if (apply && registry[entry->id] == building
            && *(void **)(building + 0x36) == entry->province
            && campaign_building_is_removable(building, entry->id)) {
            ((RemoveBuilding)0x00470cd0)(entry->province + 0x40b1b, building);
            ++removed;
        } else {
            ++skipped;
        }
        campaign_building_removals = entry->next;
        HeapFree(GetProcessHeap(), 0, entry);
    }
    if (apply && (removed || skipped)) {
        campaign_editor_notice = skipped ? "A queued building could not be removed"
                                         : "Queued buildings removed";
    }
    campaign_confirm_building = 0;
}

static const char *campaign_queue_building_removal(unsigned char *province) {
    GamePoint world;
    unsigned tribe;
    const char *error = campaign_province_cursor(province, &world, &tribe);
    if (error) return error;
    unsigned char *building = campaign_building_at(province, &world);
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen("campaign-building-remove-target.txt", "w");
        if (trace) {
            unsigned short id = 0;
            if (building) memcpy(&id, building + 0x17, sizeof(id));
            fprintf(trace, "%u\n", id);
            fclose(trace);
        }
    }
    if (!building) return "Point at a building footprint";
    unsigned short id;
    if (!campaign_editor_can_remove_building(building, tribe, &id))
        return "This building is protected";
    if (!campaign_building_is_removable(building, id))
        return "Building has workers or references";
    for (CampaignBuildingRemoval *entry = campaign_building_removals; entry; entry = entry->next)
        if (entry->id == id) return "Already queued for removal";
    DWORD now = GetTickCount();
    if (campaign_confirm_building != id || now - campaign_building_confirmation_time >= 4000) {
        campaign_confirm_building = id;
        campaign_building_confirmation_time = now;
        return "Click this object again to confirm removal";
    }
    CampaignBuildingRemoval *entry = HeapAlloc(GetProcessHeap(), 0, sizeof(*entry));
    if (!entry) return "Could not queue building removal";
    *entry = (CampaignBuildingRemoval){campaign_building_removals, province, building, id};
    campaign_building_removals = entry;
    campaign_confirm_building = 0;
    return "Removal queued for return to Realm";
}

typedef void (__thiscall *CampaignBindBuilding)(void *, void *);
typedef void (__thiscall *CampaignDestroyBuilding)(void *, unsigned);

static const char *prepare_campaign_building(unsigned char *province, const CampaignBuildingTool *tool,
                                             GamePoint world, const GamePoint *tile, unsigned tribe,
                                             unsigned char **candidate,
                                             BOOL *allowed, BOOL trace_site) {
    typedef void *(__thiscall *CreateBuilding)(void *, const GamePoint *, unsigned);
    typedef unsigned char (__thiscall *BuildingAllowed)(void *);
    typedef unsigned char (__thiscall *PointInGrid)(void *, const GamePoint *);
    typedef GameRect *(__thiscall *BuildingBounds)(void *, GameRect *);
    typedef GamePoint *(__cdecl *BuildingOrigin)(GamePoint *, const GamePoint *, const GamePoint *);
    GamePoint origin = {-1, -1};
    if (tile && !((PointInGrid)0x00431600)(province + 8 + 0x40090, tile))
        return "Point inside the province map";
    /* Start detached, as the stock construction preview does. The
       deposit factories initialize their own reserves and counters. */
    void *const *descriptors = (void **)0x005b7ca8;
    void *descriptor = descriptors[tool->type];
    if (!descriptor) return "Building template unavailable";
    void **factory = *(void ***)descriptor;
    unsigned char *building = ((CreateBuilding)factory[2])(descriptor, &origin, tribe);
    if (!building) return "Could not create building";
    ((CampaignBindBuilding)0x00469a10)(building, province);
    void **methods = *(void ***)building;
    if (tile) {
        origin = *tile;
    } else {
        GameRect sprite;
        GameRect *bounds = ((BuildingBounds)0x00469c80)(building, &sprite);
        world.y -= (unsigned)bounds->height / 2;
        if (world.y < 0) {
            ((CampaignDestroyBuilding)methods[0])(building, 1);
            return "Point inside the province map";
        }
        ((BuildingOrigin)0x00417bd0)(&origin, (const GamePoint *)(province + 8 + 0x4005f), &world);
    }
    memcpy(building + 0x8e, &origin, sizeof(origin));
    unsigned *warning = (unsigned *)0x0060b4d0;
    unsigned previous_warning = *warning;
    *allowed = ((BuildingAllowed)methods[5])(building);
    if (trace_site && GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen(tool->sites_trace, "a");
        if (trace) {
            GameRect footprint;
            ((BuildingBounds)0x00469c80)(building, &footprint);
            GamePoint limits;
            memcpy(&limits, province + 8 + 0x40047, sizeof(limits));
            fprintf(trace, "%ld %ld %d %u from %ld %ld bounds %ld %ld %ld %ld map %ld %ld\n",
                    origin.x, origin.y, *allowed, *warning, world.x, world.y,
                    footprint.left, footprint.top, footprint.width, footprint.height, limits.x, limits.y);
            fclose(trace);
        }
    }
#ifdef THEOCRACY_CAMPAIGN_FOOTPRINT_TRACE
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_FOOTPRINT", NULL, 0)) {
        FILE *trace = fopen("campaign-footprint.txt", "a");
        if (trace) {
            fprintf(trace, "%c %u %ld %ld %ld %ld %d %d %d %d\n", trace_site ? 'P' : 'V', tool->type,
                    world.x, world.y, origin.x, origin.y, *allowed,
                    zoom_distance, zoom_width, zoom_view_width);
            fclose(trace);
        }
    }
#endif
    *warning = previous_warning;
    *candidate = building;
    return NULL;
}

/* A detached template has a registry ID but no map footprint or references.
   The native save loader uses the same registry setter for an existing ID. */
static BOOL campaign_retain_detached_building_id(unsigned char *building, unsigned desired) {
    if (!desired) return TRUE;
    void *registry = (void *)0x005fb4d0;
    void *const *slots = registry;
    unsigned short current;
    memcpy(&current, building + 0x17, sizeof current);
    if (desired > FULL_BUILDING_ID_LIMIT || !current || current > FULL_BUILDING_ID_LIMIT
        || slots[current] != building) return FALSE;
    if (current == desired) return TRUE;
    typedef unsigned (__thiscall *BuildingReferences)(void *, unsigned);
    BuildingReferences references = (BuildingReferences)0x00470830;
    if (slots[desired] || references(registry, desired) || references(registry, current)) return FALSE;
    ((void (__thiscall *)(void *, unsigned))0x00470810)(registry, current);
    ((void (__thiscall *)(void *, void *, unsigned))0x00469350)(registry, building, desired);
    unsigned short retained = (unsigned short)desired;
    memcpy(building + 0x17, &retained, sizeof retained);
    return TRUE;
}

static const char *campaign_place_building_with_id(unsigned char *province, const CampaignBuildingTool *tool,
                                                    GamePoint world, const GamePoint *tile,
                                                    unsigned tribe, unsigned trainee, unsigned desired_id) {
    unsigned char *building;
    BOOL allowed;
    const char *error = prepare_campaign_building(province, tool, world, tile, tribe, &building, &allowed, TRUE);
    if (error) return error;
    void **methods = *(void ***)building;
    if (!allowed) {
        ((CampaignDestroyBuilding)methods[0])(building, 1);
        return "That site cannot hold this building";
    }
    if (!campaign_retain_detached_building_id(building, desired_id)) {
        ((CampaignDestroyBuilding)methods[0])(building, 1);
        return "Building ID is already in use";
    }
    if (tool->type == 9) {
        unsigned duration;
        if (trainee != 1 && trainee != 6 && trainee != 26) {
            ((CampaignDestroyBuilding)methods[0])(building, 1);
            return "This barracks cannot train that unit";
        }
        memcpy(&duration, building + 0x16a + 4 * trainee, sizeof duration);
        if (!duration) {
            ((CampaignDestroyBuilding)methods[0])(building, 1);
            return "This barracks cannot train that unit";
        }
        ((SetValue)methods[0xd4 / 4])(building, trainee);
    }
    CampaignBuildingUndo *undo = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*undo));
    if (!undo) {
        ((CampaignDestroyBuilding)methods[0])(building, 1);
        return "Could not record building placement";
    }
    ((CampaignBindBuilding)0x00470be0)(province + 0x40b1b, building);
    // Authored scenery uses the finished-building branch of native placement.
    building[0x10] = 1;
    ((GameMethod)0x0046c640)(building);
    if (!building[0x16]) {
        ((CampaignBindBuilding)0x00470cd0)(province + 0x40b1b, building);
        HeapFree(GetProcessHeap(), 0, undo);
        return "Building could not occupy its footprint";
    }
    undo->next = campaign_building_undo;
    undo->province = province;
    undo->building = building;
    undo->created = TRUE;
    memcpy(&undo->id, building + 0x17, sizeof(undo->id));
    campaign_building_undo = undo;
    if (GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        FILE *trace = fopen(tool->placement_trace, "w");
        if (trace) {
            unsigned short id;
            GamePoint origin;
            memcpy(&id, building + 0x17, sizeof(id));
            memcpy(&origin, building + 0x8e, sizeof(origin));
            fprintf(trace, "%ld %ld %u %u\n", origin.x, origin.y, id, building[0x16]);
            fclose(trace);
        }
    }
    return tool->placed;
}

static const char *campaign_place_building_at(unsigned char *province, const CampaignBuildingTool *tool,
                                              GamePoint world, const GamePoint *tile,
                                              unsigned tribe, unsigned trainee) {
    return campaign_place_building_with_id(province, tool, world, tile, tribe, trainee, 0);
}

static const char *campaign_place_building(unsigned char *province, const CampaignBuildingTool *tool) {
    GamePoint world;
    unsigned tribe;
    const char *error = campaign_province_cursor(province, &world, &tribe);
    if (error) return error;
    return campaign_place_building_at(province, tool, world, NULL, tribe,
                                      campaign_barracks_types[campaign_barracks_selection]);
}

static unsigned campaign_roster_category(const unsigned char *province, unsigned owner, unsigned category) {
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    const unsigned char *roster = province + 0x40b7f + 0x30 * owner;
    unsigned count = 0;
    for (unsigned list = 0; list < 2; ++list) {
        for (const unsigned char *unit = first((void *)(roster + 0x18 * list));
             unit; unit = next((void *)unit))
            if (unit[0xaf] == category) ++count;
    }
    return count;
}

static BOOL campaign_unit_tile(unsigned char *province, const GamePoint *point) {
    typedef unsigned char (__thiscall *PointInGrid)(void *, const GamePoint *);
    typedef void (__thiscall *EntityAtPoint)(void *, unsigned short *, const GamePoint *);
    typedef void *(__thiscall *AuxiliaryCell)(void *, const GamePoint *);
    typedef BOOL (__thiscall *CellAllowsPlacement)(void *);
    void *grid = province + 8 + 0x40090;
    if (!((PointInGrid)0x00431600)(grid, point)) return FALSE;
    unsigned short entity = 0;
    if (*(void **)((unsigned char *)grid + 8))
        ((EntityAtPoint)0x00431590)(grid, &entity, point);
    if (entity) return FALSE;
    GamePoint terrain;
    if (!*(void **)(province + 0x40043)) return FALSE;
    ((CampaignProjectPoint)0x00432550)(&terrain, point);
    void *cell = ((AuxiliaryCell)0x00417d50)(province + 8, &terrain);
    return cell && ((CellAllowsPlacement)0x004354a0)(cell);
}

static BOOL campaign_roster_occupies(const unsigned char *province, const GamePoint *tile) {
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    for (unsigned owner = 0; owner < 11; ++owner) {
        const unsigned char *roster = province + 0x40b7f + 0x30 * owner;
        for (unsigned list = 0; list < 2; ++list) {
            for (const unsigned char *unit = first((void *)(roster + 0x18 * list));
                 unit; unit = next((void *)unit)) {
                GamePoint position;
                memcpy(&position, unit + 0x12a, sizeof position);
                if (position.x == tile->x && position.y == tile->y) return TRUE;
            }
        }
    }
    return FALSE;
}

static BOOL campaign_available_unit_tile(unsigned char *province, const GamePoint *point) {
    return campaign_unit_tile(province, point) && !campaign_roster_occupies(province, point);
}

static BOOL campaign_available_unit_site(unsigned char *province, const GamePoint *world, GamePoint *point) {
    ((CampaignProjectPoint)0x00432430)(point, world);
    return campaign_available_unit_tile(province, point);
}

static BOOL provision_campaign_province(unsigned char *province, unsigned owner) {
    enum { SLAVE = 25, ARCHER = 6, MIN_SLAVES = 5, NEUTRAL_ARCHERS = 3 };
    typedef void *(__thiscall *CreateUnit)(void *, const GamePoint *, unsigned, unsigned);
    typedef void (__thiscall *DeleteUnit)(void *, unsigned);
    if (owner >= 6 && owner != CAMPAIGN_NEUTRAL) return FALSE;
    unsigned slaves = campaign_roster_category(province, owner, SLAVE);
    unsigned archers = owner == CAMPAIGN_NEUTRAL ? campaign_roster_category(province, owner, ARCHER) : NEUTRAL_ARCHERS;
    if (slaves >= MIN_SLAVES && archers >= NEUTRAL_ARCHERS) return TRUE;
    if (!campaign_starter_map_hook_ready) return FALSE;
    const GamePoint pending = {-1, -1};
    void *created[MIN_SLAVES + NEUTRAL_ARCHERS];
    unsigned count = 0;
    while (slaves < MIN_SLAVES || archers < NEUTRAL_ARCHERS) {
        unsigned type = slaves < MIN_SLAVES ? SLAVE : ARCHER;
        void *unit = ((CreateUnit)0x004d3fd0)(province, &pending, type, owner);
        if (!unit) {
            while (count) {
                void *previous = created[--count];
                ((GameMethod)0x004a5800)(previous);
                ((DeleteUnit)(*(void ***)previous)[0])(previous, 1);
            }
            return FALSE;
        }
        created[count++] = unit;
        if (type == SLAVE) ++slaves;
        else ++archers;
    }
    return TRUE;
}

static void position_campaign_starters(unsigned char *province) {
    typedef void (__thiscall *SetPosition)(void *, const GamePoint *);
    if (!custom_campaign_active || !*(void **)(province + 0x40043)) return;
    unsigned owner = province[0x40a96];
    if (owner >= 6 && owner != CAMPAIGN_NEUTRAL) return;
    const unsigned char *const *provinces = campaign_provinces();
    if (!provinces) return;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id)
        if (provinces[id] == province && (prophecy_mission_slots[id]
            & ~(campaign_editing ? campaign_draft_missions : campaign_disabled_missions))) return;

    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    unsigned char *waiting[8];
    unsigned count = 0;
    unsigned char *roster = province + 0x40b7f + 0x30 * owner;
    for (unsigned list = 0; list < 2; ++list) {
        for (unsigned char *unit = first(roster + 0x18 * list); unit && count < ARRAYSIZE(waiting);
             unit = next(unit)) {
            if (unit[0xaf] != 25 && (owner != CAMPAIGN_NEUTRAL || unit[0xaf] != 6)) continue;
            GamePoint position;
            memcpy(&position, unit + 0x12a, sizeof position);
            if (position.x == -1 && position.y == -1) waiting[count++] = unit;
        }
    }
    if (!count) return;
    GamePoint dimensions, center;
    memcpy(&dimensions, province + 8 + 0x40047, sizeof dimensions);
    GamePoint mid = {dimensions.x / 2, dimensions.y / 2};
    ((CampaignProjectPoint)0x00432430)(&center, &mid);
    for (LONG radius = 0; radius <= 52; radius += 2) {
        for (LONG dy = -radius; dy <= radius; dy += 2) {
            for (LONG dx = -radius; dx <= radius; dx += 2) {
                if (labs(dx) != radius && labs(dy) != radius) continue;
                GamePoint tile = {center.x + dx, center.y + dy};
                if (!campaign_unit_tile(province, &tile) || campaign_roster_occupies(province, &tile)) continue;
                ((SetPosition)0x004127d0)(waiting[--count], &tile);
                if (!count) return;
            }
        }
    }
}

static const char *campaign_place_unit_at(unsigned char *province, const CampaignUnitTool *tool,
                                          GamePoint point, unsigned tribe) {
    typedef void (__thiscall *EntityAtPoint)(void *, unsigned short *, const GamePoint *);
    typedef void *(__thiscall *CreateUnit)(void *, const GamePoint *, unsigned, unsigned);
    if (tribe >= 6 && tribe != CAMPAIGN_NEUTRAL) return "Choose a playable or neutral province";
    void *grid = province + 8 + 0x40090;
    unsigned short entity = 0;
    if (!campaign_available_unit_tile(province, &point))
        return "That tile cannot hold a unit";
    CampaignPlacement *placement = HeapAlloc(GetProcessHeap(), 0, sizeof(*placement));
    if (!placement) return "Could not allocate a draft placement";
    unsigned char *unit = ((CreateUnit)0x004d3fd0)(province, &point, tool->type, tribe);
    if (!unit) {
        HeapFree(GetProcessHeap(), 0, placement);
        return "Could not place unit";
    }
    *placement = (CampaignPlacement){.next = campaign_placements, .province = province,
        .unit = unit, .point = point};
    memcpy(&placement->id, unit + 0x94, sizeof(placement->id));
    campaign_placements = placement;
    if (unit && GetEnvironmentVariableA("THEOCRACY_PREVIEW_TRACE_BROWSER", NULL, 0)) {
        ((EntityAtPoint)0x00431590)(grid, &entity, &point);
        FILE *trace = fopen("campaign-placement-state.txt", "w");
        if (trace) {
            fprintf(trace, "%ld %ld %u\n", point.x, point.y, entity);
            fclose(trace);
        }
    }
    return tool->placed;
}

static const char *campaign_place_unit(unsigned char *province, const CampaignUnitTool *tool) {
    GamePoint world, point;
    unsigned tribe;
    const char *error = campaign_province_cursor(province, &world, &tribe);
    if (error) return error;
    ((CampaignProjectPoint)0x00432430)(&point, &world);
    return campaign_place_unit_at(province, tool, point, tribe);
}
#include "CampaignImportReplay.h"
#include "CampaignExportReplay.h"
#endif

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

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static void draw_campaign_building_preview(void *building, ProvinceSurface *surface,
                                           const void *viewport, const GamePoint *origin) {
    typedef void (__thiscall *DrawPreview)(void *, ProvinceSurface *, const GameRect *, const GamePoint *);
    if (building && viewport)
        ((DrawPreview)0x0046a410)(building, surface,
            (const GameRect *)((const unsigned char *)viewport + 0x28), origin);
}
#endif

static GameRect clip_wide_normal_world(unsigned char *province, GameRect viewport, GamePoint *camera) {
    GamePoint extent;
    unsigned short scale[2];
    memcpy(&extent, province + 0x4004f, sizeof extent);
    memcpy(scale, province + 0x40067, sizeof scale);
    if (extent.x <= 0 || extent.y <= 0) return viewport;
    BOOL border = province[0x40e5f] != 0;
    LONG left = border ? (unsigned short)(scale[0] * 16) : 0;
    LONG top = (unsigned short)(scale[1] * (border ? 16 : 2));
    if (left >= extent.x / 2) left = 0;
    if (top >= extent.y / 2) top = 0;
    LONG right = extent.x - left, bottom = extent.y - top;
    viewport.width = min(viewport.width, right - left);
    viewport.height = min(viewport.height, bottom - top);
    camera->x = max(left, min(camera->x, right - viewport.width));
    camera->y = max(top, min(camera->y, bottom - viewport.height));
    return viewport;
}

static void clear_uncovered_province(ProvinceSurface *surface, GameRect view, GameRect drawn) {
    for (LONG y = 0; y < view.height; ++y) {
        LONG start = y < drawn.height ? drawn.width : 0;
        if (start >= view.width) continue;
        unsigned short *row = (void *)((unsigned char *)surface->pixels + (view.top + y) * surface->pitch);
        memset(row + view.left + start, 0, (view.width - start) * sizeof *row);
    }
}

static void draw_zoomed_province(
        void *province, ProvinceSurface *surface, const GamePoint *origin, void *building_preview) {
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
    BOOL wide = surface->width > PROVINCE_STOCK_WIDTH;
    GamePoint *camera = (GamePoint *)(state + 0x40da7);
    if (wide) clip_wide_normal_world(state, original, camera);
    if (zoom_distance == 100) {
        if (wide) {
            *rect = clip_wide_normal_world(state, original, camera);
            clear_uncovered_province(surface, original, *rect);
        }
        draw(province, surface, origin);
        if (surface->width > PROVINCE_STOCK_WIDTH)
            refresh_wide_province_hud(viewport, surface);
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
        draw_campaign_building_preview(building_preview, surface, viewport, origin);
#endif
        *rect = original;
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
    const GamePoint original_camera = *camera;
    zoom_left = (original.width - width) / 2;
    zoom_top = (original.height - height) / 2;
    rect->width = width;
    rect->height = height;
    camera->x += zoom_left;
    camera->y += zoom_top;
    if (wide) {
        *rect = clip_wide_normal_world(state, *rect, camera);
        zoom_left = camera->x - original_camera.x;
        zoom_top = camera->y - original_camera.y;
    }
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
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    draw_campaign_building_preview(building_preview, surface, viewport, origin);
#endif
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

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static void draw_campaign_footprint(unsigned char *province, ProvinceSurface *surface,
                                    const unsigned char *building, BOOL allowed) {
    typedef GamePoint *(__cdecl *ProjectTile)(GamePoint *, const GamePoint *, const GamePoint *);
    if (!building || surface->format != 5 || !surface->pixels)
        return;
    GamePoint anchor, pitch, camera;
    unsigned cols, rows;
    memcpy(&anchor, building + 0x8e, sizeof anchor);
    memcpy(&cols, building + 0x96, sizeof cols);
    memcpy(&rows, building + 0x9a, sizeof rows);
    const unsigned char *mask = *(const void **)(building + 0x56);
    if (!mask || !cols || !rows || cols > 16 || rows > 16)
        return;
    BOOL overview = *(const unsigned *)(province + 0x40b17) == 1;
    memcpy(&pitch, province + 8 + (overview ? 0x40067 : 0x4005f), sizeof pitch);
    memcpy(&camera, province + 0x40da7, sizeof(camera));
    const void *viewport = *(const void **)(province + 0x40daf);
    GameRect clip;
    memcpy(&clip, (const unsigned char *)viewport + 0x28, sizeof(clip));
    if (pitch.x > 0 && pitch.y > 0
        && clip.left >= 0 && clip.top >= 0 && clip.width > 0 && clip.height > 0
        && clip.width <= surface->width - clip.left && clip.height <= surface->height - clip.top) {
        unsigned short color = allowed ? 0x67e8 : 0xf9c6;
        BOOL zoomed = viewport == zoom_viewport && zoom_width && zoom_height;
        int width = zoomed ? zoom_width : clip.width;
        int height = zoomed ? zoom_height : clip.height;
        int radius_x = (pitch.x / 2 - 2) * clip.width / width;
        int radius_y = (pitch.y / 4 - 1) * clip.height / height;
        for (unsigned row = 0; row < rows; ++row) {
            for (unsigned column = 0; column < cols; ++column) {
                if (!mask[row * cols + column]) continue;
                LONG tile_y = anchor.y + row + column;
                GamePoint tile = {anchor.x + (LONG)column + (anchor.y >> 1) - (tile_y >> 1), tile_y};
                GamePoint pixel;
                ((ProjectTile)0x00417b90)(&pixel, &pitch, &tile);
                int cx = (pixel.x - camera.x - (zoomed ? zoom_left : 0)) * clip.width / width;
                int cy = (pixel.y - camera.y - (zoomed ? zoom_top : 0)) * clip.height / height;
                for (int dy = -radius_y; radius_y > 0 && dy <= radius_y; ++dy) {
                    int y = cy + dy;
                    if (y < 0 || y >= clip.height) continue;
                    int span = radius_x * (radius_y - abs(dy)) / radius_y;
                    unsigned short *line = (void *)((unsigned char *)surface->pixels
                        + (clip.top + y) * surface->pitch);
                    for (int x = cx - span; x <= cx + span; ++x) {
                        if (x >= 0 && x < clip.width)
                            line[clip.left + x] = blend_rgb565(line[clip.left + x], color, 16);
                    }
                }
            }
        }
    }
}
#endif

typedef struct {
    unsigned short flags;
    unsigned char neighbors;
} ProvinceFogCell;

static ProvinceFogCell *province_fog_snapshot;
static size_t province_fog_capacity;

static unsigned char *reveal_peaceful_province_frame(unsigned char *province, size_t *count) {
    const unsigned char *session = *(const void **)0x00610664;
    if (!session || province != *(void **)0x006a42a8 || !realm_stock_prophecy()
        || *(const unsigned *)(province + 0x40b17) > 1
        || province[0x40a3b] || province[0x40a87] || province[0x40e5e]
        || province[0x40a96] != ((RealmPlayerFaction)0x004348b0)(session))
        return NULL;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (campaign_editing) return NULL;
#endif
    const unsigned char *terrain = province + 8;
    if (*(const void **)0x00610428 != terrain) return NULL;
    unsigned char *cells;
    GamePoint dimensions;
    memcpy(&cells, terrain + 0x4003b, sizeof cells);
    memcpy(&dimensions, terrain + 0x4003f, sizeof dimensions);
    if (!cells || dimensions.x <= 0 || dimensions.x > 4096
        || dimensions.y <= 4 || dimensions.y > 4096) return NULL;

    // Match the stock reveal routine's staggered interior tile range.
    const size_t row_pair = 2u * dimensions.x + 1;
    const size_t length = (size_t)dimensions.x * dimensions.y + dimensions.y / 2 - 2 * row_pair;
    if (length > province_fog_capacity) {
        HANDLE heap = GetProcessHeap();
        void *snapshot = province_fog_snapshot
            ? HeapReAlloc(heap, 0, province_fog_snapshot, length * sizeof(*province_fog_snapshot))
            : HeapAlloc(heap, 0, length * sizeof(*province_fog_snapshot));
        if (!snapshot) return NULL;
        province_fog_snapshot = snapshot;
        province_fog_capacity = length;
    }
    cells += 15 * row_pair;
    for (size_t i = 0; i < length; ++i) {
        unsigned char *cell = cells + 15 * i;
        unsigned short flags;
        memcpy(&flags, cell + 4, sizeof flags);
        province_fog_snapshot[i] = (ProvinceFogCell){flags, cell[14]};
        const unsigned short visible = flags | 0x8000 | ((flags & 0x1fff) == 0);
        memcpy(cell + 4, &visible, sizeof visible);
        cell[14] = 0xff;
    }
    *count = length;
    return cells;
}

static void restore_province_fog_frame(unsigned char *cells, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        unsigned char *cell = cells + 15 * i;
        memcpy(cell + 4, &province_fog_snapshot[i].flags, sizeof province_fog_snapshot[i].flags);
        cell[14] = province_fog_snapshot[i].neighbors;
    }
}

__declspec(dllexport) void __cdecl TheocracyZoomDraw(
        void *province, ProvinceSurface *surface, const GamePoint *origin) {
    unsigned char *building_preview = NULL;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    BOOL allowed = FALSE;
    if (campaign_editing && campaign_footprint_tool && province == *(void **)0x006a42a8) {
        const void *engine = *(const void **)0x006c030c;
        GamePoint world;
        unsigned owner;
        if (engine && !has_modal(engine) && !campaign_province_cursor(province, &world, &owner))
            prepare_campaign_building(province, campaign_footprint_tool,
                world, NULL, owner, &building_preview, &allowed, FALSE);
    }
#endif
    size_t revealed_count = 0;
    unsigned char *revealed = reveal_peaceful_province_frame(province, &revealed_count);
    draw_zoomed_province(province, surface, origin, building_preview);
    // Restore the simulation's actual sight and exploration before input,
    // updates or saves can observe the rendering override.
    if (revealed) restore_province_fog_frame(revealed, revealed_count);
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (building_preview) {
        if (surface)
            draw_campaign_footprint(province, surface, building_preview, allowed);
        ((CampaignDestroyBuilding)(*(void ***)building_preview)[0])(building_preview, 1);
    }
    if (campaign_placements && province == *(void **)0x006a42a8)
        campaign_check_placements(province);
    if (campaign_editing && province == *(void **)0x006a42a8 && surface && origin
        && surface->vtable == 0x005898e8
        && surface->width >= origin->x + 354 && surface->height >= origin->y + 131) {
        const unsigned char *state = province;
        BOOL placement_view = *(const unsigned *)(state + 0x40b17) <= 1;
        GameRect clip = {0, 0, surface->width, surface->height};
        GameRect banner = {origin->x + 34, origin->y + 54, 320, 77};
        draw_prophecy_panel(surface, banner, &clip, FALSE);
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88,
            campaign_province_notice ? campaign_province_notice :
                (campaign_footprint_tool ? campaign_footprint_tool->selected :
                 state[0x40a96] == CAMPAIGN_NEUTRAL ? "Neutral province editor" : "Province editor"),
            banner.left + 5, banner.top + 6, &clip, 0);
        const unsigned commands[] = {VK_F4, VK_F11, VK_F7, VK_F12, VK_F8, VK_F10, VK_F6, VK_F9, VK_F5, VK_BACK,
                                     CAMPAIGN_CLEAR_UNITS_COMMAND};
        char keys[ARRAYSIZE(commands)][20], line[135];
        for (unsigned i = 0; i < ARRAYSIZE(commands); ++i)
            campaign_binding_caption(CAMPAIGN_PROVINCE, commands[i], keys[i], sizeof keys[i]);
        if (!placement_view)
            snprintf(line, sizeof line, "Use Normal or Bird's Eye View to place objects");
        else if (campaign_remove_tool_active)
            snprintf(line, sizeof line, "Left-click an object to remove it");
        else if (campaign_footprint_tool)
            snprintf(line, sizeof line, "%s   %s to change %s",
                building_preview ? (allowed ? "Left-click to place" : "Cannot place here") : "Point at a map tile",
                campaign_footprint_tool == &campaign_building_tools[campaign_building_selection]
                    ? keys[0] : keys[4],
                campaign_footprint_tool == &campaign_building_tools[campaign_building_selection]
                    ? "building" : "deposit");
        else if (campaign_unit_tool_active) {
            GamePoint world, point;
            unsigned owner;
            const char *hint = campaign_province_cursor(province, &world, &owner)
                ? "Point at a free land tile"
                : campaign_available_unit_site(province, &world, &point)
                    ? "Left-click to place" : "Cannot place a unit here";
            snprintf(line, sizeof line, "%s   %s to change unit", hint, keys[2]);
        } else
            snprintf(line, sizeof line, "%s Choose building   %s Choose deposit", keys[0], keys[4]);
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88, line,
            banner.left + 5, banner.top + 23, &clip, 0);
        snprintf(line, sizeof line, "%s Building   %s/%s Unit   %s Deposit   %s Stock",
            keys[0], keys[2], keys[3], keys[4], keys[6]);
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88, line,
            banner.left + 5, banner.top + 39, &clip, 0);
        snprintf(line, sizeof line, "%s Remove   %s Clear units   %s Apply   %s Cancel",
                 keys[7], keys[10], keys[8], keys[9]);
        ((GameDrawText)0x0054c750)(surface, (void *)0x00612a88, line,
            banner.left + 5, banner.top + 55, &clip, 0);
    }
#endif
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
