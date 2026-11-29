#ifndef THEOCRACY_PROPHECY_MAP_H
#define THEOCRACY_PROPHECY_MAP_H

enum { PROPHECY_PROVINCE_COUNT = 44, PROPHECY_ICON_WIDTH = 19,
       PROPHECY_ICON_HEIGHT = 17, PROPHECY_ICON_STEP = 21 };
static unsigned char prophecy_resources[PROPHECY_PROVINCE_COUNT];
static unsigned short prophecy_mission_slots[PROPHECY_PROVINCE_COUNT];
static GamePoint prophecy_offsets[PROPHECY_PROVINCE_COUNT];
static BOOL prophecy_overlay_data_ready;

typedef void (__thiscall *RealmDraw)(void *, void *, const GamePoint *, void *);
typedef void (__thiscall *RealmBitmapDraw)(void *, void *, const GamePoint *, int);
typedef GamePoint *(__thiscall *RealmCursor)(void *, GamePoint *);
typedef unsigned char (__thiscall *RealmPlayerFaction)(const void *);
typedef const char *(__thiscall *RealmProvinceName)(const void *, const void *);

enum {
    PROPHECY_STONE = 1, PROPHECY_GOLD = 2, PROPHECY_JADE = 4,
    PROPHECY_RESOURCES = 7, PROPHECY_MISSION_MARKER = 8,
    PROPHECY_STONE_WIDTH = 346, PROPHECY_STONE_HEIGHT = 313,
};
static const struct { const char *label; unsigned bitmap; } prophecy_icons[] = {
    {"Stone", 0x006b5d92}, {"Gold", 0x006b5dd8}, {"Jewels", 0x006b5e1e},
    {"Mission", 0},
};
static unsigned char prophecy_stone[800 + PROPHECY_STONE_WIDTH * PROPHECY_STONE_HEIGHT];
static BOOL prophecy_stone_ready;

typedef struct {
    unsigned found;
    unsigned long long stone, gold, jade;
} ProphecyMineReserves;

static unsigned prophecy_available_sources(unsigned starting, ProphecyMineReserves reserves) {
    if (!reserves.stone && (reserves.found & 1))
        starting &= ~1u;
    if (!reserves.gold && (reserves.found & 2))
        starting &= ~2u;
    if (!reserves.jade && (reserves.found & 4))
        starting &= ~4u;
    return starting;
}

static ProphecyMineReserves prophecy_mine_reserves(const unsigned char *province) {
    ProphecyMineReserves reserves = {0};
    GovernorPointer first = (GovernorPointer)0x00418eb0;
    GovernorPointer next = (GovernorPointer)0x00418ec0;
    for (const unsigned char *building = first((void *)(province + 0x40b1b));
         building; building = next((void *)building)) {
        const unsigned table = *(const unsigned *)building;
        if (table != 0x00583c7c && table != 0x00581a44 && table != 0x0058238c)
            continue;
        unsigned left;
        memcpy(&left, building + 0x17a, sizeof left);
        if (table == 0x00583c7c) {
            reserves.found |= 1;
            reserves.stone += left;
        } else if (table == 0x00581a44) {
            reserves.found |= 2;
            reserves.gold += left;
        } else {
            reserves.found |= 4;
            reserves.jade += left;
        }
    }
    return reserves;
}

static GamePoint project_prophecy_anchor(GamePoint point, GamePoint origin, GamePoint camera) {
    return (GamePoint){origin.x + point.x - camera.x, origin.y + point.y - camera.y};
}

static unsigned disclosed_prophecy_missions(const unsigned char *const *missions,
        unsigned slots, const void *province) {
    /* These handlers activate via the native briefing scene. Other
       handlers can activate silently, so their flags alone cannot reveal them. */
    const unsigned briefing_slots = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) |
                                   (1u << 6) | (1u << 7) | (1u << 9) | (1u << 11);
    const unsigned local_briefing_slots = (1u << 5) | (1u << 8) | (1u << 10);
    slots &= briefing_slots | local_briefing_slots;
    unsigned disclosed = 0;
    for (unsigned id = 1; slots && id <= 12; ++id) {
        if (!(slots & (1u << id)))
            continue;
        slots &= ~(1u << id);
        const unsigned char *mission = missions[id];
        if (!mission || mission[0x2c] || !mission[0x2d] || !mission[0x2e])
            continue;
        if (local_briefing_slots & (1u << id)) {
            // Setup records the destination when it opens the province
            // briefing. Startup activation alone leaves it unbound.
            const void *destination;
            memcpy(&destination, mission + 0x24, sizeof destination);
            if (!province || destination != province)
                continue;
        }
        disclosed |= 1u << id;
    }
    return disclosed;
}

