#ifndef THEOCRACY_CAMPAIGN_EXCHANGE_H
#define THEOCRACY_CAMPAIGN_EXCHANGE_H

#include "CampaignExchangeJson.h"

static BOOL exchange_fields(const ExchangeJson *json, unsigned index,
                            const char *const *names, unsigned count,
                            unsigned required, unsigned *fields) {
    const ExchangeToken *tokens = json->tokens;
    if (tokens[index].kind != EXCHANGE_OBJECT) return FALSE;
    memset(fields, 0, count * sizeof *fields);
    unsigned seen = 0;
    for (unsigned key = index + 1; key < tokens[index].next;) {
        char name[32];
        if (!exchange_token_text(tokens[key], name, sizeof name)) return FALSE;
        unsigned field = 0;
        while (field < count && strcmp(name, names[field])) ++field;
        if (field == count || (seen & (1u << field))) return FALSE;
        seen |= 1u << field;
        fields[field] = key + 1;
        key = tokens[key + 1].next;
    }
    return (seen & required) == required;
}

static BOOL exchange_unsigned(const ExchangeJson *json, unsigned index,
                              unsigned low, unsigned high, unsigned *value) {
    return index && exchange_token_number(json->tokens[index], high, value) && *value >= low;
}

static int exchange_choice(const ExchangeJson *json, unsigned index,
                           const char *const *choices, unsigned count) {
    char value[32];
    if (index && exchange_token_text(json->tokens[index], value, sizeof value))
        for (unsigned i = 0; i < count; ++i)
            if (!strcmp(value, choices[i])) return (int)i;
    return -1;
}

static BOOL exchange_boolean(const ExchangeJson *json, unsigned index) {
    return index && (json->tokens[index].kind == EXCHANGE_FALSE
                    || json->tokens[index].kind == EXCHANGE_TRUE);
}

static BOOL exchange_pair(const ExchangeJson *json, unsigned index, unsigned limit,
                          BOOL distinct, unsigned out[2]) {
    const ExchangeToken *tokens = json->tokens;
    return index && tokens[index].kind == EXCHANGE_ARRAY && tokens[index].next == index + 3
        && exchange_unsigned(json, index + 1, 0, limit, out)
        && exchange_unsigned(json, index + 2, 0, limit, out + 1)
        && (!distinct || out[0] != out[1]);
}

static BOOL exchange_member(unsigned value, const unsigned *allowed, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        if (value == allowed[i]) return TRUE;
    return FALSE;
}

static const char *const exchange_goods[] = {"corn", "meat", "wood", "stone", "gold", "jade"};
static const char *const exchange_schools[] = {"sun", "moon", "stars", "nature", "spirit"};
static const unsigned exchange_unit_types[] = {1, 6, 15, 20, 25, 26};
static const unsigned exchange_building_types[] = {0, 3, 9, 14, 15, 23};

static BOOL exchange_amounts(const ExchangeJson *json, unsigned index, const char *const *names,
                             unsigned count) {
    unsigned fields[6], value;
    if (!exchange_fields(json, index, names, count, 0, fields)) return FALSE;
    for (unsigned i = 0; i < count; ++i)
        if (fields[i] && !exchange_unsigned(json, fields[i], 0, 999999, &value)) return FALSE;
    return TRUE;
}

static BOOL exchange_object_edit(const ExchangeJson *json, unsigned index) {
    static const char *const names[] = {"action", "tile", "type", "training", "goods"};
    static const char *const actions[] = {"add", "remove", "stock"};
    static const unsigned trainees[] = {1, 6, 26};
    unsigned fields[ARRAYSIZE(names)], tile[2], type = 0, trainee;
    if (!exchange_fields(json, index, names, ARRAYSIZE(names), 3, fields)
        || !exchange_pair(json, fields[1], 65535, FALSE, tile)) return FALSE;
    int action = exchange_choice(json, fields[0], actions, ARRAYSIZE(actions));
    if (action < 0 || (action == 0 && !fields[2]) || (action == 2 && !fields[4])) return FALSE;
    if (fields[2] && (!exchange_unsigned(json, fields[2], 0, 23, &type)
        || !exchange_member(type, exchange_building_types, ARRAYSIZE(exchange_building_types)))) return FALSE;
    if (fields[3] && (action != 0 || type != 9 || !exchange_unsigned(json, fields[3], 0, 26, &trainee)
        || !exchange_member(trainee, trainees, ARRAYSIZE(trainees)))) return FALSE;
    return !fields[4] || (action != 1 && exchange_amounts(json, fields[4], exchange_goods, ARRAYSIZE(exchange_goods)));
}

