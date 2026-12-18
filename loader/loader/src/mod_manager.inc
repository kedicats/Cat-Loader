/* Local mod management. Live changes run outside the user-mod update loop. */
#include "third_party/miniz/miniz.h"

#define MM_PATH 1024
#define MM_CONFIG_LIMIT 65536
#define MM_ICON_LIMIT (5u * 1024u * 1024u)
#define MM_ICON_EDGE 1024u
#define MM_ZIP_ENTRIES 8192
#define MM_ZIP_LIMIT (256u * 1024u * 1024u)

static const char *const mm_folders[] = {
    "mods", ".disabled_mods", ".removed_mods", "inbox", ".mod_actions", ".pending_mods"
};
enum { MM_ENABLED, MM_DISABLED, MM_REMOVED, MM_INBOX, MM_ACTIONS, MM_PENDING };
static int mm_ready;
static const char *mm_error(char *error, const char *message) {
    snprintf(error, 192, "%s", message);
    return NULL;
}

static int mm_segment(const char *name, size_t length, size_t max) {
    if (!length || length > max || name[0] == '.' || name[length - 1] == '.' ||
        name[0] == ' ' || name[length - 1] == ' ') return 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = name[i];
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':' || c == '*'
            || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
    }
    return 1;
}

static int mm_name(const char *name, size_t length) {
    return mm_segment(name, length, 63) && strcasecmp(name, "modloader_credit") != 0;
}

static int mm_suffix(const char *name, const char *suffix) {
    size_t n = strlen(name), k = strlen(suffix);
    return n > k && !strcasecmp(name + n - k, suffix);
}

static void mm_path(char path[MM_PATH], int folder, const char *name) {
    snprintf(path, MM_PATH, "%s/%s%s%s", g_dir, mm_folders[folder], name ? "/" : "", name ? name : "");
}

static int mm_directory(const char *path) {
    struct stat st;
    return lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int mm_make_dir(const char *path) {
    return mkdir(path, 0700) == 0 || (errno == EEXIST && mm_directory(path));
}

static FILE *mm_open(const char *path, size_t max, size_t *size) {
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > max) {
        close(fd);
        return NULL;
    }
    FILE *file = fdopen(fd, "rb");
    if (!file) close(fd);
    else if (size) *size = (size_t)st.st_size;
    return file;
}

static int mm_atomic_write(char path[MM_PATH], const char *data, size_t length) {
    char temporary[MM_PATH + 16];
    size_t parent = (size_t)(strrchr(path, '/') - path);
    snprintf(temporary, sizeof temporary, "%.*s/.write-XXXXXX", (int)parent, path);
    int fd = mkstemp(temporary);
    if (fd < 0) return 0;
    FILE *file = fdopen(fd, "wb");
    if (!file) { close(fd); unlink(temporary); return 0; }
    int ok = fwrite(data, 1, length, file) == length && fflush(file) == 0 && fsync(fd) == 0;
    if (fclose(file)) ok = 0;
    if (ok && rename(temporary, path) == 0) return 1;
    unlink(temporary);
    return 0;
}

static int mm_destination_free(const char *path) {
    struct stat st;
    return lstat(path, &st) != 0 && errno == ENOENT;
}

static void mm_migrate_folder(int folder) {
    char old[MM_PATH], target[MM_PATH];
    snprintf(old, sizeof old, "%s/%s", g_dir, mm_folders[folder] + 1);
    if (!mm_directory(old)) return;
    mm_path(target, folder, NULL);
    if (mm_destination_free(target) && rename(old, target) == 0) return;
    if (!mm_directory(target)) return;
    DIR *directory = opendir(old);
    if (!directory) return;
    struct dirent *entry;
    while ((entry = readdir(directory))) {
        const char *name = entry->d_name;
        if (!mm_name(name, strlen(name))) continue;
        char source[MM_PATH + 64];
        snprintf(source, sizeof source, "%s/%.63s", old, name);
        mm_path(target, folder, name);
        if (!mm_destination_free(target) || rename(source, target))
            Lx_(ML_WARNING, "loader.mods", "startup", "Could not migrate %s from %s", name, mm_folders[folder] + 1);
    }
    closedir(directory);
    rmdir(old);
}

static void mm_hide_media(void) {
    char path[MM_PATH];
    snprintf(path, sizeof path, "%s/.nomedia", g_dir);
    int fd = open(path, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600);
    if (fd >= 0) close(fd);
    else if (errno != EEXIST) Lx_(ML_WARNING, "loader.mods", "startup", "Could not create .nomedia");
}

