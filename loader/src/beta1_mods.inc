typedef struct { char name[64]; int env,upd,stop,owner; } Mod;
static Mod g_mods[32],g_console_mod,g_credit_component;
static Mod g_manager_component={.env=LUA_NOREF,.upd=LUA_NOREF,.stop=LUA_NOREF};
static int g_nmods,g_next_owner;
#ifdef ML_RENDER_HUD
static Mod g_render_component={.env=LUA_NOREF,.upd=LUA_NOREF,.stop=LUA_NOREF};
static int render_alive(lua_State *L){
    int owner=(int)luaL_checkinteger(L,1);
    for(int i=0;i<g_nmods;i++)if(g_mods[i].owner==owner){lua_pushboolean(L,1);return 1;}
    lua_pushboolean(L,0);return 1;
}
#endif
static lua_State *g_L;
static int g_lua_state,g_in_tick,g_tick_n;
static double g_last_tick;
static pthread_mutex_t g_tick_lock=PTHREAD_MUTEX_INITIALIZER;
static void disable_owner_hooks(lua_State *L,int owner);
static int load_mod(lua_State *L,const char *name);
static int unload_mod(lua_State *L,const char *name);

static int msgh(lua_State *L) {
    const char *message=lua_tostring(L,1);
    /* A hostile/broken __tostring must not recursively break the error handler. */
    luaL_traceback(L,L,message?message:"non-string Lua error value",1);
    return 1;
}
static int docall(lua_State *L,int arguments,int results) {
    int base=lua_gettop(L)-arguments;
    lua_pushcfunction(L,msgh);lua_insert(L,base);
    int status=lua_pcall(L,arguments,results,base);lua_remove(L,base);
    return status;
}
/* Count hooks are inherited by new Lua threads. Use the current call's
 * deadline, never one captured by a suspended coroutine. Do not longjmp
 * through a native frame or replace a mod's own debug hook. */
