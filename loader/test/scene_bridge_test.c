/* Execute production scene bindings against controlled managed/engine APIs. */
#define ML_LOOKUP_TEST_EMBED 1
#include "lookup_cache_test.c"
static MClass S_Scene,S_Params,S_Manager,S_App,S_GO,S_Transform,S_Resources,S_Type,S_UObj;
static MClass *scene_classes[]={&S_Scene,&S_Params,&S_Manager,&S_App,&S_GO,&S_Transform,&S_Resources,&S_Type,&S_UObj};
static MType scene_type,param_type,go_type,type_type;
static MMethod methods[6],app_methods[1],go_methods[2],tr_methods[1],resource_methods[1],scene_methods[2];
static MField cached_field;
typedef struct {Hdr hdr;uintptr_t cached;int32_t scene;void *parent,*go;} SceneObject;
static SceneObject go_object,transform_object;
static int active_scene=1,next_scene=2,unloaded,activate_calls,resolver_calls,mode,late_ready;
static const char *unity_version="2022.3.29f1";
static int loaded(int32_t h){return h>0&&h<next_scene&&h!=unloaded;}
static void active_call(int32_t *h){*h=active_scene;}
static void create_call(void *name,const int32_t *physics,int32_t *out){assert(name&&physics&&*physics==0);*out=next_scene++;}
static uint8_t activate_call(const int32_t *h){activate_calls++;assert(h);if(!loaded(*h))return 0;active_scene=*h;return 1;}
static void move_call(void *obj,const int32_t *h){assert(loaded(*h));((SceneObject*)obj)->scene=*h;}
static void of_call(void *obj,int32_t *out){*out=((SceneObject*)obj)->scene;}
static void *name_call(int32_t h){return mk_str(h==1?"Bootstrap":"Custom");}
static void *unload_call(const int32_t *h,int32_t options){assert(*h!=1&&*h!=active_scene&&options==0);unloaded=*h;return newobj(&C_Obj,32);}
static void *transform_call(void *obj){assert(obj==&go_object);return &transform_object;}
static void *parent_call(void *obj){return ((SceneObject*)obj)->parent;}
static void *version_call(void){return mk_str(unity_version);}
static void *resolve_scene(const char *n){
    resolver_calls++;
    if(strstr(n,"Application::get_unityVersion"))return version_call;
    if(mode==4&&!late_ready)return NULL;
    if(mode==3||(mode==5&&strstr(n,"SetActiveScene")))return NULL;
#define IC(shortname,signature,fn) if(!strcmp(n,mode==1?shortname:shortname signature))return fn
    IC("UnityEngine.SceneManagement.SceneManager::GetActiveScene_Injected","(UnityEngine.SceneManagement.Scene&)",active_call);
    IC("UnityEngine.SceneManagement.SceneManager::CreateScene_Injected","(System.String,UnityEngine.SceneManagement.CreateSceneParameters&,UnityEngine.SceneManagement.Scene&)",create_call);
    IC("UnityEngine.SceneManagement.SceneManager::SetActiveScene_Injected","(UnityEngine.SceneManagement.Scene&)",activate_call);
    IC("UnityEngine.SceneManagement.SceneManager::MoveGameObjectToScene_Injected","(UnityEngine.GameObject,UnityEngine.SceneManagement.Scene&)",move_call);
    IC("UnityEngine.GameObject::get_scene_Injected","(UnityEngine.SceneManagement.Scene&)",of_call);
    IC("UnityEngine.SceneManagement.SceneManager::UnloadSceneAsyncInternal_Injected","(UnityEngine.SceneManagement.Scene&,UnityEngine.SceneManagement.UnloadSceneOptions)",unload_call);
    IC("UnityEngine.SceneManagement.Scene::GetIsLoadedInternal","(System.Int32)",loaded);
    IC("UnityEngine.SceneManagement.Scene::GetNameInternal","(System.Int32)",name_call);
    IC("UnityEngine.GameObject::get_transform","()",transform_call);
    IC("UnityEngine.Transform::get_parent","()",parent_call);
#undef IC
    return NULL;
}
static void *scene_class(void *img,const char *ns,const char *name){
    for(size_t i=0;i<sizeof scene_classes/sizeof scene_classes[0];i++){
        MClass *k=scene_classes[i];if(!strcmp(ns,k->ns)&&!strcmp(name,k->name))return k;
    }return a_class_from_name(img,ns,name);
}
static char *full_type_name(void *t){
    MClass*k=((MType*)t)->k;if(!k)return strdup("void");char b[200];snprintf(b,sizeof b,"%s%s%s",k->ns?k->ns:"",k->ns&&*k->ns?".":"",k->name);return strdup(b);
}
static void *m_active(void *o,void **a,void **e){(void)o;(void)a;*e=NULL;return boxv(&S_Scene,&active_scene);}
static void *m_create(void *o,void **a,void **e){(void)o;*e=NULL;int32_t h=next_scene++;return boxv(&S_Scene,&h);}
static void *m_activate(void *o,void **a,void **e){(void)o;*e=NULL;uint8_t ok=activate_call(a[0]);return boxv(&C_Bool,&ok);}
static void *m_move(void *o,void **a,void **e){(void)o;*e=NULL;move_call(a[0],a[1]);return NULL;}
static void *m_of(void *o,void **a,void **e){(void)a;*e=NULL;return boxv(&S_Scene,&((SceneObject*)o)->scene);}
static void *m_version(void *o,void **a,void **e){(void)o;(void)a;*e=NULL;return version_call();}
static void *m_transform(void *o,void **a,void **e){(void)a;*e=NULL;return transform_call(o);}
static void *m_parent(void *o,void **a,void **e){(void)a;*e=NULL;return parent_call(o);}
static void *m_loaded(void *o,void **a,void **e){(void)o;*e=NULL;uint8_t v=loaded(*(int32_t*)a[0]);return boxv(&C_Bool,&v);}
static void *m_name(void *o,void **a,void **e){(void)o;*e=NULL;return name_call(*(int32_t*)a[0]);}
static void *m_unload(void *o,void **a,void **e){(void)o;*e=NULL;return unload_call(a[0],0);}
static void *m_roots(void *o,void **a,void **e){(void)o;(void)a;*e=NULL;char *array=newobj(&C_CamArr,40);*(uint32_t*)(array+24)=1;*(void**)(array+32)=&go_object;return array;}
static MMethod method(const char *n,void *fn,int count,MType *one,MType *two){return(MMethod){.methodPointer=fn,.name=n,.nparams=count,.params={one,two},.flags=0x10,.ret=&T_void,.fn=fn};}
static void setup_scene_fixture(void){
    S_Scene=(MClass){.ns="UnityEngine.SceneManagement",.name="Scene",.valuetype=1,.vsize=4};
    S_Params=(MClass){.ns="UnityEngine.SceneManagement",.name="CreateSceneParameters",.valuetype=1,.vsize=4};
    S_Manager=(MClass){.ns="UnityEngine.SceneManagement",.name="SceneManager",.methods=methods,.nm=6};
    S_App=(MClass){.ns="UnityEngine",.name="Application",.methods=app_methods,.nm=1};
    S_GO=(MClass){.ns="UnityEngine",.name="GameObject",.methods=go_methods,.nm=2,.parent=&S_UObj};
    S_Transform=(MClass){.ns="UnityEngine",.name="Transform",.methods=tr_methods,.nm=1};
    S_Resources=(MClass){.ns="UnityEngine",.name="Resources",.methods=resource_methods,.nm=1};
    S_Type=(MClass){.ns="System",.name="Type"};S_UObj=(MClass){.ns="UnityEngine",.name="Object",.fields=&cached_field,.nf=1};
    cached_field=(MField){.name="m_CachedPtr",.type=&T_ptr,.off=offsetof(SceneObject,cached),.parent=&S_UObj};
    scene_type=(MType){T_VALUETYPE,&S_Scene,0};param_type=(MType){T_VALUETYPE,&S_Params,0};go_type=(MType){T_CLASS,&S_GO,0};type_type=(MType){T_CLASS,&S_Type,0};
    methods[0]=method("GetActiveScene",m_active,0,NULL,NULL);methods[1]=method("CreateScene",m_create,1,&T_str,NULL);
    methods[2]=method("SetActiveScene",m_activate,1,&scene_type,NULL);methods[3]=method("MoveGameObjectToScene",m_move,2,&go_type,&scene_type);
    methods[4]=method("UnloadSceneAsync",m_unload,1,&scene_type,NULL);methods[5]=method("Unused",m_active,0,NULL,NULL);
    app_methods[0]=method("get_unityVersion",m_version,0,NULL,NULL);
    go_methods[0]=method("get_scene",m_of,0,NULL,NULL);go_methods[1]=method("get_transform",m_transform,0,NULL,NULL);go_methods[0].flags=go_methods[1].flags=0;
    tr_methods[0]=method("get_parent",m_parent,0,NULL,NULL);tr_methods[0].flags=0;
    resource_methods[0]=method("FindObjectsOfTypeAll",m_roots,1,&type_type,NULL);
    scene_methods[0]=method("GetIsLoadedInternal",m_loaded,1,&T_i32,NULL);scene_methods[1]=method("GetNameInternal",m_name,1,&T_i32,NULL);S_Scene.methods=scene_methods;S_Scene.nm=2;
    go_object=(SceneObject){.hdr={&S_GO,NULL},.cached=1,.scene=1};transform_object=(SceneObject){.hdr={&S_Transform,NULL},.cached=1,.go=&go_object};
    A.class_from_name=scene_class;A.type_get_name=full_type_name;A.resolve_icall=resolve_scene;
    g_main_th=pthread_self();g_main_th_set=1;
}
static void *native_vtable[3];static struct {void **vtable;} native_manager;
static int32_t native_handle;
static void *native_manager_get(void){return &native_manager;}
static void *native_lookup(void *m,int32_t h){assert(m==&native_manager);if(!loaded(h))return NULL;native_handle=h;return &native_handle;}
static uint8_t native_activate(void *m,void *s){assert(m==&native_manager);return activate_call(s);}
static void reset_fixture(int which){
    memset(&g_native_scene,0,sizeof g_native_scene);
    mode=which;late_ready=0;active_scene=1;next_scene=2;unloaded=0;activate_calls=0;
    memset(&g_scene_methods,0,sizeof g_scene_methods);memset(g_owned_scenes,0,sizeof g_owned_scenes);g_scene_icall_profile=0;ml_cache_start();
    for(int i=0;i<6;i++)methods[i].methodPointer=which==3?methods[i].fn:NULL;
    for(int i=0;i<2;i++)go_methods[i].methodPointer=which==3?go_methods[i].fn:NULL;
    for(int i=0;i<2;i++)scene_methods[i].methodPointer=which==3?scene_methods[i].fn:NULL;
    tr_methods[0].methodPointer=which==3?tr_methods[0].fn:NULL;
    app_methods[0].methodPointer=which==3?app_methods[0].fn:NULL;
    go_object.scene=1;transform_object.parent=NULL;
}
static int script(const char *s){if(luaL_dostring(g_L,s)!=LUA_OK){fprintf(stderr,"Lua failure: %s\n",lua_tostring(g_L,-1));lua_pop(g_L,1);return 0;}return 1;}
static const char *cap_script="local c=assert(mapbridge.scene_api());for _,k in ipairs({'active','create','activate','move','of','roots','unload','loaded'})do assert(c[k],'Native scene API unavailable: '..k)end";
static const char *cycle_script="local b=mapbridge;local old=assert(b.scene_active());local h=assert(b.scene_create('UKMAP_Fixture'));assert(b.scene_loaded(h));assert(b.scene_activate(h));assert(b.scene_active()==h);assert(b.scene_activate(h));assert(b.scene_move(GO,h));assert(b.scene_of(GO)==h);assert(#b.scene_roots(h)==1);assert(not b.scene_unload(h));assert(b.scene_activate(old));assert(b.scene_unload(h));assert(not b.scene_loaded(h));assert(not b.scene_activate(h));assert(not b.scene_unload(old))";
int main(void){
    bind_fixture();setup_scene_fixture();push_obj(g_L,&go_object);lua_setglobal(g_L,"GO");
    for(int m=0;m<2;m++){reset_fixture(m);EXPECT(script(cap_script));if(!failures){EXPECT(script(cycle_script));EXPECT(activate_calls==2);}puts(m?"CHECK short icalls":"CHECK full-signature icalls and stripped version getter");}
    reset_fixture(4);EXPECT(script("local c=mapbridge.scene_api();assert(not c.activate)"));late_ready=1;EXPECT(script(cap_script));
    reset_fixture(3);methods[2].methodPointer=NULL;EXPECT(script("assert(not mapbridge.scene_api().activate)"));methods[2].methodPointer=methods[2].fn;EXPECT(script(cap_script));
    reset_fixture(3);unity_version="2021.3.0f1";EXPECT(script(cap_script));EXPECT(script(cycle_script));unity_version="2022.3.29f1";
    reset_fixture(0);unity_version="2021.3.0f1";EXPECT(script("local c=mapbridge.scene_api();assert(not c.active and not c.activate);assert(not mapbridge.scene_activate(1))"));EXPECT(activate_calls==0);unity_version="2022.3.29f1";
    reset_fixture(5);native_vtable[2]=native_lookup;native_manager.vtable=native_vtable;
    g_native_scene=(MgNativeScene){.manager=native_manager_get,.lookup=native_lookup,.activate=native_activate,.vtable=native_vtable,.vtable_low=(uintptr_t)native_vtable,.vtable_high=(uintptr_t)(native_vtable+3)};
    EXPECT(script(cap_script));EXPECT(script("assert(mapbridge.scene_api().activation_backend=='engine/8c2')"));EXPECT(script(cycle_script));
    reset_fixture(0);EXPECT(script(cap_script));
    int queries=resolver_calls;EXPECT(script("for i=1,300 do assert(mapbridge.scene_active())end"));EXPECT(resolver_calls==queries);

    if(!failures){
        /* Exercise the scene API directly without importing a mod runtime. */
        reset_fixture(3);
        EXPECT(script(cap_script));
        EXPECT(script("local co=coroutine.create(function() "
                      "local b=mapbridge; assert(not b.scene_create('TestScene')); local h=assert(b.scene_create('UKMAP_TestScene')); "
                      "coroutine.yield(h); assert(b.scene_unload(h)) end); "
                      "local ok,h=coroutine.resume(co); assert(ok,h); assert(mapbridge.scene_loaded(h)); "
                      "assert(coroutine.resume(co)); assert(coroutine.status(co)=='dead'); "
                      "assert(not mapbridge.scene_loaded(h))"));
        EXPECT(script("local J=assert(io.open('test/fixtures/original_api_contract.json')):read('*a');for block,names in J:gmatch('\"([%w_]+)\"%s*:%s*%[(.-)%]')do local api=assert(_G[block]);for name in names:gmatch('\"([^\"]+)\"')do assert(type(api[name])=='function',block..'.'..name)end end;assert(il2cpp.version=='0.11.3'and mapbridge.version=='0.1.0-alpha3')"));
    }
    lua_close(g_L);fclose(g_log);if(failures){fprintf(stderr,"%d scene compatibility failures\n",failures);return 1;}
    puts("PASS coroutine scene lifecycle, public API contract, full/short icalls, stripped getter, managed fallback, late binding and scene lifecycle");return 0;
}
