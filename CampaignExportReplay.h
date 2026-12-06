#ifndef THEOCRACY_CAMPAIGN_EXPORT_REPLAY_H
#define THEOCRACY_CAMPAIGN_EXPORT_REPLAY_H

#include "CampaignExportWorld.h"
#include "CampaignExportWrite.h"
#include "CampaignFullExport.h"

typedef struct {
    CampaignEntry entry;
    char root[MAX_PATH];
    WCHAR path[MAX_PATH];
    int slot;
    BOOL pending, full;
} CampaignExportRequest;

static CampaignExportRequest campaign_export;
static char campaign_export_error[124];

static BOOL queue_campaign_export(const CampaignEntry *entry, int slot, const WCHAR *path, BOOL full) {
    if (campaign_export.pending || (slot < 0 && entry->draft_only)
        || !queue_campaign_draft(entry, slot))
        return FALSE;
    campaign_export.entry = *entry;
    campaign_export.slot = slot;
    strcpy(campaign_export.root, campaign_browser_root);
    lstrcpynW(campaign_export.path, path, ARRAYSIZE(campaign_export.path));
    campaign_export.pending = TRUE;
    campaign_export.full = full;
    return TRUE;
}

static BOOL load_campaign_export_state(const char *root, const CampaignEntry *entry, int slot) {
    char browser_root[MAX_PATH];
    strcpy(browser_root, campaign_browser_root);
    strcpy(campaign_browser_root, root);
    BOOL queued = queue_campaign_draft(entry, slot);
    strcpy(campaign_browser_root, browser_root);
    if (!queued) return FALSE;
    campaign_pending_fresh_reset = FALSE;
    const char *path = (const char *)(uintptr_t)TheocracyMenuAction(4, NULL, NULL, NULL);
    return path && ((unsigned char (__cdecl *)(const char *, unsigned))0x00492660)(path, 0);
}

static BOOL normalize_campaign_export_base(const ExportWorld *target, const ExportWorld *base) {
    const unsigned char *const *provinces = campaign_provinces();
    campaign_next_player_tribe = (int)target->player;
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i) {
        unsigned owner = target->provinces[i].owner, previous = base->provinces[i].owner;
        if (owner == previous || (owner == CAMPAIGN_NEUTRAL
            && (target->rules.excluded_tribes & (1u << previous)))) continue;
        campaign_claim_tribe = (int)owner;
        const char *result = transfer_campaign_province(i);
        campaign_claim_tribe = -1;
        if (strcmp(result, "Province owner and starting roster updated")) {
            snprintf(campaign_export_error, sizeof campaign_export_error,
                "Province %u ownership cannot be reproduced from the template.", i);
            return FALSE;
        }
    }
    for (unsigned i = 0; i < EXPORT_TRIBES; ++i) {
        if (!(target->rules.excluded_tribes & (1u << i))) continue;
        if (strcmp(exclude_campaign_tribe(i), "Tribe removed. Its provinces are now neutral.")) {
            snprintf(campaign_export_error, sizeof campaign_export_error,
                "Tribe %u exclusion cannot be reproduced from the template.", i);
            return FALSE;
        }
    }
    for (unsigned i = 0; i < EXPORT_PROVINCES; ++i)
        if (!provinces[i] || provinces[i][0x40a96] != target->provinces[i].owner) return FALSE;
    return TRUE;
}

static BOOL validate_campaign_export_file(const WCHAR *path) {
    FILE *file = _wfopen(path, L"rb");
    if (!file) return FALSE;
    enum { MAX_EXPORT = 8 * 1024 * 1024 };
    char *source = malloc(MAX_EXPORT + 1);
    size_t bytes = source ? fread(source, 1, MAX_EXPORT + 1, file) : 0;
    BOOL ok = bytes && bytes <= MAX_EXPORT && !ferror(file);
    fclose(file);
    if (ok) {
        source[bytes] = '\0';
        ExchangeJson json;
        CampaignExchange document;
        ok = read_campaign_exchange_json(source, &json, &document,
                                          campaign_export_error, sizeof campaign_export_error);
        if (ok) free(json.tokens);
    }
    free(source);
    return ok;
}

