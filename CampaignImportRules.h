#ifndef THEOCRACY_CAMPAIGN_IMPORT_RULES_H
#define THEOCRACY_CAMPAIGN_IMPORT_RULES_H

/* Overlay portable rule fields on the loaded template without rewriting the
   native mission definitions or the stock script attachment lists. */
static BOOL apply_exchange_rules(const ExchangeJson *json, const CampaignExchange *exchange,
                                 unsigned editable_missions, CampaignRules *rules) {
    static const char *const mission_names[] = {"id", "enabled"};
    static const char *const names[] = {"victory_provinces", "spanish"};
    CampaignRules updated = *rules;
    updated.victory_awarded = FALSE;
    if (exchange->missions) {
        for (unsigned i = exchange->missions + 1; i < json->tokens[exchange->missions].next;
             i = json->tokens[i].next) {
            unsigned fields[2], mission;
            if (!exchange_fields(json, i, mission_names, ARRAYSIZE(mission_names), 3, fields)
                || !exchange_unsigned(json, fields[0], 1, 11, &mission)) return FALSE;
            unsigned bit = 1u << mission;
            if (!(editable_missions & bit)) return FALSE;
            if (json->tokens[fields[1]].kind == EXCHANGE_TRUE) updated.missions &= ~bit;
            else updated.missions |= bit;
        }
    }
    if (exchange->rules) {
        unsigned fields[2];
        if (!exchange_fields(json, exchange->rules, names, ARRAYSIZE(names), 0, fields)
            || (fields[0] && !exchange_unsigned(json, fields[0], 0, 44, &updated.victory_provinces)))
            return FALSE;
        if (fields[1] && !exchange_read_invasion(json, fields[1], &updated.invasion)) return FALSE;
    }
    *rules = updated;
    return TRUE;
}

#endif
