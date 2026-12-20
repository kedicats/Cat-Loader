/* Optional player clock. Inert until a mod explicitly acquires it.
 * Unity 2022.3 PhysicsScene has one int handle; the _Injected icalls below
 * are checked by name, never by APK offsets. No Unity calls on workers.
 */
typedef struct {
    int ready, active, owner, depth, manual_depth, fixed, paused;
    int cleanup, cleaning, old_mode, scene;
    float dt, fixed_dt, scale, elapsed, offset, old_scale, base_time, base_level;
    float fixed_elapsed,fixed_offset,base_fixed;
    double heartbeat;
    float (*get_scale)(void);
    void (*set_scale)(float);
    float (*get_time)(void);
    float (*get_level)(void);
    float (*get_fixed)(void);
    int (*get_mode)(void);
    void (*set_mode)(int);
    void (*get_scene)(int *);
    void (*simulate)(int *, float);
    unsigned long queries, steps;
} PlayerClock;
static PlayerClock pt={.cleanup=LUA_NOREF};
typedef struct {void *object;uint32_t handle;int held;} PlayerEnumerator;
static PlayerEnumerator pt_enums[512];
static int pt_nenum,pt_held;
static double pt_enum_heartbeat;
static unsigned long pt_coroutine_blocks;
typedef struct {void *object;uint32_t handle;} NamedEnumerator;
static NamedEnumerator pt_named_stack[32],pt_named_result;
static int pt_named_depth;
static int pt_enum_index(void *object) {for(int i=0;i<pt_nenum;i++)if(pt_enums[i].object==object)return i;return -1;}
static void pt_enum_clear(void) {
    for(int i=0;i<pt_nenum;i++)if(pt_enums[i].handle)A.gchandle_free(pt_enums[i].handle);
    pt_nenum=pt_held=0;
}

static double pt_now(void) {
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (double)t.tv_sec+(double)t.tv_nsec*1e-9;
}
static int pt_main(void) {return g_main_th_set&&pthread_equal(pthread_self(),g_main_th);}
static int pt_error(lua_State *L,const char *why) {lua_pushnil(L);lua_pushstring(L,why);return 2;}

#include "timebodies.inc"
#include "timeshaders.inc"

static void pt_restore(void) {
    if(!pt.active)return;
    pt_world_restore();pt_shader_restore();pt.fixed_offset+=pt.fixed_elapsed;pt.fixed_elapsed=0;
    pt.offset+=pt.elapsed;pt.elapsed=0;
    pt.active=0;pt.depth=pt.manual_depth=pt.fixed=0;
    if(pt.set_mode)pt.set_mode(pt.old_mode);
    if(pt.set_scale)pt.set_scale(pt.old_scale);
}
static void pt_abort_owner(lua_State *L,int owner) {
    if((!pt.active&&!pt_held)||pt.owner!=owner||pt.cleaning)return;
    pt_restore();pt_enum_clear();pt.cleaning=1;
    if(pt.cleanup!=LUA_NOREF) {
        int top=lua_gettop(L);lua_rawgeti(L,LUA_REGISTRYINDEX,pt.cleanup);
        lua_pushliteral(L,"native clock recovery");
        if(lua_pcall(L,1,0,0)!=LUA_OK)L_("PLAYER CLOCK cleanup: %s",lua_tostring(L,-1));
        lua_settop(L,top);
    }
    pt.cleaning=0;
}
static void pt_release_owner(lua_State *L,int owner) {
    if(!owner||pt.owner!=owner)return;
    pt_abort_owner(L,owner);
    pt_enum_clear();
    luaL_unref(L,LUA_REGISTRYINDEX,pt.cleanup);
    pt.cleanup=LUA_NOREF;
    pt.offset=pt.fixed_offset=pt.elapsed=pt.fixed_elapsed=0;
    pt.owner=pt.depth=pt.manual_depth=pt.fixed=0;
    for(int i=0;i<g_nhk;i++)if(g_hk[i].pt_owner==owner) {
        g_hk[i].pt_scope=0;
        g_hk[i].pt_owner=0;
    }
}
static void pt_watchdog(lua_State *L) {
    /* A scope may legitimately enclose a nested Unity callback/tick. A
     * nonzero depth alone is not a fault. Ownership errors and expired
     * leases below recover the world once, then become inactive. */
    if(pt.active&&pt_now()-pt.heartbeat>3.0) {
        L_("PLAYER CLOCK: lease expired; restoring world");pt_abort_owner(L,pt.owner);
    }
    if(pt_held&&pt_now()-pt_enum_heartbeat>3.0) {
        L_("PLAYER CLOCK: coroutine lease expired");pt_abort_owner(L,pt.owner);
    }
}