static int mm_pending(const char *name, int *from, int *to) {
    char path[MM_PATH];
    mm_path(path, MM_ACTIONS, name);
    FILE *file = mm_open(path, 2, NULL);
    if (!file) return 0;
    int a = fgetc(file), b = fgetc(file);
    fclose(file);
    if (a < '0' || a > '2' || b < '0' || b > '2' || a == b) return 0;
    *from = a - '0';
    *to = b - '0';
    return 1;
}

static void mm_apply_actions(void) {
    mm_ready = 0;
    char path[MM_PATH], source[MM_PATH], target[MM_PATH];
    mm_migrate_folder(MM_DISABLED);
    mm_migrate_folder(MM_REMOVED);
    mm_hide_media();
    for (int i = MM_ENABLED; i <= MM_PENDING; i++) {
        mm_path(path, i, NULL);
        if (!mm_make_dir(path)) return;
    }
    mm_ready = 1;
    mm_path(path, MM_ACTIONS, NULL);
    DIR *dir = opendir(path);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        const char *name = entry->d_name;
        if (!mm_name(name, strlen(name))) continue;
        int from, to;
        if (!mm_pending(name, &from, &to)) continue;
        mm_path(path, MM_ACTIONS, name);
        mm_path(source, from, name);
        mm_path(target, to, name);
        if (mm_directory(source) && mm_destination_free(target) && rename(source, target) == 0) {
            unlink(path);
            L_("MOD %s: applied scheduled folder change", name);
        } else if (mm_destination_free(source) && mm_directory(target)) {
            unlink(path); /* A previous process moved the folder before exiting. */
        } else {
            Lx_(ML_WARNING, "loader.mods", "startup", "Could not apply pending change for %s", name);
        }
    }
    closedir(dir);
}

static int mm_lua_error(lua_State *L, const char *message) {
    lua_pushnil(L);
    lua_pushstring(L, message);
    return 2;
}

static void mm_push_loaded(lua_State *L, const char *name) {
    for (int i = 0; i < g_nmods; i++) {
        if (!strcmp(name, g_mods[i].name)) {
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, "loaded");
            return;
        }
    }
}

static int mm_list(lua_State *L) {
    int packs = lua_toboolean(L, 1);
    lua_newtable(L);
    int count = 0;
    for (int folder = packs ? MM_INBOX : MM_ENABLED; folder <= (packs ? MM_INBOX : MM_REMOVED); folder++) {
        char path[MM_PATH], mod[MM_PATH], main[MM_PATH + 16];
        mm_path(path, folder, NULL);
        DIR *dir = opendir(path);
        if (!dir) continue;
        struct dirent *entry;
        while (count < 512 && (entry = readdir(dir))) {
            const char *name = entry->d_name;
            size_t length = strlen(name);
            if (!mm_segment(name, length, packs ? 240 : 63)) continue;
            mm_path(mod, folder, name);
            struct stat st;
            if (lstat(mod, &st)) continue;
            if (packs) {
                if (!S_ISREG(st.st_mode) || !mm_suffix(name, ".zip")) continue;
            } else {
                if (!mm_name(name, length) || !S_ISDIR(st.st_mode)) continue;
                snprintf(main, sizeof main, "%s/main.lua", mod);
                if (stat(main, &st) || !S_ISREG(st.st_mode)) continue;
            }
            lua_createtable(L, 0, 4);
            lua_pushstring(L, name); lua_setfield(L, -2, "name");
            lua_pushinteger(L, folder); lua_setfield(L, -2, "folder");
            if (!packs) {
                int from, to;
                if (mm_pending(name, &from, &to) && from == folder) {
                    lua_pushinteger(L, to); lua_setfield(L, -2, "pending");
                }
                mm_push_loaded(L, name);
            }
            lua_rawseti(L, -2, ++count);
        }
        closedir(dir);
    }
    return 1;
}

