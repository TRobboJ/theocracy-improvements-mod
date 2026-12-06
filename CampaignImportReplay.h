#ifndef THEOCRACY_CAMPAIGN_IMPORT_REPLAY_H
#define THEOCRACY_CAMPAIGN_IMPORT_REPLAY_H

typedef unsigned char *(__thiscall *ImportTribeRecord)(void *, unsigned);

#include "CampaignExportWorld.h"
#include "CampaignFullRealm.h"

typedef struct {
    CampaignImportStage stage;
    CampaignExchange document;
    ExchangeJson json;
    ExportWorld baseline;
    char *source;
    unsigned province;
    BOOL realm_applied, entering;
    unsigned char *replayed_province;
    unsigned char retained_units[FULL_UNIT_ID_LIMIT / 8 + 1];
    char error[128];
} CampaignImportReplay;

static CampaignImportReplay campaign_import;

static char *read_campaign_import_file(const WCHAR *path, const char **error) {
    enum { EXCHANGE_FILE_LIMIT = 8 * 1024 * 1024 };
    FILE *file = _wfopen(path, L"rb");
    if (!file) {
        *error = "Could not open the JSON campaign.";
        return NULL;
    }
    char *source = malloc(EXCHANGE_FILE_LIMIT + 1);
    size_t bytes = source ? fread(source, 1, EXCHANGE_FILE_LIMIT + 1, file) : 0;
    BOOL valid = bytes && bytes <= EXCHANGE_FILE_LIMIT && !ferror(file)
        && !memchr(source, '\0', bytes);
    fclose(file);
    if (!valid) {
        free(source);
        *error = "Campaign JSON is empty, unreadable, or too large.";
        return NULL;
    }
    source[bytes] = '\0';
    return source;
}

static void cancel_campaign_import(void) {
    discard_campaign_import(&campaign_import.stage);
    release_export_world(&campaign_import.baseline);
    free(campaign_import.json.tokens);
    free(campaign_import.source);
    campaign_import = (CampaignImportReplay){0};
}

/* On success the replay owns source. The title caller owns it on failure. */
static BOOL queue_campaign_import(const char *root, char *source, char *error, size_t capacity) {
    if (campaign_import.source) return FALSE;
    CampaignImportReplay *import = &campaign_import;
    if (!read_campaign_exchange_json(source, &import->json, &import->document, error, capacity))
        return FALSE;
    if (stage_campaign_import(&import->stage, root, import->document.name, import->document.fresh)) {
        char browser_root[MAX_PATH];
        strcpy(browser_root, campaign_browser_root);
        strcpy(campaign_browser_root, import->stage.staging_root);
        BOOL queued = queue_campaign_draft(&import->stage.entry, -1);
        strcpy(campaign_browser_root, browser_root);
        if (queued) {
            campaign_pending_fresh_reset = FALSE;
            campaign_pending_fresh_draft = import->document.fresh;
            import->source = source;
            return TRUE;
        }
    }
    cancel_campaign_import();
    snprintf(error, capacity, "Could not stage the campaign template");
    return FALSE;
}

static BOOL import_province_ownership(const ExchangeJson *json, unsigned fields[4]) {
    unsigned id, owner = CAMPAIGN_NEUTRAL;
    if (!exchange_unsigned(json, fields[0], 0, 43, &id)) return FALSE;
    if (!fields[1]) return TRUE;
    if (json->tokens[fields[1]].kind == EXCHANGE_NUMBER
        && !exchange_unsigned(json, fields[1], 0, 5, &owner)) return FALSE;
    const unsigned char *const *provinces = campaign_provinces();
    if (!provinces || !provinces[id]) return FALSE;
    if (provinces[id][0x40a96] == owner) return TRUE;
    int previous = campaign_claim_tribe;
    campaign_claim_tribe = (int)owner;
    const char *result = transfer_campaign_province(id);
    campaign_claim_tribe = previous;
    return !strcmp(result, "Province owner and starting roster updated");
}

static BOOL import_tribes(const ExchangeJson *json, unsigned list) {
    static const char *const names[] = {"id", "enabled", "start", "jewels", "mana"};
    if (!list) return TRUE;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        unsigned fields[ARRAYSIZE(names)], id, value;
        if (!exchange_fields(json, i, names, ARRAYSIZE(names), 1, fields)
            || !exchange_unsigned(json, fields[0], 0, 5, &id)) return FALSE;
        if (fields[1] && json->tokens[fields[1]].kind == EXCHANGE_FALSE) {
            if (strcmp(exclude_campaign_tribe(id), "Tribe removed. Its provinces are now neutral.")) return FALSE;
            continue;
        }
        if (fields[2]) {
            if (!exchange_unsigned(json, fields[2], 0, 43, &value)) return FALSE;
            campaign_draft_starts[id] = value + 1;
        }
        if (!fields[3] && !fields[4]) continue;
        unsigned jewels = 0;
        if ((fields[3] && !exchange_unsigned(json, fields[3], 0, 999999, &jewels))
            || !apply_import_tribe_resources(json, id, fields[3] != 0, jewels, fields[4])) return FALSE;
    }
    return TRUE;
}