static BOOL prophecy_rects_overlap(GameRect a, GameRect b) {
    return a.left < b.left + b.width && b.left < a.left + a.width &&
           a.top < b.top + b.height && b.top < a.top + a.height;
}

static BOOL prophecy_rect_inside(GameRect outer, GameRect inner) {
    return inner.left >= outer.left && inner.top >= outer.top &&
           inner.left + inner.width <= outer.left + outer.width &&
           inner.top + inner.height <= outer.top + outer.height;
}

static void draw_prophecy_details(void *surface, void *font, char *text,
        LONG x, LONG y, LONG width, const GameRect *clip) {
    MeasureText measure = (MeasureText)0x004ad680;
    GameDrawText draw = (GameDrawText)0x0054c750;
    for (char *line = text; *line && y + 15 <= clip->top + clip->height; y += 15) {
        char *end = line;
        for (char *word = line; *word && *word != '\n';) {
            char *boundary = word + strcspn(word, " \n");
            char separator = *boundary;
            *boundary = 0;
            GamePoint size;
            measure(&size, font, line);
            *boundary = separator;
            if (size.x > width && end != line)
                break;
            end = boundary;
            if (separator != ' ')
                break;
            word = boundary + 1;
        }
        char separator = *end;
        *end = 0;
        draw(surface, font, line, x, y, (void *)clip, 0);
        *end = separator;
        line = separator ? end + 1 : end;
    }
}

static BOOL prophecy_place_row(GameRect *row, GameRect viewport,
        const GameRect *occupied, unsigned count) {
    const GameRect preferred = *row;
    if (row->width > viewport.width || row->height > viewport.height)
        return FALSE;
    for (LONG dy = 0; dy <= 48; dy += 6) {
        for (LONG distance = 0; distance <= 36; distance += 6) {
            for (LONG sign = -1; sign <= (distance ? 1 : -1); sign += 2) {
                GameRect candidate = preferred;
                candidate.left += sign * distance;
                candidate.top -= dy;
                if (!prophecy_rect_inside(viewport, candidate))
                    continue;
                unsigned j = 0;
                while (j < count && !prophecy_rects_overlap(candidate, occupied[j]))
                    ++j;
                if (j == count) {
                    *row = candidate;
                    return TRUE;
                }
            }
        }
    }

    // Keep the real icons even if every nearby position is occupied.
    if (row->left < viewport.left)
        row->left = viewport.left;
    if (row->top < viewport.top)
        row->top = viewport.top;
    if (row->left + row->width > viewport.left + viewport.width)
        row->left = viewport.left + viewport.width - row->width;
    if (row->top + row->height > viewport.top + viewport.height)
        row->top = viewport.top + viewport.height - row->height;
    return TRUE;
}

static void load_prophecy_stone(void) {
    WCHAR path[MAX_PATH];
    if (!get_mod_path(path, L"..\\data\\realm\\panel\\ablak.raw"))
        return;
    FILE *file = _wfopen(path, L"rb");
    if (!file)
        return;
    prophecy_stone_ready = fread(prophecy_stone, 1, sizeof prophecy_stone, file) ==
        sizeof prophecy_stone && fgetc(file) == EOF && !memcmp(prophecy_stone, "mhwanh\0\4", 8) &&
        prophecy_stone[8] * 256 + prophecy_stone[9] == PROPHECY_STONE_WIDTH &&
        prophecy_stone[10] * 256 + prophecy_stone[11] == PROPHECY_STONE_HEIGHT;
    fclose(file);
}

static void draw_prophecy_panel(void *surface, GameRect panel, const GameRect *clip, BOOL mission) {
    const ProvinceSurface *target = surface;
    if (!target->pixels || (target->format != 4 && target->format != 5) ||
        target->width <= 0 || target->pitch / 2 < target->width)
        return;
    LONG left = max(0, max(panel.left, clip->left));
    LONG top = max(0, max(panel.top, clip->top));
    LONG right = min(target->width, min(panel.left + panel.width, clip->left + clip->width));
    LONG bottom = min(target->height, min(panel.top + panel.height, clip->top + clip->height));
    unsigned green_shift = target->format == 5 ? 2 : 3;
    unsigned red_shift = target->format == 5 ? 11 : 10;
    for (LONG y = top; y < bottom; ++y) {
        unsigned short *row = (void *)((unsigned char *)target->pixels + y * target->pitch);
        for (LONG x = left; x < right; ++x) {
            LONG dx = x - panel.left, dy = y - panel.top;
            if (mission && labs(dx - 9) + labs(dy - 8) > 8)
                continue;
            unsigned r = 70, g = 65, b = 52;
            if (dx == 0 || dy == 0) {
                r = 208; g = 204; b = 179;
            } else if (dx < panel.width - 1 && dy < panel.height - 1) {
                if (prophecy_stone_ready && !mission) {
                    unsigned index = prophecy_stone[800 + dy % PROPHECY_STONE_HEIGHT *
                        PROPHECY_STONE_WIDTH + dx % PROPHECY_STONE_WIDTH];
                    const unsigned char *rgb = prophecy_stone + 32 + index * 3;
                    r = (rgb[0] + 210u) / 2; g = (rgb[1] + 205u) / 2; b = (rgb[2] + 187u) / 2;
                } else {
                    r = 224; g = 196; b = 112;
                }
            }
            row[x] = ((r >> 3) << red_shift) | ((g >> green_shift) << 5) | (b >> 3);
        }
    }
}

