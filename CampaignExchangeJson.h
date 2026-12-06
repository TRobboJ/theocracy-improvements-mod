#ifndef THEOCRACY_CAMPAIGN_EXCHANGE_JSON_H
#define THEOCRACY_CAMPAIGN_EXCHANGE_JSON_H

typedef enum {
    EXCHANGE_OBJECT, EXCHANGE_ARRAY, EXCHANGE_STRING, EXCHANGE_NUMBER,
    EXCHANGE_TRUE, EXCHANGE_FALSE
} ExchangeKind;

typedef struct {
    const char *begin, *end;
    unsigned next;
    ExchangeKind kind;
} ExchangeToken;

typedef struct {
    const char *cursor;
    ExchangeToken *tokens;
    unsigned count, capacity;
} ExchangeJson;

static int exchange_hex(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static BOOL exchange_code_unit(const char **cursor, unsigned *value) {
    unsigned unit = 0;
    for (unsigned i = 0; i < 4; ++i) {
        int digit = exchange_hex((unsigned char)**cursor);
        if (digit < 0) return FALSE;
        ++*cursor;
        unit = unit * 16 + (unsigned)digit;
    }
    *value = unit;
    return TRUE;
}

/* Decode a JSON string as UTF-8. During tokenization, pass NULL to check syntax
   without copying. Control characters are rejected by the individual fields. */
static BOOL exchange_string(const char **cursor, char *out, size_t capacity) {
    const char *p = *cursor;
    if (*p != '"') return FALSE;
    ++p;
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        char bytes[4];
        unsigned length = 1;
        if (c < 32) return FALSE;
        if (c != '\\') bytes[0] = (char)c;
        else if (*p == 'u') {
            ++p;
            unsigned unit;
            if (!exchange_code_unit(&p, &unit) || !unit) return FALSE;
            WCHAR wide[2] = {(WCHAR)unit, 0};
            int units = 1;
            if (unit >= 0xd800 && unit <= 0xdbff) {
                if (*p++ != '\\' || *p++ != 'u' || !exchange_code_unit(&p, &unit)
                    || unit < 0xdc00 || unit > 0xdfff) return FALSE;
                wide[1] = (WCHAR)unit;
                units = 2;
            }
            int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                wide, units, bytes, sizeof bytes, NULL, NULL);
            if (written <= 0) return FALSE;
            length = (unsigned)written;
        } else {
            if (!*p) return FALSE;
            const char *escapes = "\"\\/bfnrt";
            const char *at = strchr(escapes, *p++);
            if (!at) return FALSE;
            bytes[0] = "\"\\/\b\f\n\r\t"[at - escapes];
        }
        if (out) {
            if (length >= capacity) return FALSE;
            memcpy(out, bytes, length);
            out += length;
            capacity -= length;
        }
    }
    if (*p != '"') return FALSE;
    if (out) *out = '\0';
    *cursor = p + 1;
    return TRUE;
}

enum { EXCHANGE_DEPTH_LIMIT = 16, EXCHANGE_TOKEN_LIMIT = 400000 };

static unsigned exchange_push_token(ExchangeJson *json) {
    if (json->count == json->capacity) {
        if (json->capacity >= EXCHANGE_TOKEN_LIMIT) return 0;
        unsigned capacity = json->capacity ? min(json->capacity * 2, EXCHANGE_TOKEN_LIMIT) : 256;
        ExchangeToken *tokens = realloc(json->tokens, sizeof(*tokens) * capacity);
        if (!tokens) return 0;
        json->tokens = tokens;
        json->capacity = capacity;
    }
    return json->count++;
}

static BOOL exchange_read_token(ExchangeJson *json, unsigned depth, BOOL key) {
    if (depth > EXCHANGE_DEPTH_LIMIT) return FALSE;
    unsigned index = exchange_push_token(json);
    if (!index) return FALSE;
    const char *start = campaign_json_space(json->cursor);
    json->cursor = start;
    ExchangeKind kind;
    switch (*start) {
    case '"':
        kind = EXCHANGE_STRING;
        if (!exchange_string(&json->cursor, NULL, 0)) return FALSE;
        break;
    case '{':
    case '[': {
        if (key) return FALSE;
        BOOL object = *start == '{';
        char close = object ? '}' : ']';
        kind = object ? EXCHANGE_OBJECT : EXCHANGE_ARRAY;
        json->cursor = campaign_json_space(start + 1);
        if (*json->cursor != close) {
            for (;;) {
                if (object) {
                    if (!exchange_read_token(json, depth + 1, TRUE)) return FALSE;
                    json->cursor = campaign_json_space(json->cursor);
                    if (*json->cursor != ':') return FALSE;
                    ++json->cursor;
                }
                if (!exchange_read_token(json, depth + 1, FALSE)) return FALSE;
                json->cursor = campaign_json_space(json->cursor);
                if (*json->cursor == close) break;
                if (*json->cursor != ',') return FALSE;
                ++json->cursor;
            }
        }
        ++json->cursor;
        break;
    }
    case 't':
    case 'f': {
        if (key) return FALSE;
        BOOL yes = *start == 't';
        size_t length = yes ? 4 : 5;
        if (strncmp(start, yes ? "true" : "false", length)) return FALSE;
        json->cursor += length;
        kind = yes ? EXCHANGE_TRUE : EXCHANGE_FALSE;
        break;
    }
    default:
        if (key || *start < '0' || *start > '9') return FALSE;
        kind = EXCHANGE_NUMBER;
        ++json->cursor;
        if (*start != '0')
            while (*json->cursor >= '0' && *json->cursor <= '9') ++json->cursor;
        break;
    }
    json->tokens[index] = (ExchangeToken){start, json->cursor, json->count, kind};
    return TRUE;
}

static BOOL exchange_parse_json(const char *text, ExchangeJson *json) {
    *json = (ExchangeJson){.cursor = text};
    // Keep token 0 as the absent-field sentinel.
    exchange_push_token(json);
    if (!json->capacity) return FALSE;
    if (strncmp(text, "\xef\xbb\xbf", 3) == 0) json->cursor += 3;
    if (exchange_read_token(json, 0, FALSE) && !*campaign_json_space(json->cursor))
        return TRUE;
    free(json->tokens);
    *json = (ExchangeJson){0};
    return FALSE;
}

static BOOL exchange_token_text(ExchangeToken token, char *out, size_t capacity) {
    const char *cursor = token.begin;
    return token.kind == EXCHANGE_STRING && exchange_string(&cursor, out, capacity)
        && cursor == token.end
        && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, out, -1, NULL, 0) > 0;
}

static BOOL exchange_token_number(ExchangeToken token, unsigned limit, unsigned *value) {
    if (token.kind != EXCHANGE_NUMBER) return FALSE;
    unsigned result = 0;
    for (const char *p = token.begin; p < token.end; ++p) {
        unsigned digit = (unsigned)(*p - '0');
        if (digit > limit || result > (limit - digit) / 10) return FALSE;
        result = result * 10 + digit;
    }
    *value = result;
    return TRUE;
}

#endif
