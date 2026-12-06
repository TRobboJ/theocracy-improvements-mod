#ifndef THEOCRACY_REALM_WIDE_H
#define THEOCRACY_REALM_WIDE_H

enum { REALM_MAP_HEIGHT = 546, REALM_CLOCK_X = 256, REALM_RIGHT_X = 513 };
static int realm_wide_width;
static unsigned char realm_top_art[0x48] __attribute__((aligned(4)));
static unsigned char realm_bottom_art[0x48] __attribute__((aligned(4)));
static char realm_art_paths[2][80];
static unsigned short *realm_gutters;
static int realm_art_width;

static BOOL realm_stock_prophecy(void) {
    const unsigned char *session = *(const void **)0x00610664;
    const unsigned *scenario = session ? *(const unsigned **)(session + 0x45) : NULL;
    return scenario && *scenario == 0x00586578;
}

static BOOL realm_patch(void *address, const void *data, size_t size) {
    DWORD protection, unused;
    if (!VirtualProtect(address, size, PAGE_EXECUTE_READWRITE, &protection))
        return FALSE;
    memcpy(address, data, size);
    FlushInstructionCache(GetCurrentProcess(), address, size);
    VirtualProtect(address, size, protection, &unused);
    return TRUE;
}

static BOOL realm_redirect(unsigned address, unsigned stock, const void *target) {
    int *operand = (void *)(address + 1);
    if (*(const unsigned char *)address != 0xe8 || address + 5 + *operand != stock)
        return FALSE;
    int displacement = (unsigned)target - address - 5;
    return realm_patch(operand, &displacement, sizeof(displacement));
}

static unsigned char *read_realm_art(const WCHAR *name, unsigned width, unsigned height) {
    WCHAR path[MAX_PATH];
    if (!get_mod_path(path, name))
        return NULL;
    FILE *file = _wfopen(path, L"rb");
    if (!file)
        return NULL;
    size_t size = HUD_RAW_HEADER_SIZE + width * height;
    unsigned char *data = malloc(size);
    BOOL valid = data && fread(data, 1, size, file) == size && fgetc(file) == EOF &&
        !memcmp(data, "mhwanh\0\4", 8) &&
        (unsigned)(data[8] * 256 + data[9]) == width &&
        (unsigned)(data[10] * 256 + data[11]) == height;
    fclose(file);
    if (!valid) {
        free(data);
        return NULL;
    }
    return data;
}

static BOOL generate_realm_bar(int width, BOOL top) {
    unsigned stock_width = top ? 800 : 804, height = top ? 30 : 24;
    const WCHAR *source = top ? L"..\\data\\realm\\ff.raw" : L"..\\data\\panel\\fopanel3.raw";
    WCHAR file_name[32], destination[MAX_PATH];
    char *native_path = realm_art_paths[top ? 0 : 1];
    wsprintfW(file_name, top ? L"RealmTop-%d.raw" : L"RealmBottom-%d.raw", width);
    if (!get_mod_path(destination, file_name))
        return FALSE;
    snprintf(native_path, sizeof realm_art_paths[0], top ?
        "Theocracy Improvements Mod/RealmTop-%d.raw" : "Theocracy Improvements Mod/RealmBottom-%d.raw", width);
    unsigned extra = width - PROVINCE_STOCK_WIDTH;
    unsigned output_width = stock_width + extra;
    unsigned char *input = read_realm_art(source, stock_width, height);
    unsigned char *output = malloc(HUD_RAW_HEADER_SIZE + output_width * height);
    BOOL success = FALSE;
    if (input && output) {
        memcpy(output, input, HUD_RAW_HEADER_SIZE);
        output[8] = output_width >> 8;
        output[9] = output_width & 255;
        for (unsigned y = 0; y < height; ++y) {
            const unsigned char *in = input + HUD_RAW_HEADER_SIZE + y * stock_width;
            unsigned char *out = output + HUD_RAW_HEADER_SIZE + y * output_width;
            if (top) {
                unsigned half = extra / 2;
                memcpy(out, in, REALM_CLOCK_X);
                for (unsigned x = 0; x < half; ++x)
                    out[REALM_CLOCK_X + x] = in[310 + x % 72];
                memcpy(out + REALM_CLOCK_X + half, in + REALM_CLOCK_X, REALM_RIGHT_X - REALM_CLOCK_X);
                for (unsigned x = half; x < extra; ++x)
                    out[REALM_RIGHT_X + x] = in[310 + (x - half) % 72];
                memcpy(out + REALM_RIGHT_X + extra, in + REALM_RIGHT_X, stock_width - REALM_RIGHT_X);
            } else {
                memcpy(out, in, 360);
                const unsigned span = 80 + extra, traversals = 2 * (extra / 158) + 1;
                for (unsigned x = 0; x < span; ++x) {
                    unsigned reflected = (x * 79 * traversals / (span - 1)) % 158;
                    out[360 + x] = in[360 + min(reflected, 158 - reflected)];
                }
                memcpy(out + 440 + extra, in + 440, stock_width - 440);
            }
        }
        FILE *file = _wfopen(destination, L"wb");
        if (file) {
            size_t size = HUD_RAW_HEADER_SIZE + output_width * height;
            size_t written = fwrite(output, 1, size, file);
            success = fclose(file) == 0 && written == size;
        }
    }
    free(input);
    free(output);
    if (success)
        ((LoadGameArt)0x00546cf0)(top ? realm_top_art : realm_bottom_art, native_path, 1);
    return success;
}

