#ifndef THEOCRACY_CAMPAIGN_EXPORT_WRITE_H
#define THEOCRACY_CAMPAIGN_EXPORT_WRITE_H

static void write_export_text(FILE *file, const char *text) {
    fputc('"', file);
    while (*text) {
        unsigned char c = (unsigned char)*text++;
        if (c == '"' || c == '\\') fputc('\\', file);
        if (c < 32) fprintf(file, "\\u%04x", c);
        else fputc(c, file);
    }
    fputc('"', file);
}

static void write_export_amounts(FILE *file, const char *const *names, const unsigned *values, unsigned count) {
    fputc('{', file);
    for (unsigned i = 0; i < count; ++i)
        fprintf(file, "%s\"%s\": %u", i ? ", " : "", names[i], values[i]);
    fputc('}', file);
}

static void write_export_rules(FILE *file, const CampaignRules *rules, BOOL all_missions) {
    fprintf(file, ",\n  \"rules\": {\"victory_provinces\": %u, \"spanish\": ", rules->victory_provinces);
    if (rules->invasion.landfall_count) {
        fputc('[', file);
        for (unsigned i = 0; i < rules->invasion.landfall_count; ++i) {
            CampaignLandfall event = rules->invasion.landfalls[i];
            fprintf(file, "%s{\"date\": [%u, %u, %u], \"landfall\": %u}",
                i ? ", " : "", event.year, event.month, event.day, event.province - 1);
        }
        fputc(']', file);
    } else if (rules->invasion.year && !rules->invasion.count) {
        fprintf(file, "[%u, %u, %u]", rules->invasion.year, rules->invasion.month, rules->invasion.day);
    } else if (rules->invasion.year) {
        const CampaignInvasion *set = &rules->invasion;
        fprintf(file, "{\"date\": [%u, %u, %u], \"landfall\": ", set->year, set->month, set->day);
        if (set->province) fprintf(file, "%u", set->province - 1);
        else fputs("\"random\"", file);
        fprintf(file, ", \"count\": %u}", set->count);
    } else {
        fputs("\"stock\"", file);
    }
    fputs("}", file);
    if (all_missions || rules->missions) {
        fputs(",\n  \"missions\": [", file);
        BOOL written = FALSE;
        for (unsigned i = 1; i <= 11; ++i) {
            BOOL enabled = !(rules->missions & (1u << i));
            if (enabled && !all_missions) continue;
            fprintf(file, "%s{\"id\": %u, \"enabled\": %s}", written ? ", " : "", i,
                enabled ? "true" : "false");
            written = TRUE;
        }
        fputc(']', file);
    }
}

static void write_export_tribes(FILE *file, const ExportWorld *target, const ExportWorld *base) {
    BOOL written = FALSE;
    fputs(",\n  \"tribes\": [", file);
    for (unsigned i = 0; i < EXPORT_TRIBES; ++i) {
        const ExportTribe *a = &target->tribes[i], *b = &base->tribes[i];
        BOOL disabled = (target->rules.excluded_tribes & (1u << i)) != 0;
        BOOL mana = memcmp(a->mana, b->mana, sizeof a->mana) != 0;
        if (!disabled && a->jewels == b->jewels && !mana && !target->rules.starts[i]) continue;
        fprintf(file, "%s\n    {\"id\": %u", written ? "," : "", i);
        written = TRUE;
        if (disabled) {
            fputs(", \"enabled\": false}", file);
            continue;
        }
        if (a->jewels != b->jewels) fprintf(file, ", \"jewels\": %u", a->jewels);
        if (target->rules.starts[i]) fprintf(file, ", \"start\": %u", target->rules.starts[i] - 1);
        if (mana) {
            fputs(", \"mana\": ", file);
            write_export_amounts(file, exchange_schools, a->mana, ARRAYSIZE(a->mana));
        }
        fputc('}', file);
    }
    fputs(written ? "\n  ]" : "]", file);
}

static BOOL write_export_diplomacy(FILE *file, const ExportWorld *target, const ExportWorld *base) {
    static const char *const relations[] = {"hostile", "closed", "open", "trade", "alliance"};
    BOOL written = FALSE;
    fputs(",\n  \"diplomacy\": [", file);
    for (unsigned a = 0; a < EXPORT_TRIBES; ++a) {
        for (unsigned b = a + 1; b < EXPORT_TRIBES; ++b) {
            if (target->rules.excluded_tribes & ((1u << a) | (1u << b))) continue;
            unsigned value = target->tribes[a].relation[b], reverse = target->tribes[b].relation[a];
            if (value == base->tribes[a].relation[b] && reverse == base->tribes[b].relation[a]) continue;
            if (!value || value > ARRAYSIZE(relations) || value != reverse) return FALSE;
            fprintf(file, "%s\n    {\"tribes\": [%u, %u], \"relationship\": \"%s\"}",
                written ? "," : "", a, b, relations[value - 1]);
            written = TRUE;
        }
    }
    fputs(written ? "\n  ]" : "]", file);
    return TRUE;
}