static uint32_t mm_png_uint(const unsigned char *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* Only the built-in menu can request an icon, from a known mod directory. */
static int mm_icon(lua_State *L) {
    size_t length, size = 0;
    const char *name = luaL_checklstring(L, 1, &length);
    lua_Integer folder = luaL_checkinteger(L, 2);
    if (!mm_name(name, length) || folder < MM_ENABLED || folder > MM_REMOVED) return 0;
    char directory[MM_PATH], path[MM_PATH + 16];
    mm_path(directory, (int)folder, name);
    if (!mm_directory(directory)) return 0;
    snprintf(path, sizeof path, "%s/icon.png", directory);
    FILE *file = mm_open(path, MM_ICON_LIMIT, &size);
    if (!file) return 0;

    const unsigned char signature[] = {137, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
    unsigned char header[24];
    uint32_t width = 0, height = 0;
    if (size >= 33 && fread(header, 1, sizeof header, file) == sizeof header &&
        !memcmp(header, signature, sizeof signature)) {
        width = mm_png_uint(header + 16);
        height = mm_png_uint(header + 20);
    }
    if (!width || !height || width > MM_ICON_EDGE || height > MM_ICON_EDGE) {
        fclose(file);
        return 0;
    }
    unsigned char *bytes = lua_newuserdatauv(L, size, 0);
    memcpy(bytes, header, sizeof header);
    size_t remaining = size - sizeof header;
    int complete = fread(bytes + sizeof header, 1, remaining, file) == remaining && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!complete) return 0;

    void *byte = find_class("System.Byte");
    void *array = byte ? A.array_new(byte, (uintptr_t)size) : NULL;
    if (!array) return 0;
    push_obj(L, array);
    memcpy((char *)array + A.array_object_header_size(), bytes, size);
    lua_pushinteger(L, width);
    lua_pushinteger(L, height);
    return 3;
}

static int mm_schedule(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    lua_Integer from = luaL_checkinteger(L, 2);
    lua_Integer to = luaL_checkinteger(L, 3);
    if (!mm_ready || !mm_name(name, length) || from < MM_ENABLED || from > MM_REMOVED ||
        to < -1 || to > MM_REMOVED)
        return mm_lua_error(L, "Mod folder is unavailable.");
    char path[MM_PATH], target[MM_PATH];
    mm_path(path, (int)from, name);
    if (!mm_directory(path)) return mm_lua_error(L, "Mod folder moved. Refresh the list.");
    mm_path(path, MM_ACTIONS, name);
    if (to == -1 || to == from) {
        if (unlink(path) && errno != ENOENT) return mm_lua_error(L, "Could not undo this change.");
    } else {
        mm_path(target, (int)to, name);
        if (!mm_destination_free(target)) return mm_lua_error(L, "A mod with this name is already there.");
        char action[2] = {(char)('0' + from), (char)('0' + to)};
        if (!mm_atomic_write(path, action, sizeof action)) return mm_lua_error(L, "Could not save this change.");
    }
    lua_pushboolean(L, 1);
    return 1;
}

/* Only the manager invokes this after the user-mod update loop. */
static int mm_change(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    lua_Integer from = luaL_checkinteger(L, 2), to = luaL_checkinteger(L, 3);
    if (!mm_ready || !mm_name(name, length) || from < MM_ENABLED || from > MM_REMOVED ||
        to < MM_ENABLED || to > MM_REMOVED || from == to)
        return mm_lua_error(L, "Invalid mod action.");
    char source[MM_PATH], target[MM_PATH];
    mm_path(source, (int)from, name);
    mm_path(target, (int)to, name);
    if (!mm_directory(source)) return mm_lua_error(L, "Mod folder moved. Reopen Mods.");
    if (to == MM_REMOVED && !mm_destination_free(target)) {
        for (int n = 2; n <= 512; n++) {
            char version[64];
            snprintf(version, sizeof version, "%.54s (%u)", name, (unsigned)n);
            mm_path(target, MM_REMOVED, version);
            if (mm_destination_free(target)) break;
        }
    }
    if (!mm_destination_free(target)) return mm_lua_error(L, "A mod with this name already exists there.");
    int cleaned = from != MM_ENABLED || unload_mod(L, name);
    if (rename(source, target)) {
        if (from == MM_ENABLED) load_mod(L, name);
        return mm_lua_error(L, "Could not move the mod folder.");
    }
    char queued[MM_PATH];
    mm_path(queued, MM_ACTIONS, name);
    unlink(queued);
    if (to == MM_ENABLED && !load_mod(L, name)) {
        rename(target, source);
        return mm_lua_error(L, "Mod could not load. See modloader.log.");
    }
    lua_pushboolean(L, 1);
    if (!cleaned) lua_pushliteral(L, "Stopped. Some existing changes may last until the scene reloads.");
    else if(to == MM_REMOVED) lua_pushliteral(L, "Moved to Removed.");
    else if(from == MM_REMOVED) lua_pushliteral(L, "Restored to Installed.");
    else if(to == MM_ENABLED) lua_pushliteral(L, "Mod loaded.");
    else lua_pushliteral(L, "Mod disabled.");
    return 2;
}

static int mm_config_name(const char *name, size_t length) {
    return mm_segment(name, length, 160) && (mm_suffix(name, ".cfg") || mm_suffix(name, ".ini") || !strcmp(name, "mod.cfg.txt"));
}

static int mm_reload_mod(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    if (!mm_name(name, length)) return mm_lua_error(L, "Invalid mod folder.");
    char path[MM_PATH];
    mm_path(path, MM_ENABLED, name);
    if (!mm_directory(path)) return mm_lua_error(L, "Enabled mod folder is unavailable.");
    unload_mod(L, name);
    if (!load_mod(L, name)) return mm_lua_error(L, "Mod could not reload. See modloader.log.");
    lua_pushboolean(L, 1);
    return 1;
}

static int mm_configs(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    lua_Integer folder = luaL_checkinteger(L, 2);
    if (!mm_name(name, length) || folder < MM_ENABLED || folder > MM_DISABLED)
        return mm_lua_error(L, "Mod folder is unavailable.");
    char path[MM_PATH], config[MM_PATH + 192];
    mm_path(path, (int)folder, name);
    DIR *dir = mm_directory(path) ? opendir(path) : NULL;
    if (!dir) return mm_lua_error(L, "Mod folder moved. Refresh the list.");
    lua_newtable(L);
    const char *standard[] = {"mod.cfg", "mod.cfg.txt"};
    for (size_t i = 0; i < sizeof standard / sizeof standard[0]; i++) {
        snprintf(config, sizeof config, "%s/%s", path, standard[i]);
        FILE *file = mm_open(config, MM_CONFIG_LIMIT, NULL);
        if (file) {
            fclose(file);
            closedir(dir);
            lua_pushstring(L, standard[i]);
            lua_rawseti(L, -2, 1);
            return 1;
        }
    }
    int count = 0;
    struct dirent *entry;
    while (count < 128 && (entry = readdir(dir))) {
        if (!mm_config_name(entry->d_name, strlen(entry->d_name))) continue;
        snprintf(config, sizeof config, "%s/%.160s", path, entry->d_name);
        FILE *file = mm_open(config, MM_CONFIG_LIMIT, NULL);
        if (file) {
            fclose(file);
            lua_pushstring(L, entry->d_name);
            lua_rawseti(L, -2, ++count);
        }
    }
    closedir(dir);
    return 1;
}

static int mm_config(lua_State *L) {
    size_t length, file_length, size;
    int reading = lua_isnoneornil(L, 4);
    const char *name = luaL_checklstring(L, 1, &length);
    lua_Integer folder = luaL_checkinteger(L, 2);
    const char *file_name = luaL_checklstring(L, 3, &file_length);
    if (!mm_name(name, length) || folder < MM_ENABLED || folder > MM_DISABLED ||
        !mm_config_name(file_name, file_length)) return mm_lua_error(L, "Invalid config file.");
    char dir[MM_PATH], path[MM_PATH+192];
    mm_path(dir, (int)folder, name);
    snprintf(path, sizeof path, "%s/%.160s", dir, file_name);
    FILE *file = mm_directory(dir) ? mm_open(path, MM_CONFIG_LIMIT, &size) : NULL;
    if (!file) return mm_lua_error(L, "Could not read config file.");
    char *bytes = lua_newuserdatauv(L, size + 1, 0);
    size_t n = fread(bytes, 1, size + 1, file);
    int bad = ferror(file) || n != size || memchr(bytes, 0, n) != NULL;
    fclose(file);
    if (bad) return mm_lua_error(L, "Config changed or is not a text file.");
    if (reading) {
        lua_pushlstring(L, bytes, size);
        return 1;
    }
    size_t before_size, after_size;
    const char *before = luaL_checklstring(L, 4, &before_size);
    const char *after = luaL_checklstring(L, 5, &after_size);
    if (before_size != size || memcmp(bytes, before, size))
        return mm_lua_error(L, "Config changed. Open it again to refresh.");
    if (after_size > MM_CONFIG_LIMIT || memchr(after, 0, after_size) ||
        !mm_atomic_write(path, after, after_size))
        return mm_lua_error(L, "Could not save config file.");
    lua_pushboolean(L, 1);
    return 1;
}

typedef struct {
    char name[241];
    char path[MM_PATH];
    char installed[64];
    char message[192];
    int state;
    int staged;
} MMImport;
static MMImport mm_job;
static pthread_mutex_t mm_job_lock = PTHREAD_MUTEX_INITIALIZER;

static int mm_zip_path(const char *path, size_t length, int directory) {
    size_t start = 0;
    if (directory && length && path[length - 1] == '/') length--;
    if (!length || length > 360) return 0;
    for (size_t i = 0; i <= length; i++) {
        if (i == length || path[i] == '/') {
            if (!mm_segment(path + start, i - start, 240) &&
                (i - start != 7 || memcmp(path + start, ".gitkeep", 7))) return 0;
            start = i + 1;
        }
    }
    return 1;
}

/* Recognize a single mod, including the layout emitted by the Online ZIP. */
static int mm_zip_rank(const char *path, size_t *prefix, const char **name, size_t *name_size) {
    const char *main = strrchr(path, '/');
    if (!main) return !strcmp(path, "main.lua") ? 1 : 0;
    if (strcmp(main + 1, "main.lua")) return 0;
    const char *root = path;
    int rank = 2;
    if (!strncmp(path, "ModLoader/mods/", 15)) { root += 15; rank = 4; }
    else if (!strncmp(path, "mods/", 5)) { root += 5; rank = 3; }
    else if (!strncmp(path, "Source/", 7) || !strncmp(path, "__MACOSX/", 9)) return 0;
    if (main <= root || memchr(root, '/', (size_t)(main - root))) return 0;
    *prefix = (size_t)(main + 1 - path);
    *name = root;
    *name_size = (size_t)(main - root);
    return rank;
}

static void mm_clean_stage(const char *path) {
    DIR *dir = opendir(path);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        char child[MM_PATH + 256];
        snprintf(child, sizeof child, "%s/%s", path, entry->d_name);
        if (mm_directory(child)) mm_clean_stage(child);
        else unlink(child);
    }
    closedir(dir);
    rmdir(path);
}

