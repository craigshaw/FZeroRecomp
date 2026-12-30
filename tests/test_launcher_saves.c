#include "launcher_saves.h"
#include "save_location.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s (%s)\n", \
    __FILE__, __LINE__, #x, SDL_GetError()); exit(1); } } while (0)

static unsigned char original[2048], imported[2048];
static void CheckFile(const char *path, const unsigned char *expected) {
    size_t size = 0;
    void *data = SDL_LoadFile(path, &size);
    CHECK(data && size == 2048 && !SDL_memcmp(data, expected, size));
    SDL_free(data);
}

int main(int argc, char **argv) {
    char error[1024];
    SDL_RemovePath("config.ini");
    SDL_RemovePath("config.ini.save-folder.tmp");
    CHECK(FZeroSaveLocationLoad(error, sizeof(error)) && FZeroSaveIsDefault());
    /* CTest provides an isolated working directory. Remove only known test
     * artifacts so repeated runs still exercise a missing saves directory. */
    SDL_RemovePath("saves/save.srm");
    SDL_RemovePath("saves/save.srm.bak");
    SDL_RemovePath("saves/save.srm.importing");
    SDL_RemovePath("saves");
    SDL_PathInfo info;
    CHECK(!SDL_GetPathInfo("saves", &info));
    for (int i = 0; i < 2048; ++i) {
        original[i] = (unsigned char)i;
        imported[i] = (unsigned char)(i * 7 + 3);
    }
    const char *source = "download-\xc3\xa9.srm";
    CHECK(SDL_SaveFile(source, original, sizeof(original)));
    CHECK(FZeroImportSave(source, error, sizeof(error)) && !error[0]);
    CheckFile("saves/save.srm", original);
    CheckFile(source, original);

    CHECK(SDL_SaveFile(source, imported, sizeof(imported)));
    CHECK(FZeroImportSave(source, error, sizeof(error)));
    CheckFile("saves/save.srm", imported);
    CheckFile("saves/save.srm.bak", original);
    /* Importing the backup must read it before the backup gets replaced. */
    CHECK(FZeroImportSave("saves/save.srm.bak", error, sizeof(error)));
    CheckFile("saves/save.srm", original);
    CheckFile("saves/save.srm.bak", imported);
    CHECK(FZeroImportSave("saves/../saves/save.srm", error, sizeof(error)));
    CheckFile("saves/save.srm", original);

    CHECK(!FZeroImportSave("missing.srm", error, sizeof(error)) && error[0]);
    CHECK(SDL_SaveFile("empty.srm", "", 0));
    CHECK(!FZeroImportSave("empty.srm", error, sizeof(error)) && error[0]);
    CheckFile("saves/save.srm", original);
    /* A failed backup must prevent both replacement and clearing. */
    CHECK(SDL_RemovePath("saves/save.srm.bak"));
    CHECK(SDL_CreateDirectory("saves/save.srm.bak"));
    CHECK(!FZeroImportSave(source, error, sizeof(error)) && error[0]);
    CHECK(!FZeroClearSave(error, sizeof(error)) && error[0]);
    CheckFile("saves/save.srm", original);
    CHECK(SDL_RemovePath("saves/save.srm.bak"));
    /* Do not overwrite an existing temporary import. */
    CHECK(SDL_SaveFile("saves/save.srm.importing", imported, sizeof(imported)));
    CHECK(!FZeroImportSave(source, error, sizeof(error)) && error[0]);
    CheckFile("saves/save.srm", original);
    CheckFile("saves/save.srm.importing", imported);
    CHECK(SDL_RemovePath("saves/save.srm.importing"));
    CHECK(FZeroClearSave(error, sizeof(error)));
    CHECK(!SDL_GetPathInfo("saves/save.srm", &info));
    CheckFile("saves/save.srm.bak", original);
    /* A custom location is persistent and owns its import, backup and clear. */
    char *cwd = SDL_GetCurrentDirectory();
    CHECK(cwd);
    char selected[FZERO_SAVE_PATH_CAPACITY], custom_save[FZERO_SAVE_PATH_CAPACITY];
    SDL_snprintf(selected, sizeof(selected), "%s/custom-saves", cwd);
    SDL_free(cwd);
    CHECK(SDL_CreateDirectory(selected));
    const char *config = "# local preferences\n[Settings]\nVolume = 25\n"
                         "[KeyMap]\nDisplayPerf = F\n";
    CHECK(SDL_SaveFile("config.ini", config, SDL_strlen(config)));
    CHECK(FZeroSaveLocationSelect(selected, error, sizeof(error)));
    CHECK(!FZeroSaveIsDefault());
    CHECK(FZeroSaveLocationLoad(error, sizeof(error)));
    CHECK(!SDL_strcmp(FZeroSaveDirectory(), selected));
    size_t config_size = 0;
    char *saved_config = SDL_LoadFile("config.ini", &config_size);
    CHECK(saved_config && SDL_strstr(saved_config, config) == saved_config);
    CHECK(SDL_strstr(saved_config, "[Save]\nFolder = ") != NULL);
    SDL_free(saved_config);
    CHECK(FZeroSavePath(custom_save, sizeof(custom_save), "save.srm"));
    CHECK(FZeroImportSave(source, error, sizeof(error)));
    CheckFile(custom_save, imported);
    CHECK(FZeroImportSave("saves/save.srm.bak", error, sizeof(error)));
    CheckFile(custom_save, original);
    char custom_backup[FZERO_SAVE_PATH_CAPACITY];
    CHECK(FZeroSavePath(custom_backup, sizeof(custom_backup), "save.srm.bak"));
    CheckFile(custom_backup, imported);
    CHECK(FZeroClearSave(error, sizeof(error)));
    CHECK(!SDL_GetPathInfo(custom_save, &info));
    CheckFile(custom_backup, original);
    CHECK(!FZeroSaveLocationSelect("relative-folder", error, sizeof(error)));
    CHECK(!SDL_strcmp(FZeroSaveDirectory(), selected));
    CHECK(FZeroSaveLocationSelect("", error, sizeof(error)));
    CHECK(FZeroSaveLocationLoad(error, sizeof(error)) && FZeroSaveIsDefault());
    /* Optionally verify a user's file, read-only, in this isolated directory. */
    if (argc == 2) {
        size_t size = 0, actual_size = 0;
        void *expected = SDL_LoadFile(argv[1], &size);
        CHECK(expected);
        CHECK(FZeroImportSave(argv[1], error, sizeof(error)));
        void *actual = SDL_LoadFile("saves/save.srm", &actual_size);
        CHECK(actual && size == actual_size && !SDL_memcmp(expected, actual, size));
        SDL_free(expected); SDL_free(actual);
    }
    /* RecompLauncher owns the save location even with a stale custom setting.
     * Keep the standalone configuration and files untouched. */
    CHECK(SDL_CreateDirectory("managed"));
    cwd = SDL_GetCurrentDirectory();
    CHECK(cwd);
    char managed[FZERO_SAVE_PATH_CAPACITY];
    SDL_snprintf(managed, sizeof(managed), "%smanaged", cwd);
    SDL_free(cwd);
    CHECK(!FZeroSaveIsManaged());
    CHECK(!FZeroUseManagedData("managed", error, sizeof(error)));
    CHECK(FZeroUseManagedData(managed, error, sizeof(error)));
    CHECK(FZeroSaveIsManaged());
    char stale[FZERO_SAVE_PATH_CAPACITY + 32];
    SDL_snprintf(stale, sizeof(stale), "[Save]\nFolder=%s\n", selected);
    CHECK(SDL_SaveFile("config.ini", stale, SDL_strlen(stale)));
    CHECK(FZeroSaveLocationLoad(error, sizeof(error)));
    CHECK(!SDL_strcmp(FZeroSaveFile(), "saves/save.srm"));
    CHECK(!FZeroSaveLocationSelect(selected, error, sizeof(error)) && error[0]);
    CHECK(SDL_SaveFile(source, original, sizeof(original)));
    CHECK(FZeroImportSave(source, error, sizeof(error)));
    CheckFile("saves/save.srm", original);
    CHECK(FZeroClearSave(error, sizeof(error)));
    CheckFile("saves/save.srm.bak", original);
    CHECK(!SDL_GetPathInfo(custom_save, &info));
    puts("launcher save tests: passed");
    return 0;
}