static BOOL prepare_realm_wide(int width) {
    if (realm_art_width)
        return realm_art_width == width;
    const int half = (width - PROVINCE_STOCK_WIDTH) / 2;
    unsigned char *map = read_realm_art(L"..\\data\\campaign\\realm\\terkep.raw",
                                       PROVINCE_STOCK_WIDTH, REALM_MAP_HEIGHT);
    unsigned short *gutters = malloc(2 * half * REALM_MAP_HEIGHT * sizeof(*gutters));
    if (!map || !gutters || !generate_realm_bar(width, TRUE) || !generate_realm_bar(width, FALSE)) {
        free(map);
        free(gutters);
        return FALSE;
    }
    for (int y = 0; y < REALM_MAP_HEIGHT; ++y) {
        const unsigned char *row = map + HUD_RAW_HEADER_SIZE + y * PROVINCE_STOCK_WIDTH;
        for (int x = 0; x < half; ++x) {
            // Reflect only the original stone margins, preserving the map artwork.
            int left = (half - x) % 144, right = (x + 1) % 144;
            const unsigned char *a = map + 32 + 3 * row[min(left, 144 - left)];
            const unsigned char *b = map + 32 + 3 * row[799 - min(right, 144 - right)];
            gutters[y * 2 * half + x] = (a[0] >> 3) << 11 | (a[1] >> 2) << 5 | a[2] >> 3;
            gutters[y * 2 * half + half + x] = (b[0] >> 3) << 11 | (b[1] >> 2) << 5 | b[2] >> 3;
        }
    }
    free(map);
    realm_gutters = gutters;
    realm_art_width = width;
    return TRUE;
}

static void draw_realm_gutters(ProvinceSurface *surface, const GamePoint *origin,
                               const GameRect *clip) {
    if (!realm_wide_width || surface->width != realm_wide_width || surface->height < 576 ||
        (surface->format != 4 && surface->format != 5) || !surface->pixels ||
        surface->pitch / 2 < surface->width)
        return;
    int half = (realm_wide_width - PROVINCE_STOCK_WIDTH) / 2;
    int first_y = max(0, max(origin->y, clip->top));
    int last_y = min(surface->height, min(origin->y + REALM_MAP_HEIGHT, clip->top + clip->height));
    for (int y = first_y; y < last_y; ++y) {
        unsigned short *out = (void *)((unsigned char *)surface->pixels + y * surface->pitch);
        const unsigned short *in = realm_gutters + (y - origin->y) * half * 2;
        unsigned short *right = out + half + PROVINCE_STOCK_WIDTH;
        if (surface->format == 5) {
            memcpy(out, in, half * sizeof(*in));
            memcpy(right, in + half, half * sizeof(*in));
        } else {
            for (int x = 0; x < half; ++x) {
                out[x] = ((in[x] & 0xffc0) >> 1) | (in[x] & 31);
                right[x] = ((in[x + half] & 0xffc0) >> 1) | (in[x + half] & 31);
            }
        }
    }
}