static BOOL exchange_unit_edit(const ExchangeJson *json, unsigned index) {
    static const char *const names[] = {"type", "tile", "count"};
    unsigned fields[ARRAYSIZE(names)], tile[2], type, count;
    return exchange_fields(json, index, names, ARRAYSIZE(names), 1, fields)
        && exchange_unsigned(json, fields[0], 0, 26, &type)
        && exchange_member(type, exchange_unit_types, ARRAYSIZE(exchange_unit_types))
        && (!fields[1] || exchange_pair(json, fields[1], 65535, FALSE, tile))
        && (!fields[2] || exchange_unsigned(json, fields[2], 1, fields[1] ? 1 : 255, &count));
}

typedef BOOL (*ExchangeCheck)(const ExchangeJson *, unsigned);

static BOOL exchange_list(const ExchangeJson *json, unsigned index, unsigned limit, ExchangeCheck check) {
    const ExchangeToken *tokens = json->tokens;
    if (!index) return TRUE;
    if (tokens[index].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned child = index + 1; child < tokens[index].next; child = tokens[child].next) {
        if (!limit || !check(json, child)) return FALSE;
        --limit;
    }
    return TRUE;
}

typedef struct {
    char name[257];
    BOOL fresh;
    int player;
    unsigned format;
    unsigned tribes, provinces, roads, diplomacy, missions, rules;
} CampaignExchange;

static BOOL exchange_province_fields(const ExchangeJson *json, unsigned index, unsigned fields[4]) {
    static const char *const names[] = {"id", "owner", "objects", "units"};
    return exchange_fields(json, index, names, ARRAYSIZE(names), 1, fields);
}

static BOOL exchange_validate_provinces(const ExchangeJson *json, unsigned index,
                                       int owners[44], unsigned *bad) {
    static const char *const neutral[] = {"neutral"};
    const ExchangeToken *tokens = json->tokens;
    uint64_t seen = 0;
    if (!index) return TRUE;
    if (tokens[index].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned child = index + 1; child < tokens[index].next; child = tokens[child].next) {
        unsigned fields[4], id, owner;
        *bad = child;
        if (!exchange_province_fields(json, child, fields)
            || !exchange_unsigned(json, fields[0], 0, 43, &id)
            || (seen & (UINT64_C(1) << id))) return FALSE;
        seen |= UINT64_C(1) << id;
        if (fields[1]) {
            if (exchange_unsigned(json, fields[1], 0, 5, &owner)) owners[id] = (int)owner;
            else if (exchange_choice(json, fields[1], neutral, ARRAYSIZE(neutral)) == 0) owners[id] = 7;
            else return FALSE;
        }
        if (!exchange_list(json, fields[2], 4096, exchange_object_edit)
            || !exchange_list(json, fields[3], 4096, exchange_unit_edit)) return FALSE;
    }
    return TRUE;
}

static BOOL exchange_validate_tribes(const ExchangeJson *json, unsigned index,
                                    const int owners[44], unsigned *disabled, unsigned *bad) {
    static const char *const names[] = {"id", "enabled", "start", "jewels", "mana"};
    const ExchangeToken *tokens = json->tokens;
    unsigned seen = 0;
    uint64_t starts = 0;
    if (!index) return TRUE;
    if (tokens[index].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned child = index + 1; child < tokens[index].next; child = tokens[child].next) {
        unsigned fields[ARRAYSIZE(names)], id, start, jewels;
        *bad = child;
        if (!exchange_fields(json, child, names, ARRAYSIZE(names), 1, fields)
            || !exchange_unsigned(json, fields[0], 0, 5, &id) || (seen & (1u << id))) return FALSE;
        seen |= 1u << id;
        if (fields[1] && !exchange_boolean(json, fields[1])) return FALSE;
        if (fields[1] && tokens[fields[1]].kind == EXCHANGE_FALSE) *disabled |= 1u << id;
        if (fields[2]) {
            if (!exchange_unsigned(json, fields[2], 0, 43, &start) || (*disabled & (1u << id))
                || (owners[start] >= 0 && owners[start] != (int)id)
                || (starts & (UINT64_C(1) << start))) return FALSE;
            starts |= UINT64_C(1) << start;
        }
        if ((fields[3] && !exchange_unsigned(json, fields[3], 0, 999999, &jewels))
            || (fields[4] && !exchange_amounts(json, fields[4], exchange_schools, ARRAYSIZE(exchange_schools))))
            return FALSE;
    }
    return TRUE;
}

static BOOL exchange_waypoint(const ExchangeJson *json, unsigned index) {
    unsigned point[2];
    return exchange_pair(json, index, 1023, FALSE, point);
}

