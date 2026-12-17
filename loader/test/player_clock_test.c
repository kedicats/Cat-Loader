#define main archived_bridge_main
#include "bridge_compat_test.c"
#undef main
#include <math.h>

static int checks,mode,simulated,recovered;
static float scale=1,world_time=100,world_level=20;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"clock test line %d: %s\n",__LINE__,#x);abort();}}while(0)
static float real_scale(void){return scale;}
static void set_scale(float f){scale=f;}
static float get_time(void){return world_time;}
static float get_level(void){return world_level;}
static float get_fixed_clock(void){return 50;}
static int get_mode(void){return mode;}
static void set_mode(int v){mode=v;}
static void get_scene(int *v){*v=42;}
static void simulate(int *scene,float step){CHECK(*scene==42);CHECK(step>.019&&step<.021);CHECK(pt.depth==0&&pt.manual_depth==0);simulated++;}
static int cleanup(lua_State *L){(void)L;recovered++;CHECK(!pt.active);CHECK(scale==1);CHECK(mode==0);return 0;}
static void start(void){
 lua_settop(g_L,0);lua_pushliteral(g_L,"start");lua_pushcfunction(g_L,cleanup);lua_pushnumber(g_L,.02);
 CHECK(l_player_time(g_L)==1);CHECK(lua_toboolean(g_L,-1));lua_settop(g_L,0);
}
static float result(HkRegs *r){float f;uint32_t bits=(uint32_t)r->rd[0];memcpy(&f,&bits,4);return f;}
static void command(const char *op,float n){lua_settop(g_L,0);lua_pushstring(g_L,op);lua_pushnumber(g_L,n);CHECK(l_player_time(g_L)==1);lua_settop(g_L,0);}
static void *clock_worker(void *unused){(void)unused;Hook h={.pt_getter=1};HkRegs r={0};CHECK(pt_getter(&h,&r)==0);return NULL;}
static int fail(lua_State *L){return luaL_error(L,"intentional owner fault");}
static int update_calls,scoped_calls;
static Hook game_scope={.pt_scope=1,.pt_owner=7};
static void scoped_game_update(void *self,const void *mi) {
 (void)self;(void)mi;HkRegs registers={0};pt_enter(&game_scope,&registers);
 CHECK(pt.depth==1);scoped_calls++;
 Hook getter={.pt_getter=1};CHECK(pt_getter(&getter,&registers)==1);
 CHECK(fabsf(result(&registers)-pt.dt)<1e-6);
 pt_leave(&game_scope,&registers);CHECK(pt.depth==0);
}
static int mod_frame(lua_State *L) {
 (void)L;CHECK(pt.depth==0);CHECK(pt.manual_depth==0);CHECK(pt.active);
 Hook getter={.pt_getter=1};HkRegs registers={0};CHECK(pt_getter(&getter,&registers)==0);
 update_calls++;return 0;
}
int main(void){
 g_log=stdout;g_main_th_set=1;g_main_th=pthread_self();g_lua_state=1;
 g_L=luaL_newstate();luaL_openlibs(g_L);g_scope.id=7;
 pt.ready=1;pt.owner=7;pt.get_scale=real_scale;pt.set_scale=set_scale;pt.get_time=get_time;pt.get_level=get_level;pt.get_fixed=get_fixed_clock;pt.get_mode=get_mode;pt.set_mode=set_mode;pt.get_scene=get_scene;pt.simulate=simulate;
 Hook h={.pt_getter=1,.pt_scope=1,.pt_owner=7};HkRegs r={0};
 CHECK(pt_getter(&h,&r)==0);start();CHECK(pt.active&&mode==2&&scale==0);
 CHECK(pt_getter(&h,&r)==0);pt_enter(&h,&r);CHECK(pt.depth==1);CHECK(r.idx>>63);
 pt.dt=.016f;CHECK(pt_getter(&h,&r)==1);CHECK(fabsf(result(&r)-.016f)<1e-6);
 pt.fixed=1;CHECK(pt_getter(&h,&r)==1);CHECK(fabsf(result(&r)-.02f)<1e-6);pt.fixed=0;
 h.pt_getter=2;CHECK(pt_getter(&h,&r)==1&&result(&r)==1);
 pt.paused=1;CHECK(pt_getter(&h,&r)==1&&result(&r)==0);pt.paused=0;
 h.pt_getter=3;pt.elapsed=2;CHECK(pt_getter(&h,&r)==1&&result(&r)==102);
 h.pt_getter=4;CHECK(pt_getter(&h,&r)==1&&result(&r)==22);
 pthread_t thread;CHECK(!pthread_create(&thread,NULL,clock_worker,NULL));CHECK(!pthread_join(thread,NULL));
 pt.manual_depth=2;command("step",.02);CHECK(simulated==1&&pt.depth==1&&pt.manual_depth==2);pt.manual_depth=0;
 pt_leave(&h,&r);CHECK(pt.depth==0);CHECK(!(r.idx>>63));
 command("finish",0);CHECK(!pt.active&&mode==0&&scale==1);CHECK(pt.offset==2);
 pt_enter(&h,&r);h.pt_getter=3;CHECK(pt_getter(&h,&r)==1&&result(&r)==102);pt_leave(&h,&r);
 /* Manual player physics must expose a real fixed-step clock context. */
 start();pt.manual_depth=1;Hook fixed_flag={.pt_getter=5},fixed_clock={.pt_getter=6};HkRegs fr={0};
 pt.fixed=0;CHECK(pt_getter(&fixed_flag,&fr)==1&&fr.rx[0]==0);
 lua_settop(g_L,0);lua_pushliteral(g_L,"fixed");lua_pushboolean(g_L,1);CHECK(l_player_time(g_L)==1);lua_settop(g_L,0);
 CHECK(pt_getter(&fixed_flag,&fr)==1&&fr.rx[0]==1);CHECK(fabsf(pt.fixed_elapsed-.02f)<.0001f);
 CHECK(pt_getter(&fixed_clock,&fr)==1);float fixed_value;uint32_t fixed_bits=(uint32_t)fr.rd[0];memcpy(&fixed_value,&fixed_bits,4);CHECK(fabsf(fixed_value-50.02f)<.001f);
 pt.paused=1;CHECK(pt_getter(&fixed_flag,&fr)==1&&fr.rx[0]==0);pt.paused=0;
 pt.manual_depth=0;CHECK(pt_getter(&fixed_flag,&fr)==0);
 Hook collision={.pt_scope=1,.pt_owner=7};HkRegs collision_regs={0};pt_enter(&collision,&collision_regs);
 CHECK(pt.depth==1);CHECK(pt_getter(&fixed_flag,&fr)==1&&fr.rx[0]==1);pt_leave(&collision,&collision_regs);CHECK(pt.depth==0);CHECK(pt_getter(&fixed_flag,&fr)==0);
 pt_restore();pt.fixed_offset=0;
 start();pt.elapsed=3;pt_abort_owner(g_L,99);CHECK(pt.active);pt_abort_owner(g_L,7);CHECK(!pt.active&&recovered==1&&pt.offset==5);
 start();pt.heartbeat=pt_now()-4;pt_watchdog(g_L);CHECK(!pt.active&&recovered==2);
 start();lua_pushcfunction(g_L,fail);CHECK(docall_owned(g_L,0,0,7,"test","on_update")!=LUA_OK);lua_pop(g_L,1);CHECK(!pt.active&&recovered==3);
 /* Ordinary hook recursion remains suppressed. Explicit player scheduler
  * callbacks can reenter from a Lua->managed call, both pre and post. */
 g_nhk=1;Hook *hook=&g_hk[0];memset(hook,0,sizeof *hook);hook->orig=(void *)0x1234;hook->is_static=1;hook->ret.kind=HKA_VOID;
 CHECK(luaL_dostring(g_L,"pre_n=0;post_n=0;function pre()pre_n=pre_n+1 end;function post()post_n=post_n+1 end")==0);
 lua_getglobal(g_L,"pre");hook->pre[0]=luaL_ref(g_L,LUA_REGISTRYINDEX);hook->npre=1;hook->pre_owner[0]=7;
 lua_getglobal(g_L,"post");hook->post[0]=luaL_ref(g_L,LUA_REGISTRYINDEX);hook->npost=1;hook->post_owner[0]=7;
 g_in_tick=1;r=(HkRegs){0};CHECK(hk_pre_c(0,&r)==hook->orig);hk_post_c(0,&r);lua_getglobal(g_L,"pre_n");CHECK(lua_tointeger(g_L,-1)==0);lua_pop(g_L,1);
 hook->pt_reentrant=1;CHECK(hk_pre_c(0,&r)==hook->orig);hk_post_c(0,&r);
 lua_getglobal(g_L,"pre_n");CHECK(lua_tointeger(g_L,-1)==1);lua_pop(g_L,1);lua_getglobal(g_L,"post_n");CHECK(lua_tointeger(g_L,-1)==1);lua_pop(g_L,1);
 g_in_hook=1;CHECK(hk_pre_c(0,&r)==hook->orig);g_in_hook=0;g_in_tick=0;
 /* The real Unity coroutine gate writes exactly one Boolean byte through
  * IntPtr and bypasses only registered held enumerators on the main thread. */
 A.gchandle_new=a_gchandle_new;A.gchandle_free=a_gchandle_free;
 void *iterator=(void *)(uintptr_t)0x4444;pt_nenum=pt_held=1;pt_enums[0]=(PlayerEnumerator){iterator,0,1};
 Hook setup={.pt_setup=1};uint8_t boolean=0;HkRegs cr={0};cr.x[0]=(uintptr_t)iterator;cr.x[1]=(uintptr_t)&boolean;
 CHECK(pt_getter(&setup,&cr)==1);CHECK(boolean==1);CHECK(pt_coroutine_blocks==1);
 cr.x[0]=0x5555;boolean=0;CHECK(pt_getter(&setup,&cr)==0&&boolean==0);
 cr.x[0]=(uintptr_t)iterator;cr.x[1]=0;CHECK(pt_getter(&setup,&cr)==0);
 cr.x[1]=(uintptr_t)&boolean;pt_enums[0].held=0;pt_held=0;CHECK(pt_getter(&setup,&cr)==0);
 pt_enter(&setup,&cr);CHECK(pt.depth==1);pt_leave(&setup,&cr);CHECK(pt.depth==0);
 pt_enum_clear();CHECK(pt_nenum==0&&pt_held==0);
 /* A nested callback can still be inside a valid scope. Its depth is not
  * sufficient evidence of corruption and must not emit/recover per frame. */
 start();pt.depth=1;pt_watchdog(g_L);CHECK(pt.active&&recovered==3&&pt.depth==1);pt.depth=0;pt_restore();
 /* Reproduce the real MethodInfo->loader wrapper->game Update->tick path.
  * Clock binding unwraps the loader entry, so mod updates see world time. */
 g_orig[0]=scoped_game_update;
 CHECK(runtime_body_code((void *)g_hooks[0])==(void *)scoped_game_update);
 CHECK(runtime_body_code((void *)scoped_game_update)==(void *)scoped_game_update);
 CHECK(runtime_body_code((void *)g_hooks[3])==(void *)g_hooks[3]);
 /* Exercise the public bind operation with a MethodInfo which points at
  * the real loader wrapper, matching the failing phone's startup order. */
 A.class_get_method_from_name=a_class_get_method_from_name;A.method_get_param_count=a_method_get_param_count;
 A.method_get_flags=a_method_get_flags;A.method_get_name=a_method_get_name;
 A.method_get_return_type=a_method_get_return_type;A.type_get_type=a_type_get_type;
 MType void_type={.t=T_VOID};MMethod update_method={.methodPointer=(void *)g_hooks[0],.name="Update",.nparams=0,.ret=&void_type};
 MClass scoped_class={.ns="Test",.name="ScopedUpdate",.methods=&update_method,.nm=1};
 lua_settop(g_L,0);luaL_newmetatable(g_L,MT_CLS);lua_pop(g_L,1);lua_pushliteral(g_L,"bind");
 LCls *binding=lua_newuserdatauv(g_L,sizeof *binding,0);binding->klass=&scoped_class;luaL_setmetatable(g_L,MT_CLS);
 lua_pushliteral(g_L,"Update");lua_pushinteger(g_L,0);CHECK(l_player_time(g_L)==1);
 int binding_id=(int)lua_tointeger(g_L,-1);CHECK(binding_id>=0&&binding_id<g_nhk);
 CHECK(g_hk[binding_id].code==(void *)scoped_game_update);CHECK(g_hk[binding_id].code!=(void *)g_hooks[0]);
 CHECK(update_method.methodPointer==(void *)g_hooks[0]);lua_settop(g_L,0);
 start();g_nmods=1;g_credit_component.upd=g_console_mod.upd=LUA_NOREF;
 lua_pushcfunction(g_L,mod_frame);g_mods[0]=(Mod){.name="clock_frames",.owner=7,.upd=luaL_ref(g_L,LUA_REGISTRYINDEX)};
 FILE *previous_log=g_log,*quiet=tmpfile();CHECK(quiet!=NULL);g_log=quiet;
 for(int i=0;i<1000;i++){g_last_tick=0;hook_0(NULL,NULL);}
 CHECK(scoped_calls==1000&&update_calls==1000);CHECK(pt.active&&pt.depth==0&&recovered==3);
 CHECK(ftell(quiet)==0);g_log=previous_log;fclose(quiet);pt_restore();
 pt.owner=7;g_hk[binding_id].pt_owner=7;g_hk[binding_id].pt_scope=1;
 pt_release_owner(g_L,7);CHECK(pt.owner==0&&pt.cleanup==LUA_NOREF&&!g_hk[binding_id].pt_scope);
 char rebind[120];
 CHECK(pt_native_hook(&update_method,(void *)scoped_game_update,0,1,8,rebind,sizeof rebind)==binding_id);
 CHECK(g_hk[binding_id].pt_owner==8&&g_hk[binding_id].pt_scope);
 lua_close(g_L);g_L=NULL;printf("PASS native player clock: %d assertions; host registers, not ARM64 execution\n",checks);return 0;
}