/* Getter interceptions run in C even during Lua->IL2CPP calls. Ordinary
 * Lua hooks remain non-reentrant. The original clock is used by the world
 * and all worker threads, including physics callbacks outside player scope.
 */
static int pt_getter(Hook *h,HkRegs *r) {
    if(h->pt_setup&&pt_main()) {
        void *enumerator=(void *)(uintptr_t)r->x[0];
        if(pt_named_depth>0&&!pt_named_stack[pt_named_depth-1].object) {
            pt_named_stack[pt_named_depth-1].object=enumerator;
            pt_named_stack[pt_named_depth-1].handle=enumerator?A.gchandle_new(enumerator,0):0;
        }
        int at=pt_enum_index(enumerator);
        if(at>=0&&pt_enums[at].held&&r->x[1]) {
            /* Unity 2022.3 SetupCoroutine.InvokeMoveNext writes a System.Bool
             * through its IntPtr second argument. Keep the real coroutine
             * alive while Lua advances its real IEnumerator directly. */
            *(uint8_t *)(uintptr_t)r->x[1]=1;pt_coroutine_blocks++;return 1;
        }
    }
    if(!h->pt_getter||!pt_main()||pt.depth+pt.manual_depth<=0)return 0;
    if(!pt.active&&(h->pt_getter<3||h->pt_getter==5))return 0;
    float value=0;
    switch(h->pt_getter) {
    case 1:value=pt.paused?0:(pt.fixed?pt.fixed_dt:pt.dt)*pt.scale;break;
    case 2:value=pt.paused?0:pt.scale;break;
    case 3:value=pt.active?pt.base_time+pt.elapsed:pt.get_time()+pt.offset;break;
    case 4:value=pt.active?pt.base_level+pt.elapsed:pt.get_level()+pt.offset;break;
    case 5:r->rx[0]=pt.fixed&&!pt.paused&&pt.scale>0;pt.queries++;return 1;
    case 6:value=pt.active?pt.base_fixed+pt.fixed_elapsed:(pt.get_fixed?pt.get_fixed():0)+pt.fixed_offset;break;
    default:return 0;
    }
    uint32_t bits;memcpy(&bits,&value,sizeof bits);r->rd[0]=bits;pt.queries++;return 1;
}
static void pt_enter(Hook *h,HkRegs *r) {
    if(!pt_main())return;
    if(h->pt_named&&pt_named_depth<32) {
        pt_named_stack[pt_named_depth++]=(NamedEnumerator){0};r->idx|=UINT64_C(1)<<62;
    }
    int registered=h->pt_setup&&pt_enum_index((void *)(uintptr_t)r->x[0])>=0;
    if(((h->pt_scope&&h->pt_owner==pt.owner)||registered)&&pt.ready) {pt.depth++;r->idx|=UINT64_C(1)<<63;}
}
static void pt_leave(Hook *h,HkRegs *r) {
    if(pt_main())pt_shader_render(h);
    if((r->idx&(UINT64_C(1)<<62))&&pt_named_depth>0&&pt_main()) {
        if(pt_named_result.handle)A.gchandle_free(pt_named_result.handle);
        pt_named_result=pt_named_stack[--pt_named_depth];
        r->idx&=~(UINT64_C(1)<<62);
    }
    if((r->idx>>63)&&pt_main()) {
        if(pt.depth>0)pt.depth--;
        r->idx&=~(UINT64_C(1)<<63);
        /* TimeController is allowed to process hitstop, but cannot restart
         * the world while this clock owns it. */
        if(pt.active&&pt.set_scale)pt.set_scale(0);
    }
}
static int pt_native_hook(void *mi,void *code,int getter,int scope,int owner,char *why,size_t size) {
    for(int i=0;i<g_nhk;i++)if(g_hk[i].code==code) {
        Hook *h=&g_hk[i];
        if(scope&&h->pt_scope&&h->pt_owner!=owner){snprintf(why,size,"scope owned by another mod");return -1;}
        if(getter)h->pt_getter=getter;
        if(scope){h->pt_scope=1;h->pt_owner=owner;}
        return i;
    }
    if(!code||g_nhk>=HK_MAX){snprintf(why,size,"missing native code or hook slots");return -1;}
    Hook *h=&g_hk[g_nhk];memset(h,0,sizeof *h);h->code=code;h->mi=mi;
    h->is_static=getter!=0;h->ret.kind=getter==5?HKA_INT:getter?HKA_F32:HKA_VOID;
    if(mi) {
        h->nparam=(int)A.method_get_param_count(mi);
        uint32_t flags;h->is_static=(A.method_get_flags(mi,&flags)&0x10)!=0;
        const char *bad=hk_classify(h,mi);
        if(bad){snprintf(why,size,"%s",bad);return -1;}
        snprintf(h->name,sizeof h->name,"clock:%s",A.method_get_name(mi));
    }else {
#ifdef __arm__
        h->ret.size = getter ? 4 : 0;
#endif
        snprintf(h->name,sizeof h->name,"clock:getter%d",getter);
    }
    if(hk_install(code,(unsigned)g_nhk,&h->orig,why,size)!=0)return -1;
    h->used=1;h->pt_getter=getter;h->pt_scope=scope;h->pt_owner=owner;
    return g_nhk++;
}
static int pt_prepare(lua_State *L) {
    if(pt.ready){lua_pushboolean(L,1);return 1;}
    if(!A.resolve_icall)return pt_error(L,"il2cpp_resolve_icall unavailable");
#define PT_RESOLVE(member,name) do {*(void **)(&pt.member)=A.resolve_icall(name);if(!pt.member)return pt_error(L,"missing icall: " name);}while(0)
    PT_RESOLVE(get_scale,"UnityEngine.Time::get_timeScale");
    PT_RESOLVE(set_scale,"UnityEngine.Time::set_timeScale");
    PT_RESOLVE(get_time,"UnityEngine.Time::get_time");
    PT_RESOLVE(get_level,"UnityEngine.Time::get_timeSinceLevelLoad");
    PT_RESOLVE(get_fixed,"UnityEngine.Time::get_fixedTime");
    PT_RESOLVE(get_mode,"UnityEngine.Physics::get_simulationMode");
    PT_RESOLVE(set_mode,"UnityEngine.Physics::set_simulationMode");
    PT_RESOLVE(get_scene,"UnityEngine.Physics::get_defaultPhysicsScene_Injected");
    PT_RESOLVE(simulate,"UnityEngine.Physics::Simulate_Internal_Injected");
#undef PT_RESOLVE
    const char *names[]={"UnityEngine.Time::get_deltaTime","UnityEngine.Time::get_timeScale","UnityEngine.Time::get_time","UnityEngine.Time::get_timeSinceLevelLoad","UnityEngine.Time::get_inFixedTimeStep","UnityEngine.Time::get_fixedTime"};
    const char *methods[]={"get_deltaTime","get_timeScale","get_time","get_timeSinceLevelLoad","get_inFixedTimeStep","get_fixedTime"};
    void *time_class=find_class("UnityEngine.Time");
    for(int i=0;i<6;i++) {
        void *code=A.resolve_icall(names[i]);char why[200];
        int id=code?pt_native_hook(NULL,code,i+1,0,0,why,sizeof why):-1;
        if(id<0) {
            /* Some Unity builds use a 12-byte icall getter. Never overwrite
             * the adjacent function; use the managed wrapper in that case. */
            void *mi=time_class?A.class_get_method_from_name(time_class,methods[i],0):NULL;
            id=mi?pt_native_hook(mi,*(void **)mi,i+1,0,0,why,sizeof why):-1;
            if(id<0)return pt_error(L,code?why:names[i]);
            L_("PLAYER CLOCK %s: managed wrapper fallback",methods[i]);
        }
        if(g_hk[id].code==code) {
            if(i==1)pt.get_scale=(float(*)(void))g_hk[id].orig;
            if(i==2)pt.get_time=(float(*)(void))g_hk[id].orig;
            if(i==3)pt.get_level=(float(*)(void))g_hk[id].orig;
            if(i==5)pt.get_fixed=(float(*)(void))g_hk[id].orig;
        }
    }
    /* Exercise the native float-return trampoline without changing the
     * world's clock or running physics. A bad getter disables acquisition. */
    void *delta_mi=time_class?A.class_get_method_from_name(time_class,"get_deltaTime",0):NULL;
    void *scale_mi=time_class?A.class_get_method_from_name(time_class,"get_timeScale",0):NULL;
    if(!delta_mi||!scale_mi)return pt_error(L,"Time wrapper self-test unavailable");
    pt.active=1;pt.manual_depth=1;pt.dt=.012345f;pt.scale=.75f;pt.fixed=pt.paused=0;
    float delta=((float(*)(const void *))*(void **)delta_mi)(delta_mi);
    float scale=((float(*)(const void *))*(void **)scale_mi)(scale_mi);
    pt.active=0;pt.manual_depth=0;
    if(!(delta>.009258f&&delta<.009260f&&scale>.7499f&&scale<.7501f))
        return pt_error(L,"native float clock self-test failed; world unchanged");
    L_("PLAYER CLOCK: native float trampoline self-test passed");
    pt.ready=1;lua_pushboolean(L,1);return 1;
}