static void *__thiscall create_wide_realm_map(void *map, GameRect rect) {
    typedef void *(__thiscall *MapConstructor)(void *, GameRect);
    if (realm_wide_width) {
        rect.left += (realm_wide_width - PROVINCE_STOCK_WIDTH) / 2;
        rect.width = PROVINCE_STOCK_WIDTH;
    }
    return ((MapConstructor)0x0051fdf0)(map, rect);
}

static unsigned char __thiscall realm_map_click_inside(const GameRect *bounds,
                                                       const GamePoint *pointer) {
    typedef unsigned char (__thiscall *Contains)(const GameRect *, const GamePoint *);
    Contains contains = (Contains)0x0044d940;
    if (!realm_wide_width) return contains(bounds, pointer);
    // The event supplies a map-local pointer. The wide map's control
    // rectangle is positioned at the center of the full display.
    const GameRect local = {0, 0, bounds->width, bounds->height};
    return contains(&local, pointer);
}

static void *__thiscall create_wide_realm_hud(void *hud, const GameRect *rect) {
    typedef void *(__thiscall *HudConstructor)(void *, const GameRect *);
    void *result = ((HudConstructor)0x0051c000)(hud, rect);
    if (!realm_wide_width)
        return result;
    unsigned char *panel = hud;
    int extra = realm_wide_width - PROVINCE_STOCK_WIDTH;
    *(void **)(panel + 0x69) = realm_top_art;
    ((GameRect *)(panel + 0x28))->width = realm_wide_width;
    MoveControl move = (MoveControl)0x00450860;
    unsigned char *realm = *(void **)0x006115e8;
    move(realm + 0x60c, REALM_CLOCK_X + extra / 2, 0, FALSE);
    static const unsigned right_controls[] = {0x7a, 0x150, 0x226, 0x2fc, 0x3d2, 0x4a8};
    for (unsigned i = 0; i < sizeof right_controls / sizeof right_controls[0]; ++i) {
        void *control = panel + right_controls[i];
        const GameRect *bounds = (const void *)((unsigned char *)control + 0x28);
        move(control, bounds->left + extra, bounds->top, FALSE);
    }
    return result;
}

static void __cdecl run_wide_realm(void) {
    typedef void *(__thiscall *ModeConstructor)(void *, int, int, int, void *, void *);
    typedef unsigned char (__thiscall *SelectMode)(void *, void *);
    void (__cdecl *run_native)(void) = (void *)0x0051f9c0;
    void **realm_mode = (void **)0x00612d84;
    void *stock = *realm_mode;
    void *graphics = *(void **)0x006c030c;
    unsigned char *realm = *(void **)0x006115e8;
    int *right_corner_x = (void *)0x005204ab;
    const int stock_right = 768;
    WCHAR path[MAX_PATH];
    int width = viewport_width_for_display(PROVINCE_STOCK_WIDTH, PROVINCE_HEIGHT);
    if (!stock || !graphics || !realm || !realm_stock_prophecy() ||
        width == PROVINCE_STOCK_WIDTH || *right_corner_x != stock_right ||
        !get_mod_path(path, L"Options.ini") ||
        !GetPrivateProfileIntW(L"Options", L"WideViewport", 0, path) ||
        !prepare_realm_wide(width)) {
        run_native();
        return;
    }

    unsigned char mode[0x28] __attribute__((aligned(4)));
    SelectMode select = (SelectMode)0x0054f7f0;
    int format = *(const int *)((const unsigned char *)stock + 8);
    ((ModeConstructor)0x00471d60)(mode, width, PROVINCE_HEIGHT, format, NULL, NULL);
    ((SetPointer)0x0054f320)(mode, (void *)0x006166b0);
    ((SetPointer)0x0054f360)(mode, (void *)0x006bdba0);
    if (select(graphics, mode)) {
        unsigned char *status = realm + 4;
        void *status_art = *(void **)(status + 0x69);
        GameRect *status_rect = (void *)(status + 0x28);
        LONG status_width = status_rect->width;
        int right = width - 32;
        if (realm_patch(right_corner_x, &right, sizeof right)) {
            *realm_mode = mode;
            realm_wide_width = width;
            *(void **)(status + 0x69) = realm_bottom_art;
            status_rect->width += width - PROVINCE_STOCK_WIDTH;
            run_native();
            *(void **)(status + 0x69) = status_art;
            status_rect->width = status_width;
            realm_wide_width = 0;
            *realm_mode = stock;
            realm_patch(right_corner_x, &stock_right, sizeof stock_right);
            select(graphics, stock);
            ((GameMethod)0x0054f300)(mode);
            return;
        }
    }
    select(graphics, stock);
    ((GameMethod)0x0054f300)(mode);
    run_native();
}