static BOOL import_diplomacy(const ExchangeJson *json, unsigned list) {
    static const char *const names[] = {"tribes", "relationship"};
    static const char *const relations[] = {"hostile", "closed", "open", "trade", "alliance"};
    if (!list) return TRUE;
    void *session = *(void **)0x00610664;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        unsigned fields[2], tribes[2];
        if (!exchange_fields(json, i, names, ARRAYSIZE(names), 3, fields)
            || !exchange_pair(json, fields[0], 5, TRUE, tribes)) return FALSE;
        int selection = exchange_choice(json, fields[1], relations, ARRAYSIZE(relations));
        if (selection < 0) return FALSE;
        unsigned value = (unsigned)selection + 1;
        for (unsigned side = 0; side < 2; ++side) {
            unsigned a = tribes[side], b = tribes[1 - side];
            unsigned char *record = ((ImportTribeRecord)0x004acff0)(session, a);
            if (!record || *record != a) return FALSE;
            ((void (__thiscall *)(void *, unsigned))0x00542f30)(record, b);
            memcpy(record + 5 + 4 * b, &value, sizeof value);
        }
    }
    return TRUE;
}

static BOOL import_roads(const ExchangeJson *json, unsigned list, const ExportWorld *baseline) {
    static const char *const names[] = {"provinces", "open", "waypoints"};
    if (!list) return TRUE;
    uint64_t seen[FULL_PROVINCES] = {0};
    unsigned passes = baseline ? 2 : 1;
    for (unsigned pass = 0; pass < passes; ++pass)
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        unsigned fields[3], ends[2];
        if (!exchange_fields(json, i, names, ARRAYSIZE(names), 3, fields)
            || !exchange_pair(json, fields[0], 43, TRUE, ends)) return FALSE;
        BOOL open = json->tokens[fields[1]].kind == EXCHANGE_TRUE;
        seen[ends[0]] |= UINT64_C(1) << ends[1];
        seen[ends[1]] |= UINT64_C(1) << ends[0];
        if (baseline && open != (pass == 0)) continue;
        CampaignRoadPlan plan = {0};
        if (fields[2]) {
            unsigned end = json->tokens[fields[2]].next;
            for (unsigned p = fields[2] + 1; p < end; p = json->tokens[p].next) ++plan.count;
            if (plan.count < 2) return FALSE;
            plan.points = HeapAlloc(GetProcessHeap(), 0, plan.count * sizeof *plan.points);
            if (!plan.points) return FALSE;
            unsigned cursor = 0;
            for (unsigned p = fields[2] + 1; p < end; p = json->tokens[p].next) {
                unsigned point[2];
                if (!exchange_pair(json, p, 1023, FALSE, point)) {
                    HeapFree(GetProcessHeap(), 0, plan.points);
                    return FALSE;
                }
                plan.points[cursor++] = (GamePoint){(LONG)point[0], (LONG)point[1]};
            }
        }
        BOOL unchanged = FALSE;
        if (baseline) {
            for (unsigned r = 0; r < baseline->roads_used; ++r) {
                const ExportRoad *prior = &baseline->roads[r];
                BOOL reverse = prior->first == ends[1] && prior->last == ends[0];
                if (!reverse && (prior->first != ends[0] || prior->last != ends[1])) continue;
                unchanged = open == (prior->plan.count != 0);
                if (unchanged && open && plan.count) {
                    unchanged = prior->plan.count == plan.count;
                    for (unsigned p = 0; unchanged && p < plan.count; ++p) {
                        GamePoint point = prior->plan.points[reverse ? plan.count - p - 1 : p];
                        unchanged = point.x == plan.points[p].x && point.y == plan.points[p].y;
                    }
                }
                break;
            }
        }
        const char *notice = unchanged ? (open ? "Road already open" : "Road already closed")
            : set_campaign_road_path(ends[0], ends[1], open, plan);
        if (plan.points) HeapFree(GetProcessHeap(), 0, plan.points);
        if (open ? strcmp(notice, "Road already open") && strcmp(notice, "Road added to draft")
                        && strcmp(notice, "Authored road reopened") && strcmp(notice, "Authored road updated")
                 : strcmp(notice, "Road already closed") && strcmp(notice, "Road closed. Save the draft to keep it."))
            return FALSE;
    }
    if (baseline) {
        for (unsigned i = 0; i < baseline->roads_used; ++i) {
            const ExportRoad *road = &baseline->roads[i];
            if (!road->plan.count || (seen[road->first] & (UINT64_C(1) << road->last))) continue;
            const char *notice = set_campaign_road_path(road->first, road->last, FALSE, (CampaignRoadPlan){0});
            if (strcmp(notice, "Road closed. Save the draft to keep it.")) return FALSE;
        }
    }
    return TRUE;
}