static void draw_prophecy_icon(void *surface, unsigned index, LONG x, LONG y,
        const GameRect *clip, void *font) {
    GameRect icon = {x, y, PROPHECY_ICON_WIDTH, PROPHECY_ICON_HEIGHT};
    if (!prophecy_rect_inside(*clip, icon))
        return;
    if (prophecy_icons[index].bitmap) {
        GamePoint origin = {x, y};
        ((RealmBitmapDraw)0x0044d8a0)(surface, (void *)prophecy_icons[index].bitmap, &origin, 0);
    } else {
        draw_prophecy_panel(surface, icon, clip, TRUE);
        ((GameDrawText)0x0054c750)(surface, font, "!", x + 7, y + 1, (void *)clip, 0);
    }
}

static void __thiscall draw_prophecy_resources(void *panel, void *surface,
        const GamePoint *origin, void *native_clip) {
    if (realm_wide_width)
        draw_realm_gutters(surface, origin, native_clip);
    ((RealmDraw)0x00520300)(panel, surface, origin, native_clip);
    if (!prophecy_overlay_enabled || !prophecy_overlay_data_ready)
        return;
    const unsigned char *session = *(void **)0x00610664;
    const unsigned char *realm = *(void **)0x006115e8;
    const unsigned char *view = panel;
    if (!session || !realm || *(void **)0x006a42a8)
        return;
    const unsigned *scenario = *(const unsigned **)(session + 0x45);
    if (!scenario || *scenario != 0x00586578 ||
        *(const unsigned *)(realm + 0x141b) != PROPHECY_PROVINCE_COUNT)
        return;
    const unsigned char *handler = *(const void *const *)((const unsigned char *)scenario + 0x0c);
    const unsigned char *const *missions = NULL;
    if (handler && *(const unsigned *)handler == 0x00586f3c &&
        *(const unsigned *)(handler + 0x24) == 13)
        missions = *(const void *const *)(handler + 4);

    const unsigned char *const *provinces = *(const void **)(realm + 0x1417);
    const GameRect *bounds = (const GameRect *)(view + 0x28);
    const GamePoint *camera = (const GamePoint *)(view + 0x4df);
    GameRect viewport = {origin->x, origin->y, bounds->width, bounds->height};
    GameRect overlay_clip = *(const GameRect *)native_clip;
    if (realm_wide_width) {
        overlay_clip.left = 0;
        overlay_clip.width = realm_wide_width;
    }
    const GameRect *clip = &overlay_clip;
    GameDrawText draw = (GameDrawText)0x0054c750;
    void *font = (void *)0x00612a88;
    const LONG legend_x = (realm_wide_width ? 0 : viewport.left) + 12;
    const LONG legend_y = viewport.top + 45;
    const GameRect legend = {legend_x - 5, legend_y - 5, 111, 110};
    draw_prophecy_panel(surface, legend, clip, FALSE);
    draw(surface, font, "Resources", legend_x, legend_y, (void *)clip, 0);
    static const unsigned legend_order[] = {1, 2, 0, 3};
    for (unsigned i = 0; i < sizeof legend_order / sizeof legend_order[0]; ++i) {
        unsigned kind = legend_order[i];
        LONG y = legend_y + 16 + PROPHECY_ICON_STEP * i;
        draw_prophecy_icon(surface, kind, legend_x, y, clip, font);
        draw(surface, font, prophecy_icons[kind].label, legend_x + PROPHECY_ICON_STEP + 3,
             y + 2, (void *)clip, 0);
    }
    GamePoint anchors[PROPHECY_PROVINCE_COUNT] = {0};
    BOOL anchored[PROPHECY_PROVINCE_COUNT] = {0};
    BOOL owned[PROPHECY_PROVINCE_COUNT] = {0};
    const unsigned player = ((RealmPlayerFaction)0x004348b0)(session);
    GameRect rows[PROPHECY_PROVINCE_COUNT] = {0};
    unsigned char visible_icons[PROPHECY_PROVINCE_COUNT] = {0};
    unsigned short disclosed_slots[PROPHECY_PROVINCE_COUNT] = {0};
    ProphecyMineReserves reserves[PROPHECY_PROVINCE_COUNT] = {0};
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        const unsigned char *province = provinces[id];
        if (!province)
            continue;
        const unsigned char *node = *(const void **)(province + 0x40a97);
        if (!node)
            continue;
        GamePoint point;
        memcpy(&point, node + 4, sizeof point);
        anchors[id] = project_prophecy_anchor(point, *origin, *camera);
        anchored[id] = TRUE;
        owned[id] = player < 11 && province[0x40a96] == player;
        if (missions && province[0x40a21])
            disclosed_slots[id] = disclosed_prophecy_missions(missions, prophecy_mission_slots[id],
                                                               province);
        unsigned mask = prophecy_resources[id];
        if (mask & PROPHECY_RESOURCES) {
            reserves[id] = prophecy_mine_reserves(province);
            mask = prophecy_available_sources(mask, reserves[id]);
        }
        mask |= prophecy_mission_slots[id] ? PROPHECY_MISSION_MARKER : 0;
        if (!mask)
            continue;
        visible_icons[id] = mask;
        LONG width = PROPHECY_ICON_WIDTH + PROPHECY_ICON_STEP * (__builtin_popcount(mask) - 1);
        rows[id] = (GameRect){anchors[id].x + prophecy_offsets[id].x - width / 2,
                             anchors[id].y + prophecy_offsets[id].y, width, PROPHECY_ICON_HEIGHT};
    }
    GamePoint cursor;
    ((RealmCursor)0x0054f160)(panel, &cursor);
    cursor.x += origin->x;
    cursor.y += origin->y;
    int hovered = -1;
    GameRect occupied[2 * PROPHECY_PROVINCE_COUNT + 1];
    unsigned occupied_count = 0;
    occupied[occupied_count++] = legend;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        if (anchored[id])
            occupied[occupied_count++] = (GameRect){anchors[id].x - 13, anchors[id].y - 12, 26, 24};
    }
    GameRect pointer = {cursor.x, cursor.y, 1, 1};
