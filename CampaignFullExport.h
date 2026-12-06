#ifndef THEOCRACY_CAMPAIGN_FULL_EXPORT_H
#define THEOCRACY_CAMPAIGN_FULL_EXPORT_H

static void write_full_label(FILE *file, const char *name) {
    if (*name) {
        fputs(", \"name\": ", file);
        write_export_text(file, name);
    }
}

static void write_full_tribes(FILE *file, const ExportWorld *world) {
    fputs(",\n  \"tribes\": [", file);
    for (unsigned i = 0; i < EXPORT_TRIBES; ++i) {
        const ExportTribe *tribe = &world->tribes[i];
        fprintf(file, "%s\n    {\"id\": %u", i ? "," : "", i);
        write_full_label(file, tribe->name);
        BOOL enabled = !(world->rules.excluded_tribes & (1u << i));
        fprintf(file, ", \"enabled\": %s, \"provinces\": [", enabled ? "true" : "false");
        BOOL written = FALSE;
        for (unsigned province = 0; province < EXPORT_PROVINCES; ++province) {
            if (world->provinces[province].owner != i) continue;
            fprintf(file, "%s%u", written ? ", " : "", province);
            written = TRUE;
        }
        fputc(']', file);
        if (world->rules.starts[i]) fprintf(file, ", \"start\": %u", world->rules.starts[i] - 1);
        fprintf(file, ", \"jewels\": %u, \"mana\": ", tribe->jewels);
        write_export_amounts(file, exchange_schools, tribe->mana, ARRAYSIZE(tribe->mana));
        fputc('}', file);
    }
    fputs("\n  ]", file);
}

static void write_full_diplomacy(FILE *file, const ExportWorld *world) {
    fputs(",\n  \"diplomacy\": [", file);
    for (unsigned i = 0; i < EXPORT_TRIBES; ++i) {
        for (unsigned j = i + 1; j < EXPORT_TRIBES; ++j) {
            fprintf(file, "%s\n    {\"tribes\": [%u, %u], \"codes\": [%u, %u]}",
                i || j != 1 ? "," : "", i, j, world->tribes[i].relation[j], world->tribes[j].relation[i]);
        }
    }
    fputs("\n  ]", file);
}

static void write_full_roads(FILE *file, const ExportWorld *world) {
    fputs(",\n  \"roads\": [", file);
    for (unsigned i = 0; i < world->roads_used; ++i) {
        const ExportRoad *road = &world->roads[i];
        fprintf(file, "%s\n    {\"provinces\": [%u, %u], \"open\": %s",
            i ? "," : "", road->first, road->last, road->plan.count ? "true" : "false");
        if (road->plan.count) {
            fputs(", \"waypoints\": [", file);
            for (unsigned j = 0; j < road->plan.count; ++j)
                fprintf(file, "%s[%ld, %ld]", j ? ", " : "", road->plan.points[j].x, road->plan.points[j].y);
            fputc(']', file);
        }
        fputc('}', file);
    }
    fputs(world->roads_used ? "\n  ]" : "]", file);
}

static const char *full_building_name(unsigned type) {
    for (unsigned i = 0; i < ARRAYSIZE(campaign_building_tools); ++i)
        if (campaign_building_tools[i].type == type) return campaign_building_tools[i].selected + sizeof "Building:";
    for (unsigned i = 0; i < ARRAYSIZE(campaign_deposit_tools); ++i)
        if (campaign_deposit_tools[i].type == type) return campaign_deposit_tools[i].selected;
    return "";
}

static const char *full_unit_name(unsigned type) {
    for (unsigned i = 0; i < ARRAYSIZE(campaign_unit_tools); ++i)
        if (campaign_unit_tools[i].type == type) return campaign_unit_tools[i].selected + sizeof "Unit:";
    return "";
}

static void write_full_buildings(FILE *file, const ExportBuilding *buildings, unsigned count) {
    fputs(",\n      \"buildings\": [", file);
    for (unsigned i = 0; i < count; ++i) {
        const ExportBuilding *b = &buildings[i];
        fprintf(file, "%s\n        {\"id\": %u, \"type\": %u", i ? "," : "", b->id, b->type);
        write_full_label(file, full_building_name(b->type));
        fprintf(file, ", \"owner\": %u, \"tile\": [%ld, %ld], \"protected\": %s",
            b->owner, b->tile.x, b->tile.y, b->protected_object ? "true" : "false");
        if (b->type == 9) fprintf(file, ", \"training\": %u", b->training);
        if (b->type == 3 || b->type == 14 || b->type == 15) fprintf(file, ", \"reserve\": %u", b->reserve);
        fputs(", \"goods\": ", file);
        write_export_amounts(file, exchange_goods, b->goods, ARRAYSIZE(b->goods));
        fputc('}', file);
    }
    fputs(count ? "\n      ]" : "]", file);
}

static void write_full_units(FILE *file, const ExportUnit *units, unsigned count) {
    fputs(",\n      \"units\": [", file);
    for (unsigned i = 0; i < count; ++i) {
        const ExportUnit *u = &units[i];
        fprintf(file, "%s\n        {\"id\": %u, \"type\": %u", i ? "," : "", u->id, u->type);
        write_full_label(file, full_unit_name(u->type));
        fprintf(file, ", \"tribe\": %u, \"protected\": %s", u->owner, u->protected_object ? "true" : "false");
        if (!u->pending) fprintf(file, ", \"tile\": [%ld, %ld]", u->tile.x, u->tile.y);
        fputc('}', file);
    }
    fputs(count ? "\n      ]" : "]", file);
}

static void write_full_campaign(FILE *file, const ExportWorld *world, const char *name, BOOL fresh) {
    fputs("{\n  \"format\": 2,\n  \"name\": ", file);
    write_export_text(file, name);
    fprintf(file, ",\n  \"template\": \"%s\",\n  \"player_tribe\": %u",
        fresh ? "start-fresh" : "copy-prophecy", world->player);
    write_export_rules(file, &world->rules, TRUE);
    write_full_tribes(file, world);
    write_full_diplomacy(file, world);
    write_full_roads(file, world);
    fputs(",\n  \"provinces\": [", file);
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i) {
        const ExportProvince *province = &world->provinces[i];
        fprintf(file, "%s\n    {\"id\": %u", i ? "," : "", i);
        write_full_label(file, province->name);
        write_full_buildings(file, world->buildings + province->first_building, province->building_count);
        write_full_units(file, world->units + province->first_unit, province->unit_count);
        fputs("\n    }", file);
    }
    fputs("\n  ]\n}\n", file);
}

#endif