static BOOL import_full_tribes(const CampaignImportReplay *import) {
    const ExchangeJson *json = &import->json;
    unsigned list = import->document.tribes;
    FullTribe tribes[FULL_TRIBES];
    unsigned owners[FULL_PROVINCES];
    for (unsigned p = 0; p < FULL_PROVINCES; ++p) owners[p] = CAMPAIGN_NEUTRAL;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullTribe tribe;
        if (!full_state_read_tribe(json, i, &tribe)) return FALSE;
        tribes[tribe.id] = tribe;
        for (unsigned p = 0; p < FULL_PROVINCES; ++p)
            if (tribe.provinces & (UINT64_C(1) << p)) owners[p] = tribe.id;
    }

    const unsigned char *const *provinces = campaign_provinces();
    if (!provinces) return FALSE;
    int previous = campaign_claim_tribe;
    for (unsigned p = 0; p < FULL_PROVINCES; ++p) {
        if (!provinces[p]) return FALSE;
        unsigned old = provinces[p][0x40a96], owner = owners[p];
        if (old == owner) continue;
        if (old >= FULL_TRIBES && old != CAMPAIGN_NEUTRAL) {
            if (owner == CAMPAIGN_NEUTRAL) continue; // Template-owned special faction.
            return FALSE;
        }
        if (old < FULL_TRIBES && !tribes[old].enabled && owner == CAMPAIGN_NEUTRAL) continue;
        campaign_claim_tribe = (int)owner;
        const char *result = transfer_campaign_province_staged(p, TRUE);
        campaign_claim_tribe = previous;
        if (strcmp(result, "Province owner and starting roster updated")) return FALSE;
    }
    for (unsigned id = 0; id < FULL_TRIBES; ++id) {
        const FullTribe *tribe = &tribes[id];
        BOOL excluded = (campaign_draft_excluded_tribes & (1u << id)) != 0;
        if (tribe->enabled && excluded) return FALSE;
        if (!tribe->enabled && !excluded
            && strcmp(exclude_campaign_tribe(id), "Tribe removed. Its provinces are now neutral."))
            return FALSE;
        campaign_draft_starts[id] = tribe->start_present ? tribe->start + 1 : 0;
        if (!apply_import_tribe_resources(json, id, TRUE, tribe->jewels, tribe->mana)) return FALSE;
    }
    return campaign_start_owners_valid(campaign_draft_starts)
        && campaign_player_owns_province((unsigned)import->document.player);
}

static const char *apply_import_realm(CampaignImportReplay *import) {
    const CampaignExchange *document = &import->document;
    const ExchangeJson *json = &import->json;
    if (document->fresh && !reset_fresh_campaign()) return "Start Fresh template failed";
    CampaignRules rules = {.missions = campaign_draft_missions, .victory_provinces = campaign_draft_victory,
                           .invasion = campaign_draft_invasion};
    if (!apply_exchange_rules(json, document, editable_campaign_missions(PLAYER_FACING_MISSION_BITS), &rules))
        return "Campaign rules cannot be applied";
    if (rules.invasion.year || rules.invasion.landfall_count) {
        void *realm = *(void **)0x006115e8;
        if (!campaign_invasion_hooks_ready || !realm || campaign_invasion_day(rules.invasion)
            <= ((unsigned (__thiscall *)(void *))0x004420a0)(realm)) return "Invasion date must be in the future";
    }
    campaign_draft_missions = campaign_disabled_missions = rules.missions;
    campaign_draft_victory = rules.victory_provinces;
    campaign_draft_invasion = rules.invasion;
    campaign_next_player_tribe = document->player;
    if (document->format == 2) {
        if (!import_full_tribes(import)) return "Full ownership or tribe resources cannot be applied";
        if (!full_apply_diplomacy(json, document->diplomacy)) return "Diplomacy cannot be applied";
        ExportWorld baseline;
        if (!capture_export_world(&baseline)) return "Could not read the template road network";
        BOOL roads_applied = import_roads(json, document->roads, &baseline);
        release_export_world(&baseline);
        if (!roads_applied) return "A requested road cannot be applied";
    } else {
    if (document->provinces) {
        for (unsigned i = document->provinces + 1; i < json->tokens[document->provinces].next;
             i = json->tokens[i].next) {
            unsigned fields[4];
            if (!exchange_province_fields(json, i, fields) || !import_province_ownership(json, fields))
                return "Province ownership cannot be applied";
        }
    }
    if (!import_tribes(json, document->tribes) || !campaign_start_owners_valid(campaign_draft_starts)
        || (document->player >= 0 && !campaign_player_owns_province((unsigned)document->player)))
        return "Tribe settings or starting provinces are invalid";
    if (!import_diplomacy(json, document->diplomacy)) return "Diplomacy cannot be applied";
    if (!import_roads(json, document->roads, NULL)) return "A requested road cannot be applied";
    }
    return NULL;
}

