#ifndef THEOCRACY_CAMPAIGN_IMPORT_STAGE_H
#define THEOCRACY_CAMPAIGN_IMPORT_STAGE_H

typedef struct {
    CampaignEntry entry;
    char root[MAX_PATH];
    char staging_root[MAX_PATH];
    char checkpoint_directory[MAX_PATH];
    char checkpoint[MAX_PATH];
} CampaignImportStage;

static BOOL stage_campaign_import(CampaignImportStage *stage, const char *root, const char *name, BOOL fresh) {
    *stage = (CampaignImportStage){0};
    DWORD length = GetFullPathNameA(root, sizeof stage->root, stage->root, NULL);
    if (!length || length + sizeof("\\.incoming\\drafts\\save00.tsg..rules") + 128 >= MAX_PATH)
        return FALSE;
    snprintf(stage->staging_root, sizeof stage->staging_root, "%s\\.incoming", stage->root);
    if (!CreateDirectoryA(stage->root, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    if (!CreateDirectoryA(stage->staging_root, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    DWORD attributes = GetFileAttributesA(stage->staging_root);
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)
        || (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) return FALSE;
    if (!create_campaign_template(stage->staging_root, name, TRUE, fresh, &stage->entry)) return FALSE;
    snprintf(stage->checkpoint_directory, sizeof stage->checkpoint_directory, "%s\\%s\\drafts\\%s",
        stage->staging_root, stage->entry.id, stage->entry.revision);
    snprintf(stage->checkpoint, sizeof stage->checkpoint, "%s\\save00.tsg", stage->checkpoint_directory);
    return TRUE;
}

static void discard_campaign_import(CampaignImportStage *stage) {
    if (!stage->entry.id[0]) return;
    char campaign[MAX_PATH], folder[MAX_PATH], file[MAX_PATH], digest[65];
    snprintf(campaign, sizeof campaign, "%s\\%s", stage->staging_root, stage->entry.id);
    if (campaign_rules_checksum(stage->checkpoint, digest)
        && campaign_draft_rules_path(stage->checkpoint, digest, file)) DeleteFileA(file);
    DeleteFileA(stage->checkpoint);
    RemoveDirectoryA(stage->checkpoint_directory);
    snprintf(folder, sizeof folder, "%s\\drafts", campaign);
    RemoveDirectoryA(folder);
    snprintf(folder, sizeof folder, "%s\\revisions\\%s", campaign, stage->entry.revision);
    snprintf(file, sizeof file, "%s\\starting-world.tsg", folder);
    DeleteFileA(file);
    snprintf(file, sizeof file, "%s\\snapshot.json", folder);
    DeleteFileA(file);
    RemoveDirectoryA(folder);
    snprintf(folder, sizeof folder, "%s\\revisions", campaign);
    RemoveDirectoryA(folder);
    snprintf(file, sizeof file, "%s\\campaign.json", campaign);
    DeleteFileA(file);
    RemoveDirectoryA(campaign);
    RemoveDirectoryA(stage->staging_root);
    stage->entry.id[0] = '\0';
}

/* Only call after the native editor has completed the replay and written Draft
   1. Leave the stage private when the write or move fails. */
static BOOL commit_campaign_import(CampaignImportStage *stage) {
    if (!stage->entry.id[0]) return FALSE;
    char digest[65], sidecar[MAX_PATH], source[MAX_PATH], target[MAX_PATH];
    CampaignRules rules;
    if (!campaign_rules_checksum(stage->checkpoint, digest)
        || !campaign_draft_rules_path(stage->checkpoint, digest, sidecar)
        || GetFileAttributesA(sidecar) == INVALID_FILE_ATTRIBUTES
        || !campaign_read_draft_rules(stage->checkpoint, digest, &rules)
        || rules.victory_awarded) return FALSE;
    snprintf(source, sizeof source, "%s\\%s", stage->staging_root, stage->entry.id);
    snprintf(target, sizeof target, "%s\\%s", stage->root, stage->entry.id);
    if (!MoveFileExA(source, target, MOVEFILE_WRITE_THROUGH)) return FALSE;
    RemoveDirectoryA(stage->staging_root);
    stage->entry.id[0] = '\0';
    return TRUE;
}

#endif