#ifdef PROPHECY_OVERLAY_TRACE
    FILE *trace = fopen("prophecy-draw.tmp", "w");
#endif
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        if (!rows[id].width)
            continue;
        GameRect row = rows[id];
        if (!prophecy_rects_overlap(viewport, (GameRect){anchors[id].x - 13,
                    anchors[id].y - 12, 26, 24}) ||
            !prophecy_place_row(&row, viewport, occupied, occupied_count))
            continue;
        occupied[occupied_count++] = row;
        if (owned[id] && prophecy_rects_overlap(row, pointer))
            hovered = id;
#ifdef PROPHECY_OVERLAY_TRACE
        if (trace && prophecy_rect_inside(*clip, row))
            fprintf(trace, "%u %u %ld %ld %ld %ld %u\n", id, visible_icons[id],
                    row.left, row.top, row.width, row.height, (unsigned)disclosed_slots[id]);
#endif
        for (unsigned kind = 0; kind < sizeof prophecy_icons / sizeof prophecy_icons[0]; ++kind) {
            if (visible_icons[id] & (1u << kind)) {
                draw_prophecy_icon(surface, kind, row.left, row.top, clip, font);
                row.left += PROPHECY_ICON_STEP;
            }
        }
    }
    if (hovered < 0 && prophecy_rect_inside(viewport, pointer)) {
        for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
            if (owned[id] && prophecy_rects_overlap(pointer,
                    (GameRect){anchors[id].x - 13, anchors[id].y - 12, 26, 24})) {
                hovered = id;
                break;
            }
        }
    }
#ifdef PROPHECY_OVERLAY_TRACE
    if (trace) {
        fprintf(trace, "hover %d\n", hovered);
        if (fclose(trace) == 0)
            MoveFileExA("prophecy-draw.tmp", "prophecy-draw.txt", MOVEFILE_REPLACE_EXISTING);
    }
