/* Exercise production startup/logging with real stdio in an isolated directory. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <assert.h>

static char command_path[512], media_path[512], data_path[512];
static int deny_media, deny_data, log_open_attempts;
static FILE *fixture_fopen(const char *path, const char *mode) {
    if (!strcmp(path, "/proc/self/cmdline")) return fopen(command_path, mode);
    const char *media = "/storage/emulated/0/Android/media/com.aarongamingdev.ULTRAKILL/ModLoader/modloader.log";
    const char *data = "/storage/emulated/0/Android/data/com.aarongamingdev.ULTRAKILL/files/ModLoader/modloader.log";
    int is_media = !strcmp(path, media), is_data = !strcmp(path, data);
    if (is_media || is_data) {
        log_open_attempts++;
        if ((is_media && deny_media) || (is_data && deny_data)) {
            errno = EACCES;
            return NULL;
        }
        return fopen(is_media ? media_path : data_path, mode);
    }
    return fopen(path, mode);
}
static int fixture_mkdir(const char *path, mode_t mode) {
    (void)path; (void)mode;
    return 0;
}
#define HOST_TEST 1
#define HK_FAKE_INSTALL 1
#define fopen fixture_fopen
#define mkdir fixture_mkdir
#include "../loader/src/modloader.c"
#undef fopen
#undef mkdir

int __android_log_print(int priority, const char *tag, const char *format, ...) {
    (void)priority; (void)tag; (void)format;
    return 0;
}
static void seed(const char *path, const char *text) {
    FILE *f = fopen(path, "w"); assert(f);
    assert(fputs(text, f) >= 0); assert(!fclose(f));
}
static void expect(const char *path, const char *present, const char *absent) {
    char contents[4096]; FILE *f = fopen(path, "r"); assert(f);
    size_t size = fread(contents, 1, sizeof contents - 1, f);
    assert(!ferror(f)); contents[size] = 0; assert(!fclose(f));
    assert(strstr(contents, present));
    if (absent) assert(!strstr(contents, absent));
}
static void close_session(void) {
    assert(g_log); assert(!fclose(g_log)); g_log = NULL;
}
int main(void) {
    char temporary[] = "/tmp/ml-log-session-XXXXXX";
    assert(mkdtemp(temporary));
    snprintf(command_path, sizeof command_path, "%s/cmdline", temporary);
    snprintf(media_path, sizeof media_path, "%s/media.log", temporary);
    snprintf(data_path, sizeof data_path, "%s/data.log", temporary);
    seed(command_path, "com.aarongamingdev.ULTRAKILL");
    seed(media_path, "OLD_SESSION\n");
    assert(setup_dir());
    L_("CURRENT_SESSION_FIRST");
    int opened_at_start = log_open_attempts;
    L_("CURRENT_SESSION_SECOND");
    assert(log_open_attempts == opened_at_start);
    expect(media_path, "CURRENT_SESSION_FIRST", "OLD_SESSION");
    expect(media_path, "CURRENT_SESSION_SECOND", NULL);
    close_session();
    printf("PASS startup removes old records; multiple current-session writes survive\n");

    assert(setup_dir()); L_("NEXT_SESSION"); close_session();
    expect(media_path, "NEXT_SESSION", "CURRENT_SESSION");
    assert(!unlink(media_path));
    assert(setup_dir()); L_("NEW_FILE"); close_session();
    expect(media_path, "NEW_FILE", NULL);
    printf("PASS next launch replaces the last session; missing log is created\n");

    seed(data_path, "OLD_FALLBACK_SESSION\n"); deny_media = 1;
    assert(setup_dir()); L_("FALLBACK_SESSION"); close_session();
    expect(data_path, "FALLBACK_SESSION", "OLD_FALLBACK_SESSION");
    expect(media_path, "NEW_FILE", NULL);
    deny_data = 1;
    assert(!setup_dir()); assert(!g_log);
    Lx_(ML_WARNING, "loader", "io", "NO_FILE_LOG_CONTINUES");
    printf("PASS fallback path resets independently; file-open failure remains safe\n");
    assert(!unlink(command_path)); assert(!unlink(media_path)); assert(!unlink(data_path));
    assert(!rmdir(temporary));
    return 0;
}