static BOOL exchange_validate_connections(const ExchangeJson *json, unsigned index,
                                          BOOL roads, unsigned disabled, unsigned *bad) {
    static const char *const road_names[] = {"provinces", "open", "waypoints"};
    static const char *const relation_names[] = {"tribes", "relationship"};
    static const char *const relations[] = {"hostile", "closed", "open", "trade", "alliance"};
    const ExchangeToken *tokens = json->tokens;
    uint64_t seen[44] = {0};
    if (!index) return TRUE;
    if (tokens[index].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned child = index + 1; child < tokens[index].next; child = tokens[child].next) {
        unsigned fields[3], endpoints[2];
        *bad = child;
        if (!exchange_fields(json, child, roads ? road_names : relation_names, roads ? 3 : 2, 3, fields)
            || !exchange_pair(json, fields[0], roads ? 43 : 5, TRUE, endpoints)) return FALSE;
        unsigned first = min(endpoints[0], endpoints[1]), last = max(endpoints[0], endpoints[1]);
        uint64_t bit = UINT64_C(1) << last;
        if (seen[first] & bit) return FALSE;
        seen[first] |= bit;
        if (roads) {
            if (!exchange_boolean(json, fields[1]) || (fields[2] && tokens[fields[1]].kind != EXCHANGE_TRUE)
                || !exchange_list(json, fields[2], 65536, exchange_waypoint)) return FALSE;
        } else if (exchange_choice(json, fields[1], relations, ARRAYSIZE(relations)) < 0
            || (disabled & ((1u << first) | (1u << last)))) return FALSE;
    }
    return TRUE;
}

static BOOL exchange_validate_missions(const ExchangeJson *json, unsigned index, unsigned *bad) {
    static const char *const names[] = {"id", "enabled"};
    const ExchangeToken *tokens = json->tokens;
    unsigned seen = 0;
    if (!index) return TRUE;
    if (tokens[index].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned child = index + 1; child < tokens[index].next; child = tokens[child].next) {
        unsigned fields[2], id;
        *bad = child;
        if (!exchange_fields(json, child, names, ARRAYSIZE(names), 3, fields)
            || !exchange_unsigned(json, fields[0], 1, 11, &id) || (seen & (1u << id))
            || !exchange_boolean(json, fields[1])) return FALSE;
        seen |= 1u << id;
    }
    return TRUE;
}

static BOOL exchange_landfall_date(const ExchangeJson *json, unsigned index, CampaignLandfall *event) {
    return index && json->tokens[index].kind == EXCHANGE_ARRAY && json->tokens[index].next == index + 4
        && exchange_unsigned(json, index + 1, 1, 9999, &event->year)
        && exchange_unsigned(json, index + 2, 1, 18, &event->month)
        && exchange_unsigned(json, index + 3, 1, 20, &event->day);
}

static BOOL exchange_read_invasion(const ExchangeJson *json, unsigned index, CampaignInvasion *out) {
    static const char *const legacy[] = {"date", "landfall", "count"};
    static const char *const event_names[] = {"date", "landfall"};
    static const char *const stock[] = {"stock"}, *const random[] = {"random"};
    *out = (CampaignInvasion){0};
    if (exchange_choice(json, index, stock, ARRAYSIZE(stock)) == 0) return TRUE;
    if (json->tokens[index].kind == EXCHANGE_ARRAY
        && json->tokens[index].next > index + 1 && json->tokens[index + 1].kind == EXCHANGE_OBJECT) {
        for (unsigned i = index + 1; i < json->tokens[index].next; i = json->tokens[i].next) {
            unsigned fields[2], coast;
            CampaignLandfall event = {0};
            if (out->landfall_count >= CAMPAIGN_LANDFALL_LIMIT
                || !exchange_fields(json, i, event_names, ARRAYSIZE(event_names), 3, fields)
                || !exchange_landfall_date(json, fields[0], &event)
                || !exchange_unsigned(json, fields[1], 0, 43, &coast)
                || !campaign_valid_coast(coast + 1)) return FALSE;
            event.province = coast + 1;
            unsigned position = out->landfall_count++;
            while (position && campaign_landfall_order(out->landfalls[position - 1])
                > campaign_landfall_order(event)) {
                out->landfalls[position] = out->landfalls[position - 1];
                --position;
            }
            out->landfalls[position] = event;
        }
        return TRUE;
    }
    CampaignLandfall date = {0};
    if (exchange_landfall_date(json, index, &date)) {
        out->year = date.year;
        out->month = date.month;
        out->day = date.day;
        return TRUE;
    }
    unsigned fields[3], coast;
    if (!exchange_fields(json, index, legacy, ARRAYSIZE(legacy), 7, fields)
        || !exchange_landfall_date(json, fields[0], &date)
        || !exchange_unsigned(json, fields[2], 1, 3, &out->count)) return FALSE;
    out->year = date.year;
    out->month = date.month;
    out->day = date.day;
    if (exchange_choice(json, fields[1], random, ARRAYSIZE(random)) != 0) {
        if (!exchange_unsigned(json, fields[1], 0, 43, &coast)) return FALSE;
        out->province = coast + 1;
    }
    return valid_campaign_invasion(*out);
}

