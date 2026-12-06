#ifndef THEOCRACY_CAMPAIGN_CATALOG_H
#define THEOCRACY_CAMPAIGN_CATALOG_H

#include "CampaignExchangeJsonSpace.h"

typedef struct {
    char id[33];
    char revision[33];
    char name[257];
    BOOL draft_only;
    BOOL template_known, fresh_template;
} CampaignEntry;

typedef struct {
    unsigned missions;
    unsigned victory_provinces;
    BOOL victory_awarded;
    // One-based province IDs. Zero keeps the stock starting province.
    unsigned starts[6];
    unsigned excluded_tribes;
    CampaignInvasion invasion;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    CampaignSourceIndex sources;
#endif
} CampaignRules;

static BOOL campaign_valid_starts(const unsigned starts[6]) {
    uint64_t seen = 0;
    for (unsigned tribe = 0; tribe < 6; ++tribe) {
        unsigned province = starts[tribe];
        if (!province) continue;
        if (province > PROPHECY_PROVINCE_COUNT) return FALSE;
        uint64_t bit = UINT64_C(1) << (province - 1);
        if (seen & bit) return FALSE;
        seen |= bit;
    }
    return TRUE;
}

static BOOL campaign_valid_tribe_exclusions(const unsigned starts[6], unsigned excluded) {
    if (excluded > 63) return FALSE;
    for (unsigned tribe = 0; tribe < 6; ++tribe)
        if (starts[tribe] && (excluded & (1u << tribe))) return FALSE;
    return TRUE;
}

__declspec(dllexport) BOOL __cdecl TheocracyDefaultCampaignRoot(char *path, unsigned capacity) {
    if (!path || !capacity || capacity > MAX_PATH) return FALSE;
    const GUID saved_games = {
        0x4c5c32ff, 0xbb9d, 0x43b0, {0xb5, 0xb4, 0x2d, 0x72, 0xe5, 0x4e, 0xaa, 0xa4}
    };
    typedef HRESULT (WINAPI *KnownFolderPath)(const GUID *, DWORD, HANDLE, WCHAR **);
    typedef void (WINAPI *FreeFolderPath)(void *);
    HMODULE shell = LoadLibraryW(L"shell32.dll");
    HMODULE ole = LoadLibraryW(L"ole32.dll");
    KnownFolderPath locate = shell ? (KnownFolderPath)GetProcAddress(shell, "SHGetKnownFolderPath") : NULL;
    FreeFolderPath release = ole ? (FreeFolderPath)GetProcAddress(ole, "CoTaskMemFree") : NULL;
    WCHAR *saved = NULL;
    BOOL ok = FALSE;
    if (locate && release && locate(&saved_games, 0x4000, NULL, &saved) == S_OK && saved) {
        WCHAR root[MAX_PATH];
        int units = _snwprintf(root, MAX_PATH, L"%ls\\Theocracy\\Custom Campaigns", saved);
        if (units >= 0 && units < MAX_PATH) {
            BOOL substitutions = FALSE;
            UINT codepage = GetACP();
            BOOL *substitution_flag = codepage == CP_UTF8 ? NULL : &substitutions;
            DWORD flags = codepage == CP_UTF8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
            int bytes = WideCharToMultiByte(codepage, flags, root, -1, path, (int)capacity,
                                           NULL, substitution_flag);
            ok = bytes > 0 && !substitutions;
        }
    }
    if (saved && release) release(saved);
    if (ole) FreeLibrary(ole);
    if (shell) FreeLibrary(shell);
    return ok;
}

/* Campaign names are stored as UTF-8, with JSON quote and backslash escapes. */
static const char *campaign_json_text(const char *text, char *out, size_t capacity) {
    if (*text++ != '"' || !capacity) return NULL;
    while (*text && *text != '"') {
        unsigned char ch = (unsigned char)*text++;
        if (ch == '\\') {
            ch = (unsigned char)*text++;
            if (ch != '\\' && ch != '"' && ch != '/') return NULL;
        }
        if (ch < 32 || capacity <= 1) return NULL;
        *out++ = (char)ch;
        --capacity;
    }
    if (*text != '"') return NULL;
    *out = '\0';
    return text + 1;
}

