#ifndef THEOCRACY_CAMPAIGN_FULL_STATE_H
#define THEOCRACY_CAMPAIGN_FULL_STATE_H

enum {
    FULL_PROVINCES = 44, FULL_TRIBES = 6, FULL_NATIVE_TRIBES = 11,
    FULL_BUILDING_ID_LIMIT = 8191, FULL_UNIT_ID_LIMIT = 65529
};

typedef struct {
    unsigned id, type;
    int owner;
    GamePoint tile;
    BOOL positioned, protected_object;
    unsigned training, reserve, goods;
    BOOL training_present, reserve_present;
} FullObject;

typedef struct {
    unsigned id, start, jewels, mana;
    uint64_t provinces;
    BOOL enabled, start_present;
} FullTribe;

static BOOL full_state_read_label(const ExchangeJson *json, unsigned index, char *out, size_t size) {
    if (!index) {
        *out = '\0';
        return TRUE;
    }
    if (!exchange_token_text(json->tokens[index], out, size)) return FALSE;
    for (const unsigned char *ch = (const unsigned char *)out; *ch; ++ch)
        if (*ch < 32 || *ch == 127) return FALSE;
    return TRUE;
}

static BOOL full_state_read_tribe(const ExchangeJson *json, unsigned index, FullTribe *tribe) {
    static const char *const names[] = {"id", "name", "enabled", "provinces", "start", "jewels", "mana"};
    unsigned fields[ARRAYSIZE(names)];
    char label[128];
    *tribe = (FullTribe){0};
    if (!exchange_fields(json, index, names, ARRAYSIZE(names), 0x6d, fields)
        || !exchange_unsigned(json, fields[0], 0, FULL_TRIBES - 1, &tribe->id)
        || !full_state_read_label(json, fields[1], label, sizeof label)
        || !exchange_boolean(json, fields[2])
        || json->tokens[fields[3]].kind != EXCHANGE_ARRAY
        || !exchange_unsigned(json, fields[5], 0, UINT32_MAX, &tribe->jewels)
        || !exchange_amounts(json, fields[6], exchange_schools, ARRAYSIZE(exchange_schools)))
        return FALSE;
    tribe->enabled = json->tokens[fields[2]].kind == EXCHANGE_TRUE;
    tribe->mana = fields[6];
    for (unsigned i = fields[3] + 1; i < json->tokens[fields[3]].next; i = json->tokens[i].next) {
        unsigned province;
        if (!exchange_unsigned(json, i, 0, FULL_PROVINCES - 1, &province)
            || (tribe->provinces & (UINT64_C(1) << province))) return FALSE;
        tribe->provinces |= UINT64_C(1) << province;
    }
    if (fields[4]) {
        if (!exchange_unsigned(json, fields[4], 0, FULL_PROVINCES - 1, &tribe->start)
            || !(tribe->provinces & (UINT64_C(1) << tribe->start))) return FALSE;
        tribe->start_present = TRUE;
    }
    return tribe->enabled || !tribe->provinces;
}

static BOOL full_state_province_fields(const ExchangeJson *json, unsigned index, unsigned fields[4]) {
    static const char *const names[] = {"id", "name", "buildings", "units"};
    char label[128];
    return exchange_fields(json, index, names, ARRAYSIZE(names), 13, fields)
        && full_state_read_label(json, fields[1], label, sizeof label);
}

static BOOL full_state_read_object(const ExchangeJson *json, unsigned index, BOOL building, FullObject *object) {
    static const char *const building_names[] = {"id", "type", "owner", "tile", "protected",
                                                  "training", "reserve", "goods", "name"};
    static const char *const unit_names[] = {"id", "type", "tribe", "tile", "protected", "name"};
    unsigned fields[9], tile[2], owner = 0;
    char label[128];
    *object = (FullObject){.owner = -1};
    if (!exchange_fields(json, index, building ? building_names : unit_names, building ? 9 : 6,
                         building ? 11 : 3, fields)
        || !exchange_unsigned(json, fields[0], 1,
            building ? FULL_BUILDING_ID_LIMIT : FULL_UNIT_ID_LIMIT, &object->id)
        || !exchange_unsigned(json, fields[1], 0, building ? 65535 : 255, &object->type)
        || !full_state_read_label(json, fields[building ? 8 : 5], label, sizeof label)) return FALSE;
    if (fields[2]) {
        if (!exchange_unsigned(json, fields[2], 0, FULL_NATIVE_TRIBES - 1, &owner)) return FALSE;
        object->owner = (int)owner;
    }
    if (fields[3]) {
        if (!exchange_pair(json, fields[3], 65535, FALSE, tile)) return FALSE;
        object->tile = (GamePoint){(LONG)tile[0], (LONG)tile[1]};
        object->positioned = TRUE;
    }
    if (fields[4]) {
        if (!exchange_boolean(json, fields[4])) return FALSE;
        object->protected_object = json->tokens[fields[4]].kind == EXCHANGE_TRUE;
    }
    if (!building) return TRUE;
    if (fields[5]) {
        if (object->type != 9 || !exchange_unsigned(json, fields[5], 0, 255, &object->training))
            return FALSE;
        object->training_present = TRUE;
    }
    if (fields[6]) {
        if ((object->type != 3 && object->type != 14 && object->type != 15)
            || !exchange_unsigned(json, fields[6], 0, UINT32_MAX, &object->reserve)) return FALSE;
        object->reserve_present = TRUE;
    }
    object->goods = fields[7];
    return !fields[7] || exchange_amounts(json, fields[7], exchange_goods, ARRAYSIZE(exchange_goods));
}