static const char *mm_import_file(const char *input, const char *archive, int destination,
                                  char result[64], char error[192]) {
    char path[MM_PATH+362], target[MM_PATH], stage[MM_PATH];
    size_t size;
    FILE *file = mm_open(input, MM_ZIP_LIMIT, &size);
    if (!file) return mm_error(error, "Could not read ZIP (256 MB maximum).");
    mz_zip_archive zip = {0};
    if (size < 22 || !mz_zip_reader_init_cfile(&zip, file, size, 0)) {
        fclose(file);
        return mm_error(error, "Invalid ZIP file.");
    }

    const char *status = NULL;
    char prefix[362] = "";
    size_t prefix_len = 0;
    int rank = 0, matches = 0;
    uint32_t count = mz_zip_reader_get_num_files(&zip);
    if (count > MM_ZIP_ENTRIES) {
        mm_error(error, "ZIP has too many files.");
        goto close_zip;
    }
    for (uint32_t i = 0; i < count; i++) {
        mz_zip_archive_file_stat entry;
        char name[362];
        unsigned length = mz_zip_reader_get_filename(&zip, i, name, sizeof name);
        if (length < 2 || length >= sizeof name || strlen(name) != length - 1 ||
            !mz_zip_reader_file_stat(&zip, i, &entry)) {
            mm_error(error, "ZIP has an invalid filename.");
            goto close_zip;
        }
        if (!strncmp(name, "__MACOSX/", 9)) continue;
        if (!mm_zip_path(name, length - 1, entry.m_is_directory)) {
            mm_error(error, "ZIP contains an unsafe path.");
            goto close_zip;
        }
        if (entry.m_is_directory) continue;
        size_t len = 0, name_size = strlen(archive) - 4;
        const char *mod = archive;
        int current = mm_zip_rank(name, &len, &mod, &name_size);
        if (!current || current < rank) continue;
        if (current == rank) { matches++; continue; }
        rank = current;
        matches = 1;
        if (!mm_name(mod, name_size)) result[0] = 0;
        else snprintf(result, 64, "%.*s", (int)name_size, mod);
        prefix_len = len;
        memcpy(prefix, name, len);
        prefix[len] = 0;
    }
    if (matches != 1 || !result[0]) {
        mm_error(error, "ZIP must contain one mod folder with main.lua.");
        goto close_zip;
    }
    mm_path(target, MM_ENABLED, result);
    mm_path(path, MM_DISABLED, result);
    if (!mm_destination_free(target) || !mm_destination_free(path)) {
        mm_error(error, "That mod name is already installed. Check Installed.");
        goto close_zip;
    }
    mm_path(path, MM_PENDING, result);
    if (!mm_destination_free(path)) {
        mm_error(error, "That mod is already queued for installation.");
        goto close_zip;
    }
    mm_path(target, destination, result);
    mm_path(stage, destination, ".import-XXXXXX");
    if (!mkdtemp(stage)) {
        mm_error(error, "Could not create the import folder.");
        goto close_zip;
    }
    uint64_t expanded = 0;
    for (uint32_t i = 0; i < count; i++) {
        mz_zip_archive_file_stat entry;
        if (!mz_zip_reader_file_stat(&zip, i, &entry)) goto failed_zip;
        const char *name = entry.m_filename;
        if (entry.m_is_directory || strncmp(name, prefix, prefix_len) || !strncmp(name, "__MACOSX/", 9))
            continue;
        unsigned mode = (entry.m_external_attr >> 16) & 0170000;
        if ((mode && mode != 0100000) || !entry.m_is_supported || entry.m_is_encrypted ||
            entry.m_uncomp_size > MM_ZIP_LIMIT || expanded + entry.m_uncomp_size > MM_ZIP_LIMIT)
            goto failed_zip;
        expanded += entry.m_uncomp_size;
        snprintf(path, sizeof path, "%s/%.*s", stage, 360, name + prefix_len);
        for (char *p = path + strlen(stage) + 1; *p; p++) {
            if (*p != '/') continue;
            *p = 0;
            if (!mm_make_dir(path)) goto failed_zip;
            *p = '/';
        }
        int fd = open(path, O_CREAT | O_EXCL | O_WRONLY | O_NOFOLLOW, 0600);
        if (fd < 0) goto failed_zip;
        FILE *output = fdopen(fd, "wb");
        if (!output) { close(fd); goto failed_zip; }
        int ok = mz_zip_reader_extract_to_cfile(&zip, i, output, 0);
        if (fclose(output) || !ok) goto failed_zip;
    }
    snprintf(path, sizeof path, "%s/main.lua", stage);
    lua_State *syntax = luaL_newstate();
    int valid = syntax && luaL_loadfilex(syntax, path, "t") == LUA_OK;
    if (syntax) lua_close(syntax);
    if (!valid) {
        mm_error(error, "main.lua contains a syntax error or is unreadable.");
        goto clean_stage;
    }
    if (!mm_destination_free(target) || rename(stage, target)) {
        mm_error(error, "Could not finish installing the mod.");
        goto clean_stage;
    }
    status = result;
    goto close_zip;
failed_zip:
    mm_error(error, "ZIP extraction failed. Check file contents and free space.");
clean_stage:
    mm_clean_stage(stage);
close_zip:
    mz_zip_reader_end(&zip);
    fclose(file);
    return status;
}