static const ExportRoad *find_export_road(const ExportWorld *world, const ExportRoad *key) {
    for (unsigned i = 0; i < world->roads_used; ++i) {
        const ExportRoad *road = &world->roads[i];
        if ((road->first == key->first && road->last == key->last)
            || (road->first == key->last && road->last == key->first)) return road;
    }
    return NULL;
}

static void write_export_roads(FILE *file, const ExportWorld *target, const ExportWorld *base) {
    BOOL written = FALSE;
    fputs(",\n  \"roads\": [", file);
    for (unsigned i = 0; i < target->roads_used; ++i) {
        const ExportRoad *road = &target->roads[i], *prior = find_export_road(base, road);
        BOOL open = road->plan.count != 0;
        if ((!open || !road->authored) && open == (prior && prior->plan.count != 0)) continue;
        fprintf(file, "%s\n    {\"provinces\": [%u, %u], \"open\": %s",
            written ? "," : "", road->first, road->last, open ? "true" : "false");
        if (open && road->authored) {
            fputs(", \"waypoints\": [", file);
            for (unsigned j = 0; j < road->plan.count; ++j)
                fprintf(file, "%s[%ld, %ld]", j ? ", " : "", road->plan.points[j].x, road->plan.points[j].y);
            fputc(']', file);
        }
        fputc('}', file);
        written = TRUE;
    }
    fputs(written ? "\n  ]" : "]", file);
}

static BOOL export_same_tile(GamePoint a, GamePoint b) {
    return a.x == b.x && a.y == b.y;
}

static const ExportBuilding *find_export_building(const ExportBuilding *items, unsigned count,
                                                   const ExportBuilding *key) {
    for (unsigned i = 0; i < count; ++i)
        if (items[i].type == key->type && items[i].owner == key->owner
            && export_same_tile(items[i].tile, key->tile)) return &items[i];
    return NULL;
}

static BOOL export_valid_tile(GamePoint point) {
    return point.x >= 0 && point.x <= 65535 && point.y >= 0 && point.y <= 65535;
}

static BOOL write_export_buildings(FILE *file, const ExportBuilding *target, unsigned total,
                                    const ExportBuilding *base, unsigned previous, unsigned owner) {
    BOOL written = FALSE;
    fputs(", \"objects\": [", file);
    for (unsigned i = 0; i < previous; ++i) {
        const ExportBuilding *building = &base[i];
        if (find_export_building(target, total, building)) continue;
        if (building->owner != owner || !export_valid_tile(building->tile)
            || !exchange_member(building->type, exchange_building_types, ARRAYSIZE(exchange_building_types))) return FALSE;
        fprintf(file, "%s{\"action\": \"remove\", \"tile\": [%ld, %ld]}",
            written ? ", " : "", building->tile.x, building->tile.y);
        written = TRUE;
    }
    for (unsigned i = 0; i < total; ++i) {
        const ExportBuilding *building = &target[i], *prior = find_export_building(base, previous, building);
        const unsigned empty[CAMPAIGN_STOCK_COUNT] = {0};
        BOOL goods = memcmp(building->goods, prior ? prior->goods : empty, sizeof building->goods) != 0;
        if (prior && !goods && prior->training == building->training) continue;
        if (building->owner != owner || !export_valid_tile(building->tile)) return FALSE;
        if (prior) {
            if (prior->training == building->training) {
                fprintf(file, "%s{\"action\": \"stock\", \"tile\": [%ld, %ld], \"goods\": ",
                    written ? ", " : "", building->tile.x, building->tile.y);
                write_export_amounts(file, exchange_goods, building->goods, CAMPAIGN_STOCK_COUNT);
                fputc('}', file);
                written = TRUE;
                continue;
            }
            // A barracks training selection is part of its authored template.
            if (building->type != 9) return FALSE;
            fprintf(file, "%s{\"action\": \"remove\", \"tile\": [%ld, %ld]}",
                written ? ", " : "", building->tile.x, building->tile.y);
            written = TRUE;
            goods = memcmp(building->goods, empty, sizeof building->goods) != 0;
        }
        if (!exchange_member(building->type, exchange_building_types, ARRAYSIZE(exchange_building_types)))
            return FALSE;
        fprintf(file, "%s{\"action\": \"add\", \"type\": %u, \"tile\": [%ld, %ld]",
            written ? ", " : "", building->type, building->tile.x, building->tile.y);
        if (building->type == 9) fprintf(file, ", \"training\": %u", building->training);
        if (goods) {
            fputs(", \"goods\": ", file);
            write_export_amounts(file, exchange_goods, building->goods, CAMPAIGN_STOCK_COUNT);
        }
        fputc('}', file);
        written = TRUE;
    }
    fputc(']', file);
    return TRUE;
}

