#ifndef THEOCRACY_CAMPAIGN_COPY_H
#define THEOCRACY_CAMPAIGN_COPY_H

#include <bcrypt.h>
#include <errno.h>

static BOOL campaign_checksum_from(const char *path, long offset, char hex[65]) {
    FILE *file = fopen(path, "rb");
    if (!file) return FALSE;
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    BOOL ok = FALSE;
    unsigned char buffer[8192], digest[32];
    if (fseek(file, offset, SEEK_SET) != 0
        || BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0
        || BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0) != 0)
        goto done;
    size_t bytes;
    while ((bytes = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        if (BCryptHashData(hash, buffer, (ULONG)bytes, 0) != 0) goto done;
    }
    if (ferror(file) || BCryptFinishHash(hash, digest, sizeof(digest), 0) != 0) goto done;
    for (unsigned i = 0; i < sizeof(digest); ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    ok = TRUE;
done:
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    fclose(file);
    return ok;
}

static BOOL campaign_copy_checksum(const char *path, char hex[65]) {
    return campaign_checksum_from(path, 0, hex);
}

/* The stock UI updates the display label after finalizing a slot write. */
static BOOL campaign_rules_checksum(const char *path, char hex[65]) {
    return campaign_checksum_from(path, 0x40, hex);
}

static BOOL campaign_copy_id(char id[33]) {
    unsigned char bytes[16];
    if (BCryptGenRandom(NULL, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return FALSE;
    bytes[6] = (bytes[6] & 15) | 64;
    bytes[8] = (bytes[8] & 63) | 128;
    for (unsigned i = 0; i < sizeof(bytes); ++i) snprintf(id + i * 2, 3, "%02x", bytes[i]);
    return TRUE;
}

static BOOL campaign_draft_rules_path(const char *slot, const char *digest, char path[MAX_PATH]) {
    int length = snprintf(path, MAX_PATH, "%s.%s.rules", slot, digest);
    return length >= 0 && length < MAX_PATH;
}

static BOOL campaign_read_draft_rules(const char *slot, const char *digest, CampaignRules *rules) {
    char path[MAX_PATH], line[CAMPAIGN_LANDFALL_TEXT + 128];
    if (!campaign_draft_rules_path(slot, digest, path)) return FALSE;
    FILE *file = fopen(path, "rb");
    if (!file) return errno == ENOENT;
    BOOL ok = fgets(line, sizeof(line), file) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!ok || line[0] < '0' || line[0] > '9') return FALSE;
    CampaignInvasion invasion = {0};
    char *extension = strstr(line, " A ");
    if (extension) {
        char *end = strchr(extension + 3, '\n');
        if (!end || end[1]) return FALSE;
        *end = '\0';
        if (!parse_campaign_landfalls(extension + 3, &invasion)) return FALSE;
        extension[0] = '\n';
        extension[1] = '\0';
    } else if ((extension = strstr(line, " S ")) != NULL) {
        int consumed = 0;
        if (sscanf(extension, " S %u %u %u %u %u%n", &invasion.year, &invasion.month,
                   &invasion.day, &invasion.province, &invasion.count, &consumed) != 5 ||
            strcmp(extension + consumed, "\n") || !valid_campaign_invasion(invasion))
            return FALSE;
        extension[0] = '\n';
        extension[1] = '\0';
    }
    char *end;
    unsigned long mask = strtoul(line, &end, 10);
    if (mask & ~PLAYER_FACING_MISSION_BITS) return FALSE;
    unsigned target = 0, awarded = 0, starts[6] = {0}, excluded = 0;
    if (strcmp(end, "\n")) {
        if (*end != ' ' || end[1] < '0' || end[1] > '9') return FALSE;
        target = strtoul(end + 1, &end, 10);
        if (target > PROPHECY_PROVINCE_COUNT || *end != ' ') return FALSE;
        if (end[1] != '0' && end[1] != '1') return FALSE;
        awarded = end[1] == '1';
        end += 2;
        if (awarded && !target) return FALSE;
        if (strcmp(end, "\n")) {
            for (unsigned tribe = 0; tribe < 6; ++tribe) {
                if (*end != ' ' || end[1] < '0' || end[1] > '9') return FALSE;
                unsigned long province = strtoul(end + 1, &end, 10);
                if (province > PROPHECY_PROVINCE_COUNT) return FALSE;
                starts[tribe] = (unsigned)province;
            }
            if (*end == ' ' && end[1] >= '0' && end[1] <= '9') {
                unsigned long value = strtoul(end + 1, &end, 10);
                if (value > 63) return FALSE;
                excluded = (unsigned)value;
            }
            if (strcmp(end, "\n") || !campaign_valid_starts(starts)) return FALSE;
        }
    }
    if (!campaign_valid_tribe_exclusions(starts, excluded)) return FALSE;
    *rules = (CampaignRules){(unsigned)mask, target, awarded};
    rules->excluded_tribes = excluded;
    rules->invasion = invasion;
    memcpy(rules->starts, starts, sizeof starts);
    return TRUE;
}

static BOOL campaign_write_draft_rules(const char *directory, const char *slot,
                                       const char *digest, CampaignRules rules) {
    char path[MAX_PATH], temporary[MAX_PATH];
    if (!campaign_draft_rules_path(slot, digest, path)
        || !GetTempFileNameA(directory, "tcr", 0, temporary))
        return FALSE;
    FILE *file = fopen(temporary, "wb");
    BOOL ok = FALSE;
    if (file) {
        BOOL has_starts = rules.excluded_tribes != 0;
        for (unsigned tribe = 0; tribe < 6; ++tribe)
            has_starts |= rules.starts[tribe] != 0;
        ok = fprintf(file, "%u", rules.missions) > 0;
        if (ok && (rules.victory_provinces || has_starts))
            ok = fprintf(file, " %u %u", rules.victory_provinces,
                      (unsigned)(rules.victory_awarded != FALSE)) > 0
                && campaign_valid_starts(rules.starts);
        for (unsigned tribe = 0; ok && has_starts && tribe < 6; ++tribe)
            ok = fprintf(file, " %u", rules.starts[tribe]) > 0;
        if (ok && rules.excluded_tribes) ok = campaign_valid_tribe_exclusions(rules.starts, rules.excluded_tribes)
            && fprintf(file, " %u", rules.excluded_tribes) > 0;
        if (ok && rules.invasion.year) ok = valid_campaign_invasion(rules.invasion) &&
            fprintf(file, " S %u %u %u %u %u", rules.invasion.year, rules.invasion.month,
                    rules.invasion.day, rules.invasion.province, rules.invasion.count) > 0;
        if (ok && rules.invasion.landfall_count) {
            char events[CAMPAIGN_LANDFALL_TEXT];
            ok = format_campaign_landfalls(&rules.invasion, events, sizeof events)
                && fprintf(file, " A %s", events) > 0;
        }
        if (ok) ok = fputc('\n', file) != EOF;
        if (fclose(file) != 0) ok = FALSE;
        if (ok) ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    if (!ok) DeleteFileA(temporary);
    return ok;
}

static BOOL campaign_copy_manifest(const char *path, const char *checksum,
                                   const unsigned date[3], CampaignRules rules,
                                   const unsigned char *realm) {
    FILE *file = fopen(path, "wb");
    if (!file) return FALSE;
    BOOL ok = fprintf(file,
        "{\n\"format\":1,\"scenario\":\"prophecy\",\"engine_sha256\":"
        "\"d922d2f114b5ef33a1d2b10b5f1ebebce2bfc28d9ec933cd8db4b7f20e1d78e2\",\n"
        "\"snapshot\":\"starting-world.tsg\",\"snapshot_sha256\":\"%s\","
        "\"realm_date\":[%u,%u,%u],\"disabled_missions\":%u,\"victory_provinces\":%u,\n"
        "\"starting_provinces\":[%u,%u,%u,%u,%u,%u],\"excluded_tribes\":%u,\n",
        checksum, date[0], date[1], date[2], rules.missions, rules.victory_provinces,
        rules.starts[0], rules.starts[1], rules.starts[2], rules.starts[3], rules.starts[4],
        rules.starts[5], rules.excluded_tribes) > 0
        && campaign_valid_tribe_exclusions(rules.starts, rules.excluded_tribes)
        && campaign_valid_starts(rules.starts);
    if (ok && realm) ok = write_campaign_source_index(file, realm, rules.missions);
    if (ok && rules.invasion.year)
        ok = valid_campaign_invasion(rules.invasion) && fprintf(file,
            "\"spanish_year\":%u,\"spanish_month\":%u,\"spanish_day\":%u,\"spanish_province\":%u,\"spanish_count\":%u,\n",
            rules.invasion.year, rules.invasion.month, rules.invasion.day,
            rules.invasion.province, rules.invasion.count) > 0;
    if (ok && rules.invasion.landfall_count) {
        char events[CAMPAIGN_LANDFALL_TEXT];
        ok = format_campaign_landfalls(&rules.invasion, events, sizeof events)
            && fprintf(file, "\"spanish_schedule\":\"%s\",\n", events) > 0;
    }
    if (ok) ok = fputs("\"province_maps\":{\n", file) >= 0;
    for (unsigned i = 0; ok && i < 44; ++i) {
        char source[80], relative[40], digest[65];
        snprintf(relative, sizeof(relative), "map/realm/map%02u.map", i);
        snprintf(source, sizeof(source), "data/campaign/%s", relative);
        ok = campaign_copy_checksum(source, digest)
            && fprintf(file, "\"%s\":\"%s\"%s\n", relative, digest, i < 43 ? "," : "") > 0;
    }
    if (ok) ok = fputs("}}\n", file) >= 0;
    return fclose(file) == 0 && ok;
}

static BOOL campaign_write_entry(const char *path, const CampaignEntry *entry) {
    FILE *file = fopen(path, "wb");
    if (!file) return FALSE;
    BOOL ok = fprintf(file, "{\"format\":1,\"id\":\"%s\",\"name\":\"", entry->id) > 0;
    for (const char *p = entry->name; ok && *p; ++p) {
        if (*p == '"' || *p == '\\') ok = fputc('\\', file) != EOF;
        if (ok) ok = fputc((unsigned char)*p, file) != EOF;
    }
    const char *template = !entry->template_known ? "" : entry->fresh_template
        ? ",\"template\":\"start-fresh\"" : ",\"template\":\"copy-prophecy\"";
    if (ok) ok = fprintf(file, "\",\"current\":\"%s\"%s%s}\n", entry->revision,
                         entry->draft_only ? ",\"draft_only\":true" : "", template) > 0;
    return fclose(file) == 0 && ok;
}

typedef struct {
    CampaignEntry base;
    char staged[MAX_PATH], target[MAX_PATH], snapshot[MAX_PATH], manifest[MAX_PATH];
    char revision[33], checksum[65];
    CampaignRules rules;
    BOOL staged_owned;
} CampaignPublication;

static void campaign_discard_publication(CampaignPublication *publication) {
    if (publication->staged_owned) {
        DeleteFileA(publication->snapshot);
        DeleteFileA(publication->manifest);
        RemoveDirectoryA(publication->staged);
    }
    memset(publication, 0, sizeof(*publication));
}

static BOOL campaign_stage_publication(CampaignPublication *publication, const char *root,
                                       const CampaignEntry *base, int slot) {
    char source[MAX_PATH];
    if (strlen(root) + sizeof("\\\\revisions\\.publish-\\starting-world.tsg") + 64 >= MAX_PATH
        || !read_campaign_rules(root, base, &publication->rules)
        || !campaign_copy_id(publication->revision))
        return FALSE;
    publication->base = *base;
    snprintf(source, sizeof(source), "%s\\%s\\drafts\\%s\\save%02d.tsg",
             root, base->id, base->revision, slot);
    snprintf(publication->staged, sizeof(publication->staged), "%s\\%s\\revisions\\.publish-%s",
             root, base->id, publication->revision);
    snprintf(publication->target, sizeof(publication->target), "%s\\%s\\revisions\\%s",
             root, base->id, publication->revision);
    snprintf(publication->snapshot, sizeof(publication->snapshot), "%s\\starting-world.tsg",
             publication->staged);
    snprintf(publication->manifest, sizeof(publication->manifest), "%s\\snapshot.json",
             publication->staged);
    publication->staged_owned = CreateDirectoryA(publication->staged, NULL);
    char rule_digest[65];
    if (publication->staged_owned && CopyFileA(source, publication->snapshot, TRUE)
        && campaign_readable_save(publication->snapshot)
        && campaign_copy_checksum(publication->snapshot, publication->checksum)
        && campaign_rules_checksum(publication->snapshot, rule_digest)
        && campaign_read_draft_rules(source, rule_digest, &publication->rules)
        && !publication->rules.victory_awarded)
        return TRUE;
    campaign_discard_publication(publication);
    return FALSE;
}

static BOOL campaign_finish_publication(CampaignPublication *publication, const char *root,
                                        const unsigned char *realm) {
    CampaignEntry current;
    char checksum[65], parent[MAX_PATH], metadata[MAX_PATH], temporary[MAX_PATH];
    unsigned date[3];
    memcpy(date, realm + 0x7fc, sizeof(date));
    if (!publication->staged_owned
        || !campaign_copy_checksum(publication->snapshot, checksum)
        || strcmp(checksum, publication->checksum)
        || !read_campaign_entry(root, publication->base.id, &current)
        || strcmp(current.revision, publication->base.revision)
        || !campaign_copy_manifest(publication->manifest, checksum, date, publication->rules, realm))
        return FALSE;
    snprintf(parent, sizeof(parent), "%s\\%s", root, current.id);
    snprintf(metadata, sizeof(metadata), "%s\\campaign.json", parent);
    if (!GetTempFileNameA(parent, "tcp", 0, temporary)) return FALSE;
    memcpy(current.revision, publication->revision, sizeof(current.revision));
    current.draft_only = FALSE;
    CampaignEntry latest;
    BOOL moved = campaign_write_entry(temporary, &current)
        && read_campaign_entry(root, current.id, &latest)
        && !strcmp(latest.revision, publication->base.revision)
        && latest.draft_only == publication->base.draft_only
        && !strcmp(latest.name, current.name)
        && MoveFileExA(publication->staged, publication->target, MOVEFILE_WRITE_THROUGH);
    BOOL ok = moved && MoveFileExA(temporary, metadata,
                                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) {
        DeleteFileA(temporary);
        if (moved) MoveFileExA(publication->target, publication->staged, MOVEFILE_WRITE_THROUGH);
    }
    return ok;
}

/* Publish only after the entire revision and its dependency manifest exist. */
static BOOL create_campaign_template(const char *root, const char *name, BOOL draft_only, BOOL fresh,
                                     CampaignEntry *created) {
    char id[33], revision[33], digest[65];
    char staged[MAX_PATH], target[MAX_PATH], revisions[MAX_PATH], folder[MAX_PATH];
    char snapshot[MAX_PATH], manifest[MAX_PATH], metadata[MAX_PATH];
    if (!root || !*root || strlen(root) + sizeof("\\.copy-\\revisions\\starting-world.tsg") + 64 >= MAX_PATH
        || !campaign_copy_id(id) || !campaign_copy_id(revision))
        return FALSE;
    snprintf(target, sizeof(target), "%s\\%s", root, id);
    snprintf(staged, sizeof(staged), "%s\\.copy-%s", root, id);
    snprintf(revisions, sizeof(revisions), "%s\\revisions", staged);
    snprintf(folder, sizeof(folder), "%s\\%s", revisions, revision);
    snprintf(snapshot, sizeof(snapshot), "%s\\starting-world.tsg", folder);
    snprintf(manifest, sizeof(manifest), "%s\\snapshot.json", folder);
    snprintf(metadata, sizeof(metadata), "%s\\campaign.json", staged);
    if (!CreateDirectoryA(root, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    if (!CreateDirectoryA(staged, NULL)) return FALSE;
    BOOL ok = FALSE;
    const unsigned date[] = {1419, 6, 3};
    if (!CreateDirectoryA(revisions, NULL) || !CreateDirectoryA(folder, NULL)
        || !CopyFileA("data/campaign/init.dat", snapshot, TRUE)
        || !campaign_copy_checksum(snapshot, digest)
        || strcmp(digest, "4788413d84411bfc2ff288559c8a9ae8582e86230cb6c06d146126a3c07d3c8d"))
        goto done;
    FILE *save = fopen(snapshot, "r+b");
    if (!save) goto done;
    /* This exact initializer stores tribe 7. The native title start selects tribe 0. */
    BOOL patched = fseek(save, 0x4c, SEEK_SET) == 0 && fputc(0, save) == 0;
    if (fclose(save) != 0 || !patched || !campaign_copy_checksum(snapshot, digest)
        || !campaign_copy_manifest(manifest, digest, date, (CampaignRules){0}, NULL))
        goto done;
    CampaignEntry entry;
    memcpy(entry.id, id, sizeof(id));
    memcpy(entry.revision, revision, sizeof(revision));
    snprintf(entry.name, sizeof(entry.name), "%s", name);
    entry.draft_only = draft_only;
    entry.template_known = TRUE;
    entry.fresh_template = fresh;
    if (campaign_write_entry(metadata, &entry)) ok = MoveFileExA(staged, target, MOVEFILE_WRITE_THROUGH);
    if (ok && created) *created = entry;
done:
    if (!ok) {
        DeleteFileA(metadata);
        DeleteFileA(manifest);
        DeleteFileA(snapshot);
        RemoveDirectoryA(folder);
        RemoveDirectoryA(revisions);
        RemoveDirectoryA(staged);
    }
    return ok;
}

static BOOL copy_prophecy_campaign(const char *root, const char *name, BOOL draft_only) {
    return create_campaign_template(root, name, draft_only, draft_only, NULL);
}

__declspec(dllexport) BOOL __cdecl TheocracyCopyProphecy(const char *root) {
    return copy_prophecy_campaign(root, "Copy of Prophecy", FALSE);
}

#endif
