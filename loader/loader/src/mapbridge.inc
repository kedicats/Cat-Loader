/* Included after the existing loader's hook implementation. Additive UKMap API. */
#include <limits.h>
#include <math.h>
#include "ukmap_core.h"
static int g_maps_guard_active;
static unsigned long g_maps_guard_blocks;
static int mapguard_active(void){return __atomic_load_n(&g_maps_guard_active,__ATOMIC_RELAXED);}
static int mapguard_intercept(Hook*h,HkRegs*r){
    if(!mapguard_active()||!h->maps_guard)return 0;
    memset(r->rx,0,sizeof r->rx);memset(r->rd,0,sizeof r->rd);
    __atomic_add_fetch(&g_maps_guard_blocks,1,__ATOMIC_RELAXED);return 1;
}
static int mg_error(lua_State*L,const char*e){lua_pushnil(L);lua_pushstring(L,e);return 2;}
static int mg_main(void){return g_main_th_set&&pthread_equal(pthread_self(),g_main_th);}
static int mg_path(const char*relative,char*absolute,size_t cap){
    if(!uk_safe_path(relative,0)||(strncmp(relative,"maps/",5)&&strncmp(relative,"map_imports/",12)))return 0;
    char path[1600],root[1200],actual[1600];
    if(snprintf(path,sizeof path,"%s/%s",g_dir,relative)>=(int)sizeof path)return 0;
    if(!realpath(g_dir,root)||!realpath(path,actual))return 0;
    size_t n=strlen(root);if(strncmp(actual,root,n)||actual[n]!='/'||strlen(actual)>=cap)return 0;
    snprintf(absolute,cap,"%s",actual);return 1;
}
static void*mg_method(void*k,const char*name,const char*signature,int argc){
    for(;k;k=A.class_get_parent(k)){
        void*it=NULL,*m;while((m=A.class_get_methods(k,&it))){
            if(strcmp(A.method_get_name(m),name)||(int)A.method_get_param_count(m)!=argc||A.method_is_generic(m))continue;
            char sig[1000];hk_sig(m,sig,sizeof sig);if(!strcmp(sig,signature)&&*(void**)m)return m;
        }
    }return NULL;
}
static int mg_invoke(void*m,void*obj,void**args,void**ret,char*error,size_t cap){
    if(!m)return snprintf(error,cap,"required compiled method missing"),0;
    void*exc=NULL;void*r=A.runtime_invoke(m,obj,args,&exc);
    if(exc){A.format_exception(exc,error,(int)cap);return 0;}if(ret)*ret=r;return 1;
}
static int l_mg_mesh(lua_State*L){
    if(!mg_main())return mg_error(L,"mesh creation requires Unity main thread");
    char path[1600],error[600];if(!mg_path(luaL_checkstring(L,1),path,sizeof path))return mg_error(L,"mesh path is outside map data");
    FILE*f=fopen(path,"rb");if(!f)return mg_error(L,"cannot open mesh");fseek(f,0,SEEK_END);long length=ftell(f);rewind(f);
    if(length<=0||(unsigned long)length>UKMAP_MAX_FILE){fclose(f);return mg_error(L,"mesh file budget");}
    unsigned char*bytes=malloc((size_t)length);if(!bytes){fclose(f);return mg_error(L,"mesh allocation");}
    size_t n=fread(bytes,1,(size_t)length,f);fclose(f);UkMeshView v;
    if(n!=(size_t)length||!uk_mesh_validate(bytes,n,&v,error,sizeof error)){free(bytes);return mg_error(L,n!=(size_t)length?"incomplete mesh read":error);}
    void*mk=find_class("UnityEngine.Mesh"),*vk=find_class("UnityEngine.Vector3"),*uk=find_class("UnityEngine.Vector2"),*ik=find_class("System.Int32");
    uint32_t align=0;
    if(!mk||!vk||!uk||!ik||A.class_value_size(vk,&align)!=12||A.class_value_size(uk,&align)!=8||A.class_value_size(ik,&align)!=4){free(bytes);return mg_error(L,"mesh native array layout unavailable");}
    void*ctor=mg_method(mk,".ctor","",0),*sv=mg_method(mk,"set_vertices","UnityEngine.Vector3[]",1),*sn=mg_method(mk,"set_normals","UnityEngine.Vector3[]",1),*su=mg_method(mk,"set_uv","UnityEngine.Vector2[]",1),*ss=mg_method(mk,"set_subMeshCount","System.Int32",1),*st=mg_method(mk,"SetTriangles","System.Int32[],System.Int32",2),*bounds=mg_method(mk,"RecalculateBounds","",0);
    void*fmt=mg_method(mk,"set_indexFormat","UnityEngine.Rendering.IndexFormat",1);
    if(!ctor||!sv||!sn||!su||!ss||!st||!bounds||(v.vertices>65535&&!fmt)){free(bytes);return mg_error(L,"required non-generic Mesh API stripped/missing");}
    void*mesh=A.object_new(mk);uint32_t mh=mesh?A.gchandle_new(mesh,0):0;
    void*arrays[4]={NULL,NULL,NULL,NULL};uint32_t handles[4]={0,0,0,0};int ok=0;uint32_t header=A.array_object_header_size();
    if(!mesh){snprintf(error,sizeof error,"Mesh allocation failed");goto done;}
    if(!mg_invoke(ctor,mesh,NULL,NULL,error,sizeof error))goto done;
    for(int i=0;i<3;i++){arrays[i]=A.array_new(i==2?uk:vk,v.vertices);if(!arrays[i]){snprintf(error,sizeof error,"vertex array allocation");goto done;}handles[i]=A.gchandle_new(arrays[i],0);}
    for(uint32_t i=0;i<v.vertices;i++){
        memcpy((char*)arrays[0]+header+12ull*i,v.attributes+32ull*i,12);
        memcpy((char*)arrays[1]+header+12ull*i,v.attributes+32ull*i+12,12);
        memcpy((char*)arrays[2]+header+8ull*i,v.attributes+32ull*i+24,8);
    }
    void*args[2];int32_t value;
    if(v.vertices>65535){value=1;args[0]=&value;if(!mg_invoke(fmt,mesh,args,NULL,error,sizeof error))goto done;}
    for(int i=0;i<3;i++){args[0]=arrays[i];if(!mg_invoke(i==0?sv:i==1?sn:su,mesh,args,NULL,error,sizeof error))goto done;}
    value=(int32_t)v.submeshes;args[0]=&value;if(!mg_invoke(ss,mesh,args,NULL,error,sizeof error))goto done;
    for(uint32_t i=0;i<v.submeshes;i++){
        uint32_t start=uk_u32(v.spans+i*8),count=uk_u32(v.spans+i*8+4);
        arrays[3]=A.array_new(ik,count);if(!arrays[3]){snprintf(error,sizeof error,"index array allocation");goto done;}handles[3]=A.gchandle_new(arrays[3],0);
        memcpy((char*)arrays[3]+header,v.index_data+4ull*start,4ull*count);value=(int32_t)i;args[0]=arrays[3];args[1]=&value;
        if(!mg_invoke(st,mesh,args,NULL,error,sizeof error))goto done;
        A.gchandle_free(handles[3]);handles[3]=0;arrays[3]=NULL;
    }
    if(!mg_invoke(bounds,mesh,NULL,NULL,error,sizeof error))goto done;
    push_obj(L,mesh);ok=1;
done:
    for(int i=0;i<4;i++)if(handles[i])A.gchandle_free(handles[i]);
    if(!ok&&mesh){void*destroy=mg_method(find_class("UnityEngine.Object"),"Destroy","UnityEngine.Object",1);void*a[1]={mesh};char ignored[128];if(destroy)mg_invoke(destroy,NULL,a,NULL,ignored,sizeof ignored);}
    if(mh)A.gchandle_free(mh);
    free(bytes);return ok?1:mg_error(L,error);
}
/* A typed object[] construction is needed for Renderer.sharedMaterials. The
 * write barrier is used; an arbitrary numeric address is never accepted. */
