#ifndef ML_DIAGNOSTICS_H
#define ML_DIAGNOSTICS_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

enum { ML_INFO = 0, ML_WARNING = 1, ML_ERROR = 2 };
enum {
    ML_CFG_CREATED = 1u << 0, ML_CFG_READ_ERROR = 1u << 1,
    ML_CFG_WRITE_ERROR = 1u << 2, ML_CFG_MIGRATED = 1u << 3,
    ML_CFG_BAD_CONSOLE = 1u << 4, ML_CFG_UNKNOWN = 1u << 5,
    ML_CFG_LONG_LINE = 1u << 6, ML_CFG_BAD_PANEL = 1u << 7,
    ML_CFG_LAYOUT_UPDATED = 1u << 8
};
#define ML_SETTINGS_FILE "modloadersettgins.txt"
#define ML_PANEL_LAYOUT_VERSION 2
#define ML_PANEL_DEFAULTS {.61,.54,.36,.40,0}
typedef struct { double x,y,width,height; int minimized; } MLPanel;
typedef struct { int console,layout_version,profile; MLPanel panel; unsigned status, bad_lines; } MLStartup;
/* Always starts the full loader. Legacy stage.txt supplies console only on
 * first migration; its numeric stage is never used or rewritten. */
MLStartup ml_read_startup(const char *directory);
MLPanel ml_panel_defaults(void);
void ml_panel_clamp(MLPanel *panel);
/* Atomic geometry-only update; preserves console and unrelated file content. */
int ml_save_console(const char *directory,const MLPanel *panel,int enabled);
int ml_save_panel(const char *directory,const MLPanel *panel);

#define ML_DIAG_CAPACITY 192
#define ML_DIAG_MESSAGE 1024
typedef struct {
    uint64_t sequence;
    time_t timestamp;
    unsigned repeats;
    int level;
    char source[64], phase[32], message[ML_DIAG_MESSAGE];
} MLDiagnostic;
/* All log levels enter this bounded, thread-safe UI history. File
 * logging remains the caller's responsibility and is never gated by console. */
void ml_diag_push(int level, const char *source, const char *phase, const char *message);
size_t ml_diag_snapshot(MLDiagnostic *out, size_t capacity, uint64_t *generation);
void ml_diag_reset(void);
const char *ml_level_name(int level);

#endif
