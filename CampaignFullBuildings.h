#ifndef THEOCRACY_CAMPAIGN_FULL_BUILDINGS_H
#define THEOCRACY_CAMPAIGN_FULL_BUILDINGS_H

static const CampaignBuildingTool *full_building_tool(unsigned type) {
    for (unsigned i = 0; i < ARRAYSIZE(campaign_building_tools); ++i)
        if (campaign_building_tools[i].type == type) return &campaign_building_tools[i];
    for (unsigned i = 0; i < ARRAYSIZE(campaign_deposit_tools); ++i)
        if (campaign_deposit_tools[i].type == type) return &campaign_deposit_tools[i];
    return NULL;
}

static BOOL full_building_matches_location(const ExportBuilding *prior, const FullObject *desired) {
    return prior && prior->type == desired->type && prior->tile.x == desired->tile.x
        && prior->tile.y == desired->tile.y
        && (desired->owner < 0 || prior->owner == (unsigned)desired->owner);
}

static BOOL full_building_goods(const ExchangeJson *json, const FullObject *desired,
                                const ExportBuilding *prior, unsigned goods[CAMPAIGN_STOCK_COUNT]) {
    memset(goods, 0, sizeof prior->goods);
    if (prior) memcpy(goods, prior->goods, sizeof prior->goods);
    if (!desired->goods) return TRUE;
    unsigned fields[CAMPAIGN_STOCK_COUNT];
    if (!exchange_fields(json, desired->goods, exchange_goods, ARRAYSIZE(exchange_goods), 0, fields))
        return FALSE;
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i)
        if (fields[i] && !exchange_unsigned(json, fields[i], 0, UINT32_MAX, &goods[i])) return FALSE;
    return TRUE;
}

static BOOL full_write_building_goods(unsigned char *building, const unsigned goods[CAMPAIGN_STOCK_COUNT]) {
    if (!memcmp(building + 0x1a, goods, sizeof(unsigned) * CAMPAIGN_STOCK_COUNT)) return TRUE;
    unsigned capacity = ((unsigned (__thiscall *)(void *))0x00470720)(building);
    uint64_t total = 0;
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i) total += goods[i];
    if (total > capacity) {
        if (!capacity || total > 999999 || !campaign_initial_stock_hook_ready) return FALSE;
        memcpy(building + 0x1a, goods, sizeof(unsigned) * CAMPAIGN_STOCK_COUNT);
    } else {
        set_campaign_building_goods(building, goods);
    }
    return !memcmp(building + 0x1a, goods, sizeof(unsigned) * CAMPAIGN_STOCK_COUNT);
}

static BOOL full_apply_building(const ExchangeJson *json, unsigned char *province,
                                const FullObject *desired, const ExportBuilding *prior) {
    unsigned owner = province[0x40a96];
    BOOL existing = full_building_matches_location(prior, desired);
    unsigned training = desired->training_present ? desired->training
        : prior && prior->type == desired->type ? prior->training : 26;
    unsigned goods[CAMPAIGN_STOCK_COUNT];
    if (!full_building_goods(json, desired, prior, goods)) return FALSE;
    if (prior && prior->protected_object) {
        if (!existing || (desired->training_present && training != prior->training)
            || (desired->reserve_present && desired->reserve != prior->reserve))
            return FALSE;
        if (!memcmp(goods, prior->goods, sizeof goods)) return TRUE;
        // Protection prevents replacing the building. The Province editor
        // still allows changing stock in an owned building with storage.
        unsigned char *building = import_building_at(province, &desired->tile);
        return prior->owner == owner && building
            && *(unsigned short *)(building + 0x17) == desired->id
            && ((unsigned (__thiscall *)(void *))0x00470720)(building)
            && full_write_building_goods(building, goods);
    }
    unsigned char *building;
    if (existing) {
        building = import_building_at(province, &desired->tile);
        if (!building || *(unsigned short *)(building + 0x17) != desired->id) return FALSE;
    } else {
        if (desired->owner >= 0 && (unsigned)desired->owner != owner) return FALSE;
        const CampaignBuildingTool *tool = full_building_tool(desired->type);
        if (!tool || campaign_place_building_with_id(province, tool, (GamePoint){0},
                &desired->tile, owner, training, desired->id) != tool->placed) return FALSE;
        building = campaign_building_undo->building;
    }
    if (desired->type == 9 && *(unsigned *)(building + 0x216) != training) {
        if (training != 1 && training != 6 && training != 26) return FALSE;
        if (!*(unsigned *)(building + 0x16a + 4 * training)) return FALSE;
        void **methods = *(void ***)building;
        ((void (__thiscall *)(void *, unsigned))methods[0xd4 / 4])(building, training);
        if (*(unsigned *)(building + 0x216) != training) return FALSE;
    }
    if (desired->reserve_present)
        memcpy(building + 0x17a, &desired->reserve, sizeof desired->reserve);
    return full_write_building_goods(building, goods);
}