static BOOL exchange_validate_rules(const ExchangeJson *json, unsigned index) {
    static const char *const names[] = {"victory_provinces", "spanish"};
    unsigned fields[2], value;
    if (!index) return TRUE;
    if (!exchange_fields(json, index, names, ARRAYSIZE(names), 0, fields)
        || (fields[0] && !exchange_unsigned(json, fields[0], 0, 44, &value))) return FALSE;
    CampaignInvasion invasion;
    return !fields[1] || exchange_read_invasion(json, fields[1], &invasion);
}

#include "CampaignFullState.h"

/* A validated document owns no strings except the name. Keep its token tree
   and source buffer alive when replaying the arrays into the native world. */
static BOOL exchange_validate_campaign(const ExchangeJson *json, CampaignExchange *out,
                                       const char **section, unsigned *bad) {
    static const char *const names[] = {
        "format", "name", "template", "player_tribe", "tribes",
        "provinces", "roads", "diplomacy", "missions", "rules"
    };
    static const char *const templates[] = {"copy-prophecy", "start-fresh"};
    unsigned fields[ARRAYSIZE(names)], version, player, disabled = 0;
    WCHAR name[65];
    int owners[44];
    for (unsigned i = 0; i < ARRAYSIZE(owners); ++i) owners[i] = -1;
    *section = "campaign";
    *bad = 1;
    *out = (CampaignExchange){.player = -1};
    if (!exchange_fields(json, 1, names, ARRAYSIZE(names), 7, fields)) return FALSE;
    *section = "format";
    if (!exchange_unsigned(json, fields[0], 1, 2, &version)) return FALSE;
    out->format = version;
    *section = "name";
    if (!exchange_token_text(json->tokens[fields[1]], out->name, sizeof out->name)
        || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, out->name, -1, name, ARRAYSIZE(name)) <= 1)
        return FALSE;
    BOOL nonspace = FALSE;
    for (const WCHAR *p = name; *p; ++p) {
        if (*p < 32 || (*p >= 127 && *p <= 159)) return FALSE;
        if (*p != ' ') nonspace = TRUE;
    }
    if (!nonspace) return FALSE;
    *section = "template";
    int template = exchange_choice(json, fields[2], templates, ARRAYSIZE(templates));
    if (template < 0) return FALSE;
    out->fresh = template == 1;
    if (version == 2) return exchange_validate_full_state(json, fields, out, section, bad);
    *section = "provinces";
    *bad = fields[5];
    if (!exchange_validate_provinces(json, fields[5], owners, bad)) return FALSE;
    *section = "tribes";
    *bad = fields[4];
    if (!exchange_validate_tribes(json, fields[4], owners, &disabled, bad)) return FALSE;
    *section = "player_tribe";
    *bad = fields[3];
    if (fields[3]) {
        if (!exchange_unsigned(json, fields[3], 0, 5, &player) || (disabled & (1u << player))) return FALSE;
        out->player = (int)player;
    }
    *section = "provinces";
    *bad = fields[5];
    for (unsigned i = 0; i < ARRAYSIZE(owners); ++i)
        if (owners[i] >= 0 && (disabled & (1u << owners[i]))) return FALSE;
    *section = "roads";
    *bad = fields[6];
    if (!exchange_validate_connections(json, fields[6], TRUE, disabled, bad)) return FALSE;
    *section = "diplomacy";
    *bad = fields[7];
    if (!exchange_validate_connections(json, fields[7], FALSE, disabled, bad)) return FALSE;
    *section = "missions";
    *bad = fields[8];
    if (!exchange_validate_missions(json, fields[8], bad)) return FALSE;
    *section = "rules";
    *bad = fields[9];
    if (!exchange_validate_rules(json, fields[9])) return FALSE;
    out->tribes = fields[4];
    out->provinces = fields[5];
    out->roads = fields[6];
    out->diplomacy = fields[7];
    out->missions = fields[8];
    out->rules = fields[9];
    return TRUE;
}

static BOOL read_campaign_exchange_json(const char *text, ExchangeJson *json,
                                        CampaignExchange *out, char *error, size_t capacity) {
    if (!exchange_parse_json(text, json)) {
        snprintf(error, capacity, "Invalid campaign JSON syntax");
        return FALSE;
    }
    const char *section;
    unsigned bad;
    if (exchange_validate_campaign(json, out, &section, &bad)) return TRUE;
    if (bad) {
        unsigned line = 1;
        for (const char *p = text; p < json->tokens[bad].begin; ++p)
            if (*p == '\n') ++line;
        snprintf(error, capacity, "Invalid campaign %s near line %u", section, line);
    } else {
        snprintf(error, capacity, "Invalid campaign %s", section);
    }
    free(json->tokens);
    *json = (ExchangeJson){0};
    return FALSE;
}

#endif
