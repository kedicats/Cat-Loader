static int open_libraries(lua_State *L){luaL_openlibs(L);return 0;}
static int bootstrap_lua(lua_State *L) {
    ml_cache_start();
    luaL_openlibs(L);
    register_mapbridge(L);
    lua_setwarnf(L,lua_warning_to_log,&g_warning);
    lua_pushcfunction(L,l_log);lua_setglobal(L,"log");lua_pushcfunction(L,l_log);lua_setglobal(L,"print");
    luaL_newmetatable(L,MT_OBJ);luaL_setfuncs(L,obj_mt,0);lua_pop(L,1);
    luaL_newmetatable(L,MT_CLS);luaL_setfuncs(L,cls_mt,0);lua_pop(L,1);
    luaL_newlib(L,il2cpp_lib);
    /* Old mods sometimes compare this field literally. Keep the compatible
     * API version and expose the actual loader build as additive metadata. */
    lua_pushliteral(L,"0.11.3");lua_setfield(L,-2,"version");
#ifdef ML_GAME_6B
    lua_pushliteral(L,"6B");
#elif defined(ML_GAME_8C2)
    lua_pushliteral(L,"8c2");
#else
    lua_pushliteral(L,"8D");
#endif
    lua_setfield(L,-2,"loader_target");
    lua_pushliteral(L,ML_LOADER_VERSION);lua_setfield(L,-2,"loader_version");
    lua_pushstring(L,g_dir);lua_setfield(L,-2,"dir");lua_setglobal(L,"il2cpp");
    if(luaL_dostring(L,
        "local Obj=il2cpp.class('UnityEngine.Object')\n"
        "function il2cpp.find_object(c)return Obj.FindObjectOfType(c)end\n"
        "function il2cpp.find_objects(c)return Obj.FindObjectsOfType(c)end\n")!=LUA_OK) {
        Lx_(ML_WARNING,"loader","bootstrap","Bootstrap script error: %s",lua_tostring(L,-1));lua_pop(L,1);
    }
    if(luaL_loadbuffer(L,(const char *)BI_NETLIB,BI_NETLIB_len,"netlib")==LUA_OK) {
        lua_getglobal(L,"package");lua_getfield(L,-1,"preload");lua_pushvalue(L,-3);
        lua_setfield(L,-2,"netlib");lua_pop(L,3);
    } else {Lx_(ML_WARNING,"loader","bootstrap","Could not load netlib: %s",lua_tostring(L,-1));lua_pop(L,1);}
    char mods[700];snprintf(mods,sizeof mods,"%s/mods",g_dir);mkdirs(mods);
    mm_apply_actions();
    g_credit_component.env=g_credit_component.upd=g_credit_component.stop=LUA_NOREF;
    load_script(L,&g_credit_component,"loader.credit",BI_CREDIT,BI_CREDIT_len,2);
    g_console_mod.env=g_console_mod.upd=g_console_mod.stop=LUA_NOREF;
    if(g_console_enabled)load_script(L,&g_console_mod,"loader.console",BI_CONSOLE,BI_CONSOLE_len,1);
    static char names[64][64];int count=0;
    DIR *directory=opendir(mods);
    if(directory) {
        struct dirent *entry;
        while((entry=readdir(directory))) {
            if(entry->d_name[0]=='.')continue;
            if(strcmp(entry->d_name,"modloader_credit")==0){L_("Skipped mods/modloader_credit: built-in version already running");continue;}
            if(strlen(entry->d_name)>=64){Lx_(ML_WARNING,"loader","scan","Mod folder name exceeds 63 bytes; skipped");continue;}
            char path[900];struct stat info;snprintf(path,sizeof path,"%s/%.63s",mods,entry->d_name);
            if(stat(path,&info)!=0 || !S_ISDIR(info.st_mode))continue;
            if(count>=64){Lx_(ML_WARNING,"loader","scan","64-folder scan limit; remaining folders skipped");break;}
            snprintf(names[count++],64,"%.63s",entry->d_name);
        }
        closedir(directory);
    }
    g_manager_component.env=g_manager_component.upd=g_manager_component.stop=LUA_NOREF;
    if(mm_ready)load_script(L,&g_manager_component,"loader.mods",BI_MANAGER,BI_MANAGER_len,3);
#ifdef ML_RENDER_HUD
    if(!load_script(L,&g_render_component,"loader.render",BI_RENDER,BI_RENDER_len,4))render_owner=0;
#endif
    qsort(names,(size_t)count,64,cmp_str);L_("STEP loading mods (%d folders)",count);
    for(int i=0;i<count;i++)load_mod(L,names[i]);
    return 0;
}
static void init_lua_once(void) {
    g_lua_state=-1;L_("STEP initializing Lua (main thread)");
    lua_State *L=luaL_newstate();if(!L){Lx_(ML_ERROR,"loader","bootstrap","Lua state unavailable");return;}
    lua_pushcfunction(L,bootstrap_lua);
    if(docall(L,0,0)!=LUA_OK) {
        Lx_(ML_ERROR,"loader","bootstrap","Lua initialization ERROR: %s",lua_tostring(L,-1));
        for(int i=0;i<g_nhk;i++) {
            for(int j=0;j<g_hk[i].npre;j++)g_hk[i].pre[j]=LUA_NOREF;
            for(int j=0;j<g_hk[i].npost;j++)g_hk[i].post[j]=LUA_NOREF;
        }
        lua_close(L);return;
    }
    g_L=L;g_lua_state=1;
    L_("=== MOD SYSTEM READY: %d user mods loaded ===",g_nmods);
    L_("Console=%d; main menu/pause only; API=0.11.3 loader=" ML_LOADER_VERSION,g_console_enabled);
    L_("Online shared-hook reentry policy: per-listener-v1");
}