static unsigned char *import_building_at(unsigned char *province, const GamePoint *tile) {
    unsigned char *building, *next;
    memcpy(&building, province + 0x40b1f, sizeof building);
    for (; building; building = next) {
        memcpy(&next, building + 4, sizeof next);
        if (!next) break;
        GamePoint origin;
        memcpy(&origin, building + 0x8e, sizeof origin);
        if (origin.x == tile->x && origin.y == tile->y) return building;
    }
    return NULL;
}

static BOOL import_building_stock(const ExchangeJson *json, unsigned index, unsigned char *building) {
    typedef unsigned (__thiscall *ReadGoods)(void *, unsigned);
    unsigned fields[CAMPAIGN_STOCK_COUNT], goods[CAMPAIGN_STOCK_COUNT], total = 0;
    if (!exchange_fields(json, index, exchange_goods, ARRAYSIZE(exchange_goods), 0, fields)) return FALSE;
    unsigned capacity = ((unsigned (__thiscall *)(void *))0x00470720)(building);
    ReadGoods read = (ReadGoods)0x00408580;
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i) {
        goods[i] = read(building, i);
        if (fields[i] && !exchange_unsigned(json, fields[i], 0, 999999, &goods[i])) return FALSE;
        if (goods[i] > capacity - total) return FALSE;
        total += goods[i];
    }
    if (!capacity) return FALSE;
    set_campaign_building_goods(building, goods);
    for (unsigned i = 0; i < CAMPAIGN_STOCK_COUNT; ++i)
        if (read(building, i) != goods[i]) return FALSE;
    return TRUE;
}

#include "CampaignFullBuildings.h"

static BOOL full_unit_same(const ExportUnit *unit, const FullObject *desired) {
    return unit && unit->type == desired->type
        && (desired->owner < 0 || unit->owner == (unsigned)desired->owner)
        && (unit->protected_object || (unit->pending != desired->positioned
            && (!desired->positioned || (unit->tile.x == desired->tile.x && unit->tile.y == desired->tile.y))));
}

static BOOL full_units_match(const ExchangeJson *json, unsigned list, const ExportUnit *units,
                             unsigned count) {
    unsigned seen = 0;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject object;
        if (!full_state_read_object(json, i, FALSE, &object)) return FALSE;
        const ExportUnit *unit = NULL;
        for (unsigned j = 0; j < count; ++j)
            if (units[j].id == object.id) { unit = &units[j]; break; }
        if (!full_unit_same(unit, &object)) return FALSE;
        ++seen;
    }
    return seen == count;
}

static const ExportUnit *full_find_unit(const ExportUnit *units, unsigned count, unsigned id) {
    for (unsigned i = 0; i < count; ++i)
        if (units[i].id == id) return &units[i];
    return NULL;
}

static BOOL full_find_spawn_tile(unsigned char *province, GamePoint *tile) {
    // Stock newborn placement uses this province seed directly in unit grid coordinates.
    GamePoint seed;
    memcpy(&seed, province + 0x40f55, sizeof seed);
    typedef unsigned char (__thiscall *PointInGrid)(void *, const GamePoint *);
    if (!((PointInGrid)0x00431600)(province + 8 + 0x40090, &seed)) return FALSE;
    for (LONG radius = 0; radius <= 64; radius += 2) {
        for (LONG y = -radius; y <= radius; y += 2) {
            for (LONG x = -radius; x <= radius; x += 2) {
                if (labs(x) != radius && labs(y) != radius) continue;
                GamePoint candidate = {seed.x + x, seed.y + y};
                if (!campaign_available_unit_tile(province, &candidate)) continue;
                *tile = candidate;
                return TRUE;
            }
        }
    }
    return FALSE;
}

