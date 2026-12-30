#pragma once
#include <stdbool.h>
#include <stddef.h>

#define FZERO_SAVE_PATH_CAPACITY 4160

#ifdef __cplusplus
extern "C" {
#endif

/* Call once at startup if RecompLauncher provides a data directory.
 * On failure the caller must stop before loading any settings or saves. */
bool FZeroUseManagedData(const char *path, char *error, size_t capacity);
bool FZeroSaveIsManaged(void);

/* Only standalone runs use the optional folder in config.ini [Save]. */
bool FZeroSaveLocationLoad(char *error, size_t capacity);
bool FZeroSaveLocationSelect(const char *folder, char *error, size_t capacity);
const char *FZeroSaveDirectory(void);
const char *FZeroSaveFile(void);
bool FZeroSavePath(char *out, size_t capacity, const char *name);
bool FZeroSaveEnsureDirectory(void);
bool FZeroSaveDirectoryAvailable(void);
bool FZeroSaveIsDefault(void);

typedef enum FZeroSavePathState {
    FZERO_SAVE_PATH_ERROR = -1,
    FZERO_SAVE_PATH_MISSING = 0,
    FZERO_SAVE_PATH_EXISTS = 1
} FZeroSavePathState;
/* A UTF-8 path probe, including custom Windows folders with Unicode names. */
FZeroSavePathState FZeroSavePathStatus(const char *path);

#ifdef __cplusplus
}
#endif