static void *__thiscall create_fixed_menu_mode(void *mode, int width, int height,
                                               int format, void *palette, void *root) {
    typedef void *(__thiscall *ModeConstructor)(void *, int, int, int, void *, void *);
    const unsigned char *engine = *(const void **)0x006c030c;
    const int *active = NULL;
    if (engine)
        memcpy(&active, engine + 0x22, sizeof active);
    /* Keep the caller's canvas while laying out the native 800-pixel UI. */
    if (active && active[0] > width &&
        active[0] <= PROVINCE_MAX_WIDTH && active[1] == height)
        width = active[0];
    return ((ModeConstructor)0x00471d60)(mode, width, height, format, palette, root);
}

static void move_control_horizontally(void *control, int left) {
    const GameRect *bounds = (const void *)((unsigned char *)control + 0x28);
    ((HudControlMove)0x00450860)(control, left, bounds->top, FALSE);
}

static int active_wide_menu_width(void *engine) {
    const int *mode = NULL;
    if (engine)
        memcpy(&mode, (unsigned char *)engine + 0x22, sizeof mode);
    return mode && mode[0] > PROVINCE_STOCK_WIDTH && mode[0] <= PROVINCE_MAX_WIDTH &&
           mode[1] == PROVINCE_HEIGHT ? mode[0] : 0;
}

static void center_wide_dialog(void *dialog, int width) {
    const GameRect *bounds = (const void *)((unsigned char *)dialog + 0x28);
    if (bounds->width > 0 && bounds->width < width)
        move_control_horizontally(dialog, (width - bounds->width) / 2);
}

static void __thiscall center_native_menu(void *dialog, void *parent) {
    ((SetPointer)0x0054f1c0)(dialog, parent);
    int width = active_wide_menu_width(*(void **)0x006c030c);
    if (dialog && width)
        center_wide_dialog(dialog, width);
}

static BOOL retain_menu_surface;
static void *fixed_menu_root;
static int fixed_menu_width;
static unsigned fixed_menu_clear_frames;

static unsigned char __thiscall paint_fixed_menu(void *root, void *surface) {
    typedef unsigned char (__thiscall *PaintControl)(void *, void *);
    typedef void (__thiscall *FillSurface)(void *, const GameRect *, unsigned);
    PaintControl paint = (PaintControl)0x0054eef0;
    FillSurface fill = (FillSurface)0x00485bd0;
    if (root != fixed_menu_root || !surface)
        return paint(root, surface);
    if (fixed_menu_clear_frames) {
        GameRect canvas = {0, 0, fixed_menu_width, PROVINCE_HEIGHT};
        fill(surface, &canvas, 0);
        ((GameMethod)0x0054efc0)(root);
        --fixed_menu_clear_frames;
    }
    unsigned char drawn = paint(root, surface);
    int margin = (fixed_menu_width - PROVINCE_STOCK_WIDTH) / 2;
    if (margin > 0) {
        GameRect left = {0, 0, margin, PROVINCE_HEIGHT};
        int right_edge = margin + PROVINCE_STOCK_WIDTH;
        GameRect right = {right_edge, 0, fixed_menu_width - right_edge, PROVINCE_HEIGHT};
        fill(surface, &left, 0);
        fill(surface, &right, 0);
    }
    return drawn;
}