static void fail_campaign_import(const char *reason);

static BOOL fail_replay_unit(unsigned id, const char *reason) {
    char detail[96];
    snprintf(detail, sizeof detail, "Unit %u: %s", id, reason);
    fail_campaign_import(detail);
    return FALSE;
}

static void retain_campaign_import_unit(unsigned id) {
    if (id <= FULL_UNIT_ID_LIMIT) campaign_import.retained_units[id / 8] |= 1u << (id % 8);
}

static BOOL prune_campaign_import_roster(unsigned char *province) {
    typedef void (__thiscall *DestroyUnit)(void *, unsigned);
    unsigned char *roster = province + 0x40b7f + 0x30 * province[0x40a96];
    for (unsigned list = 0; list < 2; ++list) {
        void *head = roster + 0x18 * list;
        for (unsigned char *unit = ((ChildIterator)0x00418eb0)(head), *next; unit; unit = next) {
            next = ((ChildIterator)0x00418ec0)(unit);
            unsigned short id;
            memcpy(&id, unit + 0x94, sizeof id);
            if (id <= FULL_UNIT_ID_LIMIT && (campaign_import.retained_units[id / 8] & (1u << (id % 8))))
                continue;
            if (!prepare_campaign_unit_removal(province, unit, TRUE))
                return fail_replay_unit(id, "stock reinforcements cannot be removed");
            ((GameMethod)0x004a5800)(unit);
            ((DestroyUnit)(*(void ***)unit)[0])(unit, 1);
        }
    }
    return TRUE;
}

static BOOL full_replay_units(const ExchangeJson *json, unsigned list, unsigned char *province,
                              const ExportUnit *units, unsigned count, BOOL inactive_mission, BOOL reconcile) {
    typedef void (__thiscall *SetPosition)(void *, const GamePoint *);
    typedef unsigned char *(__cdecl *CreateDetachedUnit)(const GamePoint *, unsigned, unsigned);
    typedef void (__thiscall *DestroyUnit)(void *, unsigned);
    unsigned char **registry = (void *)0x006181d8;
    const GamePoint pending = {-1, -1};
    unsigned owner = province[0x40a96];
    memset(campaign_import.retained_units, 0, sizeof campaign_import.retained_units);
    for (unsigned j = 0; j < count; ++j) {
        const ExportUnit *unit = &units[j];
        FullObject desired = {0};
        for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
            if (!full_state_read_object(json, i, FALSE, &desired)) return FALSE;
            if (desired.id == unit->id) break;
            desired.id = 0;
        }
        if (desired.id && full_unit_same(unit, &desired)) continue;
        unsigned char *live = registry[unit->id];
        BOOL replaceable_mission_unit = inactive_mission && unit->owner == owner
            && full_campaign_unit_type(unit->type);
        if (!live || (!replaceable_mission_unit && (unit->protected_object || live[0x92])))
            return fail_replay_unit(unit->id, "template unit cannot be replaced");
        if (desired.id && desired.type == unit->type
            && (desired.owner < 0 || (unsigned)desired.owner == unit->owner)) {
            if (!desired.positioned) return FALSE;
            continue;
        }
        if (live[0x92]) ((GameMethod)0x00496af0)(live);
        if (live[0x93]) ((void (__thiscall *)(void *, void *))0x004d04f0)(province, live);
        ((GameMethod)0x004a5800)(live);
        ((DestroyUnit)(*(void ***)live)[0])(live, 1);
        if (registry[unit->id]) return FALSE;
    }
    // Reserve explicit positions before filling the spawn area.
    for (unsigned automatic = 0; automatic < 2; ++automatic)
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject desired;
        if (!full_state_read_object(json, i, FALSE, &desired)) return FALSE;
        if (desired.positioned == (BOOL)automatic) continue;
        const ExportUnit *prior = full_find_unit(units, count, desired.id);
        unsigned char *live = prior ? registry[desired.id] : NULL;
        BOOL matching_type = live && live[0xaf] == desired.type
            && (desired.owner < 0 || live[0xae] == (unsigned)desired.owner);
        if (matching_type && full_unit_same(prior, &desired)) {
            retain_campaign_import_unit(desired.id);
            continue;
        }
        // Province entry can specialize a template unit for an AI group.
        // Keep it intact until the stock exit has dismantled that group.
        if (live && !matching_type) {
            if (!reconcile) return fail_replay_unit(desired.id, "active mission unit cannot be replaced");
            live = NULL;
        }
        if ((desired.owner >= 0 && (unsigned)desired.owner != owner)
            || !full_campaign_unit_type(desired.type))
            return fail_replay_unit(desired.id, "unsupported tribe or type");
        if (desired.positioned && !campaign_available_unit_tile(province, &desired.tile)) return FALSE;
        if (!desired.positioned) {
            if (!full_find_spawn_tile(province, &desired.tile))
                return fail_replay_unit(desired.id, "no free starting tile");
            desired.positioned = TRUE;
        }
        BOOL created = live == NULL;
        unsigned short id = (unsigned short)desired.id;
        if (created) {
            BOOL preserve_id = registry[desired.id] == NULL;
            live = ((CreateDetachedUnit)0x004a5da0)(&pending, desired.type, owner);
            if (!live) return FALSE;
            memcpy(&id, live + 0x94, sizeof id);
            if (registry[id] != live) return FALSE;
            if (preserve_id && id != desired.id) {
                ((void (__thiscall *)(void *, unsigned))0x00470810)(registry, id);
                ((void (__thiscall *)(void *, void *, unsigned))0x00469350)(registry, live, desired.id);
                id = (unsigned short)desired.id;
                memcpy(live + 0x94, &id, sizeof id);
            }
            ((void (__thiscall *)(void *, void *))0x004d4140)(province, live);
        }
        if (desired.positioned) {
            if (live[0x93]) ((void (__thiscall *)(void *, void *))0x004d04f0)(province, live);
            ((SetPosition)0x004127d0)(live, &desired.tile);
            if (((unsigned char (__thiscall *)(void *))(*(void ***)province)[0xd8 / 4])(province))
                ((GameMethod)0x004965f0)(live);
            short grid[2];
            memcpy(grid, live + 0xe3, sizeof grid);
            if (grid[0] != desired.tile.x || grid[1] != desired.tile.y)
                return fail_replay_unit(desired.id, "engine rejected starting tile");
            CampaignPlacement *placement = HeapAlloc(GetProcessHeap(), 0, sizeof *placement);
            if (!placement) return FALSE;
            *placement = (CampaignPlacement){.next = campaign_placements, .province = province,
                .unit = live, .point = desired.tile, .id = id};
            campaign_placements = placement;
        }
        retain_campaign_import_unit(id);
    }
    // Some province exits restore stock AI forces. Keep only the selected
    // owner's authored roster once the game has released its live groups.
    if (reconcile) campaign_import.replayed_province = province;
    return TRUE;
}

