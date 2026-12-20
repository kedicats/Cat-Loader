/* Reuse the archived managed-object fixture, not its executable entry point. */
#define main archived_bridge_main
#include "bridge_compat_test.c"
#undef main
#include <assert.h>

static int checks;
#define CHECK(condition) do { checks++; assert(condition); } while(0)
static int reenter(lua_State *L){(void)L;tick();return 0;}
static void script(const char *source) {
    int top=lua_gettop(g_L);
    CHECK(luaL_loadstring(g_L,source)==LUA_OK);
    if(docall(g_L,0,0)!=LUA_OK){fprintf(stderr,"SCRIPT FAIL: %s\n",lua_tostring(g_L,-1));abort();}
    lua_settop(g_L,top);
}
static void mod(const char *name,const char *source) {
    char directory[800],path[900];snprintf(directory,sizeof directory,"%s/mods/%s",g_dir,name);
    mkdirs(directory);snprintf(path,sizeof path,"%s/main.lua",directory);write_file(path,source);
}
static int integer(const char *key) {
    lua_getglobal(g_L,key);int result=(int)lua_tointeger(g_L,-1);lua_pop(g_L,1);return result;
}
static void frame(void){g_last_tick=0;tick();}
static void *foreign_thread(void *opaque) {
    int index=*(int *)opaque;HkRegs r;memset(&r,0,sizeof r);
    r.x[0]=(uintptr_t)g_cam;r.x[1]=2;r.x[2]=3;
    CHECK(hk_pre_c((unsigned)index,&r)==g_hk[index].orig);
    tick();return NULL;
}
int main(int argc,char **argv) {
    int enabled=argc>1?atoi(argv[1]):0;
    char temporary[]="/tmp/ml-isolation-XXXXXX";CHECK(mkdtemp(temporary)!=NULL);
    snprintf(g_dir,sizeof g_dir,"%s",temporary);setup_mock();
    MClass *all[]={&C_Obj,&C_Str,&C_F32,&C_I32,&C_Bool,&C_Mode,&C_Vec3,&C_Cam,&C_CamArr,&C_Byte,&C_ByteArr,&C_Time};
    memcpy(g_all,all,sizeof all);
#undef S
#define S(f) A.f=a_##f
    S(domain_get);S(domain_get_assemblies);S(assembly_get_image);S(image_get_name);
    S(image_get_class_count);S(image_get_class);S(class_from_name);S(class_get_name);
    S(class_get_namespace);S(class_get_methods);S(class_get_fields);S(class_get_parent);
    S(class_get_type);S(class_from_type);S(class_get_method_from_name);S(class_get_field_from_name);
    S(class_get_static_field_data);S(class_get_element_class);S(class_is_valuetype);S(class_is_enum);
    S(class_value_size);S(runtime_class_init);S(method_get_name);S(method_get_param_count);
    S(method_get_param);S(method_get_return_type);S(method_get_flags);S(method_is_generic);
    S(runtime_invoke);S(field_get_name);S(field_get_flags);S(field_get_type);S(field_get_offset);
    S(field_get_parent);S(type_get_type);S(type_is_byref);S(type_get_name);S(type_get_object);
    S(object_get_class);S(object_unbox);S(value_box);S(string_new);S(string_length);S(string_chars);
    S(array_length);S(array_object_header_size);S(gchandle_new);S(gchandle_free);
    S(gc_wbarrier_set_field);S(format_exception);S(free);S(thread_attach);S(object_new);S(array_new);S(field_static_get_value);
#undef S
    char path[900];snprintf(path,sizeof path,"%s/modloader.log",g_dir);
    g_log=fopen(path,"w+");CHECK(g_log!=NULL);
    snprintf(path,sizeof path,"%s/" ML_SETTINGS_FILE,g_dir);
    write_file(path,enabled?"console=1\n":"console=0\n");
    read_settings();CHECK(g_console_enabled==enabled);
    mod("a_good",
        "rawset(_G,'good_updates',0);rawset(_G,'good_pre',0);rawset(_G,'good_post',0)\n"
        "rawset(_G,'inherited',0);rawset(_G,'failed_chunk',0);rawset(_G,'failed_start',0);rawset(_G,'failed_update',0)\n"
        "rawset(_G,'echo_good',0);rawset(_G,'pre_after',0);rawset(_G,'post_after',0)\n"
        "rawset(_G,'on_update',function() inherited=inherited+1 end)\n"
        "rawset(_G,'on_start',function() error('inherited startup callback') end)\n"
        "warn('warning from a_good')\n"
        "local c=il2cpp.class('Test.Cam')\n"
        "assert(il2cpp.hook(c,'Add',2,function(self,a,b) _G.good_pre=_G.good_pre+1;reenter();return 'args',{[2]=10}end,\n"
        "function(self,r)_G.good_post=_G.good_post+1;return r*2 end)==0)\n"
        "il2cpp.hook(c,'Echo',1,function()_G.echo_good=_G.echo_good+1 end,nil,'Int32')\n"
        "function on_update(dt) _G.good_updates=_G.good_updates+1;reenter() end\n");
    mod("b_chunkfail",
        "il2cpp.hook(il2cpp.class('Test.Cam'),'Echo',1,function()failed_chunk=failed_chunk+1 end,nil,'Int32')\n"
        "error('chunk failed')\n");
    mod("c_startfail",
        "function on_start()il2cpp.hook(il2cpp.class('Test.Cam'),'Echo',1,function()failed_start=failed_start+1 end,nil,'Int32');error('start failed')end\n"
        "function on_update(dt)_G.failed_start=_G.failed_start+1000 end\n");
    mod("d_updatefail",
        "il2cpp.hook(il2cpp.class('Test.Cam'),'Echo',1,function()failed_update=failed_update+1 end,nil,'Int32')\n"
        "function on_update(dt)error({not_a_string=true})end\n");
    mod("e_syntax","this is not valid Lua (((");
    mod("f_bad_listener",
        "local c=il2cpp.class('Test.Cam')\n"
        "il2cpp.hook(c,'Add',2,function()error('bad pre')end,function()return {}end)\n"
        "il2cpp.hook(c,'Add',2,function()return 'args',{[1]=999,[2]={bad=true}}end)\n");
    mod("m_no_callbacks","local value=1+2;return value\n");
    mod("z_good_after",
        "il2cpp.hook(il2cpp.class('Test.Cam'),'Add',2,function()_G.pre_after=_G.pre_after+1;return 'args',{[1]=5}end,\n"
        "function(self,r)_G.post_after=_G.post_after+1;return r+1 end)\n");
    init_lua_once();CHECK(g_lua_state==1 && g_nmods==5);
#ifdef ML_GAME_6B
    CHECK(!load_mod_ex(g_L,"online",(const unsigned char *)"return",6) && g_nmods==5);
#endif
    CHECK(g_credit_component.upd!=LUA_NOREF); /* neither internal UI takes a mod slot */
    CHECK((g_console_mod.upd!=LUA_NOREF)==enabled);
    lua_pushcfunction(g_L,reenter);lua_setglobal(g_L,"reenter");
    script("assert(il2cpp.version=='0.11.3' and il2cpp.loader_version=='Ultrakill Cat Loader 1.8');assert(_mods==nil and _console_snapshot==nil and _console_save==nil and _console_layout==nil)");
    for(int i=0;i<3;i++)frame();
    CHECK(integer("good_updates")==3 && integer("inherited")==0);
    CHECK(integer("failed_start")==0 && integer("failed_update")==0);
    int updates=g_tick_n;HkRegs r;memset(&r,0,sizeof r);
    r.x[0]=(uintptr_t)g_cam;r.x[1]=2;r.x[2]=3;
    CHECK(hk_pre_c(0,&r)==g_hk[0].orig);
    CHECK(r.x[1]==5 && r.x[2]==10); /* bad partial [1]=999 was rolled back */
    CHECK(integer("pre_after")==1 && integer("good_pre")==1);
    r.rx[0]=15;hk_post_c(0,&r);CHECK(r.rx[0]==31);
    CHECK(integer("post_after")==1 && g_hk[0].errs==3);
    CHECK(listener_count(g_hk[0].pre,g_hk[0].npre)==2);
    CHECK(listener_count(g_hk[0].post,g_hk[0].npost)==2 && g_tick_n==updates);
    memset(&r,0,sizeof r);r.x[0]=(uintptr_t)g_cam;r.x[1]=2;r.x[2]=3;
    CHECK(hk_pre_c(0,&r)!=NULL);r.rx[0]=15;hk_post_c(0,&r);
    CHECK(r.rx[0]==31 && g_hk[0].errs==3 && integer("pre_after")==2 && integer("good_pre")==2 && integer("good_post")==2);
    int echo=hk_id("Cam.Echo");CHECK(echo>=0);
    memset(&r,0,sizeof r);r.x[0]=(uintptr_t)g_cam;r.x[1]=7;
    CHECK(hk_pre_c((unsigned)echo,&r)!=NULL);
    CHECK(integer("failed_chunk")==0 && integer("failed_start")==0 && integer("failed_update")==0);
    CHECK(listener_count(g_hk[echo].pre,g_hk[echo].npre)==1);
    CHECK(integer("echo_good")==1);
    script("assert(il2cpp.hook(il2cpp.class('Test.Cam'),'Add',2,function()end)==0)");
    CHECK(listener_count(g_hk[0].pre,g_hk[0].npre)==3); /* dead slots are reusable */
    printf("PASS chunk/start/update/individual hook failures isolate source owners; good callbacks continue\n");
    pthread_t worker;int index=0;int before=g_tick_n;
    CHECK(pthread_create(&worker,NULL,foreign_thread,&index)==0);CHECK(pthread_join(worker,NULL)==0);
    CHECK(g_tick_n==before && integer("pre_after")==2);
    write_file(path,enabled?"4\nconsole=0\n":"4\nconsole=1\n");frame();
    CHECK(g_console_enabled==enabled); /* startup option is not hot-reloaded */
    printf("PASS main-thread-only dispatch and non-reentrant tick; console restart semantics\n");
    MLDiagnostic events[ML_DIAG_CAPACITY];uint64_t generation;
    size_t count=ml_diag_snapshot(events,ML_DIAG_CAPACITY,&generation);int chunk=0,start=0,warning=0;
    for(size_t i=0;i<count;i++) {
        if(strcmp(events[i].source,"b_chunkfail")==0 && strcmp(events[i].phase,"chunk")==0)chunk=1;
        if(strcmp(events[i].source,"c_startfail")==0 && strcmp(events[i].phase,"on_start")==0)start=1;
        if(strcmp(events[i].source,"a_good")==0 && events[i].level==ML_WARNING)warning=1;
    }
    CHECK(chunk && start && warning);
    fflush(g_log);CHECK(fseek(g_log,0,SEEK_END)==0);long size=ftell(g_log);CHECK(size>0);
    CHECK(fseek(g_log,0,SEEK_SET)==0);char *log_text=calloc(1,(size_t)size+1);CHECK(log_text!=NULL);
    CHECK(fread(log_text,1,(size_t)size,g_log)==(size_t)size);
    CHECK(strstr(log_text,"[ERROR][b_chunkfail][chunk]")!=NULL);
    CHECK(strstr(log_text,"[WARN][a_good][chunk]")!=NULL);free(log_text);
    printf("PASS structured file logging and bounded all-level history with console=%d\n",enabled);
    uint64_t before_credit;ml_diag_snapshot(NULL,0,&before_credit);
    lua_pushcfunction(g_L,l_credit_log);lua_setglobal(g_L,"_credit_for_test");
    script("_credit_for_test('modloader_credit: built-in v2.1 started');_credit_for_test('modloader_credit: create failed: missing TMP');_credit_for_test=nil");
    CHECK(ml_diag_snapshot(events,1,&generation)==1 && generation==before_credit+1);
    CHECK(events[0].level==ML_WARNING && !strcmp(events[0].source,"loader.credit"));
    printf("PASS credit routine chatter is muted and genuine UI failures remain visible\n");
    for(int i=0;i<220;i++)Lx_(ML_INFO,"stream_test","update","all_level_%d",i);
    lua_pushcfunction(g_L,l_console_snapshot);lua_setglobal(g_L,"_snapshot_for_test");
    script("local d=_snapshot_for_test(-1);assert(#d.entries==192);assert(d.entries[1].message=='all_level_28' and d.entries[192].message=='all_level_219');assert(d.entries[1].level=='INFO');assert(_snapshot_for_test(d.generation)==nil);_snapshot_for_test=nil;collectgarbage('collect')");
    printf("PASS native snapshot exports the complete bounded INFO stream; unchanged generation allocates no snapshot\n");
    int existing=g_nmods;
    for(int i=existing;i<32;i++){char name[32];snprintf(name,sizeof name,"capacity_%d",i);const unsigned char source[]="return";load_mod_ex(g_L,name,source,sizeof source-1);}
    CHECK(g_nmods==32 && (g_console_mod.upd!=LUA_NOREF)==enabled);
    const unsigned char extra[]="return";load_mod_ex(g_L,"overflow",extra,sizeof extra-1);CHECK(g_nmods==32);
    CHECK(integer("inherited")==0);
    CHECK(legacy_level("HOOK: OptionsManager.Update kancalandi (slot 2)")==ML_INFO);
    CHECK(legacy_level("HOOK: 3 kanca kuruldu; Lua, ilk Update'te baslayacak")==ML_INFO);
    CHECK(legacy_level("HOOK: CameraController.Update(0) yok")==ML_WARNING);
    CHECK(legacy_level("HOOK: mprotect basarisiz errno=13")==ML_WARNING);
    printf("PASS both built-in UI components use no user mod slots; hook success is INFO\n");
#ifdef ML_GAME_6B
    script("assert(il2cpp.loader_target=='6B')");
#elif defined(ML_GAME_8C2)
    script("assert(il2cpp.loader_target=='8c2')");
#else
    script("assert(il2cpp.loader_target=='8D')");
#endif
    lua_pushcfunction(g_L,l_live_console);lua_setglobal(g_L,"toggle_test");
    script("assert(not toggle_test(false))");
    for(int i=0;i<8;i++){
        script("assert(toggle_test(true) and toggle_test())");
        CHECK(g_console_mod.upd!=LUA_NOREF && ml_read_startup(g_dir).console==1);
        script("assert(not toggle_test(false) and not toggle_test())");
        CHECK(g_console_mod.upd==LUA_NOREF && ml_read_startup(g_dir).console==0);
    }
    stop_console(g_L);lua_close(g_L);g_L=NULL;fclose(g_log);g_log=NULL;
    printf("TOTAL console=%d checks=%d\n",enabled,checks);return 0;
}