static BOOL export_unit_matches(const ExportUnit *a, const ExportUnit *b, unsigned pass) {
    if (a->owner != b->owner || a->type != b->type) return FALSE;
    if (pass == 0) return a->id == b->id && a->legacy_pending == b->legacy_pending && export_same_tile(a->tile, b->tile);
    if (pass == 1) return a->legacy_pending == b->legacy_pending && (a->legacy_pending || export_same_tile(a->tile, b->tile));
    return b->legacy_pending && a->id == b->id;
}

static BOOL write_export_units(FILE *file, const ExportUnit *target, unsigned total,
                               const ExportUnit *base, unsigned previous, unsigned owner) {
    BOOL written = FALSE, ok = TRUE;
    unsigned char old_matched[EXPORT_UNIT_LIMIT / 8 + 1] = {0};
    unsigned char new_matched[EXPORT_UNIT_LIMIT / 8 + 1] = {0};
    unsigned matched = 0;
    for (unsigned pass = 0; pass < 3 && matched < previous; ++pass) {
        for (unsigned i = 0; i < previous; ++i) {
            if (old_matched[i / 8] & (1u << (i % 8))) continue;
            for (unsigned j = 0; j < total; ++j) {
                if ((new_matched[j / 8] & (1u << (j % 8))) || !export_unit_matches(&target[j], &base[i], pass))
                    continue;
                old_matched[i / 8] |= 1u << (i % 8);
                new_matched[j / 8] |= 1u << (j % 8);
                ++matched;
                break;
            }
        }
    }
    if (matched != previous) return FALSE;
    fputs(", \"units\": [", file);
    for (unsigned i = 0; i < total; ++i) {
        if (new_matched[i / 8] & (1u << (i % 8))) continue;
        const ExportUnit *unit = &target[i];
        if (unit->owner != owner || !exchange_member(unit->type, exchange_unit_types, ARRAYSIZE(exchange_unit_types))
            || (!unit->legacy_pending && !export_valid_tile(unit->tile))) {
            ok = FALSE;
            break;
        }
        fprintf(file, "%s{\"type\": %u", written ? ", " : "", unit->type);
        if (!unit->legacy_pending) fprintf(file, ", \"tile\": [%ld, %ld]", unit->tile.x, unit->tile.y);
        fputc('}', file);
        written = TRUE;
    }
    fputc(']', file);
    return ok;
}

static BOOL write_export_provinces(FILE *file, const ExportWorld *target, const ExportWorld *base,
                                  const ExportWorld *normalized, unsigned *bad) {
    BOOL written = FALSE;
    fputs(",\n  \"provinces\": [", file);
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i) {
        const ExportProvince *a = &target->provinces[i], *b = &normalized->provinces[i];
        unsigned owner = a->owner, from = base->provinces[i].owner;
        BOOL ownership = owner != from && (owner != CAMPAIGN_NEUTRAL
            || !(target->rules.excluded_tribes & (1u << from)));
        *bad = i;
        if (ownership && owner >= EXPORT_TRIBES && owner != CAMPAIGN_NEUTRAL) return FALSE;
        const ExportBuilding *buildings = target->buildings + a->first_building;
        const ExportBuilding *previous_buildings = normalized->buildings + b->first_building;
        const ExportUnit *units = target->units + a->first_unit;
        const ExportUnit *previous_units = normalized->units + b->first_unit;
        BOOL buildings_changed = a->building_count != b->building_count
            || memcmp(buildings, previous_buildings, a->building_count * sizeof *buildings) != 0;
        BOOL units_changed = a->unit_count != b->unit_count
            || memcmp(units, previous_units, a->unit_count * sizeof *units) != 0;
        if (!ownership && !buildings_changed && !units_changed) continue;
        fprintf(file, "%s\n    {\"id\": %u", written ? "," : "", i);
        if (ownership) {
            if (owner == CAMPAIGN_NEUTRAL) fputs(", \"owner\": \"neutral\"", file);
            else fprintf(file, ", \"owner\": %u", owner);
        }
        if (buildings_changed && !write_export_buildings(file, buildings, a->building_count,
            previous_buildings, b->building_count, owner)) return FALSE;
        if (units_changed && !write_export_units(file, units, a->unit_count,
            previous_units, b->unit_count, owner)) return FALSE;
        fputc('}', file);
        written = TRUE;
    }
    fputs(written ? "\n  ]" : "]", file);
    return TRUE;
}

#endif
