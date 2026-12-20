/* Unity 2022 scene primitives. No C# code injection or local physics scene.
 * Native injected signatures checked against UnityCsReference/2022.3.
 * Managed wrappers are preferred, then IL2CPP's registered engine icalls.
 * Unknown APIs fail before detaching or hiding a bootstrap world. */
#include "scenecompat.inc"
typedef struct {
    void *active,*create,*create1,*activate,*move,*unload,*of,*name,*loaded;
    void *find_all,*get_transform,*get_parent;
    void *scene_class,*params_class,*go_class;
    int prepared;
} MgSceneMethods;
static MgSceneMethods g_scene_methods;
static int g_scene_icall_profile;
typedef struct { int32_t handle;char name[160]; } MgOwnedScene;
static MgOwnedScene g_owned_scenes[16];
enum {MSC_ACTIVE,MSC_CREATE,MSC_ACTIVATE,MSC_MOVE,MSC_OF,MSC_UNLOAD,MSC_LOADED,MSC_NAME,MSC_TRANSFORM,MSC_PARENT,MSC_COUNT};
static const struct {const char *full,*short_name;} mg_scene_names[MSC_COUNT]={
 {"UnityEngine.SceneManagement.SceneManager::GetActiveScene_Injected(UnityEngine.SceneManagement.Scene&)","UnityEngine.SceneManagement.SceneManager::GetActiveScene_Injected"},
 {"UnityEngine.SceneManagement.SceneManager::CreateScene_Injected(System.String,UnityEngine.SceneManagement.CreateSceneParameters&,UnityEngine.SceneManagement.Scene&)","UnityEngine.SceneManagement.SceneManager::CreateScene_Injected"},
 {"UnityEngine.SceneManagement.SceneManager::SetActiveScene_Injected(UnityEngine.SceneManagement.Scene&)","UnityEngine.SceneManagement.SceneManager::SetActiveScene_Injected"},
 {"UnityEngine.SceneManagement.SceneManager::MoveGameObjectToScene_Injected(UnityEngine.GameObject,UnityEngine.SceneManagement.Scene&)","UnityEngine.SceneManagement.SceneManager::MoveGameObjectToScene_Injected"},
 {"UnityEngine.GameObject::get_scene_Injected(UnityEngine.SceneManagement.Scene&)","UnityEngine.GameObject::get_scene_Injected"},
 {"UnityEngine.SceneManagement.SceneManager::UnloadSceneAsyncInternal_Injected(UnityEngine.SceneManagement.Scene&,UnityEngine.SceneManagement.UnloadSceneOptions)","UnityEngine.SceneManagement.SceneManager::UnloadSceneAsyncInternal_Injected"},
 {"UnityEngine.SceneManagement.Scene::GetIsLoadedInternal(System.Int32)","UnityEngine.SceneManagement.Scene::GetIsLoadedInternal"},
 {"UnityEngine.SceneManagement.Scene::GetNameInternal(System.Int32)","UnityEngine.SceneManagement.Scene::GetNameInternal"},
 {"UnityEngine.GameObject::get_transform()","UnityEngine.GameObject::get_transform"},
 {"UnityEngine.Transform::get_parent()","UnityEngine.Transform::get_parent"}};
