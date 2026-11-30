#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#ifdef STANDALONE_INSTALLER
#include <shlobj.h>
#include <shellapi.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "InstallerPatch.generated.h"

static const WCHAR title[] = L"Theocracy Improvements Mod";
static const WCHAR game[] = L"..\\theocracy-0.6.85.exe";
static const WCHAR backup[] = L"theocracy-0.6.85.stock.exe";
static const WCHAR marker[] = L"installed.sha256";

static unsigned char *read_file(const WCHAR *path, size_t *size) {
    FILE *file = _wfopen(path, L"rb");
    if (!file)
        return NULL;
    long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    unsigned char *bytes = NULL;
    if (length > 0 && length < 8 * 1024 * 1024 && fseek(file, 0, SEEK_SET) == 0) {
        bytes = malloc((size_t)length);
        if (bytes && fread(bytes, 1, (size_t)length, file) != (size_t)length) {
            free(bytes);
            bytes = NULL;
        }
    }
    fclose(file);
    *size = bytes ? (size_t)length : 0;
    return bytes;
}

static BOOL sha256(const unsigned char *bytes, size_t length, char hex[65]) {
    static const char digits[] = "0123456789ABCDEF";
    unsigned char hash[32];
    BCRYPT_ALG_HANDLE algorithm;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0)
        return FALSE;
    NTSTATUS status = BCryptHash(algorithm, NULL, 0, (PUCHAR)bytes, (ULONG)length,
                                 hash, sizeof(hash));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0)
        return FALSE;
    for (size_t i = 0; i < sizeof(hash); ++i) {
        hex[i * 2] = digits[hash[i] >> 4];
        hex[i * 2 + 1] = digits[hash[i] & 15];
    }
    hex[64] = 0;
    return TRUE;
}

