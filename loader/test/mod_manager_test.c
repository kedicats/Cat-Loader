#define main archived_bridge_main
#include "bridge_compat_test.c"
#undef main

static void run(lua_State *L, const char *script) {
    assert(luaL_loadstring(L, script) == LUA_OK);
    if (docall(L, 0, 0) != LUA_OK) {
        fprintf(stderr, "Manager assertion: %s\n", lua_tostring(L, -1));
        abort();
    }
}

static void wait_for_import(void) {
    for (int i = 0; i < 1000; i++) {
        pthread_mutex_lock(&mm_job_lock);
        int done = mm_job.state != 1;
        pthread_mutex_unlock(&mm_job_lock);
        if (done) return;
        usleep(10000);
    }
    assert(!"ZIP importer did not finish");
}

static const char *mm_import(const char *archive, char name[64], char error[192]) {
    char path[MM_PATH];
    mm_path(path, MM_INBOX, archive);
    return mm_import_file(path, archive, MM_ENABLED, name, error);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(strlen(argv[1]) < sizeof g_dir);
    snprintf(g_dir, sizeof g_dir, "%s", argv[1]);
    char path[MM_PATH];
    snprintf(path, sizeof path, "%s/disabled_mods", g_dir);
    assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof path, "%s/disabled_mods/Legacy", g_dir);
    assert(mkdir(path, 0700) == 0);
    mm_apply_actions();
    assert(mm_ready);
    mm_path(path, MM_DISABLED, "Legacy");
    assert(mm_directory(path) && strstr(path, "/.disabled_mods/"));
    snprintf(path, sizeof path, "%s/.nomedia", g_dir);
    assert(access(path,F_OK) == 0);
    setup_mock();
    g_all[0] = &C_Byte;
    for (size_t i = 1; i < sizeof g_all / sizeof g_all[0]; i++) g_all[i] = &C_Obj;
    A.domain_get = a_domain_get;
    A.domain_get_assemblies = a_domain_get_assemblies;
    A.assembly_get_image = a_assembly_get_image;
    A.class_from_name = a_class_from_name;
    A.array_new = a_array_new;
    A.array_object_header_size = a_array_object_header_size;
    A.gchandle_new = a_gchandle_new;
    lua_State *L = luaL_newstate();
    assert(L);
    luaL_openlibs(L);
    lua_pushglobaltable(L);
    mm_bind(L, lua_gettop(L));
    lua_pop(L, 1);

    run(L,
        "assert(#_mods.list(true) >= 4)\n"
        "assert(_mods.install('Sample.zip'))\n"
        "local ok,msg=_mods.schedule('../outside',0,2);assert(not ok and msg)\n");
    wait_for_import();
    run(L,
        "local state,msg=_mods.status();assert(state==2,msg)\n"
        "local row=_mods.list(false)[1];assert(row.name=='sample' and row.folder==0 and row.loaded and starts==1)\n"
        "local icon,w,h=_mods.icon('sample',0);assert(type(icon)=='userdata' and w==32 and h==16)\n"
        "assert(_mods.icon('../sample',0)==nil and _mods.icon('sample',3)==nil)\n"
        "assert(_mods.configs('sample',0)[1]=='sample.cfg')\n"
        "local before=assert(_mods.config('sample',0,'sample.cfg'))\n"
        "assert(before=='# unchanged\\r\\nname=alpha\\r\\n')\n"
        "assert(not _mods.config('sample',0,'sample.cfg','stale','corrupt'))\n"
        "assert(_mods.config('sample',0,'sample.cfg',before,'# unchanged\\r\\nname=beta\\r\\n'))\n"
        "assert(_mods.schedule('sample',0,1));assert(_mods.list(false)[1].pending==1)\n"
        "assert(_mods.schedule('sample',0,-1));assert(_mods.list(false)[1].pending==nil)\n"
        "assert(_mods.schedule('sample',0,1))");
    mm_path(path, MM_ENABLED, "sample");
    assert(mm_directory(path)); /* Lua continues to use its original MOD_DIR. */
    assert(unload_mod(L, "sample"));
    mm_apply_actions();
    run(L,
        "local row=_mods.list(false)[1];assert(row.name=='sample' and row.folder==1 and row.pending==nil)\n"
        "assert(_mods.config('sample',1,'sample.cfg')=='# unchanged\\r\\nname=beta\\r\\n')\n"
        "assert(_mods.icon('sample',0)==nil and _mods.icon('sample',1)~=nil)\n"
        "assert(_mods.schedule('sample',1,2))");
    mm_apply_actions();
    run(L, "assert(_mods.list(false)[1].folder==2);assert(_mods.schedule('sample',2,1))");
    mm_apply_actions();
    run(L, "assert(_mods.list(false)[1].folder==1);assert(_mods.schedule('sample',1,0))");
    mm_apply_actions();
    assert(load_mod(L, "sample") && g_nmods == 1);
    run(L,
        "assert(_mods.list(false)[1].loaded and starts==2 and stops==1)\n"
        "assert(_mods.change('sample',0,1));assert(stops==2 and not _mods.list(false)[1].loaded)\n"
        "assert(_mods.change('sample',1,0));assert(starts==3 and _mods.list(false)[1].loaded)\n"
        "assert(_mods.change('sample',0,2));assert(stops==3 and _mods.list(false)[1].folder==2)");
    assert(g_nmods == 0);
    char name[64], error[192];
    assert(mm_import("Sample.zip", name, error) && !strcmp(name,"sample"));
    assert(!mm_import("Sample.zip", name, error) && strstr(error, "already installed"));
    run(L, "assert(_mods.change('sample',0,2))");
    mm_path(path, MM_REMOVED, "sample (2)");
    assert(mm_directory(path));
    run(L, "assert(_mods.delete('sample (2)'))");
    assert(!mm_import("Traversal.zip", name, error) && strstr(error, "unsafe path"));
    assert(!mm_import("Broken.zip", name, error) && strstr(error, "syntax error"));
    assert(!mm_import("Duplicate.zip", name, error) && strstr(error, "extraction failed"));
    assert(!mm_import("Symlink.zip", name, error) && strstr(error, "extraction failed"));
    run(L, "assert(_mods.install('Example Mod.zip',nil,true))");
    wait_for_import();
    run(L, "local state,msg=_mods.status();assert(state==3,msg);assert(#_mods.list(false)==1)");
    mm_path(path, MM_PENDING, "Example Mod");
    assert(mm_directory(path) && g_nmods == 0);
    assert(!mm_import("Example Mod.zip", name, error) && strstr(error, "already queued"));
    run(L, "assert(_mods.apply_install());assert(_mods.apply_install()==nil)");
    assert(mm_destination_free(path) && g_nmods == 1);
    mm_path(path, MM_ENABLED, "Example Mod");
    assert(mm_directory(path));
    run(L, "assert(_mods.reload_mod('Example Mod'))");
    assert(g_nmods == 1);
    assert(mm_import("Other.zip", name, error) && !strcmp(name, "other"));
    snprintf(path, sizeof path, "%s/mods/other/mod.cfg.txt", g_dir);
    write_file(path, "test=1");
    run(L, "assert(_mods.configs('other',0)[1]=='mod.cfg.txt' and _mods.config('other',0,'mod.cfg.txt')=='test=1')");
    snprintf(path, sizeof path, "%s/mods/other/mod.cfg", g_dir);
    write_file(path, "test=2");
    run(L, "local c=_mods.configs('other',0);assert(#c==1 and c[1]=='mod.cfg' and _mods.config('other',0,'mod.cfg')=='test=2')");
    run(L, "assert(_mods.icon('sample',2) and not _mods.icon('other',0) and not _mods.icon('Example Mod',0))");
    char icon_path[MM_PATH + 16], valid_icon[MM_PATH + 16];
    mm_path(path, MM_ENABLED, "other");
    snprintf(icon_path, sizeof icon_path, "%s/icon.png", path);
    mm_path(path, MM_REMOVED, "sample");
    snprintf(valid_icon, sizeof valid_icon, "%s/icon.png", path);
    assert(symlink(valid_icon, icon_path) == 0);
    run(L, "assert(not _mods.icon('other',0))");
    assert(unlink(icon_path) == 0);
    write_file(icon_path,"not a PNG");
    run(L, "assert(not _mods.icon('other',0))");
    run(L, "assert(_mods.delete('sample'));for _,m in ipairs(_mods.list(false))do assert(m.name~='sample')end");
    mm_path(path, MM_REMOVED, "sample");
    assert(mm_destination_free(path));
    mm_path(path, MM_ENABLED, "broken");
    assert(mm_destination_free(path));
    mm_path(path, MM_ENABLED, NULL);
    DIR *dir = opendir(path);
    assert(dir);
    struct dirent *entry;
    while ((entry = readdir(dir))) assert(strncmp(entry->d_name, ".import-", 8));
    closedir(dir);
    /* Import the documented examples with a local log sink and API metadata. */
    run(L, "messages={};function log(s) messages[#messages+1]=s end;"
           "il2cpp={loader_target='8D',loader_version='Test Loader',version='0.11.3'}");
    assert(mm_import("loader_info.zip", name, error) && !strcmp(name, "loader_info"));
    assert(load_mod(L, name));
    run(L, "assert(messages[1]=='[loader_info] Test Loader | target 8D | API 0.11.3')");
    assert(mm_import("session_timer.zip", name, error) && !strcmp(name, "session_timer"));
    assert(load_mod(L, name));
    Mod *timer = &g_mods[g_nmods - 1];
    update_component(L, timer, 0.25);
    update_component(L, timer, 1.25);
    assert(unload_mod(L, name));
    run(L, "assert(#messages==2 and messages[2]=='[session_timer] Active for 1.5 seconds')");
    puts("PASS Lua examples import, startup, timed updates and shutdown");
    lua_close(L);
    printf("PASS icons, native folder moves, ZIP hot load, deferred ZIP activation, config reload, and failed-import cleanup\n");
}