static unsigned char __thiscall reset_menu_graphics(void *graphics, const int *mode) {
    typedef unsigned char (__thiscall *ResetGraphics)(void *, const int *);
    int current[3];
    memcpy(&current[0], (unsigned char *)graphics + 0x22, 2 * sizeof(int));
    memcpy(&current[2], (unsigned char *)graphics + 0x1e, sizeof(int));
    if (retain_menu_surface && mode[0] == current[0] &&
        mode[1] == current[1] && mode[2] == current[2])
        return 1;
    return ((ResetGraphics)0x0054b380)(graphics, mode);
}

static unsigned char select_fixed_menu_surface(void *engine, void *mode) {
    typedef unsigned char (__thiscall *SelectMode)(void *, void *);
    BOOL previous = retain_menu_surface;
    retain_menu_surface = TRUE;
    unsigned char selected = ((SelectMode)0x0054f7f0)(engine, mode);
    retain_menu_surface = previous;
    return selected;
}

static unsigned char __thiscall restore_fixed_menu_surface(void *engine, void *mode) {
    fixed_menu_root = NULL;
    return select_fixed_menu_surface(engine, mode);
}

static unsigned char __thiscall select_centered_fixed_menu(void *engine, void *mode) {
    typedef void (__thiscall *LayoutControl)(void *, int, int, GameRect);
    int *active = NULL;
    memcpy(&active, (unsigned char *)engine + 0x22, sizeof active);
    if (active)
        ((int *)mode)[2] = active[2];
    int width = *(const int *)mode;
    void *root = *(void **)((unsigned char *)mode + 0x14);
    if (root && width > PROVINCE_STOCK_WIDTH && width <= PROVINCE_MAX_WIDTH) {
        move_control_horizontally(root, (width - PROVINCE_STOCK_WIDTH) / 2);
        ((GameRect *)((unsigned char *)root + 0x28))->width = PROVINCE_STOCK_WIDTH;
        ((LayoutControl)0x0054eff0)(root, 0, 0, (GameRect){0, 0, width, PROVINCE_HEIGHT});
    }
    unsigned char selected = select_fixed_menu_surface(engine, mode);
    if (selected) {
        fixed_menu_root = root;
        fixed_menu_width = width;
        fixed_menu_clear_frames = 2;
    }
    return selected;
}

static void __thiscall attach_centered_wide_dialog(void *engine, void *dialog, int center) {
    typedef void (__thiscall *AttachDialog)(void *, void *, int);
    int width = active_wide_menu_width(engine);
    ((AttachDialog)0x00471fb0)(engine, dialog, center);
    if (dialog && width)
        center_wide_dialog(dialog, width);
}

static void __thiscall attach_realm_quit_confirmation(void *engine, void *dialog, int center) {
    ((void (__thiscall *)(void *, void *, int))0x00471fb0)(engine, dialog, center);
    if (!dialog) return;
    int width = realm_wide_width ? realm_wide_width : active_wide_menu_width(engine);
    if (!width) width = PROVINCE_STOCK_WIDTH;
    const GameRect *bounds = (const void *)((unsigned char *)dialog + 0x28);
    if (bounds->width > 0 && bounds->width < width &&
        bounds->height > 0 && bounds->height < PROVINCE_HEIGHT) {
        // The native move method interprets TRUE as center coordinates.
        ((HudControlMove)0x00450860)(dialog, width / 2, PROVINCE_HEIGHT / 2, TRUE);
    }
}

static void __thiscall move_emulate_confirmation(void *dialog, int x, int y, BOOL refresh) {
    int width = active_wide_menu_width(*(void **)0x006c030c);
    const GameRect *bounds = (const void *)((unsigned char *)dialog + 0x28);
    if (width && bounds->width > 0 && bounds->width < width)
        x = (width - bounds->width) / 2;
    ((HudControlMove)0x00450860)(dialog, x, y, refresh);
}

static void __thiscall paint_battle_results(void *dialog, void *surface,
                                           const GameRect *bounds, const GameRect *clip) {
    typedef void (__thiscall *Paint)(void *, void *, const GameRect *, const GameRect *);
    typedef void (__thiscall *Fill)(void *, const GameRect *, unsigned);
    int width = active_wide_menu_width(*(void **)0x006c030c);
    if (width && surface) {
        int left = (width - PROVINCE_STOCK_WIDTH) / 2;
        GameRect margin = {0, 0, left, PROVINCE_HEIGHT};
        ((Fill)0x00485bd0)(surface, &margin, 0);
        margin.left = left + PROVINCE_STOCK_WIDTH;
        margin.width = width - margin.left;
        ((Fill)0x00485bd0)(surface, &margin, 0);
    }
    ((Paint)0x00511dd0)(dialog, surface, bounds, clip);
}