static BOOL read_campaign_entry(const char *root, const char *id, CampaignEntry *out) {
    if (!campaign_identity(id)) return FALSE;
    char path[MAX_PATH], document[1024];
    int length = snprintf(path, sizeof(path), "%s\\%s\\campaign.json", root, id);
    if (length < 0 || (size_t)length >= sizeof(path)) return FALSE;
    FILE *file = fopen(path, "rb");
    if (!file) return FALSE;
    size_t size = fread(document, 1, sizeof(document) - 1, file);
    BOOL complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete || memchr(document, '\0', size)) return FALSE;
    document[size] = '\0';

    CampaignEntry candidate = {0};
    unsigned fields = 0;
    const char *text = campaign_json_space(document);
    if (*text++ != '{') return FALSE;
    for (;;) {
        char key[16];
        text = campaign_json_text(campaign_json_space(text), key, sizeof(key));
        if (!text) return FALSE;
        text = campaign_json_space(text);
        if (*text++ != ':') return FALSE;
        text = campaign_json_space(text);
        unsigned field;
        if (!strcmp(key, "format")) {
            field = 1;
            if (*text++ != '1') return FALSE;
        } else if (!strcmp(key, "id")) {
            field = 2;
            text = campaign_json_text(text, candidate.id, sizeof(candidate.id));
        } else if (!strcmp(key, "name")) {
            field = 4;
            text = campaign_json_text(text, candidate.name, sizeof(candidate.name));
        } else if (!strcmp(key, "current")) {
            field = 8;
            text = campaign_json_text(text, candidate.revision, sizeof(candidate.revision));
        } else if (!strcmp(key, "draft_only")) {
            field = 16;
            if (strncmp(text, "true", 4)) return FALSE;
            text += 4;
            candidate.draft_only = TRUE;
        } else if (!strcmp(key, "template")) {
            field = 32;
            char value[16];
            text = campaign_json_text(text, value, sizeof value);
            if (!text || (strcmp(value, "start-fresh") && strcmp(value, "copy-prophecy"))) return FALSE;
            candidate.template_known = TRUE;
            candidate.fresh_template = strcmp(value, "start-fresh") == 0;
        } else {
            return FALSE;
        }
        if (!text || (fields & field)) return FALSE;
        fields |= field;
        text = campaign_json_space(text);
        if (*text == '}') break;
        if (*text++ != ',') return FALSE;
    }
    if ((fields & 15) != 15 || *campaign_json_space(text + 1) || strcmp(candidate.id, id)
        || !campaign_identity(candidate.revision) || !candidate.name[0])
        return FALSE;
    *out = candidate;
    return TRUE;
}

static BOOL campaign_rule_number(const char *document, const char *key, unsigned *number) {
    const char *field = strstr(document, key);
    if (!field) {
        *number = 0;
        return TRUE;
    }
    const char *value = campaign_json_space(field + strlen(key));
    if (*value++ != ':' || strstr(value, key)) return FALSE;
    value = campaign_json_space(value);
    if (*value < '0' || *value > '9') return FALSE;
    char *end;
    unsigned long parsed = strtoul(value, &end, 10);
    end = (char *)campaign_json_space(end);
    if (*end != ',' && *end != '}') return FALSE;
    *number = (unsigned)parsed;
    return TRUE;
}

static BOOL campaign_manifest_starts(const char *document, unsigned starts[6]) {
    const char *key = "\"starting_provinces\"";
    memset(starts, 0, 6 * sizeof(*starts));
    const char *value = strstr(document, key);
    if (!value) return TRUE;
    value = campaign_json_space(value + strlen(key));
    if (*value++ != ':' || strstr(value, key)) return FALSE;
    value = campaign_json_space(value);
    if (*value++ != '[') return FALSE;
    for (unsigned tribe = 0; tribe < 6; ++tribe) {
        value = campaign_json_space(value);
        if (*value < '0' || *value > '9') return FALSE;
        char *end;
        unsigned long number = strtoul(value, &end, 10);
        if (number > PROPHECY_PROVINCE_COUNT) return FALSE;
        value = campaign_json_space(end);
        if (*value++ != (tribe < 5 ? ',' : ']')) return FALSE;
        starts[tribe] = (unsigned)number;
    }
    return campaign_valid_starts(starts);
}

