#ifndef THEOCRACY_CAMPAIGN_EXPORT_WORLD_H
#define THEOCRACY_CAMPAIGN_EXPORT_WORLD_H

enum { EXPORT_PROVINCES = 44, EXPORT_TRIBES = 6, EXPORT_FACTIONS = 11,
       EXPORT_BUILDING_LIMIT = 8192, EXPORT_UNIT_LIMIT = 65530, EXPORT_ROAD_LIMIT = 254 };

static BOOL full_campaign_unit_type(unsigned type) {
    return type == 28 || type == 30 || type == 32
        || exchange_member(type, exchange_unit_types, ARRAYSIZE(exchange_unit_types));
}

typedef struct {
    unsigned short id, type, owner;
    GamePoint tile;
    unsigned goods[CAMPAIGN_STOCK_COUNT];
    unsigned training, reserve;
    BOOL protected_object;
} ExportBuilding;

typedef struct {
    unsigned short id;
    unsigned char owner, type;
    GamePoint tile;
    BOOL pending, legacy_pending, protected_object;
} ExportUnit;

typedef struct {
    unsigned first, last;
    CampaignRoadPlan plan;
    BOOL authored;
} ExportRoad;

typedef struct {
    unsigned owner, first_building, building_count, first_unit, unit_count;
    char name[128];
} ExportProvince;

typedef struct {
    unsigned jewels, mana[5], relation[EXPORT_TRIBES];
    char name[128];
} ExportTribe;

typedef struct {
    ExportProvince provinces[EXPORT_PROVINCES];
    ExportTribe tribes[EXPORT_TRIBES];
    ExportBuilding *buildings;
    ExportUnit *units;
    ExportRoad roads[EXPORT_ROAD_LIMIT];
    unsigned buildings_used, units_used, roads_used, player;
    CampaignRules rules;
} ExportWorld;

static void copy_export_label(const char *native, char label[128]) {
    if (!native) return;
    WCHAR wide[128];
    if (!MultiByteToWideChar(CP_ACP, 0, native, -1, wide, ARRAYSIZE(wide))) return;
    for (const WCHAR *c = wide; *c; ++c)
        if (*c < 32 || *c == 127) return;
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, label, 128, NULL, NULL))
        label[0] = '\0';
}

static void release_export_world(ExportWorld *world) {
    for (unsigned i = 0; i < world->roads_used; ++i) free(world->roads[i].plan.points);
    free(world->buildings);
    free(world->units);
    *world = (ExportWorld){0};
}

static BOOL capture_export_province(ExportWorld *world, const unsigned char *province, unsigned id) {
    if (!province) return FALSE;
    ExportProvince *out = &world->provinces[id];
    out->owner = province[0x40a96];
    out->first_building = world->buildings_used;
    out->first_unit = world->units_used;
    if (out->owner >= EXPORT_FACTIONS) return FALSE;
    const unsigned char *entry, *next;
    memcpy(&entry, province + 0x40b1f, sizeof entry);
    for (; entry; entry = next) {
        memcpy(&next, entry + 4, sizeof next);
        if (!next) break;
        if (world->buildings_used >= EXPORT_BUILDING_LIMIT) return FALSE;
        ExportBuilding *building = &world->buildings[world->buildings_used++];
        memcpy(&building->id, entry + 0x17, sizeof building->id);
        unsigned type = campaign_registered_building_type(entry);
        if (type > UINT16_MAX) return FALSE;
        building->type = (unsigned short)type;
        memcpy(&building->tile, entry + 0x8e, sizeof building->tile);
        memcpy(&building->owner, entry + 0x3a, sizeof building->owner);
        memcpy(building->goods, entry + 0x1a, sizeof building->goods);
        if (type == 9) memcpy(&building->training, entry + 0x216, sizeof building->training);
        if (type == 3 || type == 14 || type == 15)
            memcpy(&building->reserve, entry + 0x17a, sizeof building->reserve);
        unsigned short removable_id;
        building->protected_object = !campaign_editor_can_remove_building(entry, out->owner, &removable_id)
            || !campaign_building_is_removable(entry, removable_id);
    }
    out->building_count = world->buildings_used - out->first_building;
    for (unsigned owner = 0; owner < EXPORT_FACTIONS; ++owner) {
        const unsigned char *roster = province + 0x40b7f + 0x30 * owner;
        for (unsigned list = 0; list < 2; ++list) {
            memcpy(&entry, roster + 4 + 0x18 * list, sizeof entry);
            for (; entry; entry = next) {
                memcpy(&next, entry + 4, sizeof next);
                if (!next) break;
                if (world->units_used >= EXPORT_UNIT_LIMIT) return FALSE;
                ExportUnit *unit = &world->units[world->units_used++];
                short tile[2];
                GamePoint position;
                memcpy(&unit->id, entry + 0x94, sizeof unit->id);
                unit->owner = entry[0xae];
                unit->type = entry[0xaf];
                memcpy(tile, entry + 0xe3, sizeof tile);
                memcpy(&position, entry + 0x12a, sizeof position);
                unit->tile = (GamePoint){tile[0], tile[1]};
                // The common unit writer stores these signed tile words. The full
                // runtime position can still be a sentinel in an inactive province.
                unit->pending = tile[0] < 0 || tile[1] < 0;
                unit->legacy_pending = unit->pending || position.x < 0 || position.y < 0;
                unit->protected_object = list != 0 || unit->owner != out->owner || campaign_province_has_enabled_mission(id)
                    || !full_campaign_unit_type(unit->type);
            }
        }
    }
    out->unit_count = world->units_used - out->first_unit;
    return TRUE;
}