static BOOL full_state_validate_objects(const ExchangeJson *json, unsigned list, BOOL building,
                                         unsigned char *seen, unsigned *bad) {
    if (json->tokens[list].kind != EXCHANGE_ARRAY) return FALSE;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        FullObject object;
        *bad = i;
        if (!full_state_read_object(json, i, building, &object)) return FALSE;
        unsigned bit = 1u << (object.id % 8);
        if (seen[object.id / 8] & bit) return FALSE;
        seen[object.id / 8] |= bit;
    }
    return TRUE;
}

static BOOL full_state_read_relation(const ExchangeJson *json, unsigned index,
                                     unsigned tribes[2], unsigned sides[2]) {
    static const char *const names[] = {"tribes", "codes"};
    unsigned fields[2];
    return exchange_fields(json, index, names, ARRAYSIZE(names), 3, fields)
        && exchange_pair(json, fields[0], FULL_TRIBES - 1, FALSE, tribes)
        && tribes[0] < tribes[1] && exchange_pair(json, fields[1], 5, FALSE, sides);
}

static BOOL exchange_validate_full_state(const ExchangeJson *json, const unsigned *fields,
                                         CampaignExchange *out, const char **section, unsigned *bad) {
    const ExchangeToken *tokens = json->tokens;
    unsigned player;
    *section = "player_tribe";
    *bad = fields[3];
    if (!exchange_unsigned(json, fields[3], 0, FULL_TRIBES - 1, &player)) return FALSE;
    out->player = (int)player;
    *section = "tribes";
    *bad = fields[4];
    if (!fields[4] || tokens[fields[4]].kind != EXCHANGE_ARRAY) return FALSE;
    unsigned tribes = 0;
    uint64_t owners = 0;
    for (unsigned i = fields[4] + 1; i < tokens[fields[4]].next; i = tokens[i].next) {
        FullTribe tribe;
        *bad = i;
        if (!full_state_read_tribe(json, i, &tribe) || (tribes & (1u << tribe.id))
            || (owners & tribe.provinces) || (tribe.id == player && !tribe.provinces)) return FALSE;
        tribes |= 1u << tribe.id;
        owners |= tribe.provinces;
    }
    if (tribes != (1u << FULL_TRIBES) - 1) return FALSE;

    *section = "provinces";
    *bad = fields[5];
    if (!fields[5] || tokens[fields[5]].kind != EXCHANGE_ARRAY) return FALSE;
    uint64_t seen = 0;
    unsigned char buildings[FULL_BUILDING_ID_LIMIT / 8 + 1] = {0};
    unsigned char units[FULL_UNIT_ID_LIMIT / 8 + 1] = {0};
    for (unsigned i = fields[5] + 1; i < tokens[fields[5]].next; i = tokens[i].next) {
        unsigned province[4], id;
        *bad = i;
        if (!full_state_province_fields(json, i, province)
            || !exchange_unsigned(json, province[0], 0, FULL_PROVINCES - 1, &id)
            || (seen & (UINT64_C(1) << id))) return FALSE;
        seen |= UINT64_C(1) << id;
        *section = "province buildings";
        if (!full_state_validate_objects(json, province[2], TRUE, buildings, bad)) return FALSE;
        *section = "province units";
        if (!full_state_validate_objects(json, province[3], FALSE, units, bad)) return FALSE;
        *section = "provinces";
    }
    if (seen != (UINT64_C(1) << FULL_PROVINCES) - 1) return FALSE;

    *section = "roads";
    *bad = fields[6];
    if (!fields[6] || !exchange_validate_connections(json, fields[6], TRUE, 0, bad)) return FALSE;
    *section = "diplomacy";
    *bad = fields[7];
    if (!fields[7] || tokens[fields[7]].kind != EXCHANGE_ARRAY) return FALSE;
    unsigned pairs[FULL_TRIBES] = {0};
    for (unsigned i = fields[7] + 1; i < tokens[fields[7]].next; i = tokens[i].next) {
        unsigned pair[2], sides[2];
        *bad = i;
        if (!full_state_read_relation(json, i, pair, sides) || (pairs[pair[0]] & (1u << pair[1]))) return FALSE;
        pairs[pair[0]] |= 1u << pair[1];
    }
    for (unsigned i = 0; i < FULL_TRIBES; ++i)
        if (pairs[i] != (((1u << FULL_TRIBES) - 1) & ~((1u << (i + 1)) - 1))) return FALSE;
    *section = "missions";
    *bad = fields[8];
    if (!fields[8] || !exchange_validate_missions(json, fields[8], bad)) return FALSE;
    unsigned missions = 0;
    for (unsigned i = fields[8] + 1; i < tokens[fields[8]].next; i = tokens[i].next) ++missions;
    if (missions != 11) return FALSE;
    *section = "rules";
    *bad = fields[9];
    if (!fields[9] || !exchange_validate_rules(json, fields[9])) return FALSE;
    out->tribes = fields[4];
    out->provinces = fields[5];
    out->roads = fields[6];
    out->diplomacy = fields[7];
    out->missions = fields[8];
    out->rules = fields[9];
    return TRUE;
}

#endif