#endif
    if (hovered >= 0) {
        const char *name = ((RealmProvinceName)0x0051aa00)(realm, provinces[hovered]);
        char detail[224];
        int length = snprintf(detail, sizeof detail, "%s", name ? name : "Province");
        if (length >= 0 && length < sizeof detail && !prophecy_resources[hovered])
            length += snprintf(detail + length, sizeof detail - length,
                               "\nNo recorded sources");
        unsigned starting = prophecy_resources[hovered] & ~reserves[hovered].found;
        if (length >= 0 && length < sizeof detail && starting)
            length += snprintf(detail + length, sizeof detail - length, "\nStarting:%s%s%s",
                               starting & PROPHECY_STONE ? " Stone" : "",
                               starting & PROPHECY_GOLD ? " Gold" : "",
                               starting & PROPHECY_JADE ? " Jewels (jade)" : "");
        if (length >= 0 && length < sizeof detail && (reserves[hovered].found & 2))
            length += snprintf(detail + length, sizeof detail - length, "\nGold remaining: %llu",
                               reserves[hovered].gold);
        if (length >= 0 && length < sizeof detail && (reserves[hovered].found & 1))
            length += snprintf(detail + length, sizeof detail - length, "\nStone remaining: %llu",
                               reserves[hovered].stone);
        if (length >= 0 && length < sizeof detail && (reserves[hovered].found & 4))
            length += snprintf(detail + length, sizeof detail - length, "\nJewels: %llu jade left",
                               reserves[hovered].jade);
        static const unsigned mission_names[] = {
            0, 0x0069e018, 0x0069e928, 0x0069e668, 0x0069d110, 0x0069ebf0, 0x0069cfa8,
            0x0069eeb0, 0x0069ddd0, 0x0069eab8, 0x0069e8a8, 0x0069eb78, 0x0069eb60,
        };
        for (unsigned id = 1; id < sizeof mission_names / sizeof mission_names[0]; ++id) {
            if (length < 0 || length >= (int)sizeof detail)
                break;
            if (disclosed_slots[hovered] & (1u << id)) {
                const char *title = ((LocalizedText)0x00401cc0)((void *)mission_names[id]);
                length += snprintf(detail + length, sizeof detail - length, "\nActive: %s",
                                   title ? title : "Mission");
            }
        }
        // The open water above the mainland leaves the province symbols clear.
        LONG tooltip_x = realm_wide_width >= 1000 ? realm_wide_width - 206 :
            viewport.left + viewport.width / 2 + 18;
        GameRect tooltip = {tooltip_x, legend.top, 195, 130};
        draw_prophecy_panel(surface, tooltip, clip, FALSE);
        GameRect text_clip = {tooltip.left + 6, tooltip.top + 6, tooltip.width - 12, tooltip.height - 12};
        if (prophecy_rect_inside(*clip, text_clip))
            draw_prophecy_details(surface, font, detail, text_clip.left, text_clip.top,
                                  text_clip.width, &text_clip);
    }
}

static void install_prophecy_overlay(void) {
    RealmDraw *slot = (RealmDraw *)0x00588848;
    DWORD protection;
    if (*slot == (RealmDraw)0x00520300 &&
        VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection)) {
        *slot = draw_prophecy_resources;
        VirtualProtect(slot, sizeof(*slot), protection, &protection);
    }
    WCHAR path[MAX_PATH], offsets_path[MAX_PATH];
    if (!get_mod_path(path, L"ProphecyMap.ini") ||
        GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
        return;
    load_prophecy_stone();
    const BOOL has_overrides = get_mod_path(offsets_path, L"ProphecyMapOffsets.ini") &&
        GetFileAttributesW(offsets_path) != INVALID_FILE_ATTRIBUTES;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        WCHAR key[6], value[32];
        wsprintfW(key, L"%u", id);
        unsigned mask = GetPrivateProfileIntW(L"StartingResources", key, 0, path);
        prophecy_resources[id] = mask & PROPHECY_RESOURCES;
        unsigned slots = GetPrivateProfileIntW(L"MissionSlots", key, 0, path);
        prophecy_mission_slots[id] = slots <= 0x1ffe ? slots & 0x0ffe : 0;
        if (!has_overrides ||
            !GetPrivateProfileStringW(L"ProvinceMarkerOffsets", key, L"", value, 32, offsets_path))
            GetPrivateProfileStringW(L"ProvinceMarkerOffsets", key, L"0,-32", value, 32, path);
        long x = 0, y = -32;
        if (swscanf(value, L"%ld,%ld", &x, &y) != 2 ||
            x < -128 || x > 128 || y < -128 || y > 128) {
            x = 0;
            y = -32;
        }
        prophecy_offsets[id] = (GamePoint){x, y};
    }
    prophecy_overlay_data_ready = TRUE;
}

#endif