static BOOL replace_file(const WCHAR *path, const unsigned char *bytes, size_t length) {
    WCHAR temporary[MAX_PATH];
    if (!GetTempFileNameW(L".", L"tim", 0, temporary))
        return FALSE;
    FILE *file = _wfopen(temporary, L"wb");
    BOOL ok = FALSE;
    if (file) {
        BOOL written = fwrite(bytes, 1, length, file) == length;
        ok = fclose(file) == 0 && written &&
            MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    if (!ok)
        DeleteFileW(temporary);
    return ok;
}

static BOOL exists(const WCHAR *name) {
    return GetFileAttributesW(name) != INVALID_FILE_ATTRIBUTES;
}

#ifdef STANDALONE_INSTALLER
static BOOL extract_payload(WORD id, const WCHAR *path) {
    HRSRC resource = FindResourceW(NULL, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    DWORD size = resource ? SizeofResource(NULL, resource) : 0;
    HGLOBAL loaded = size ? LoadResource(NULL, resource) : NULL;
    const void *bytes = loaded ? LockResource(loaded) : NULL;
    return bytes && replace_file(path, bytes, size);
}

static BOOL prepare_payload(void) {
    return extract_payload(102, L"ProphecyMap.ini") &&
           extract_payload(103, L"keybinds.example.cfg");
}

static int CALLBACK folder_dialog(HWND window, UINT event, LPARAM item, LPARAM context) {
    (void)item;
    (void)context;
    if (event == BFFM_INITIALIZED)
        SetWindowTextW(window, L"Theocracy Setup - Choose Game Folder");
    return 0;
}

static BOOL select_game_folder(WCHAR folder[MAX_PATH]) {
    BROWSEINFOW browse = {
        .lpszTitle = L"Choose your Theocracy folder (the folder containing theocracy-0.6.85.exe).",
        .ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX | BIF_NONEWFOLDERBUTTON,
        .lpfn = folder_dialog,
    };
    PIDLIST_ABSOLUTE selected = SHBrowseForFolderW(&browse);
    BOOL ok = selected && SHGetPathFromIDListW(selected, folder);
    CoTaskMemFree(selected);
    return ok;
}
#endif

static BOOL build_controls_art(void) {
    enum { header = 800, width = 563, height = 397 };
    size_t size;
    unsigned char *data = read_file(L"..\\data\\realm\\panel\\options.raw", &size);
    BOOL ok = data && size == header + width * height &&
        memcmp(data, "mhwanh", 6) == 0 && data[8] * 256 + data[9] == width &&
        data[10] * 256 + data[11] == height;
    if (ok) {
        for (int y = 43; y < 363; ++y)
            memcpy(data + header + y * width + 228, data + header + y * width + 290, 56);
        for (int y = 285; y < 310; ++y)
            memcpy(data + header + y * width + 34, data + header + y * width + 63, 24);
        ok = replace_file(L"ControlsBackground.raw", data, size);
    }
    free(data);
    return ok;
}

static BOOL same_game(const char *hash) {
    size_t size;
    char actual[65];
    unsigned char *bytes = read_file(game, &size);
    BOOL same = bytes && sha256(bytes, size, actual) && strcmp(actual, hash) == 0;
    free(bytes);
    return same;
}

static BOOL game_closed(void) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return FALSE;
    PROCESSENTRY32W entry = {.dwSize = sizeof(entry)};
    BOOL closed = Process32FirstW(snapshot, &entry);
    if (closed) {
        do {
            if (lstrcmpiW(entry.szExeFile, L"theocracy-0.6.85.exe") == 0) {
                closed = FALSE;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return closed;
}

static const WCHAR *install(BOOL *changed) {
    if (!game_closed())
        return L"Close Theocracy before installing or uninstalling.";
    size_t size, stock_size;
    char current[65], verified[65], installed[65] = {0};
    unsigned char *input = read_file(game, &size);
    unsigned char *stock = NULL, *output = NULL;
    const WCHAR *message = L"The Steam executable could not be read. Extract the mod folder beside theocracy-0.6.85.exe.";
    if (!input || !sha256(input, size, current))
        goto done;
    FILE *file = _wfopen(marker, L"rb");
    if (file) {
        if (fscanf(file, "%64[0-9A-Fa-f]", installed) != 1)
            installed[0] = 0;
        fclose(file);
    }
    BOOL clean = strcmp(current, stock_hash) == 0;
    if (!clean && strcmp(current, patched_hash) != 0 && _stricmp(current, installed) != 0) {
        message = L"This executable does not match the supported Steam build or a recognized prior mod install. Use Steam Verify Integrity to restore the game.";
        goto done;
    }
    int action = MessageBoxW(NULL, clean ? L"Install Theocracy Improvements Mod?" :
        L"The mod is installed. Choose Yes to install or repair this version, No to restore the stock game, or Cancel to close.",
        title, (clean ? MB_OKCANCEL : MB_YESNOCANCEL) | MB_ICONQUESTION | MB_DEFBUTTON2);
    if (action == IDCANCEL || action == 0) {
        message = NULL;
        goto done;
    }
    if (!exists(backup) && clean)
        CopyFileW(game, backup, TRUE);
    stock = read_file(backup, &stock_size);
    if (!stock || !sha256(stock, stock_size, verified) || strcmp(verified, stock_hash) != 0) {
        message = L"The stock backup could not be verified. Restore a clean Steam copy before proceeding.";
        goto done;
    }
    if (action == IDNO) {
        *changed = game_closed() && same_game(current) && replace_file(game, stock, stock_size);
        message = *changed ? L"Restored the stock executable. Mod settings and saves were kept." :
            L"Could not restore the game. Close Theocracy and check that the game folder is writable.";
        goto done;
    }
#ifdef STANDALONE_INSTALLER
    if (!prepare_payload()) {
        message = L"Could not extract the bundled mod files. Check the game folder permissions.";
        goto done;
    }
#else
    if (!exists(L"TheocracyOptions.dll") || !exists(L"ProphecyMap.ini") || !exists(L"keybinds.example.cfg")) {
        message = L"Mod files are missing. Extract the whole release ZIP again.";
        goto done;
    }
#endif
    output = calloc(1, patched_size);
    if (!output)
        goto done;
    memcpy(output, stock, stock_prefix_size);
    for (size_t i = 0; i < sizeof(patch_bytes) / sizeof(patch_bytes[0]); ++i)
        output[patch_bytes[i].offset] = patch_bytes[i].value;
    if (!sha256(output, patched_size, verified) || strcmp(verified, patched_hash) != 0) {
        message = L"The generated executable failed verification.";
        goto done;
    }
    if ((!exists(L"keybinds.cfg") &&
         !CopyFileW(L"keybinds.example.cfg", L"keybinds.cfg", TRUE)) || !build_controls_art()) {
        message = L"Could not prepare the mod files. Check the game folder permissions.";
        goto done;
    }
    if (!game_closed() || !same_game(current)) {
        message = L"The game is running or its executable changed. Close it and run Setup again.";
        goto done;
    }
#ifdef STANDALONE_INSTALLER
    if (!extract_payload(101, L"TheocracyOptions.dll")) {
        message = L"Could not write the mod DLL. Check the game folder permissions.";
        goto done;
    }
#endif
    *changed = replace_file(game, output, patched_size);
    message = *changed ? L"Installed. Launch Theocracy normally from Steam." :
        L"Could not install. Close Theocracy and check that the game folder is writable.";
    if (*changed && !replace_file(marker, (const unsigned char *)patched_hash, 64))
        message = L"Installed, but the install record could not be written. Keep this installer for uninstalling.";
done:
    free(input);
    free(stock);
    free(output);
    return message;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR args, int show) {
    (void)instance;
    (void)previous;
    (void)args;
    (void)show;
    BOOL changed = FALSE;
#ifdef STANDALONE_INSTALLER
    WCHAR folder[MAX_PATH];
    const WCHAR *message = L"Choose the Steam Theocracy folder containing theocracy-0.6.85.exe.";
    int count;
    LPWSTR *arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    HRESULT initialized = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL selected = FALSE;
    if (arguments && count == 2 && wcslen(arguments[1]) < MAX_PATH) {
        wcscpy(folder, arguments[1]);
        selected = TRUE;
    } else if (SUCCEEDED(initialized)) {
        selected = select_game_folder(folder);
    }
    LocalFree(arguments);
    if (!selected) {
        message = NULL;
    } else if (SetCurrentDirectoryW(folder) && exists(L"theocracy-0.6.85.exe")) {
        const WCHAR *subfolder = L"Theocracy Improvements Mod";
        if ((CreateDirectoryW(subfolder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) &&
            SetCurrentDirectoryW(subfolder))
            message = install(&changed);
        else
            message = L"Could not open the mod folder. Check the game folder permissions.";
    }
    if (SUCCEEDED(initialized))
        CoUninitialize();
#else
    WCHAR location[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, location, MAX_PATH);
    WCHAR *name = length && length < MAX_PATH ? wcsrchr(location, L'\\') : NULL;
    if (name)
        *name = 0;
    const WCHAR *message = L"Run Setup.exe from the extracted Theocracy Improvements Mod folder.";
    if (name && SetCurrentDirectoryW(location))
        message = install(&changed);
#endif
    if (message)
        MessageBoxW(NULL, message, title, MB_OK | (changed ? MB_ICONINFORMATION : MB_ICONERROR));
    return message && !changed;
}