static int l_mg_array(lua_State*L){
    if(!mg_main())return mg_error(L,"array creation requires Unity main thread");
    LCls*c=luaL_checkudata(L,1,MT_CLS);luaL_checktype(L,2,LUA_TTABLE);
    if(A.class_is_valuetype(c->klass))return mg_error(L,"reference arrays only");
    size_t n=lua_rawlen(L,2);if(n>16384)return mg_error(L,"reference array budget");
    void*arr=A.array_new(c->klass,n);if(!arr)return mg_error(L,"reference array allocation");push_obj(L,arr);
    void**data=(void**)((char*)arr+A.array_object_header_size());
    for(size_t i=0;i<n;i++){
        lua_rawgeti(L,2,(lua_Integer)i+1);LObj*o=luaL_testudata(L,-1,MT_OBJ);void*obj=o?o->obj:NULL;
        if(!obj&&!lua_isnil(L,-1))return luaL_error(L,"reference array: object expected");
        if(obj){int matches=0;for(void*k=A.object_get_class(obj);k;k=A.class_get_parent(k))if(k==c->klass){matches=1;break;}if(!matches)return luaL_error(L,"reference array: incompatible element type");}
        A.gc_wbarrier_set_field(arr,&data[i],obj);lua_pop(L,1);
    }return 1;
}
static int l_mg_hash(lua_State*L){char path[1600],hash[65],error[256];if(!mg_path(luaL_checkstring(L,1),path,sizeof path))return mg_error(L,"hash path outside map data");if(!uk_sha256_file(path,hash,error,sizeof error))return mg_error(L,error);lua_pushstring(L,hash);return 1;}
static void mg_vec(lua_State*L,int idx,float out[3]){
    luaL_checktype(L,idx,LUA_TTABLE);const char*keys[]={"x","y","z"};
    for(int i=0;i<3;i++){lua_getfield(L,idx,keys[i]);out[i]=(float)luaL_checknumber(L,-1);lua_pop(L,1);if(!isfinite(out[i])||fabsf(out[i])>1000000.f)luaL_error(L,"invalid ray vector");}
}
static int l_mg_raycast(lua_State*L){
    if(!mg_main())return mg_error(L,"raycast requires Unity main thread");
    float start[3],direction[3];mg_vec(L,1,start);mg_vec(L,2,direction);float distance=(float)luaL_checknumber(L,3);int32_t mask=(int32_t)luaL_checkinteger(L,4),triggers=1;
    if(!isfinite(distance)||distance<=0||distance>10000)return mg_error(L,"ray distance budget");
    void*hk=find_class("UnityEngine.RaycastHit");uint32_t align=0;int size=hk?A.class_value_size(hk,&align):0;
    void*m=mg_method(find_class("UnityEngine.Physics"),"Raycast","UnityEngine.Vector3,UnityEngine.Vector3,UnityEngine.RaycastHit&,System.Single,System.Int32,UnityEngine.QueryTriggerInteraction",6);
    if(!m||size<=0||size>512)return mg_error(L,"compiled Physics.Raycast(out RaycastHit) unavailable");
    union{uint64_t align[64];unsigned char bytes[512];}hit;memset(&hit,0,sizeof hit);void*args[]={start,direction,hit.bytes,&distance,&mask,&triggers};void*ret=NULL;char error[600];
    if(!mg_invoke(m,NULL,args,&ret,error,sizeof error))return mg_error(L,error);
    if(!ret||!*(uint8_t*)A.object_unbox(ret)){lua_pushboolean(L,0);return 1;}
    void*box=A.value_box(hk,hit.bytes);if(!box)return mg_error(L,"RaycastHit boxing failed");uint32_t handle=A.gchandle_new(box,0);
    void*field=A.class_get_field_from_name(hk,"m_Point");size_t header=(char*)A.object_unbox(box)-(char*)box;size_t offset=field?A.field_get_offset(field):0;
    if(!field||offset<header||offset-header+12>(size_t)size){A.gchandle_free(handle);return mg_error(L,"RaycastHit point layout unavailable");}
    float*p=(float*)((char*)box+offset);lua_createtable(L,0,3);for(int i=0;i<3;i++){lua_pushnumber(L,p[i]);lua_setfield(L,-2,(const char*[]){"x","y","z"}[i]);}A.gchandle_free(handle);return 1;
}
static int l_mg_list(lua_State*L){
    const char*sub=luaL_checkstring(L,1);if(strcmp(sub,"maps")&&strcmp(sub,"map_imports"))return mg_error(L,"only maps and map_imports may be listed");
    char path[1600];snprintf(path,sizeof path,"%s/%s",g_dir,sub);mkdir(path,0700);DIR*d=opendir(path);lua_newtable(L);if(!d)return 1;
    struct dirent*entry;int i=0;while((entry=readdir(d))&&i<8192){if(entry->d_name[0]=='.'||!uk_safe_path(entry->d_name,0))continue;
        char target[1900];snprintf(target,sizeof target,"%s/%s",path,entry->d_name);struct stat st;if(lstat(target,&st)||(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode)))continue;
        lua_createtable(L,0,3);lua_pushstring(L,entry->d_name);lua_setfield(L,-2,"name");lua_pushboolean(L,S_ISDIR(st.st_mode));lua_setfield(L,-2,"directory");lua_pushinteger(L,st.st_size);lua_setfield(L,-2,"bytes");lua_rawseti(L,-2,++i);
    }closedir(d);return 1;
}
typedef struct{pthread_mutex_t lock;pthread_t thread;int state,serial,ok,owner;char source[1600],root[1200],destination[128],error[512];}MgImport;
static MgImport g_mg_import={.lock=PTHREAD_MUTEX_INITIALIZER};
/* A finished job never needs to join the Unity thread. Keep the staging
 * buffers reserved until the importer has actually stopped using them. */