static double now_s(void) {
    struct timespec value;clock_gettime(CLOCK_MONOTONIC,&value);
    return(double)value.tv_sec+(double)value.tv_nsec*1e-9;
}
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
static void report_slow_updates(double started, double interval) {
    static double window_end, max_work, max_interval;
    static unsigned samples, slow_work, long_intervals;
    double work = now_s() - started;
    if (window_end == 0) window_end = started + 15.0;
    if (work > max_work) max_work = work;
    if (interval > max_interval) max_interval = interval;
    samples++;
    slow_work += work >= 0.012;
    long_intervals += interval >= 0.050;
    if (started < window_end) return;
    if (slow_work || long_intervals > 1) {
        Lx_(ML_INFO, "loader", "performance",
            "ARMv7 updates=%u loader>=12ms=%u interval>=50ms=%u max loader=%.1fms max interval=%.1fms",
            samples, slow_work, long_intervals, max_work * 1000.0, max_interval * 1000.0);
    }
    window_end = started + 15.0;
    samples = slow_work = long_intervals = 0;
    max_work = max_interval = 0;
}
#endif
static void update_component(lua_State *L,Mod *mod,double dt) {
    if(mod->upd==LUA_NOREF)return;
    int top=lua_gettop(L);lua_rawgeti(L,LUA_REGISTRYINDEX,mod->upd);lua_pushnumber(L,dt);
    if(docall_owned(L,1,0,mod->owner,mod->name,"on_update")!=LUA_OK){
        mod_error(L,mod->name,"on_update","built-in component (disabled)");
        stop_component(L,mod);
        disable_owner_hooks(L,mod->owner);
    }
    lua_settop(L,top);
}
static void tick(void) {
    if(pthread_mutex_trylock(&g_tick_lock)!=0)return;
    if((g_main_th_set && !pthread_equal(pthread_self(),g_main_th)) || g_in_tick || g_in_hook) {
        pthread_mutex_unlock(&g_tick_lock);return;
    }
    if(!g_main_th_set){g_main_th=pthread_self();g_main_th_set=1;}
    g_in_tick=1;log_batch_begin();
    if(g_lua_state==0)init_lua_once();
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
    double update_started = 0, update_interval = 0;
#endif
    if(g_lua_state==1) {
        pt_watchdog(g_L);
        double current=now_s(),dt=g_last_tick>0?current-g_last_tick:.016;
        if(dt>=.004) {
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
            if (g_last_tick > 0) { update_started = current; update_interval = dt; }
#endif
            g_last_tick=current;lua_State *L=g_L;
            update_component(L,&g_credit_component,dt);
            for(int i=0;i<g_nmods;i++) {
                Mod *mod=&g_mods[i];if(mod->upd==LUA_NOREF)continue;
                int top=lua_gettop(L);lua_rawgeti(L,LUA_REGISTRYINDEX,mod->upd);lua_pushnumber(L,dt);
                if(docall_owned(L,1,0,mod->owner,mod->name,"on_update")!=LUA_OK) {
                    mod_error(L,mod->name,"on_update","on_update (disabled)");
                    luaL_unref(L,LUA_REGISTRYINDEX,mod->upd);mod->upd=LUA_NOREF;
                    disable_owner_hooks(L,mod->owner);
                }
                lua_settop(L,top);
            }
            update_component(L,&g_console_mod,dt);
            update_component(L,&g_manager_component,dt);
#ifdef ML_RENDER_HUD
            update_component(L,&g_render_component,dt);
#endif
            g_tick_n++;
        }
    }
    log_batch_end();
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
    if (update_started > 0) report_slow_updates(update_started, update_interval);
#endif
    g_in_tick=0;pthread_mutex_unlock(&g_tick_lock);
}