/* A live province stamps the building bit into each occupied terrain cell.
   The stock visibility updater expects those cells to still resolve a building. */
static void full_clear_building_terrain(unsigned char *province, const unsigned char *building) {
    if (!building[0x16]) return;
    typedef unsigned char *(__thiscall *TerrainCell)(void *, const GamePoint *);
    unsigned char *map = province + 8;
    unsigned char *cell = ((TerrainCell)0x00417d50)(map, (const GamePoint *)(building + 0x8e));
    const unsigned char *mask;
    unsigned width, height, column_step, row_step;
    memcpy(&mask, building + 0x56, sizeof mask);
    memcpy(&width, building + 0x96, sizeof width);
    memcpy(&height, building + 0x9a, sizeof height);
    memcpy(&column_step, map + 0x4007b, sizeof column_step);
    memcpy(&row_step, map + 0x40083, sizeof row_step);
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            if (!*mask++) continue;
            unsigned char *occupied = cell + 15 * (x * column_step + y * row_step);
            occupied[0] &= (unsigned char)~0x40;
            occupied[5] |= 0x80;
        }
    }
}

static inline BOOL full_replay_province_buildings(const ExchangeJson *json, unsigned list, unsigned char *province,
                                          const ExportBuilding *prior, unsigned count) {
    unsigned short by_id[FULL_BUILDING_ID_LIMIT + 1] = {0};
    unsigned short desired_ids[FULL_BUILDING_ID_LIMIT + 1] = {0};
    for (unsigned i = 0; i < count; ++i) {
        if (!prior[i].id || prior[i].id > FULL_BUILDING_ID_LIMIT) return FALSE;
        by_id[prior[i].id] = (unsigned short)(i + 1);
    }
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject object;
        if (!full_state_read_object(json, i, TRUE, &object)) return FALSE;
        desired_ids[object.id] = 1;
        unsigned index = by_id[object.id];
        if (index && full_building_matches_location(&prior[index - 1], &object))
            desired_ids[object.id] = 2;
    }
    unsigned owner = province[0x40a96];
    for (unsigned i = 0; i < count; ++i) {
        if (desired_ids[prior[i].id] == 2) continue;
        if (prior[i].protected_object) return FALSE;
        unsigned char *building = import_building_at(province, &prior[i].tile);
        unsigned short id;
        if (!building || !campaign_editor_can_remove_building(building, owner, &id)
            || id != prior[i].id || !campaign_building_is_removable(building, id)) return FALSE;
        full_clear_building_terrain(province, building);
        ((CampaignBindBuilding)0x00470cd0)(province + 0x40b1b, building);
    }
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject object;
        if (!full_state_read_object(json, i, TRUE, &object)) return FALSE;
        unsigned index = by_id[object.id];
        if (!full_apply_building(json, province, &object, index ? &prior[index - 1] : NULL)) return FALSE;
    }
    return TRUE;
}

#endif