static void mg_release_owner(int owner){
    MgImport *j=&g_mg_import;
    pthread_mutex_lock(&j->lock);
    if(j->owner==owner){
        if(j->state==1)j->state=3; /* finish without publishing */
        else if(j->state==2)j->state=0;
    }
    pthread_mutex_unlock(&j->lock);
}
static void*mg_import_worker(void*unused){
    (void)unused;
    MgImport*j=&g_mg_import;
    int ok=uk_import_archive(j->source,j->root,j->destination,sizeof j->destination,j->error,sizeof j->error);
    pthread_mutex_lock(&j->lock);
    j->ok=ok;
    j->state=j->state==3?0:2;
    pthread_mutex_unlock(&j->lock);
    return NULL;
}
static int l_mg_import_start(lua_State*L){
    const char*relative=luaL_checkstring(L,1);char source[1600];if(strncmp(relative,"map_imports/",12)||!mg_path(relative,source,sizeof source))return mg_error(L,"put the .ukmap file in ModLoader/map_imports");
    const char*ext=strrchr(relative,'.');if(!ext||strcmp(ext,".ukmap"))return mg_error(L,"expected .ukmap archive");
    MgImport*j=&g_mg_import;pthread_mutex_lock(&j->lock);if(j->state){pthread_mutex_unlock(&j->lock);return mg_error(L,"an import is already pending; poll its result");}
    snprintf(j->source,sizeof j->source,"%s",source);snprintf(j->root,sizeof j->root,"%s/maps",g_dir);mkdir(j->root,0700);j->error[0]=j->destination[0]=0;j->state=1;j->owner=g_scope.id;j->serial=j->serial==INT_MAX?1:j->serial+1;
    int code=pthread_create(&j->thread,NULL,mg_import_worker,NULL);int id=j->serial;if(code)j->state=0;else pthread_detach(j->thread);pthread_mutex_unlock(&j->lock);
    if(code)return mg_error(L,"cannot start import worker");
    lua_pushinteger(L,id);return 1;
}
static int l_mg_import_poll(lua_State*L){
    int id=(int)luaL_checkinteger(L,1);MgImport*j=&g_mg_import;pthread_mutex_lock(&j->lock);
    if(id!=j->serial||!j->state||j->owner!=g_scope.id||j->state==3){pthread_mutex_unlock(&j->lock);return mg_error(L,"unknown import job");}
    if(j->state==1){pthread_mutex_unlock(&j->lock);lua_pushliteral(L,"running");return 1;}
    int ok=j->ok;
    char result[sizeof j->error];
    size_t size=ok?sizeof j->destination:sizeof j->error;
    memcpy(result,ok?j->destination:j->error,size);
    result[size-1]=0;
    j->state=0;
    pthread_mutex_unlock(&j->lock);
    lua_pushstring(L,ok?"done":"error");lua_pushstring(L,result);return 2;
}
static int mg_guard_hook(const char*class_name,const char*method,int argc,int required,char*error,size_t cap){
    void*k=find_class(class_name);void*m=k?A.class_get_method_from_name(k,method,argc):NULL;
    if(!m||!*(void**)m){if(!required)return 1;snprintf(error,cap,"score guard missing: %s.%s",class_name,method);return 0;}
    void*code=*(void**)m;
    for(int i=0;i<g_nhk;i++)if(g_hk[i].mi==m||g_hk[i].code==code){g_hk[i].maps_guard=1;return 1;}
    if(g_nhk>=HK_MAX){snprintf(error,cap,"no native hook slot for score guard");return 0;}
    Hook*h=&g_hk[g_nhk];memset(h,0,sizeof*h);h->mi=m;h->code=code;h->nparam=(int)A.method_get_param_count(m);
    uint32_t flags=0;h->is_static=(A.method_get_flags(m,&flags)&0x10)!=0;snprintf(h->name,sizeof h->name,"%s.%s",class_name,method);
    const char*why=hk_classify(h,m);if(why){snprintf(error,cap,"guard ABI: %s",why);return 0;}
    if(hk_install(code,(unsigned)g_nhk,&h->orig,error,cap))return 0;
    h->used=1;h->maps_guard=1;g_nhk++;return 1;
}
static int l_mg_guard_begin(lua_State*L){
    if(!mg_main())return mg_error(L,"score guard requires main thread");
    char e[600];
    static const struct{const char*c,*m;int n,required;}methods[]={
        {"GameProgressSaver","SaveProgress",1,1},{"GameProgressSaver","SaveRank",0,1},
        {"GameProgressSaver","SetBestCyber",1,0},{"GameProgressSaver","SecretFound",1,0},
        {"GameProgressSaver","ChallengeComplete",0,0},{"GameProgressSaver","AddMoney",1,0},
        {"GameProgressSaver","AddGear",1,0},{"GameProgressSaver","SetBestiary",2,0},
        {"LeaderboardController","SubmitLevelScore",7,0},{"LeaderboardController","SubmitCyberGrindScore",5,0},
        {"FinalCyberRank","NewBest",0,0}};
    for(size_t i=0;i<sizeof methods/sizeof methods[0];i++)if(!mg_guard_hook(methods[i].c,methods[i].m,methods[i].n,methods[i].required,e,sizeof e))return mg_error(L,e);
    __atomic_store_n(&g_maps_guard_active,1,__ATOMIC_RELAXED);lua_pushboolean(L,1);return 1;
}
static int l_mg_guard_end(lua_State*L){if(!mg_main())return mg_error(L,"score guard requires main thread");__atomic_store_n(&g_maps_guard_active,0,__ATOMIC_RELAXED);lua_pushboolean(L,1);return 1;}
static int l_mg_info(lua_State*L){
    lua_createtable(L,0,8);lua_pushinteger(L,1);lua_setfield(L,-2,"api");lua_pushboolean(L,mapguard_active());lua_setfield(L,-2,"guard_active");lua_pushinteger(L,__atomic_load_n(&g_maps_guard_blocks,__ATOMIC_RELAXED));lua_setfield(L,-2,"guard_blocks");
    static const struct{const char*c,*m,*sig;int n;}caps[]={
        {"UnityEngine.Mesh","set_vertices","UnityEngine.Vector3[]",1},
        {"UnityEngine.Mesh","SetTriangles","System.Int32[],System.Int32",2},
        {"UnityEngine.MeshCollider","set_sharedMesh","UnityEngine.Mesh",1},
        {"UnityEngine.Physics","SyncTransforms","",0},
        {"NewMovement","UpdateCachedTransformData","",0},
        {"UnityEngine.AudioClip","Create","System.String,System.Int32,System.Int32,System.Int32,System.Boolean",5},
        {"UnityEngine.AudioClip","SetData","System.Single[],System.Int32",2},
        {"SandboxNavmesh","Rebake","",0}};
    lua_newtable(L);for(size_t i=0;i<sizeof caps/sizeof caps[0];i++){lua_pushboolean(L,mg_method(find_class(caps[i].c),caps[i].m,caps[i].sig,caps[i].n)!=NULL);char name[256];snprintf(name,sizeof name,"%s.%s",caps[i].c,caps[i].m);lua_setfield(L,-2,name);}lua_setfield(L,-2,"declared_compiled_methods");return 1;
}
#include "scenebridge.inc"
static const luaL_Reg mapbridge_lib[]={
    {"scene_api",l_mg_scene_info},{"scene_active",l_mg_scene_active},{"scene_create",l_mg_scene_create},
    {"scene_activate",l_mg_scene_activate},{"scene_of",l_mg_scene_of},{"scene_move",l_mg_scene_move},
    {"scene_roots",l_mg_scene_roots},{"scene_unload",l_mg_scene_unload},{"type_name",l_mg_type_name},
    {"scene_loaded",l_mg_scene_loaded},
    {"mesh_load",l_mg_mesh},{"reference_array",l_mg_array},{"sha256_file",l_mg_hash},{"raycast",l_mg_raycast},{"list",l_mg_list},
    {"import_start",l_mg_import_start},{"import_poll",l_mg_import_poll},
    {"guard_begin",l_mg_guard_begin},{"guard_end",l_mg_guard_end},{"info",l_mg_info},{NULL,NULL}};
static void register_mapbridge(lua_State*L){luaL_newlib(L,mapbridge_lib);lua_pushliteral(L,"0.1.0-alpha3");lua_setfield(L,-2,"version");lua_setglobal(L,"mapbridge");}