static BOOL commit_campaign_export(const CampaignExportRequest *request, const ExportWorld *target,
                                    const ExportWorld *base, const ExportWorld *normalized, BOOL fresh) {
    WCHAR directory[MAX_PATH], temporary[MAX_PATH];
    lstrcpynW(directory, request->path, ARRAYSIZE(directory));
    WCHAR *separator = wcsrchr(directory, L'\\');
    if (!separator) return FALSE;
    separator[1] = L'\0';
    if (!GetTempFileNameW(directory, L"tce", 0, temporary)) return FALSE;
    FILE *file = _wfopen(temporary, L"wb");
    BOOL ok = FALSE;
    if (file) {
        BOOL provinces = TRUE;
        if (request->full) {
            write_full_campaign(file, target, request->entry.name, fresh);
        } else {
            fputs("{\n  \"format\": 1,\n  \"name\": ", file);
            write_export_text(file, request->entry.name);
            fprintf(file, ",\n  \"template\": \"%s\",\n  \"player_tribe\": %u",
                fresh ? "start-fresh" : "copy-prophecy", target->player);
            write_export_rules(file, &target->rules, FALSE);
            write_export_tribes(file, target, base);
            write_export_roads(file, target, base);
            unsigned province = 0;
            BOOL relations = write_export_diplomacy(file, target, normalized);
            provinces = relations && write_export_provinces(file, target, base, normalized, &province);
            if (!relations) strcpy(campaign_export_error, "Some diplomacy changes are outside the portable format.");
            else if (!provinces) snprintf(campaign_export_error, sizeof campaign_export_error,
                "Province %u has edits the portable format cannot represent.", province);
            fputs("\n}\n", file);
        }
        BOOL written = !ferror(file);
        ok = fclose(file) == 0 && written && provinces;
        if (ok) ok = validate_campaign_export_file(temporary)
            && MoveFileExW(temporary, request->path, MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING);
    }
    if (!ok) DeleteFileW(temporary);
    return ok;
}

static BOOL export_against_template(const CampaignExportRequest *request, const ExportWorld *target,
                                    const CampaignImportStage *stage, BOOL fresh) {
    if (!load_campaign_export_state(stage->staging_root, &stage->entry, -1)) return FALSE;
    campaign_fresh_draft = fresh;
    ExportWorld base = {0}, normalized = {0};
    BOOL exported = (!fresh || reset_fresh_campaign()) && capture_export_world(&base)
        && normalize_campaign_export_base(target, &base) && capture_export_world(&normalized)
        && commit_campaign_export(request, target, &base, &normalized, fresh);
    release_export_world(&base);
    release_export_world(&normalized);
    return exported;
}

/* Called while the stock title Load is still on the stack, before any
   Realm manager consumes the first loaded campaign. Restore the selected
   revision after visiting the disposable baseline. */
static void finish_campaign_export(void) {
    if (!campaign_export.pending) return;
    CampaignExportRequest request = campaign_export;
    campaign_export.pending = FALSE;
    campaign_export_error[0] = '\0';
    ExportWorld target;
    CampaignImportStage stage = {0};
    BOOL captured = capture_export_world(&target);
    BOOL fresh = request.entry.template_known ? request.entry.fresh_template
        : request.entry.draft_only || target.rules.excluded_tribes != 0;
    BOOL staged = captured && !request.full && stage_campaign_import(&stage, request.root, "Export reference", fresh);
    BOOL exported = request.full ? captured && commit_campaign_export(&request, &target, NULL, NULL, fresh)
        : staged && export_against_template(&request, &target, &stage, fresh);
    if (staged && !exported && !request.entry.template_known && !fresh) {
        campaign_export_error[0] = '\0';
        exported = export_against_template(&request, &target, &stage, TRUE);
    }
    BOOL restored = !staged || load_campaign_export_state(request.root, &request.entry, request.slot);
    discard_campaign_import(&stage);
    release_export_world(&target);
    campaign_editor_notice = !restored ? "Could not restore the selected campaign after export."
        : exported ? "Campaign JSON exported to Custom Campaigns."
        : campaign_export_error[0] ? campaign_export_error
        : "Could not export the campaign JSON.";
}

#endif