static BOOL capture_export_roads(ExportWorld *world, const unsigned char *realm,
                                 const unsigned char *const *provinces) {
    const unsigned char *const *roads, *const *towns;
    memcpy(&roads, realm + 0x142b, sizeof roads);
    memcpy(&towns, realm + 0x143f, sizeof towns);
    unsigned count = campaign_road_word(realm + 0x142f);
    if (!roads || !towns || count > EXPORT_ROAD_LIMIT
        || campaign_road_word(realm + 0x1443) != EXPORT_PROVINCES) return FALSE;
    unsigned ids[EXPORT_PROVINCES];
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i) {
        if (!towns[i]) return FALSE;
        const void *province;
        memcpy(&province, towns[i] + 0x1d, sizeof province);
        unsigned id = 0;
        while (id < EXPORT_PROVINCES && provinces[id] != province) ++id;
        if (id == EXPORT_PROVINCES) return FALSE;
        ids[i] = id;
    }
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *road = roads[i];
        if (!road || campaign_road_word(road) != 0x00588678) return FALSE;
        unsigned a = campaign_road_word(road + 8), b = campaign_road_word(road + 0x10);
        if (a >= EXPORT_PROVINCES || b >= EXPORT_PROVINCES || a == b) return FALSE;
        ExportRoad *out = &world->roads[world->roads_used++];
        out->first = ids[a];
        out->last = ids[b];
        out->authored = i >= 67;
        out->plan.count = campaign_road_word(road + 0x34);
        if (out->plan.count > 65536) return FALSE;
        if (out->plan.count) {
            const GamePoint *points;
            memcpy(&points, road + 0x40, sizeof points);
            if (!points) return FALSE;
            size_t bytes = out->plan.count * sizeof(*points);
            out->plan.points = malloc(bytes);
            if (!out->plan.points) return FALSE;
            memcpy(out->plan.points, points, bytes);
        }
    }
    return TRUE;
}

static BOOL capture_export_world(ExportWorld *world) {
    *world = (ExportWorld){0};
    const unsigned char *const *provinces = campaign_provinces();
    const unsigned char *realm = *(const void **)0x006115e8;
    void *session = *(void **)0x00610664;
    if (!provinces || !realm || !session || !realm_stock_prophecy()) return FALSE;
    world->buildings = calloc(EXPORT_BUILDING_LIMIT, sizeof *world->buildings);
    world->units = calloc(EXPORT_UNIT_LIMIT, sizeof *world->units);
    if (!world->buildings || !world->units) goto failed;
    world->player = ((RealmPlayerFaction)0x004348b0)(session);
    if (world->player >= EXPORT_TRIBES) goto failed;
    world->rules = (CampaignRules){.missions = campaign_draft_missions,
        .victory_provinces = campaign_draft_victory, .excluded_tribes = campaign_draft_excluded_tribes,
        .invasion = campaign_draft_invasion};
    memcpy(world->rules.starts, campaign_draft_starts, sizeof world->rules.starts);
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i) {
        if (!capture_export_province(world, provinces[i], i)) goto failed;
        copy_export_label(((RealmProvinceName)0x0051aa00)(realm, provinces[i]), world->provinces[i].name);
    }
    for (unsigned i = 0; i < EXPORT_TRIBES; ++i) {
        unsigned char *tribe = ((ImportTribeRecord)0x004acff0)(session, i);
        if (!tribe || *tribe != i) goto failed;
        ExportTribe *out = &world->tribes[i];
        copy_export_label(campaign_tribe_name(i), out->name);
        out->jewels = ((unsigned (__thiscall *)(void *))0x005440f0)(tribe);
        for (unsigned school = 0; school < ARRAYSIZE(out->mana); ++school)
            out->mana[school] = ((unsigned (__thiscall *)(void *, unsigned))0x005430d0)(tribe, school);
        memcpy(out->relation, tribe + 5, sizeof out->relation);
    }
    if (!capture_export_roads(world, realm, provinces)) goto failed;
    return TRUE;
failed:
    release_export_world(world);
    return FALSE;
}

#endif
