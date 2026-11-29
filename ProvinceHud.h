#ifndef THEOCRACY_PROVINCE_HUD_H
#define THEOCRACY_PROVINCE_HUD_H

enum { HUD_RAW_HEADER_SIZE = 800 };
static char province_hud_paths[4][96];

static int province_hud_shift(unsigned group, int extra) {
    int spread = extra < 120 ? extra : 120;
    static const int start[] = {-24, -32, -24, 0};
    static const int travel[] = {0, 40, 54, -34};
    return start[group] + travel[group] * spread / 120;
}

static BOOL write_province_hud(unsigned asset, int canvas_width, const WCHAR *source_name,
                               unsigned stock_width, unsigned height) {
    static const struct { unsigned left, right; } groups[] = {
        {80, 388}, {396, 506}, {508, 608}, {609, 787},
    };
    WCHAR source[MAX_PATH], directory[MAX_PATH], destination[MAX_PATH], temporary[MAX_PATH];
    WCHAR filename[36];
    wsprintfW(filename, L"ProvinceHud-%d-%u.raw", canvas_width, asset);
    if (!get_mod_path(source, source_name) || !get_mod_path(directory, L"") ||
        !get_mod_path(destination, filename))
        return FALSE;

    unsigned extra = canvas_width - PROVINCE_STOCK_WIDTH;
    unsigned width = asset == 3 ? stock_width : stock_width + extra;
    unsigned source_size = HUD_RAW_HEADER_SIZE + stock_width * height;
    unsigned target_size = HUD_RAW_HEADER_SIZE + width * height;
    unsigned char *input = malloc(source_size);
    unsigned char *output = malloc(target_size);
    BOOL success = FALSE;
    if (!input || !output)
        goto done;

    FILE *file = _wfopen(source, L"rb");
    if (!file)
        goto done;
    size_t length = fread(input, 1, source_size, file);
    int trailing = fgetc(file);
    fclose(file);
    if (length != source_size || trailing != EOF ||
        memcmp(input, "mhwanh\0\4", 8) ||
        (unsigned)(input[8] * 256 + input[9]) != stock_width ||
        (unsigned)(input[10] * 256 + input[11]) != height ||
        ((asset == 0 || asset == 3) && memcmp(input + 32, "\0\xff\0", 3)))
        goto done;

    memcpy(output, input, HUD_RAW_HEADER_SIZE);
    output[8] = width >> 8;
    output[9] = width & 255;
    for (unsigned row = 0; row < height; ++row) {
        const unsigned char *in = input + HUD_RAW_HEADER_SIZE + row * stock_width;
        unsigned char *out = output + HUD_RAW_HEADER_SIZE + row * width;
        if (asset == 0) {
            memset(out, 0, width);
            for (unsigned group = 0; group < sizeof groups / sizeof groups[0]; ++group) {
                int x = (int)groups[group].left + province_hud_shift(group, extra);
                if (group == 3)
                    x += extra;
                memcpy(out + x, in + groups[group].left, groups[group].right - groups[group].left);
            }
        } else if (asset == 3) {
            memset(out, 0, width);
        } else {
            // Reflect the stock center strip while preserving both original edge texels.
            const unsigned left = 360, right = 440, distance = right - left - 1;
            unsigned span = right - left + extra;
            unsigned traversals = 2 * (extra / (2 * distance)) + 1;
            memcpy(out, in, left);
            for (unsigned x = 0; x < span; ++x) {
                unsigned reflected = (x * distance * traversals / (span - 1)) % (2 * distance);
                out[left + x] = in[left + (reflected <= distance ? reflected : 2 * distance - reflected)];
            }
            memcpy(out + left + span, in + right, stock_width - right);
        }
    }

    if (!GetTempFileNameW(directory, L"hud", 0, temporary))
        goto done;
    file = _wfopen(temporary, L"wb");
    if (file) {
        size_t written = fwrite(output, 1, target_size, file);
        if (fclose(file) == 0 && written == target_size &&
            MoveFileExW(temporary, destination, MOVEFILE_REPLACE_EXISTING)) {
            snprintf(province_hud_paths[asset], sizeof province_hud_paths[asset],
                     "Theocracy Improvements Mod/ProvinceHud-%d-%u.raw", canvas_width, asset);
            success = TRUE;
        }
    }
    if (!success)
        DeleteFileW(temporary);

done:
    free(output);
    free(input);
    return success;
}

static BOOL prepare_province_hud(int width) {
    return write_province_hud(0, width, L"..\\data\\panel\\fopanel1.raw", 800, 30) &&
           write_province_hud(1, width, L"..\\data\\panel\\fopanel3.raw", 804, 24) &&
           write_province_hud(2, width, L"..\\data\\panel\\dd2.raw", 800, 5) &&
           write_province_hud(3, width, L"..\\data\\panel\\f1.raw", 31, 75);
}

static void select_province_hud(void) {
    static const unsigned bitmaps[] = {0x006b4868, 0x006b85e8, 0x006a9190, 0x006b8b78};
    for (unsigned asset = 0; asset < sizeof bitmaps / sizeof bitmaps[0]; ++asset) {
        const char *path = province_hud_paths[asset];
        memcpy((void *)(bitmaps[asset] + 0x3e), &path, sizeof path);
    }
}

#endif
