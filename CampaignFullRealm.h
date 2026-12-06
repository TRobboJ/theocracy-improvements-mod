#ifndef THEOCRACY_CAMPAIGN_FULL_REALM_H
#define THEOCRACY_CAMPAIGN_FULL_REALM_H

static inline BOOL full_apply_diplomacy(const ExchangeJson *json, unsigned list) {
    static const char *const names[] = {"tribes", "codes"};
    void *session = *(void **)0x00610664;
    for (unsigned i = list + 1; i < json->tokens[list].next; i = json->tokens[i].next) {
        unsigned fields[2], tribes[2], codes[2];
        if (!exchange_fields(json, i, names, ARRAYSIZE(names), 3, fields)
            || !exchange_pair(json, fields[0], 5, TRUE, tribes)
            || !exchange_pair(json, fields[1], 5, FALSE, codes)) return FALSE;
        for (unsigned side = 0; side < 2; ++side) {
            unsigned a = tribes[side], b = tribes[1 - side], current;
            unsigned char *record = ((ImportTribeRecord)0x004acff0)(session, a);
            if (!record || *record != a) return FALSE;
            memcpy(&current, record + 5 + 4 * b, sizeof current);
            if (current == codes[side]) continue;
            ((void (__thiscall *)(void *, unsigned))0x00542f30)(record, b);
            memcpy(record + 5 + 4 * b, &codes[side], sizeof current);
        }
    }
    return TRUE;
}

static BOOL apply_import_tribe_resources(const ExchangeJson *json, unsigned id,
                                        BOOL set_jewels, unsigned target_jewels, unsigned mana) {
    void *session = *(void **)0x00610664;
    unsigned char *record = ((ImportTribeRecord)0x004acff0)(session, id);
    if (!record || *record != id) return FALSE;
    if (set_jewels) {
        unsigned (__thiscall *read_jewels)(void *) = (void *)0x005440f0;
        unsigned jewels = read_jewels(record);
        if (jewels > target_jewels)
            ((void (__thiscall *)(void *, unsigned))0x00544110)(record, jewels - target_jewels);
        else if (jewels < target_jewels)
            ((void (__thiscall *)(void *, unsigned))0x00544100)(record, target_jewels - jewels);
        if (read_jewels(record) != target_jewels) return FALSE;
    }

    if (!mana) return TRUE;
    unsigned fields[ARRAYSIZE(exchange_schools)];
    if (!exchange_fields(json, mana, exchange_schools, ARRAYSIZE(exchange_schools), 0, fields))
        return FALSE;
    for (unsigned i = 0; i < ARRAYSIZE(fields); ++i) {
        if (!fields[i]) continue;
        unsigned (__thiscall *read_mana)(void *, unsigned) = (void *)0x005430d0;
        unsigned value;
        if (!exchange_unsigned(json, fields[i], 0, UINT32_MAX, &value)) return FALSE;
        if (read_mana(record, i) == value) continue;
        if (value > *(const unsigned *)0x005d86f0) return FALSE;
        ((void (__thiscall *)(void *, unsigned, unsigned))0x005431b0)(record, value, i);
        if (read_mana(record, i) != value) return FALSE;
    }
    return TRUE;
}

#endif