static BOOL full_buildings_match(const ExchangeJson *json, unsigned list,
                                 const ExportBuilding *buildings, unsigned count) {
    unsigned seen = 0;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject object;
        if (!full_state_read_object(json, i, TRUE, &object)) return FALSE;
        const ExportBuilding *building = NULL;
        for (unsigned j = 0; j < count; ++j)
            if (buildings[j].id == object.id) { building = &buildings[j]; break; }
        unsigned goods[CAMPAIGN_STOCK_COUNT];
        if (!full_building_matches_location(building, &object)
            || (object.training_present && object.training != building->training)
            || (object.reserve_present && object.reserve != building->reserve)
            || !full_building_goods(json, &object, building, goods)
            || memcmp(goods, building->goods, sizeof goods)) return FALSE;
        ++seen;
    }
    return seen == count;
}

static BOOL import_building_edit(const ExchangeJson *json, unsigned index, unsigned char *province) {
    static const char *const names[] = {"action", "tile", "type", "training", "goods"};
    static const char *const actions[] = {"add", "remove", "stock"};
    unsigned fields[5], coordinates[2], type, training = 26;
    if (!exchange_fields(json, index, names, ARRAYSIZE(names), 3, fields)
        || !exchange_pair(json, fields[1], 65535, FALSE, coordinates)) return FALSE;
    GamePoint tile = {(LONG)coordinates[0], (LONG)coordinates[1]};
    unsigned owner = province[0x40a96];
    unsigned char *building;
    int action = exchange_choice(json, fields[0], actions, ARRAYSIZE(actions));
    if (action == 0) {
        if (!exchange_unsigned(json, fields[2], 0, 23, &type)
            || (fields[3] && !exchange_unsigned(json, fields[3], 0, 26, &training))) return FALSE;
        const CampaignBuildingTool *tool = NULL;
        for (unsigned i = 0; i < ARRAYSIZE(campaign_building_tools); ++i)
            if (campaign_building_tools[i].type == type) tool = &campaign_building_tools[i];
        for (unsigned i = 0; i < ARRAYSIZE(campaign_deposit_tools); ++i)
            if (campaign_deposit_tools[i].type == type) tool = &campaign_deposit_tools[i];
        if (!tool || campaign_place_building_at(province, tool, (GamePoint){0}, &tile, owner, training)
            != tool->placed) return FALSE;
        building = campaign_building_undo->building;
    } else {
        // Existing structures are addressed by their exact native anchor.
        building = import_building_at(province, &tile);
        if (!building || *(unsigned short *)(building + 0x3a) != owner) return FALSE;
        if (fields[2] && (!exchange_unsigned(json, fields[2], 0, 23, &type)
            || campaign_registered_building_type(building) != type)) return FALSE;
        if (action == 1) {
            unsigned short id;
            if (!campaign_editor_can_remove_building(building, owner, &id)
                || !campaign_building_is_removable(building, id)) return FALSE;
            ((CampaignBindBuilding)0x00470cd0)(province + 0x40b1b, building);
            return TRUE;
        }
    }
    return !fields[4] || import_building_stock(json, fields[4], building);
}