#ifdef THEOCRACY_CAMPAIGN_PREVIEW
static BOOL campaign_copy_checksum(const char *path, char hex[65]);

static BOOL read_campaign_manifest_text(const char *document, const char *key,
                                       char *value, size_t capacity) {
    const char *field = strstr(document, key);
    if (!field) return FALSE;
    const char *text = campaign_json_space(field + strlen(key));
    if (*text != ':' || strstr(text + 1, key)) return FALSE;
    return campaign_json_text(campaign_json_space(text + 1), value, capacity) != NULL;
}

static BOOL verify_campaign_dependencies(const char *document, const char *root,
                                         const CampaignEntry *entry) {
    unsigned format;
    char expected[65], actual[65], path[MAX_PATH];
    if (!campaign_rule_number(document, "\"format\"", &format) || format != 1
        || !read_campaign_manifest_text(document, "\"scenario\"", expected, sizeof(expected))
        || strcmp(expected, "prophecy")
        || !read_campaign_manifest_text(document, "\"engine_sha256\"", expected, sizeof(expected))
        || strcmp(expected, "d922d2f114b5ef33a1d2b10b5f1ebebce2bfc28d9ec933cd8db4b7f20e1d78e2")
        || !read_campaign_manifest_text(document, "\"snapshot\"", expected, sizeof(expected))
        || strcmp(expected, "starting-world.tsg")) return FALSE;
    int length = snprintf(path, sizeof(path), "%s\\%s\\revisions\\%s\\starting-world.tsg",
                          root, entry->id, entry->revision);
    if (length < 0 || (size_t)length >= sizeof(path)
        || !read_campaign_manifest_text(document, "\"snapshot_sha256\"", expected, sizeof(expected))
        || !campaign_copy_checksum(path, actual) || strcmp(expected, actual)) return FALSE;

    const char *maps = strstr(document, "\"province_maps\"");
    if (!maps) return FALSE;
    maps = campaign_json_space(maps + sizeof("\"province_maps\"") - 1);
    if (*maps != ':') return FALSE;
    maps = campaign_json_space(maps + 1);
    if (*maps != '{') return FALSE;
    uint64_t seen = 0;
    for (unsigned i = 0; i < PROPHECY_PROVINCE_COUNT; ++i) {
        char relative[40], canonical[40];
        maps = campaign_json_text(campaign_json_space(maps + 1), relative, sizeof(relative));
        unsigned id;
        if (!maps || sscanf(relative, "map/realm/map%2u.map", &id) != 1
            || id >= PROPHECY_PROVINCE_COUNT || (seen & (UINT64_C(1) << id))) return FALSE;
        snprintf(canonical, sizeof(canonical), "map/realm/map%02u.map", id);
        if (strcmp(relative, canonical)) return FALSE;
        seen |= UINT64_C(1) << id;
        maps = campaign_json_space(maps);
        if (*maps != ':') return FALSE;
        maps = campaign_json_text(campaign_json_space(maps + 1), expected, sizeof(expected));
        if (!maps) return FALSE;
        maps = campaign_json_space(maps);
        if (*maps != (i + 1 < PROPHECY_PROVINCE_COUNT ? ',' : '}')) return FALSE;
        snprintf(path, sizeof(path), "data/campaign/%s", canonical);
        if (!campaign_copy_checksum(path, actual) || strcmp(actual, expected)) return FALSE;
    }
    return TRUE;
}