static void *mm_import_worker(void *unused) {
    (void)unused;
    char name[64] = "", error[192];
    char path[MM_PATH];
    int cached = mm_job.path[0] != 0;
    mm_path(path, MM_INBOX, mm_job.name);
    int destination = mm_job.staged ? MM_PENDING : MM_ENABLED;
    const char *result = mm_import_file(cached ? mm_job.path : path, mm_job.name, destination, name, error);
    if (cached) unlink(mm_job.path);
    pthread_mutex_lock(&mm_job_lock);
    if (result) snprintf(mm_job.installed, sizeof mm_job.installed, "%s", result);
    else snprintf(mm_job.message, sizeof mm_job.message, "%s", error);
    mm_job.state = result ? (mm_job.staged ? 3 : 2) : -1;
    pthread_mutex_unlock(&mm_job_lock);
    return NULL;
}

static int mm_start_import(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    const char *cached = luaL_optstring(L, 2, "");
    if (!mm_ready || !mm_segment(name, length, 240) || !mm_suffix(name, ".zip") ||
        strlen(cached) >= sizeof mm_job.path)
        return mm_lua_error(L, "Choose a ZIP with a valid filename.");
    pthread_mutex_lock(&mm_job_lock);
    if (mm_job.state != 0) {
        pthread_mutex_unlock(&mm_job_lock);
        return mm_lua_error(L, "Another ZIP is being installed.");
    }
    memcpy(mm_job.name, name, length + 1);
    snprintf(mm_job.path, sizeof mm_job.path, "%s", cached);
    mm_job.staged = lua_toboolean(L, 3);
    mm_job.state = 1;
    pthread_t worker;
    if (pthread_create(&worker, NULL, mm_import_worker, NULL)) {
        mm_job.state = 0;
        pthread_mutex_unlock(&mm_job_lock);
        return mm_lua_error(L, "Could not start the ZIP installer.");
    }
    pthread_detach(worker);
    pthread_mutex_unlock(&mm_job_lock);
    lua_pushboolean(L, 1);
    return 1;
}