static unsigned char __thiscall cursor_terrain_permission(void *tile) {
    typedef unsigned char (__thiscall *TileFlag)(void *);
    return tile ? ((TileFlag)0x004354a0)(tile) : 0;
}

static unsigned char __thiscall cursor_secondary_terrain_flag(void *tile) {
    typedef unsigned char (__thiscall *TileFlag)(void *);
    return tile ? ((TileFlag)0x0043b4d0)(tile) : 0;
}

static void install_wide_realm(void) {
    // A visible cursor can project off-map, particularly after a view change.
    // Use the native blocked-terrain cursor if there is no tile to inspect.
    realm_redirect(0x004ddaf5, 0x004354a0, cursor_terrain_permission);
    realm_redirect(0x004ddb0c, 0x0043b4d0, cursor_secondary_terrain_flag);
    static const unsigned pointer_bounds_calls[] = {
        0x004d761d, 0x004d7701, 0x004d77a4, 0x004d787c,
        0x004d9798, 0x004d9b9c, 0x004d9cc9, 0x004d9ea4,
        0x004dd738, 0x004dd868,
    };
    for (unsigned i = 0; i < sizeof pointer_bounds_calls / sizeof pointer_bounds_calls[0]; ++i)
        realm_redirect(pointer_bounds_calls[i], 0x004dd360, check_world_pointer_bounds);
    realm_redirect(0x004da248, 0x00430610, capture_drag_anchor);
    realm_redirect(0x0047cce0, 0x00450860, move_emulate_confirmation);
    realm_redirect(0x004d46e1, 0x00471fb0, attach_centered_wide_dialog);
    void **results_paint = (void **)0x005885c4;
    if (*results_paint == (void *)0x00511dd0) {
        void *paint = paint_battle_results;
        realm_patch(results_paint, &paint, sizeof paint);
    }
    realm_redirect(0x004f99b0, 0x0044bed0, attach_province_caravan_button);
    realm_redirect(0x004f9a30, 0x0044bed0, attach_province_caravan_button);
    realm_redirect(0x0054f832, 0x0054b380, reset_menu_graphics);
    realm_redirect(0x0054f415, 0x0054eef0, paint_fixed_menu);
    realm_redirect(0x005396d4, 0x00471d60, create_fixed_menu_mode);
    realm_redirect(0x00493489, 0x00471d60, create_fixed_menu_mode);
    realm_redirect(0x004e5068, 0x00471d60, create_fixed_menu_mode);
    realm_redirect(0x00539ebe, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x00539edd, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x004934b9, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x004934d8, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x004e5b67, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x004e5b8c, 0x0054f7f0, select_centered_fixed_menu);
    realm_redirect(0x0053a4e2, 0x0054f7f0, restore_fixed_menu_surface);
    realm_redirect(0x004939d6, 0x0054f7f0, restore_fixed_menu_surface);
    realm_redirect(0x004e6955, 0x0054f7f0, restore_fixed_menu_surface);
    realm_redirect(0x0044da73, 0x0054f1c0, center_native_menu);
    realm_redirect(0x00479b6b, 0x0054f1c0, center_native_menu);
    realm_redirect(0x004dd11c, 0x00471fb0, attach_centered_wide_dialog);
    realm_redirect(0x0051c691, 0x00471fb0, attach_realm_quit_confirmation);
    realm_redirect(0x00479475, 0x00471fb0, attach_centered_wide_dialog);
    realm_redirect(0x005215e3, 0x0044d940, realm_map_click_inside);
    if (realm_redirect(0x0051fab5, 0x0051fdf0, create_wide_realm_map) &&
        realm_redirect(0x0051fa34, 0x0051c000, create_wide_realm_hud))
        realm_redirect(0x00494afc, 0x0051f9c0, run_wide_realm);
}

#endif