static BOOL read_campaign_source_index(const char *document, CampaignSourceIndex *index) {
    *index = (CampaignSourceIndex){0};
    const char *p = strstr(document, "\"province_sources\"");
    if (!p) return TRUE;
    p = campaign_json_space(p + sizeof("\"province_sources\"") - 1);
    if (*p != ':') return FALSE;
    p = campaign_json_space(p + 1);
    if (*p++ != '[') return FALSE;
    for (unsigned id = 0; id < PROPHECY_PROVINCE_COUNT; ++id) {
        p = campaign_json_space(p);
        if (*p++ != '[') return FALSE;
        unsigned long long values[6];
        for (unsigned i = 0; i < ARRAYSIZE(values); ++i) {
            p = campaign_json_space(p);
            if (*p < '0' || *p > '9') return FALSE;
            char *end;
            values[i] = strtoull(p, &end, 10);
            p = campaign_json_space(end);
            if (*p++ != (i + 1 == ARRAYSIZE(values) ? ']' : ',')) return FALSE;
        }
        p = campaign_json_space(p);
        if (*p++ != (id + 1 == PROPHECY_PROVINCE_COUNT ? ']' : ',')) return FALSE;
        if (values[0] > 1 || values[1] > PROPHECY_RESOURCES || values[5] > PLAYER_FACING_MISSION_BITS
            || (values[5] & ~PLAYER_FACING_MISSION_BITS) || (!values[0] && values[1])
            || (!(values[1] & PROPHECY_STONE) && values[2])
            || (!(values[1] & PROPHECY_GOLD) && values[3])
            || (!(values[1] & PROPHECY_JADE) && values[4])
            || values[2] > (UINT64_C(0xffffffff) * 0x2000)
            || values[3] > (UINT64_C(0xffffffff) * 0x2000)
            || values[4] > (UINT64_C(0xffffffff) * 0x2000))
            return FALSE;
        index->resources[id] = (ProphecyMineReserves){.known = (BOOL)values[0],
            .found = (unsigned)values[1], .stone = values[2], .gold = values[3], .jade = values[4]};
        index->missions[id] = (unsigned short)values[5];
    }
    index->present = TRUE;
    return TRUE;
}
#endif

static BOOL read_campaign_rules(const char *root, const CampaignEntry *entry, CampaignRules *rules) {
    char path[MAX_PATH], document[16384];
    int length = snprintf(path, sizeof(path), "%s\\%s\\revisions\\%s\\snapshot.json",
                          root, entry->id, entry->revision);
    if (length < 0 || (size_t)length >= sizeof(path)) return FALSE;
    FILE *file = fopen(path, "rb");
    if (!file) return FALSE;
    size_t size = fread(document, 1, sizeof(document) - 1, file);
    BOOL complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete || memchr(document, '\0', size)) return FALSE;
    document[size] = '\0';
    rules->victory_awarded = FALSE;
    rules->excluded_tribes = 0;
    rules->invasion = (CampaignInvasion){0};
    if (strstr(document, "\"spanish_schedule\"")) {
        char events[CAMPAIGN_LANDFALL_TEXT];
        if (strstr(document, "\"spanish_year\"")
            || !read_campaign_manifest_text(document, "\"spanish_schedule\"", events, sizeof events)
            || !parse_campaign_landfalls(events, &rules->invasion)) return FALSE;
    }
    if (strstr(document, "\"spanish_year\"") &&
        (!campaign_rule_number(document, "\"spanish_year\"", &rules->invasion.year) ||
         !campaign_rule_number(document, "\"spanish_month\"", &rules->invasion.month) ||
         !campaign_rule_number(document, "\"spanish_day\"", &rules->invasion.day) ||
         !campaign_rule_number(document, "\"spanish_province\"", &rules->invasion.province) ||
         !campaign_rule_number(document, "\"spanish_count\"", &rules->invasion.count) ||
         !valid_campaign_invasion(rules->invasion))) return FALSE;
    if (strstr(document, "\"excluded_tribes\"")
        && (!campaign_rule_number(document, "\"excluded_tribes\"", &rules->excluded_tribes)
            || rules->excluded_tribes > 63)) return FALSE;
#ifdef THEOCRACY_CAMPAIGN_PREVIEW
    if (!verify_campaign_dependencies(document, root, entry)
        || !read_campaign_source_index(document, &rules->sources)) return FALSE;
#endif
    return campaign_rule_number(document, "\"disabled_missions\"", &rules->missions)
        && !(rules->missions & ~PLAYER_FACING_MISSION_BITS)
        && campaign_rule_number(document, "\"victory_provinces\"", &rules->victory_provinces)
        && rules->victory_provinces <= PROPHECY_PROVINCE_COUNT
        && campaign_manifest_starts(document, rules->starts)
        && campaign_valid_tribe_exclusions(rules->starts, rules->excluded_tribes);
}

#endif