static double now_s(void);
static double ml_deadline;
static void ml_watch(lua_State *L,lua_Debug *ar){
    (void)ar;
    if(ml_deadline && now_s()>=ml_deadline)
        luaL_error(L,"Lua callback exceeded time budget");
}
typedef struct {int owner;unsigned count;double total,peak,start;} MLProfile;
static MLProfile ml_profiles[64];
static void ml_sample(int owner,const char *name,double start,double end){
    MLProfile *p=&ml_profiles[(unsigned)owner%64];
    if(p->owner!=owner)*p=(MLProfile){.owner=owner,.start=start};
    double elapsed=end-start;
    p->total+=elapsed;p->count++;
    if(elapsed>p->peak)p->peak=elapsed;
    if(end-p->start>=10){
        Lx_(ML_INFO,name,"profile","%u callbacks, inclusive mean %.3f ms, peak %.3f ms",
            p->count,1000*p->total/p->count,1000*p->peak);
        *p=(MLProfile){.owner=owner,.start=end};
    }
}
static int docall_owned(lua_State *L,int arguments,int results,int owner,const char *name,const char *phase) {
    MLScope previous=g_scope;
    double outer=ml_deadline,start=now_s();
    double limit=(!strcmp(phase,"chunk")||!strcmp(phase,"on_start")||owner==g_manager_component.owner)?15.:2.;
    ml_deadline=start+limit;
    if(outer && outer<ml_deadline)ml_deadline=outer;
    if(!lua_gethook(L))lua_sethook(L,ml_watch,LUA_MASKCOUNT,16384);
    g_scope.id=owner;snprintf(g_scope.name,sizeof g_scope.name,"%s",name?name:"loader");g_scope.phase=phase;
    int status=docall(L,arguments,results);
    double end=now_s();
    ml_deadline=outer;
    if(g_profile_enabled)ml_sample(owner,g_scope.name,start,end);
    if(status==LUA_OK && end-start>=limit)
        Lx_(ML_WARNING,g_scope.name,phase,"Slow callback %.0f ms (native work cannot be interrupted)",1000*(end-start));
    if(status!=LUA_OK)pt_abort_owner(L,owner);
    g_scope=previous;
    return status;
}
static void mod_error(lua_State *L,const char *name,const char *phase,const char *label) {
    const char *message=lua_tostring(L,-1);
    Lx_(ML_ERROR,name,phase,"MOD %s: %s ERROR:\n%s",name,label,message?message:"Lua error value unavailable");
}
static int l_console_snapshot(lua_State *L) {
    uint64_t generation;
    ml_diag_snapshot(NULL,0,&generation);
    if(lua_isinteger(L,1) && (uint64_t)lua_tointeger(L,1)==generation){lua_pushnil(L);return 1;}
    /* Keep the 192-event copy off Unity's native thread stack. Lua owns this
     * temporary buffer, including cleanup if a later allocation longjmps. */
    MLDiagnostic *events=lua_newuserdatauv(L,sizeof(MLDiagnostic)*ML_DIAG_CAPACITY,0);
    size_t count=ml_diag_snapshot(events,ML_DIAG_CAPACITY,&generation);
    lua_createtable(L,0,2);
    lua_pushinteger(L,(lua_Integer)generation);lua_setfield(L,-2,"generation");
    lua_createtable(L,(int)count,0);
    for(size_t i=0;i<count;i++) {
        MLDiagnostic *event=&events[i];lua_createtable(L,0,7);
        lua_pushstring(L,ml_level_name(event->level));lua_setfield(L,-2,"level");
        lua_pushstring(L,event->source);lua_setfield(L,-2,"source");
        lua_pushstring(L,event->phase);lua_setfield(L,-2,"phase");
        lua_pushstring(L,event->message);lua_setfield(L,-2,"message");
        lua_pushinteger(L,event->repeats);lua_setfield(L,-2,"repeats");
        lua_pushinteger(L,(lua_Integer)event->timestamp);lua_setfield(L,-2,"timestamp");
        lua_pushinteger(L,(lua_Integer)event->sequence);lua_setfield(L,-2,"sequence");
        lua_rawseti(L,-2,(lua_Integer)i+1);
    }
    lua_setfield(L,-2,"entries");return 1;
}
static int l_console_layout(lua_State *L) {
    lua_createtable(L,0,5);
    lua_pushnumber(L,g_panel_settings.x);lua_setfield(L,-2,"x");
    lua_pushnumber(L,g_panel_settings.y);lua_setfield(L,-2,"y");
    lua_pushnumber(L,g_panel_settings.width);lua_setfield(L,-2,"width");
    lua_pushnumber(L,g_panel_settings.height);lua_setfield(L,-2,"height");
    lua_pushboolean(L,g_panel_settings.minimized);lua_setfield(L,-2,"minimized");
    return 1;
}
static int l_console_save(lua_State *L) {
    MLPanel panel={luaL_checknumber(L,1),luaL_checknumber(L,2),luaL_checknumber(L,3),luaL_checknumber(L,4),lua_toboolean(L,5)};
    ml_panel_clamp(&panel);g_panel_settings=panel;
    int ok=ml_save_panel(g_dir,&panel);
    if(!ok)Lx_(ML_WARNING,"loader.console","config","Could not save panel position; keeping it for this session");
    lua_pushboolean(L,ok);return 1;
}
static int l_credit_log(lua_State *L) {
    const char *message=luaL_checkstring(L,1);int level=legacy_level(message);
    if(strstr(message,"create failed:") || strstr(message,"waiting for active root Canvas:"))level=ML_WARNING;
    /* Routine credit diagnostics stay quiet; warnings/errors are recorded. */
    if(level>=ML_WARNING)Lx_(level,"loader.credit",g_scope.phase,"%s",message);
    return 0;
}
static int l_console_notice(lua_State *L) {
    const char *message=luaL_checkstring(L,1);
    Lx_(ML_WARNING,"loader.console","ui","%s",message);return 0;
}
typedef struct { char message[1536];size_t length;int enabled;MLScope source; } MLWarningState;
static MLWarningState g_warning={.enabled=1};
static void lua_warning_to_log(void *opaque,const char *message,int continuation) {
    MLWarningState *state=(MLWarningState *)opaque;
    if(state->length==0 && message[0]=='@') {
        if(strcmp(message,"@on")==0)state->enabled=1;
        else if(strcmp(message,"@off")==0)state->enabled=0;
        return;
    }
    if(!state->enabled)return;
    if(state->length==0)state->source=g_scope;
    size_t n=strlen(message),room=sizeof state->message-1-state->length;if(n>room)n=room;
    memcpy(state->message+state->length,message,n);state->length+=n;state->message[state->length]=0;
    if(!continuation) {
        Lx_(ML_WARNING,state->source.name,state->source.phase,"Lua warning: %s",state->message);
        state->length=0;
    }
}
#include "mod_manager.inc"