static void *g_scene_calls[MSC_COUNT];
static unsigned char g_scene_call_form[MSC_COUNT];
static char g_scene_unity_version[64],g_scene_last_backend[32];
static void *mg_resolve_pair(const char *full,const char *short_name,unsigned char *form){
    if(form)*form=0;
    if(!A.resolve_icall)return NULL;
    void *p=A.resolve_icall(full);if(p){if(form)*form=1;return p;}
    p=short_name?A.resolve_icall(short_name):NULL;if(p&&form)*form=2;return p;
}
static void *mg_scene_call(int which){return g_scene_calls[which];}
static int mg_scene_version_value(void *r){
    void *str=find_class("System.String");
    if(!r||!str||A.object_get_class(r)!=str)return 0;
    int32_t n=A.string_length(r);if(n<7||n>63)return 0;
    const uint16_t *c=A.string_chars(r);for(int i=0;i<n;i++){if(c[i]<32||c[i]>126)return 0;g_scene_unity_version[i]=(char)c[i];}
    g_scene_unity_version[n]=0;return !strncmp(g_scene_unity_version,"2022.3.",7);
}
static void mg_scene_methods(void){
    MgSceneMethods*s=&g_scene_methods;
    /* IL2CPP engine methods are fixed once startup assemblies are ready. The
     * per-frame active-scene check must not rescan every class/method. */
    if(s->prepared)return;
    /* The version wrapper can itself be stripped. Its stable string icall
     * is safe to query before selecting version-specific injected ABIs. */
    g_scene_unity_version[0]=0;g_scene_icall_profile=0;
    void *vm=mg_method(find_class("UnityEngine.Application"),"get_unityVersion","",0),*vr=NULL;char ve[256]={0};
    if(vm&&mg_invoke(vm,NULL,NULL,&vr,ve,sizeof ve))g_scene_icall_profile=mg_scene_version_value(vr);
    if(!vr){
        void *(*get_version)(void)=mg_resolve_pair("UnityEngine.Application::get_unityVersion()","UnityEngine.Application::get_unityVersion",NULL);
        if(get_version)g_scene_icall_profile=mg_scene_version_value(get_version());
    }
    memset(g_scene_calls,0,sizeof g_scene_calls);memset(g_scene_call_form,0,sizeof g_scene_call_form);
    if(g_scene_icall_profile)for(int i=0;i<MSC_COUNT;i++)g_scene_calls[i]=mg_resolve_pair(mg_scene_names[i].full,mg_scene_names[i].short_name,&g_scene_call_form[i]);
    void*k=find_class("UnityEngine.SceneManagement.SceneManager"),*v=find_class("UnityEngine.SceneManagement.Scene");
    s->scene_class=v;s->params_class=find_class("UnityEngine.SceneManagement.CreateSceneParameters");s->go_class=find_class("UnityEngine.GameObject");
    s->active=mg_method(k,"GetActiveScene","",0);
    s->create=mg_method(k,"CreateScene","System.String,UnityEngine.SceneManagement.CreateSceneParameters",2);
    s->create1=mg_method(k,"CreateScene","System.String",1);
    s->activate=mg_method(k,"SetActiveScene","UnityEngine.SceneManagement.Scene",1);
    s->move=mg_method(k,"MoveGameObjectToScene","UnityEngine.GameObject,UnityEngine.SceneManagement.Scene",2);
    s->unload=mg_method(k,"UnloadSceneAsync","UnityEngine.SceneManagement.Scene",1);
    s->of=mg_method(s->go_class,"get_scene","",0);
    s->name=mg_method(v,"GetNameInternal","System.Int32",1);
    s->loaded=mg_method(v,"GetIsLoadedInternal","System.Int32",1);
    s->find_all=mg_method(find_class("UnityEngine.Resources"),"FindObjectsOfTypeAll","System.Type",1);
    s->get_transform=mg_method(s->go_class,"get_transform","",0);
    s->get_parent=mg_method(find_class("UnityEngine.Transform"),"get_parent","",0);
    if(!s->activate&&!g_scene_calls[MSC_ACTIVATE]&&g_scene_icall_profile)mg_native_bind();
    s->prepared=1;
}
static int mg_scene_layout(char*e,size_t n){
    void*k=g_scene_methods.scene_class;uint32_t align=0;
    if(!k||A.class_value_size(k,&align)!=4)return snprintf(e,n,"Unity Scene handle layout is unavailable"),0;
    return 1;
}
static int mg_scene_params_layout(void){
    void*k=g_scene_methods.params_class;uint32_t align=0;
    return k?A.class_value_size(k,&align)==4:g_scene_icall_profile;
}
static int mg_scene_value(void*value,int32_t*out,char*e,size_t n){
    if(!value||A.object_get_class(value)!=g_scene_methods.scene_class)return snprintf(e,n,"Scene API returned an unexpected value"),0;
    memcpy(out,A.object_unbox(value),4);return *out!=0?1:(snprintf(e,n,"Scene handle is invalid"),0);
}
static int mg_scene_active(int32_t*out,char*e,size_t n){
    if(g_scene_methods.active){void*r=NULL;if(!mg_invoke(g_scene_methods.active,NULL,NULL,&r,e,n))return 0;return mg_scene_value(r,out,e,n);}
    void(*fn)(int32_t*)=mg_scene_call(MSC_ACTIVE);
    if(!fn)return snprintf(e,n,"GetActiveScene compiled wrapper/icall unavailable"),0;
    *out=0;fn(out);return *out!=0?1:(snprintf(e,n,"Active scene handle is invalid"),0);
}
static int mg_scene_of(void*go,int32_t*out,char*e,size_t n){
    if(g_scene_methods.of){void*r=NULL;if(!mg_invoke(g_scene_methods.of,go,NULL,&r,e,n))return 0;return mg_scene_value(r,out,e,n);}
    void(*fn)(void*,int32_t*)=mg_scene_call(MSC_OF);
    if(!fn)return snprintf(e,n,"GameObject.scene compiled wrapper/icall unavailable"),0;
    *out=0;fn(go,out);return 1;
}
static int mg_scene_loaded(int32_t handle){
    char e[256]={0};void*r=NULL;void*a[]={&handle};
    if(g_scene_methods.loaded)return mg_invoke(g_scene_methods.loaded,NULL,a,&r,e,sizeof e)&&r&&*(uint8_t*)A.object_unbox(r);
    uint8_t(*fn)(int32_t)=mg_scene_call(MSC_LOADED);
    return fn?fn(handle):0;
}
static void*mg_scene_name(int32_t handle){
    char e[256]={0};void*r=NULL;void*a[]={&handle};
    if(g_scene_methods.name){if(!mg_invoke(g_scene_methods.name,NULL,a,&r,e,sizeof e))return NULL;return r;}
    void*(*fn)(int32_t)=mg_scene_call(MSC_NAME);
    return fn?fn(handle):NULL;
}
static int mg_owned_scene(int32_t handle){for(int i=0;i<16;i++)if(g_owned_scenes[i].handle==handle)return i;return-1;}
static int mg_go_alive(void*go){
    if(!go||A.object_get_class(go)!=g_scene_methods.go_class)return 0;
    void*k=find_class("UnityEngine.Object");void*f=k?A.class_get_field_from_name(k,"m_CachedPtr"):NULL;
    if(!f)return 0;
    size_t offset=A.field_get_offset(f);
    if(offset<sizeof(void*)*2||offset>128)return 0;
    void*p=NULL;memcpy(&p,(char*)go+offset,sizeof p);return p!=NULL;
}
static int l_mg_scene_info(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    g_scene_methods.prepared=0;mg_scene_methods();char e[400]={0};
    int layout=mg_scene_layout(e,sizeof e);lua_newtable(L);lua_pushinteger(L,1);lua_setfield(L,-2,"api");
#define SC_CAP(key,expr) do{lua_pushboolean(L,layout&&(expr));lua_setfield(L,-2,key);}while(0)
    SC_CAP("active",g_scene_methods.active||mg_scene_call(MSC_ACTIVE));
    SC_CAP("create",g_scene_methods.create1||(mg_scene_params_layout()&&(g_scene_methods.create||mg_scene_call(MSC_CREATE))));
    SC_CAP("activate",g_scene_methods.activate||mg_scene_call(MSC_ACTIVATE)||mg_native_ready(&g_native_scene,NULL));
    SC_CAP("move",g_scene_methods.move||mg_scene_call(MSC_MOVE));
    SC_CAP("of",g_scene_methods.of||mg_scene_call(MSC_OF));
    SC_CAP("unload",g_scene_methods.unload||mg_scene_call(MSC_UNLOAD));
    SC_CAP("roots",g_scene_methods.find_all&&(g_scene_methods.get_transform||mg_scene_call(MSC_TRANSFORM))&&(g_scene_methods.get_parent||mg_scene_call(MSC_PARENT)));
    SC_CAP("loaded",g_scene_methods.loaded||mg_scene_call(MSC_LOADED));
#undef SC_CAP
    lua_pushboolean(L,g_scene_icall_profile);lua_setfield(L,-2,"unity_2022_3_icalls");
    const char *backend=g_scene_methods.activate?"managed":g_scene_calls[MSC_ACTIVATE]?(g_scene_call_form[MSC_ACTIVATE]==1?"icall/full":"icall/short"):mg_native_ready(&g_native_scene,NULL)?"engine/8c2":"unavailable";
    lua_pushstring(L,backend);lua_setfield(L,-2,"activation_backend");
    lua_pushstring(L,g_scene_unity_version);lua_setfield(L,-2,"unity_version");
    lua_pushstring(L,g_native_scene_id);lua_setfield(L,-2,"engine_build_id");
    if(strcmp(backend,g_scene_last_backend)){
        snprintf(g_scene_last_backend,sizeof g_scene_last_backend,"%s",backend);
        Lx_(ML_INFO,"loader","compat","Scene activation backend=%s; Unity=%s; engine=%s",backend,g_scene_unity_version[0]?g_scene_unity_version:"unknown",g_native_scene_id[0]?g_native_scene_id:"registered bindings");
    }
    return 1;
}
static int l_mg_scene_active(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();char e[400]={0};int32_t handle;
    if(!mg_scene_layout(e,sizeof e)||!mg_scene_active(&handle,e,sizeof e))return mg_error(L,e);
    lua_pushinteger(L,handle);void*name=mg_scene_name(handle);if(name)push_il2str(L,name);else lua_pushliteral(L,"");return 2;
}
static int l_mg_scene_create(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();char e[400]={0};
    const char*name=luaL_checkstring(L,1);size_t len=strlen(name);
    if(len<7||len>=160||strncmp(name,"UKMAP_",6))return mg_error(L,"scene name must begin UKMAP_ and fit 159 bytes");
    for(size_t i=0;i<len;i++)if(!((name[i]>='a'&&name[i]<='z')||(name[i]>='A'&&name[i]<='Z')||(name[i]>='0'&&name[i]<='9')||strchr("_.-",name[i])))return mg_error(L,"invalid custom scene name");
    if(!mg_scene_layout(e,sizeof e))return mg_error(L,e);
    if(!g_scene_methods.create1&&!mg_scene_params_layout())return mg_error(L,"CreateSceneParameters layout is unavailable");
    int slot=-1;
    for(int i=0;i<16;i++)if(!g_owned_scenes[i].handle||!mg_scene_loaded(g_owned_scenes[i].handle)){slot=i;break;}
    if(slot<0)return mg_error(L,"custom scene budget exhausted");
    void*str=A.string_new(name);if(!str)return mg_error(L,"scene name allocation failed");uint32_t sh=A.gchandle_new(str,0);int32_t handle=0,physics=0;int ok=0;
    if(g_scene_methods.create||g_scene_methods.create1){void*r=NULL;void*a[]={str,&physics};void*m=g_scene_methods.create&&mg_scene_params_layout()?g_scene_methods.create:g_scene_methods.create1;ok=mg_invoke(m,NULL,a,&r,e,sizeof e)&&mg_scene_value(r,&handle,e,sizeof e);}
    else{
        void(*fn)(void*,const int32_t*,int32_t*)=mg_scene_call(MSC_CREATE);
        if(fn){fn(str,&physics,&handle);ok=handle!=0;}else snprintf(e,sizeof e,"CreateScene compiled wrapper and engine icall unavailable");
    }
    if(sh)A.gchandle_free(sh);
    if(!ok)return mg_error(L,e[0]?e:"CreateScene returned invalid handle");
    g_owned_scenes[slot].handle=handle;snprintf(g_owned_scenes[slot].name,sizeof g_owned_scenes[slot].name,"%s",name);
    lua_pushinteger(L,handle);return 1;
}
static int l_mg_scene_activate(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();int32_t handle=(int32_t)luaL_checkinteger(L,1);char e[400]={0};
    if(!mg_scene_loaded(handle))return mg_error(L,"cannot activate an unloaded scene");
    int32_t previous=0;if(mg_scene_active(&previous,e,sizeof e)&&previous==handle){lua_pushboolean(L,1);return 1;}
    int ok=0;if(g_scene_methods.activate){void*r=NULL;void*a[]={&handle};if(!mg_invoke(g_scene_methods.activate,NULL,a,&r,e,sizeof e))return mg_error(L,e);ok=r&&*(uint8_t*)A.object_unbox(r);}
    else{uint8_t(*fn)(const int32_t*)=mg_scene_call(MSC_ACTIVATE);if(fn)ok=fn(&handle);else if(mg_native_ready(&g_native_scene,NULL))ok=mg_native_activate(&g_native_scene,handle);else return mg_error(L,"SetActiveScene compiled wrapper/icall/verified engine binding unavailable");}
    int32_t actual=0;if(ok&&(!mg_scene_active(&actual,e,sizeof e)||actual!=handle))return mg_error(L,"Engine did not activate the requested scene");
    lua_pushboolean(L,ok);return 1;
}
static int l_mg_scene_of(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();LObj*o=luaL_checkudata(L,1,MT_OBJ);char e[400]={0};int32_t handle=0;
    if(!mg_go_alive(o->obj)||!mg_scene_of(o->obj,&handle,e,sizeof e))return mg_error(L,"GameObject scene unavailable");
    lua_pushinteger(L,handle);return 1;
}
static int l_mg_scene_loaded(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();int32_t handle=(int32_t)luaL_checkinteger(L,1);lua_pushboolean(L,mg_scene_loaded(handle));return 1;
}
static int mg_scene_transform(void *go,void **out,char *e,size_t n){
    if(g_scene_methods.get_transform)return mg_invoke(g_scene_methods.get_transform,go,NULL,out,e,n);
    void*(*fn)(void*)=mg_scene_call(MSC_TRANSFORM);if(!fn)return snprintf(e,n,"GameObject.transform binding unavailable"),0;
    *out=fn(go);return 1;
}
static int mg_scene_parent(void *tr,void **out,char *e,size_t n){
    if(g_scene_methods.get_parent)return mg_invoke(g_scene_methods.get_parent,tr,NULL,out,e,n);
    void*(*fn)(void*)=mg_scene_call(MSC_PARENT);if(!fn)return snprintf(e,n,"Transform.parent binding unavailable"),0;
    *out=fn(tr);return 1;
}
static int l_mg_scene_move(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();LObj*o=luaL_checkudata(L,1,MT_OBJ);int32_t handle=(int32_t)luaL_checkinteger(L,2);char e[400]={0};
    if(!mg_go_alive(o->obj)||!mg_scene_loaded(handle))return mg_error(L,"scene move object/destination is not alive");
    void*tr=NULL,*parent=NULL;if(!mg_scene_transform(o->obj,&tr,e,sizeof e)||!tr||!mg_scene_parent(tr,&parent,e,sizeof e))return mg_error(L,e);
    if(parent)return mg_error(L,"MoveGameObjectToScene accepts root objects only");
    if(g_scene_methods.move){void*a[]={o->obj,&handle};if(!mg_invoke(g_scene_methods.move,NULL,a,NULL,e,sizeof e))return mg_error(L,e);}
    else{void(*fn)(void*,const int32_t*)=mg_scene_call(MSC_MOVE);if(!fn)return mg_error(L,"MoveGameObjectToScene compiled wrapper/icall unavailable");fn(o->obj,&handle);}
    int32_t actual=0;if(!mg_scene_of(o->obj,&actual,e,sizeof e)||actual!=handle)return mg_error(L,"GameObject did not move to requested scene");lua_pushboolean(L,1);return 1;
}
static int l_mg_scene_roots(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();int32_t handle=(int32_t)luaL_checkinteger(L,1);char e[400]={0};
    if(!mg_scene_loaded(handle)||!g_scene_methods.find_all||(!g_scene_methods.get_transform&&!mg_scene_call(MSC_TRANSFORM))||(!g_scene_methods.get_parent&&!mg_scene_call(MSC_PARENT)))return mg_error(L,"scene root enumeration APIs unavailable");
    void*k=g_scene_methods.go_class,*type=k?A.type_get_object(A.class_get_type(k)):NULL,*array=NULL;void*a[]={type};
    if(!type||!mg_invoke(g_scene_methods.find_all,NULL,a,&array,e,sizeof e)||!array)return mg_error(L,"scene object enumeration failed");
    uint32_t ah=A.gchandle_new(array,0);uint32_t count=A.array_length(array);if(count>131072){if(ah)A.gchandle_free(ah);return mg_error(L,"scene object enumeration budget");}
    lua_newtable(L);unsigned written=0;void**data=(void**)((char*)array+A.array_object_header_size());
    for(uint32_t i=0;i<count;i++)if(mg_go_alive(data[i])){
        int32_t scene=0;void*tr=NULL,*parent=NULL;
        if(!mg_scene_of(data[i],&scene,e,sizeof e)||scene!=handle)continue;
        if(!mg_scene_transform(data[i],&tr,e,sizeof e)||!tr||!mg_scene_parent(tr,&parent,e,sizeof e)||parent)continue;
        push_obj(L,data[i]);lua_rawseti(L,-2,++written);
    }
    if(ah)A.gchandle_free(ah);
    return 1;
}
static int l_mg_scene_unload(lua_State*L){
    if(!mg_main())return mg_error(L,"scene APIs require Unity main thread");
    mg_scene_methods();int32_t handle=(int32_t)luaL_checkinteger(L,1);int owned=mg_owned_scene(handle);char e[400]={0};
    if(owned<0)return mg_error(L,"only UKMap-created scenes may be unloaded");
    int32_t active=0;if(!mg_scene_active(&active,e,sizeof e))return mg_error(L,e);if(active==handle)return mg_error(L,"switch active scene before unloading custom scene");
    if(!mg_scene_loaded(handle)){g_owned_scenes[owned].handle=0;lua_pushboolean(L,1);return 1;}
    void*r=NULL;if(g_scene_methods.unload){void*a[]={&handle};if(!mg_invoke(g_scene_methods.unload,NULL,a,&r,e,sizeof e))return mg_error(L,e);}
    else{void*(*fn)(const int32_t*,int32_t)=mg_scene_call(MSC_UNLOAD);if(!fn)return mg_error(L,"UnloadSceneAsync compiled wrapper/icall unavailable");r=fn(&handle,0);}
    if(!r)return mg_error(L,"custom scene unload did not return an operation");
    g_owned_scenes[owned].handle=0;push_obj(L,r);return 1;
}
static int l_mg_type_name(lua_State*L){
    LObj*o=luaL_checkudata(L,1,MT_OBJ);void*k=A.object_get_class(o->obj);lua_pushfstring(L,"%s.%s",A.class_get_namespace(k),A.class_get_name(k));return 1;
}