static int mm_import_status(lua_State *L) {
    pthread_mutex_lock(&mm_job_lock);
    int state = mm_job.state;
    char message[192], name[64];
    memcpy(message, mm_job.message, sizeof message);
    memcpy(name, mm_job.installed, sizeof name);
    if (state != 1) mm_job.state = 0;
    pthread_mutex_unlock(&mm_job_lock);
    if (state == 2) {
        if (load_mod(L, name)) snprintf(message, sizeof message, "Installed and loaded %s.", name);
        else snprintf(message, sizeof message, "Installed %s. Could not load it. See modloader.log.", name);
    }
    if (state == 3) snprintf(message, sizeof message, "%s will install at the main menu.", name);
    lua_pushinteger(L, state);
    if (state != 1 && state != 0) { lua_pushstring(L, message); return 2; }
    return 1;
}

static int mm_apply_install(lua_State *L) {
    char root[MM_PATH], source[MM_PATH], target[MM_PATH], disabled[MM_PATH];
    mm_path(root, MM_PENDING, NULL);
    DIR *dir = opendir(root);
    if (!dir) return 0;
    char name[64] = "", blocked[64] = "";
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!mm_name(entry->d_name, strlen(entry->d_name))) continue;
        mm_path(source, MM_PENDING, entry->d_name);
        if (!mm_directory(source)) continue;
        mm_path(target, MM_ENABLED, entry->d_name);
        mm_path(disabled, MM_DISABLED, entry->d_name);
        if (mm_destination_free(target) && mm_destination_free(disabled) && rename(source, target) == 0) {
            snprintf(name, sizeof name, "%.63s", entry->d_name);
            break;
        }
        if (!blocked[0]) snprintf(blocked, sizeof blocked, "%.63s", entry->d_name);
    }
    closedir(dir);
    if (!name[0]) {
        if (!blocked[0]) return 0;
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "Could not install queued mod %s. Check for an existing copy.", blocked);
        return 2;
    }
    lua_pushboolean(L, 1);
    lua_pushfstring(L, load_mod(L, name) ? "Installed and loaded %s." : "Installed %s. Could not load it. See modloader.log.", name);
    return 2;
}