static int cmp_str(const void *a,const void *b){return strcmp((const char *)a,(const char *)b);}
static void env_callback(lua_State *L,int environment,const char *name) {
    lua_pushstring(L,name);lua_rawget(L,environment); /* never inherit another mod's global callback */
}
static int l_live_console(lua_State *L);
#if defined(ML_GAME_6B) && defined(__ANDROID__)
static int hud6_report(lua_State *L){
    lua_pushinteger(L,__atomic_load_n(&h6_status,__ATOMIC_RELAXED));return 1;
}
#endif
static int load_script(lua_State *L,Mod *destination,const char *name,const unsigned char *source,size_t length,int builtin) {
    char path[900],directory[800];int top=lua_gettop(L);
    snprintf(path,sizeof path,"%s/mods/%s/main.lua",g_dir,name);
    if(!source && access(path,R_OK)!=0) {
        Lx_(ML_WARNING,name,"load","MOD %s: main.lua missing; skipped",name);return 0;
    }
    Mod candidate;memset(&candidate,0,sizeof candidate);
    candidate.env=candidate.upd=candidate.stop=LUA_NOREF;candidate.owner=++g_next_owner;
    snprintf(candidate.name,sizeof candidate.name,"%s",name);
    lua_newtable(L);int environment=lua_gettop(L);
    lua_newtable(L);lua_pushglobaltable(L);lua_setfield(L,-2,"__index");lua_setmetatable(L,environment);
    lua_pushstring(L,name);lua_setfield(L,environment,"MOD_NAME");
    snprintf(directory,sizeof directory,"%s/mods/%s",g_dir,builtin==2?"modloader_credit":name);
    lua_pushstring(L,directory);lua_setfield(L,environment,"MOD_DIR");
    if(builtin==1) {
        lua_pushcfunction(L,l_console_snapshot);lua_setfield(L,environment,"_console_snapshot");
        lua_pushcfunction(L,l_console_notice);lua_setfield(L,environment,"_console_notice");
        lua_pushcfunction(L,l_console_layout);lua_setfield(L,environment,"_console_layout");
        lua_pushcfunction(L,l_console_save);lua_setfield(L,environment,"_console_save");
    }else if(builtin==2){
        lua_pushcfunction(L,l_credit_log);lua_setfield(L,environment,"log");
        lua_pushcfunction(L,l_credit_log);lua_setfield(L,environment,"print");
#ifdef ML_RENDER_HUD
    }else if(builtin==4){
        render_owner=candidate.owner;
#ifndef ML_GAME_6B
        lua_pushcfunction(L,hud_surface_masks);lua_setfield(L,environment,"_hud_surface_masks");
#elif defined(__ANDROID__)
        if(h6_init()){
            lua_pushinteger(L,(lua_Integer)(intptr_t)h6_event);
            lua_setfield(L,environment,"_hud6_event");
            lua_pushcfunction(L,hud6_report);lua_setfield(L,environment,"_hud6_report");
        }
#endif
        lua_pushcfunction(L,render_take);lua_setfield(L,environment,"_take_render_events");
        lua_pushcfunction(L,render_alive);lua_setfield(L,environment,"_render_owner_alive");
#endif
    }else if(builtin==3){
        mm_bind(L,environment);
        lua_pushcfunction(L,l_live_console);lua_setfield(L,environment,"_live_console");
    }
    int status=source?luaL_loadbuffer(L,(const char *)source,length,name):luaL_loadfile(L,path);
    if(status!=LUA_OK){mod_error(L,name,"compile","SYNTAX");goto failed;}
    lua_pushvalue(L,environment);if(!lua_setupvalue(L,-2,1))lua_pop(L,1);
    if(docall_owned(L,0,0,candidate.owner,name,"chunk")!=LUA_OK){mod_error(L,name,"chunk","RUNTIME");goto failed;}
    env_callback(L,environment,"on_update");
    if(lua_isfunction(L,-1))candidate.upd=luaL_ref(L,LUA_REGISTRYINDEX);else lua_pop(L,1);
    env_callback(L,environment,builtin?"on_shutdown":"on_stop");
    if(!builtin&&!lua_isfunction(L,-1)) {
        lua_pop(L,1);env_callback(L,environment,"on_shutdown");
    }
    if(lua_isfunction(L,-1))candidate.stop=luaL_ref(L,LUA_REGISTRYINDEX);else lua_pop(L,1);
    env_callback(L,environment,"on_start");
    if(lua_isfunction(L,-1)) {
        if(docall_owned(L,0,0,candidate.owner,name,"on_start")!=LUA_OK){mod_error(L,name,"on_start","on_start");goto failed;}
    } else lua_pop(L,1);
    lua_pushvalue(L,environment);candidate.env=luaL_ref(L,LUA_REGISTRYINDEX);
    *destination=candidate;lua_settop(L,top);
    if(builtin)Lx_(ML_INFO,"loader","bootstrap","Built-in %s ready",name);
    else L_("MOD %s: loaded (on_update: %s)",name,candidate.upd!=LUA_NOREF?"available":"unavailable");
    return 1;
failed:
    disable_owner_hooks(L,candidate.owner);
    pt_release_owner(L,candidate.owner);
    ml_drop_buffers(L,candidate.owner);
    mg_release_owner(candidate.owner);
    if(candidate.upd!=LUA_NOREF)luaL_unref(L,LUA_REGISTRYINDEX,candidate.upd);
    if(candidate.stop!=LUA_NOREF)luaL_unref(L,LUA_REGISTRYINDEX,candidate.stop);
    lua_settop(L,top);return 0;
}
static int load_mod_ex(lua_State *L,const char *name,const unsigned char *source,size_t length) {
    for(int i=0;i<g_nmods;i++)if(!strcmp(name,g_mods[i].name))return 1;
    if(g_nmods>=32){Lx_(ML_WARNING,name,"load","MOD %s: 32-mod limit; skipped",name);return 0;}
#if defined(ML_GAME_6B) || defined(ML_GAME_8C2)
    if(!strcasecmp(name,"online")){
        Lx_(ML_WARNING,name,"load","Online requires game 8D. Skipping on this target.");
        return 0;
    }
#endif
    if(!load_script(L,&g_mods[g_nmods],name,source,length,0))return 0;
    g_nmods++;
    return 1;
}
static int load_mod(lua_State *L,const char *name){return load_mod_ex(L,name,NULL,0);}
static void stop_component(lua_State *L,Mod *mod) {
    if(mod->stop!=LUA_NOREF) {
        int top=lua_gettop(L);lua_rawgeti(L,LUA_REGISTRYINDEX,mod->stop);
        if(docall_owned(L,0,0,mod->owner,mod->name,"shutdown")!=LUA_OK)
            mod_error(L,mod->name,"shutdown","component cleanup");
        lua_settop(L,top);
    }
    if(mod->upd!=LUA_NOREF)luaL_unref(L,LUA_REGISTRYINDEX,mod->upd);
    mod->upd=LUA_NOREF;
}
static int unload_mod(lua_State *L,const char *name) {
    for(int i=0;i<g_nmods;i++) {
        Mod *mod=&g_mods[i];
        if(strcmp(mod->name,name))continue;
        int cleaned=mod->stop!=LUA_NOREF;
        if(cleaned) {
            int top=lua_gettop(L);
            lua_rawgeti(L,LUA_REGISTRYINDEX,mod->stop);
            if(docall_owned(L,0,0,mod->owner,mod->name,"on_stop")!=LUA_OK) {
                mod_error(L,mod->name,"on_stop","MOD cleanup");
                cleaned=0;
            }
            lua_settop(L,top);
        }
        disable_owner_hooks(L,mod->owner);
        pt_release_owner(L,mod->owner);
        ml_drop_buffers(L,mod->owner);
        mg_release_owner(mod->owner);
        luaL_unref(L,LUA_REGISTRYINDEX,mod->stop);
        luaL_unref(L,LUA_REGISTRYINDEX,mod->upd);
        luaL_unref(L,LUA_REGISTRYINDEX,mod->env);
        memmove(mod,mod+1,(size_t)(--g_nmods-i)*sizeof *mod);
        L_("MOD %s: unloaded",name);
        return cleaned;
    }
    return 1;
}
static void stop_console(lua_State *L){stop_component(L,&g_console_mod);}

/* Only the built-in settings environment receives this closure. */
static void release_console(lua_State *L) {
    stop_console(L);
    luaL_unref(L,LUA_REGISTRYINDEX,g_console_mod.stop);
    luaL_unref(L,LUA_REGISTRYINDEX,g_console_mod.env);
    g_console_mod.env=g_console_mod.stop=LUA_NOREF;
}
static int l_live_console(lua_State *L) {
    if(lua_gettop(L)){
        luaL_checktype(L,1,LUA_TBOOLEAN);
        int enable=lua_toboolean(L,1);
        if(enable!=g_console_enabled){
            MLPanel saved=g_panel_settings;
            if(enable){
                g_panel_settings.minimized=0;
                if(!load_script(L,&g_console_mod,"loader.console",BI_CONSOLE,BI_CONSOLE_len,1)){
                    g_panel_settings=saved;return luaL_error(L,"Console startup failed");
                }
            }
            if(!ml_save_console(g_dir,&g_panel_settings,enable)){
                if(enable)release_console(L);
                g_panel_settings=saved;
                return luaL_error(L,"Could not save console setting");
            }
            if(!enable)release_console(L);
            g_console_enabled=enable;
        }
    }
    lua_pushboolean(L,g_console_enabled);return 1;
}