static BOOL import_unit_edit(const ExchangeJson *json, unsigned index, unsigned char *province) {
    static const char *const names[] = {"type", "tile", "count"};
    unsigned fields[3], type, count = 1, coordinates[2];
    if (!exchange_fields(json, index, names, ARRAYSIZE(names), 1, fields)
        || !exchange_unsigned(json, fields[0], 0, 26, &type)
        || (fields[2] && !exchange_unsigned(json, fields[2], 1, 255, &count))) return FALSE;
    const CampaignUnitTool *tool = NULL;
    for (unsigned i = 0; i < ARRAYSIZE(campaign_unit_tools); ++i)
        if (campaign_unit_tools[i].type == type) tool = &campaign_unit_tools[i];
    if (!tool) return FALSE;
    unsigned owner = province[0x40a96];
    if (fields[1]) {
        if (!exchange_pair(json, fields[1], 65535, FALSE, coordinates)) return FALSE;
        GamePoint point = {(LONG)coordinates[0], (LONG)coordinates[1]};
        return campaign_place_unit_at(province, tool, point, owner) == tool->placed;
    }
    GamePoint map, center;
    memcpy(&map, province + 8 + 0x40047, sizeof map);
    const GamePoint midpoint = {map.x / 2, map.y / 2};
    ((CampaignProjectPoint)0x00432430)(&center, &midpoint);
    for (LONG radius = 0; radius <= 64; ++radius) {
        for (LONG y = -radius; y <= radius; ++y) {
            for (LONG x = -radius; x <= radius; ++x) {
                if (labs(x) != radius && labs(y) != radius) continue;
                GamePoint point = {center.x + x, center.y + y};
                if (!campaign_available_unit_tile(province, &point)) continue;
                if (campaign_place_unit_at(province, tool, point, owner) != tool->placed) return FALSE;
                if (!--count) return TRUE;
            }
        }
    }
    return FALSE;
}

static void fail_campaign_import(const char *reason) {
    snprintf(campaign_import.error, sizeof campaign_import.error, "Import failed. %s", reason);
    campaign_editor_notice = campaign_import.error;
    campaign_province_notice = campaign_import.error;
}

static void fail_full_province_import(const char *reason, unsigned id) {
    char detail[96];
    snprintf(detail, sizeof detail, "%s in province %u", reason, id);
    fail_campaign_import(detail);
}

static BOOL step_campaign_import_province(unsigned char *province) {
    CampaignImportReplay *import = &campaign_import;
    if (!import->source || import->error[0] || !import->entering) return FALSE;
    if (*(void **)0x00610428 != province + 8 || !*(void **)(province + 0x40043)) return TRUE;
    ExchangeJson *json = &import->json;
    unsigned fields[4];
    if (import->document.format == 2) {
        unsigned id;
        if (!full_state_province_fields(json, import->province, fields)
            || !exchange_unsigned(json, fields[0], 0, FULL_PROVINCES - 1, &id)) {
            fail_campaign_import("Invalid full-state province record");
        } else {
            const ExportProvince *prior = &import->baseline.provinces[id];
            BOOL reconcile = !campaign_province_has_enabled_mission(id);
            if (!full_replay_province_buildings(json, fields[2], province,
                    import->baseline.buildings + prior->first_building, prior->building_count))
                fail_full_province_import("Invalid full-state building edit", id);
            else if (!full_units_match(json, fields[3], import->baseline.units + prior->first_unit,
                                      prior->unit_count)
                && !full_replay_units(json, fields[3], province,
                    import->baseline.units + prior->first_unit, prior->unit_count,
                    prophecy_mission_slots[id] && reconcile, reconcile) && !import->error[0])
                fail_full_province_import("Invalid full-state starting unit edit", id);
        }
    } else if (!exchange_province_fields(json, import->province, fields)) {
        fail_campaign_import("Invalid province edits");
    } else {
        for (unsigned group = 2; group < 4 && !import->error[0]; ++group) {
            unsigned list = fields[group];
            if (!list) continue;
            for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
                BOOL ok = group == 2 ? import_building_edit(json, i, province) : import_unit_edit(json, i, province);
                if (!ok) {
                    fail_campaign_import(group == 2 ? "Invalid building or deposit placement"
                                                     : "Invalid starting unit placement");
                    break;
                }
            }
        }
    }
    import->province = json->tokens[import->province].next;
    import->entering = FALSE;
    campaign_discard_province_edits = import->error[0] != '\0';
    province[0x40a95] = 1;
    return TRUE;
}

