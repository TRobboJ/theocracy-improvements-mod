#ifndef THEOCRACY_DISPLAY_BORDER_H
#define THEOCRACY_DISPLAY_BORDER_H

typedef void (WINAPI *BindTexture)(unsigned, unsigned);
static BindTexture *border_bind_slot;

static void WINAPI bind_display_border(unsigned target, unsigned texture) {
    enum {
        FILTER_MIN = 0x2801, FILTER_MAG = 0x2800, NEAREST = 0x2600,
        RGBA = 0x1908, UNSIGNED_BYTE = 0x1401
    };
    typedef unsigned char (WINAPI *IsTexture)(unsigned);
    typedef void *(WINAPI *CurrentContext)(void);
    typedef void (WINAPI *GenerateTextures)(int, unsigned *);
    typedef void (WINAPI *TextureParameter)(unsigned, unsigned, int);
    typedef void (WINAPI *TextureImage)(unsigned, int, int, int, int, int,
                                        unsigned, unsigned, const void *);
    static IsTexture is_texture;
    static CurrentContext current_context;
    static GenerateTextures generate;
    static TextureParameter parameter;
    static TextureImage image;
    static void *fallback_context;
    static unsigned fallback;
    BindTexture bind = *border_bind_slot;
    if (!is_texture) {
        HMODULE gl = GetModuleHandleW(L"opengl32.dll");
        if (gl) {
            current_context = (CurrentContext)GetProcAddress(gl, "wglGetCurrentContext");
            generate = (GenerateTextures)GetProcAddress(gl, "glGenTextures");
            parameter = (TextureParameter)GetProcAddress(gl, "glTexParameteri");
            image = (TextureImage)GetProcAddress(gl, "glTexImage2D");
            is_texture = (IsTexture)GetProcAddress(gl, "glIsTexture");
        }
    }
    if (is_texture && generate && parameter && image && current_context &&
        (!texture || !is_texture(texture))) {
        void *context = current_context();
        if (context) {
            if (context != fallback_context || !fallback || !is_texture(fallback)) {
                static const unsigned char black_rgba[4] = {0, 0, 0, 255};
                generate(1, &fallback);
                fallback_context = context;
                if (fallback) {
                    bind(target, fallback);
                    parameter(target, FILTER_MIN, NEAREST);
                    parameter(target, FILTER_MAG, NEAREST);
                    image(target, 0, RGBA, 1, 1, 0, RGBA, UNSIGNED_BYTE, black_rgba);
                }
            }
            texture = fallback;
        }
    }
    bind(target, texture);
}

static void install_display_border(void) {
    unsigned char *wrapper = (void *)GetModuleHandleW(L"ddraw.dll");
    if (!wrapper)
        return;
    const IMAGE_DOS_HEADER *dos = (const void *)wrapper;
    const IMAGE_NT_HEADERS32 *pe = (const void *)(wrapper + dos->e_lfanew);
    if (pe->FileHeader.TimeDateStamp != 0x6b002da4 ||
        pe->OptionalHeader.SizeOfImage != 0x6b000 ||
        pe->OptionalHeader.CheckSum != 0x73910)
        return;

    // This Steam wrapper draws white when its decorative GL texture is lost.
    // Intercept only the bind for that quad, leaving the game's texture alone.
    unsigned char *site = wrapper + 0x1bc05;
    unsigned char expected[] = {0xff, 0x15, 0, 0, 0, 0};
    BindTexture *slot = (void *)(wrapper + 0x5cfc8);
    memcpy(expected + 2, &slot, sizeof slot);
    static const unsigned char push_target[] = {0x68, 0xe1, 0x0d, 0, 0};
    if (memcmp(site - sizeof push_target, push_target, sizeof push_target) ||
        memcmp(site, expected, sizeof expected))
        return;
    unsigned char patch[] = {0xe8, 0, 0, 0, 0, 0x90};
    DWORD displacement = (DWORD)(uintptr_t)bind_display_border - (DWORD)(uintptr_t)(site + 5);
    memcpy(patch + 1, &displacement, sizeof displacement);
    border_bind_slot = slot;
    realm_patch(site, patch, sizeof patch);
}

#endif