static int l_player_time(lua_State *L) {
    const char *op=luaL_checkstring(L,1);
    if(!pt_main())return pt_error(L,"player_time requires Unity main thread");
    if(strcmp(op,"prepare")==0)return pt_prepare(L);
    if(strcmp(op,"coroutine_bridge")==0) {
        void *k=find_class("UnityEngine.SetupCoroutine");
        void *mi=k?A.class_get_method_from_name(k,"InvokeMoveNext",2):NULL;char why[200];
        int id=mi?pt_native_hook(mi,*(void **)mi,0,0,g_scope.id,why,sizeof why):-1;
        if(id<0)return pt_error(L,mi?why:"SetupCoroutine.InvokeMoveNext absent");
        g_hk[id].pt_setup=1;lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"type")==0) {
        LObj *o=luaL_testudata(L,2,MT_OBJ);
        if(!o||!o->obj){lua_pushnil(L);return 1;}
        void *k=A.object_get_class(o->obj);
        lua_pushstring(L,k?A.class_get_name(k):"");return 1;
    }
    if(strcmp(op,"bind")==0) {
        if(pt.owner&&pt.owner!=g_scope.id)return pt_error(L,"player clock reserved by another mod");
        pt.owner=g_scope.id;
        LCls *c=luaL_checkudata(L,2,MT_CLS);const char *name=luaL_checkstring(L,3);
        int argc=(int)luaL_checkinteger(L,4);
        void *mi=A.class_get_method_from_name(c->klass,name,argc);char why[200];
        if(!mi)return pt_error(L,"method absent");
        int id=pt_native_hook(mi,runtime_body_code(*(void **)mi),0,1,g_scope.id,why,sizeof why);
        if(id<0)return pt_error(L,why);
        lua_pushinteger(L,id);return 1;
    }
    if(strcmp(op,"reentrant")==0) {
        int id=(int)luaL_checkinteger(L,2);
        if(id<0||id>=g_nhk)return pt_error(L,"invalid hook");
        /* opt-in only; never enable all hooks or foreign listeners */
        Hook *h=&g_hk[id];
        if(h->npre!=1||h->pre_owner[0]!=g_scope.id||h->npost>1||(h->npost&&h->post_owner[0]!=g_scope.id))return pt_error(L,"hook not exclusively owned");
        g_hk[id].pt_reentrant=1;lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"named_hook")==0) {
        int id=(int)luaL_checkinteger(L,2);
        if(id<0||id>=g_nhk||!g_hk[id].pt_reentrant)return pt_error(L,"owned reentrant hook required");
        g_hk[id].pt_named=1;lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"named_result")==0) {
        if(pt_named_result.object)push_obj(L,pt_named_result.object);else lua_pushnil(L);
        if(pt_named_result.handle)A.gchandle_free(pt_named_result.handle);
        pt_named_result=(NamedEnumerator){0};return 1;
    }
    if(strcmp(op,"start")==0) {
        if(!pt.ready)return pt_error(L,"prepare required");
        if(pt.active)return pt_error(L,"player clock already acquired");
        luaL_checktype(L,2,LUA_TFUNCTION);
        if(pt.cleanup!=LUA_NOREF)luaL_unref(L,LUA_REGISTRYINDEX,pt.cleanup);
        lua_pushvalue(L,2);pt.cleanup=luaL_ref(L,LUA_REGISTRYINDEX);
        pt.old_scale=pt.get_scale();pt.old_mode=pt.get_mode();
        if(pt.old_scale<=0||pt.old_mode==2)return pt_error(L,"world paused or physics owned by another mod");
        pt.base_time=pt.get_time()+pt.offset;pt.base_level=pt.get_level()+pt.offset;
        pt.base_fixed=(pt.get_fixed?pt.get_fixed():0)+pt.fixed_offset;pt.fixed_elapsed=0;pt_shader.captured=0;
        pt.owner=g_scope.id;pt.depth=pt.manual_depth=pt.fixed=pt.paused=0;
        pt.dt=.016f;pt.fixed_dt=(float)luaL_optnumber(L,3,.02);pt.scale=1;pt.elapsed=0;
        pt.get_scene(&pt.scene);pt.heartbeat=pt_now();pt.active=1;
        pt.set_mode(2);pt.set_scale(0);pt_shader_capture();lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"info")==0) {
        lua_createtable(L,0,8);
#define PT_INFO(k,v) lua_pushnumber(L,(lua_Number)(v));lua_setfield(L,-2,k)
        PT_INFO("active",pt.active);PT_INFO("depth",pt.depth+pt.manual_depth);PT_INFO("queries",pt.queries);
        PT_INFO("steps",pt.steps);PT_INFO("owner",pt.owner);PT_INFO("ready",pt.ready);
        PT_INFO("coroutine_blocks",pt_coroutine_blocks);PT_INFO("coroutines",pt_nenum);PT_INFO("held",pt_held);
        PT_INFO("shader_render_updates",pt_shader.render_updates);PT_INFO("body_peak",pt_world.peak);PT_INFO("body_active_updates",pt_world.active_updates);PT_INFO("body_sleep_skips",pt_world.sleep_skips);
        PT_INFO("body_pose_writes",pt_world.pose_writes);PT_INFO("physics_ms",pt_world.physics_ms);PT_INFO("body_ms",pt_world.body_ms);
#undef PT_INFO
        return 1;
    }
    if(pt.owner!=g_scope.id)return pt_error(L,"player clock not owned by caller");
    if(strcmp(op,"visual_prepare")==0)return pt_shader_prepare(L);
    if(strcmp(op,"bodies_prepare")==0)return pt_world_prepare(L);
    if(strcmp(op,"body_add")==0)return pt_world_add(L);
    if(strcmp(op,"particle_add")==0)return pt_world_particle_add(L);
    if(strcmp(op,"bodies_clear")==0){pt_world_restore();lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"player_pause")==0){pt_world_particle_pause(lua_toboolean(L,2));lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"coroutine")==0) {
        LObj *o=luaL_checkudata(L,2,MT_OBJ);int mode=(int)luaL_checkinteger(L,3);
        int at=pt_enum_index(o->obj);
        if(mode==0) {
            if(at>=0){if(pt_enums[at].held)pt_held--;A.gchandle_free(pt_enums[at].handle);pt_enums[at]=pt_enums[--pt_nenum];}
        }else if(mode==1||mode==2) {
            if(at<0) {
                if(pt_nenum>=512)return pt_error(L,"player IEnumerator registry full");
                at=pt_nenum++;pt_enums[at]=(PlayerEnumerator){o->obj,A.gchandle_new(o->obj,0),0};
            }
            if(mode==2&&!pt_enums[at].held){pt_enums[at].held=1;pt_held++;}
            pt_enum_heartbeat=pt_now();
        }else return pt_error(L,"invalid IEnumerator mode");
        lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"coroutines_clear")==0){pt_enum_clear();lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"heartbeat")==0){pt_enum_heartbeat=pt_now();lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"scope")==0) {
        if(lua_toboolean(L,2))pt.manual_depth++;
        else if(pt.manual_depth>0)pt.manual_depth--;
        lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"reset_clock")==0&&!pt.active){pt.offset=0;pt.fixed_offset=0;lua_pushboolean(L,1);return 1;}
    if(!pt.active)return pt_error(L,"player clock is not active");
    if(strcmp(op,"finish")==0){pt_restore();lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"frame")==0) {
        float dt=(float)luaL_checknumber(L,2);if(!(dt>=0&&dt<=.25f))return pt_error(L,"invalid frame duration");
        pt.dt=dt;pt.paused=lua_toboolean(L,3);pt.scale=(float)luaL_optnumber(L,4,1);
        if(!(pt.scale>=0&&pt.scale<=1))pt.scale=1;
        if(!pt.paused)pt.elapsed+=dt*pt.scale;
        pt.heartbeat=pt_now();pt.set_scale(0);lua_pushboolean(L,1);return 1;
    }
    if(strcmp(op,"fixed")==0){int fixed=lua_toboolean(L,2);if(fixed&&!pt.fixed&&pt.active&&!pt.paused&&pt.scale>0)pt.fixed_elapsed+=pt.fixed_dt;pt.fixed=fixed;lua_pushboolean(L,1);return 1;}
    if(strcmp(op,"step")==0) {
        if(pt.paused||pt.scale<=0){lua_pushboolean(L,0);return 1;}
        float dt=(float)luaL_checknumber(L,2);
        if(!(dt>0&&dt<=.05f))return pt_error(L,"invalid physics step");
        /* No player scope across Physics.Simulate: world trigger/collision
         * callbacks must see stopped time, not the player's clock. */
        int depth=pt.depth,manual=pt.manual_depth;pt.depth=pt.manual_depth=0;
        double before=pt_now();pt_world_before();double physics_start=pt_now();
        pt.simulate(&pt.scene,dt);double physics_end=pt_now();pt_world_after();double after=pt_now();
        pt_world.physics_ms+=(physics_end-physics_start)*1000;pt_world.body_ms+=((physics_start-before)+(after-physics_end))*1000;
        pt.depth=depth;pt.manual_depth=manual;pt.steps++;
        lua_pushboolean(L,1);return 1;
    }
    return pt_error(L,"unknown player_time operation");
}
