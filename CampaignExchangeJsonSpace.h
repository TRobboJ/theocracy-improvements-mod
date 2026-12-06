#ifndef THEOCRACY_CAMPAIGN_JSON_SPACE_H
#define THEOCRACY_CAMPAIGN_JSON_SPACE_H

static const char *campaign_json_space(const char *text) {
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    return text;
}

#endif