static BOOL step_campaign_import_realm(void) {
    CampaignImportReplay *import = &campaign_import;
    if (!import->source) return FALSE;
    const void *engine = *(void **)0x006c030c;
    if (!campaign_editing || !engine || has_modal(engine) || !realm_stock_prophecy()
        || !prophecy_overlay_data_ready
        || *(void **)0x006a42a8) return TRUE;
    if (import->error[0]) {
        strcpy(campaign_exchange_notice, import->error);
        campaign_show_import_error = TRUE;
        campaign_editor_notice = campaign_province_notice = NULL;
        ((void (__cdecl *)(void))0x00494900)();
        return TRUE;
    }
    if (import->replayed_province) {
        unsigned char *province = import->replayed_province;
        import->replayed_province = NULL;
        if (!prune_campaign_import_roster(province)) return TRUE;
    }
    if (import->entering) {
        fail_campaign_import("Province could not open");
        return TRUE;
    }
    if (!import->realm_applied) {
        const char *error = apply_import_realm(import);
        if (error) {
            fail_campaign_import(error);
            return TRUE;
        }
        if (import->document.format == 2 && !capture_export_world(&import->baseline)) {
            fail_campaign_import("Could not read template province objects");
            return TRUE;
        }
        import->realm_applied = TRUE;
        if (import->document.provinces) import->province = import->document.provinces + 1;
    }
    ExchangeJson *json = &import->json;
    while (import->province && import->province < json->tokens[import->document.provinces].next) {
        unsigned fields[4], id;
        BOOL full = import->document.format == 2;
        BOOL valid = full ? full_state_province_fields(json, import->province, fields)
            : exchange_province_fields(json, import->province, fields);
        if (!valid
            || !exchange_unsigned(json, fields[0], 0, 43, &id)) {
            fail_campaign_import("Invalid province identity");
            return TRUE;
        }
        BOOL changed;
        if (full) {
            const ExportProvince *prior = &import->baseline.provinces[id];
            changed = !full_units_match(json, fields[3],
                    import->baseline.units + prior->first_unit, prior->unit_count)
                || !full_buildings_match(json, fields[2],
                import->baseline.buildings + prior->first_building, prior->building_count);
        } else {
            changed = (fields[2] && json->tokens[fields[2]].next > fields[2] + 1)
                || (fields[3] && json->tokens[fields[3]].next > fields[3] + 1);
        }
        if (changed) {
            import->entering = TRUE;
            if (!enter_campaign_province(id, TRUE)) fail_campaign_import("Province could not open");
            return TRUE;
        }
        import->province = json->tokens[import->province].next;
    }
    char destination[MAX_PATH];
    int written = snprintf(destination, sizeof destination, "%s\\%s\\drafts\\%s",
        import->stage.root, import->stage.entry.id, import->stage.entry.revision);
    if (written < 0 || (size_t)written + sizeof("\\save00.tsg") > sizeof destination
        || !((unsigned char (__cdecl *)(const char *))0x00492860)("save/save00.tsg")
        || !commit_campaign_import(&import->stage)) {
        fail_campaign_import("Could not write Draft 1");
        return TRUE;
    }
    strcpy(custom_campaign_save_directory, destination);
    for (int slot = 0; slot < 10; ++slot)
        TheocracyCampaignSlotPath(slot, custom_campaign_slot_paths[slot], MAX_PATH);
    cancel_campaign_import();
    campaign_editor_notice = "Campaign imported. Draft 1 saved.";
    return TRUE;
}

#endif