#include "mods_picker.inc"

static int mm_delete(lua_State *L) {
    size_t length;
    const char *name = luaL_checklstring(L, 1, &length);
    if (!mm_name(name, length)) return mm_lua_error(L, "Invalid mod folder.");
    char path[MM_PATH];
    mm_path(path, MM_REMOVED, name);
    if (!mm_directory(path)) return mm_lua_error(L, "Removed mod folder is unavailable.");
    mm_clean_stage(path);
    if (!mm_destination_free(path)) return mm_lua_error(L, "Could not delete all files.");
    lua_pushboolean(L, 1);
    lua_pushliteral(L, "Mod files deleted.");
    return 2;
}

static void mm_bind(lua_State *L, int environment) {
    static const luaL_Reg functions[] = {
        {"list", mm_list}, {"icon", mm_icon}, {"schedule", mm_schedule}, {"change", mm_change}, {"delete", mm_delete}, {"configs", mm_configs},
        {"config", mm_config}, {"reload_mod", mm_reload_mod}, {"install", mm_start_import},
        {"status", mm_import_status}, {"apply_install", mm_apply_install},
        {"pick", mm_pick}, {"pick_poll", mm_pick_poll}, {NULL, NULL}
    };
    luaL_newlib(L, functions);
    lua_setfield(L, environment, "_mods");
}
