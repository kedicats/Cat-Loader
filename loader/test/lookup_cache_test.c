/* Exercise the real lookup path; the managed API boundary is instrumented. */
#define main archived_bridge_main
#include "bridge_compat_test.c"
#undef main
static unsigned long method_walks,field_lookups,class_lookups;
static void *generic_method;
static int test_is_generic(void *m){return m==generic_method;}
static void *return_ten(void *o,void **a,void **e){(void)o;(void)a;*e=NULL;int n=10;return boxv(&C_I32,&n);}
static void *return_twenty(void *o,void **a,void **e){(void)o;(void)a;*e=NULL;int n=20;return boxv(&C_I32,&n);}
static int failures;
#define EXPECT(test) do{if(!(test)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#test);failures++;}}while(0)
static void *count_methods(void *k,void **it){method_walks++;return a_class_get_methods(k,it);}
static void *count_field(void *k,const char *n){field_lookups++;return a_class_get_field_from_name(k,n);}
static void *count_class(void *i,const char *ns,const char *n){class_lookups++;return a_class_from_name(i,ns,n);}
static void bind_fixture(void){
    setup_mock();MClass *all[]={&C_Obj,&C_Str,&C_F32,&C_I32,&C_Bool,&C_Mode,&C_Vec3,&C_Cam,&C_CamArr,&C_Byte,&C_ByteArr,&C_Time};memcpy(g_all,all,sizeof all);
#undef S
#define S(f) A.f=a_##f
    S(domain_get);S(domain_get_assemblies);S(assembly_get_image);S(image_get_name);S(image_get_class_count);S(image_get_class);
    S(class_from_name);S(class_get_name);S(class_get_namespace);S(class_get_methods);S(class_get_fields);S(class_get_parent);
    S(class_get_type);S(class_from_type);S(class_get_method_from_name);S(class_get_field_from_name);S(class_get_static_field_data);
    S(class_get_element_class);S(class_is_valuetype);S(class_is_enum);S(class_value_size);S(runtime_class_init);
    S(method_get_name);S(method_get_param_count);S(method_get_param);S(method_get_return_type);S(method_get_flags);S(method_is_generic);
    S(runtime_invoke);S(field_get_name);S(field_get_flags);S(field_get_type);S(field_get_offset);S(field_get_parent);
    S(type_get_type);S(type_is_byref);S(type_get_name);S(type_get_object);S(object_get_class);S(object_unbox);S(value_box);
    S(string_new);S(string_length);S(string_chars);S(array_length);S(array_object_header_size);S(gchandle_new);S(gchandle_free);
    S(gc_wbarrier_set_field);S(format_exception);S(free);S(thread_attach);S(object_new);S(array_new);S(field_static_get_value);
#undef S
    A.class_get_methods=count_methods;A.class_get_field_from_name=count_field;A.class_from_name=count_class;
    snprintf(g_dir,sizeof g_dir,"/tmp/ml_lookup_%ld",(long)getpid());mkdirs(g_dir);g_log=tmpfile();init_lua_once();assert(g_L);
}
static void correctness(void){
    lua_State *L=g_L;lua_settop(L,0);int any=0;
    static MMethod methods[3];static MClass klass;
    methods[0]=(MMethod){.methodPointer=(void*)1,.name="Pick",.nparams=1,.params={&T_str},.ret=&T_i32};
    methods[1]=(MMethod){.methodPointer=(void*)1,.name="Pick",.nparams=1,.params={&C_Obj.type},.ret=&T_i32};
    methods[2]=(MMethod){.methodPointer=(void*)1,.name="Pick",.nparams=1,.params={&T_i32},.ret=&T_i32,.flags=0x10};
    klass=(MClass){.name="Overloads",.ns="Test",.parent=&C_Cam,.methods=methods,.nm=3};
    push_obj(L,g_cam);EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[1]);
    lua_settop(L,0);lua_pushstring(L,"text");EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[0]);
    lua_settop(L,0);lua_pushnil(L);EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[0]);
    lua_settop(L,0);lua_pushinteger(L,4);EXPECT(find_method(L,&klass,"Pick",1,1,1,&any)==&methods[2]);
    lua_settop(L,0);lua_pushboolean(L,1);EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[0]); /* same fallback as uncached */
    EXPECT(find_field(&klass,"hp")==&F_cam[0]);EXPECT(find_field(&klass,"missing")==NULL);
    unsigned long fields=field_lookups,walks=method_walks;
    for(int i=0;i<200;i++){EXPECT(find_field(&klass,"hp")==&F_cam[0]);EXPECT(find_field(&klass,"missing")==NULL);find_method(L,&klass,"Pick",1,1,0,&any);}
    EXPECT(field_lookups-fields<=2);EXPECT(method_walks-walks<=1);
    EXPECT(find_class("Test.Cam")==&C_Cam);unsigned long classes=class_lookups;
    for(int i=0;i<200;i++)EXPECT(find_class("Test.Cam")==&C_Cam);
    EXPECT(class_lookups-classes<=1);
    EXPECT(find_class("Late.Arrival")==NULL);
    static MClass late={.ns="Late",.name="Arrival"};g_all[11]=&late;
    EXPECT(find_class("Late.Arrival")==&late);g_all[11]=&C_Time;
    for(int i=0;i<10000;i++){char key[50];snprintf(key,sizeof key,"missing_%d",i);EXPECT(find_field(&klass,key)==NULL);}
    EXPECT(find_field(&klass,"hp")==&F_cam[0]);
    char one[240],two[240];memset(one,'x',239);one[239]=0;memcpy(two,one,sizeof one);two[238]='y';
    static MField long_fields[2];static MClass long_class;
    long_fields[0]=(MField){.name=one,.type=&T_i32};long_fields[1]=(MField){.name=two,.type=&T_i32};long_class=(MClass){.name="LongNames",.fields=long_fields,.nf=2};
    EXPECT(find_field(&long_class,one)==&long_fields[0]);EXPECT(find_field(&long_class,two)==&long_fields[1]);
    /* A large overload family must bypass the cache, never drop the last match. */
    static MMethod many[19];static MClass large;
    for(int i=0;i<19;i++)many[i]=(MMethod){.methodPointer=(void*)1,.name="Many",.nparams=1,.params={i==18?&C_Obj.type:&T_str},.ret=&T_i32};
    large=(MClass){.name="Large",.methods=many,.nm=19};lua_settop(L,0);push_obj(L,g_cam);
    for(int i=0;i<3;i++)EXPECT(find_method(L,&large,"Many",1,1,0,&any)==&many[18]);
    /* Generic definitions are excluded on cold and warm resolution. */
    A.method_is_generic=test_is_generic;generic_method=&methods[0];ml_cache_start();
    lua_settop(L,0);lua_pushstring(L,"s");EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[1]);
    EXPECT(find_method(L,&klass,"Pick",1,1,0,&any)==&methods[1]);generic_method=NULL;A.method_is_generic=a_method_is_generic;ml_cache_start();
    /* Native code/invokers may change after a hook is installed: retain only
     * MethodInfo, and read current code availability on every invocation. */
    static MMethod hot;static MClass hot_class;
    hot=(MMethod){.methodPointer=(void*)1,.name="Hot",.ret=&T_i32,.fn=return_ten};
    hot_class=(MClass){.name="HotClass",.methods=&hot,.nm=1};((Hdr*)g_cam)->klass=&hot_class;
    push_obj(L,g_cam);lua_setglobal(L,"LIVE");EXPECT(luaL_dostring(L,"assert(LIVE:Hot()==10)")==LUA_OK);
    hot.methodPointer=(void*)2;hot.fn=return_twenty;EXPECT(luaL_dostring(L,"assert(LIVE:Hot()==20)")==LUA_OK);
    hot.methodPointer=NULL;EXPECT(luaL_dostring(L,"local ok,e=pcall(function()LIVE:Hot()end);assert(not ok and e:find('stripped',1,true))")==LUA_OK);
    static MType ref_i32={.t=T_I4,.k=&C_I32,.byref=1};static MMethod ref_method;static MClass ref_class;
    ref_method=(MMethod){.methodPointer=(void*)1,.name="Ref",.nparams=1,.params={&ref_i32},.ret=&T_void};
    ref_class=(MClass){.name="RefClass",.methods=&ref_method,.nm=1};((Hdr*)g_cam)->klass=&ref_class;
    push_obj(L,g_cam);lua_setglobal(L,"LIVE_REF");
    EXPECT(luaL_dostring(L,"for i=1,2 do local ok,e=pcall(function()LIVE_REF:Ref(1)end);assert(not ok and e:find('ref/out',1,true))end")==LUA_OK);
    ((Hdr*)g_cam)->klass=&C_Cam;
    /* Force two positive fields into one direct-mapped slot. Metadata pointer
     * identity and the complete key must survive alternating collisions. */
    static char collision_name[50];static MField collision_fields[2];static MClass collision_class;
    unsigned slot=(unsigned)(ml_key(&collision_class,"alpha")&(ML_FIELD_CACHE_SIZE-1));
    for(int i=0;;i++){snprintf(collision_name,sizeof collision_name,"beta_%d",i);if((ml_key(&collision_class,collision_name)&(ML_FIELD_CACHE_SIZE-1))==slot)break;}
    collision_fields[0]=(MField){.name="alpha",.type=&T_i32};collision_fields[1]=(MField){.name=collision_name,.type=&T_i32};
    collision_class=(MClass){.name="Collisions",.fields=collision_fields,.nf=2};
    for(int i=0;i<100;i++){EXPECT(find_field(&collision_class,"alpha")==&collision_fields[0]);EXPECT(find_field(&collision_class,collision_name)==&collision_fields[1]);}
    unsigned long before_churn=method_walks;
    for(int i=0;i<500;i++){
        char field[64];snprintf(field,sizeof field,"get_absent_%d",i);
        EXPECT(try_getter(L,&klass,field+4,g_cam,0)==-1);
    }
    EXPECT(method_walks-before_churn<500);
    EXPECT(try_getter(L,&klass,"fieldOfView",g_cam,0)==1);lua_pop(L,1);
    EXPECT(sizeof ml_getters+sizeof ml_methods+sizeof ml_fields+sizeof ml_classes<=2*1024*1024);
    lua_settop(L,0);
}
static void *worker_lookup(void *unused){(void)unused;for(int i=0;i<200;i++)EXPECT(find_field(&C_Cam,"hp")==&F_cam[0]);return NULL;}
#ifndef ML_LOOKUP_TEST_EMBED
int main(void){
    bind_fixture();correctness();unsigned long before=field_lookups;pthread_t worker;pthread_create(&worker,NULL,worker_lookup,NULL);pthread_join(worker,NULL);
    EXPECT(field_lookups-before==200);lua_close(g_L);g_L=NULL;if(g_log)fclose(g_log);
    if(failures){fprintf(stderr,"%d lookup regressions\n",failures);return 1;}
    puts("PASS bounded lookup reuse, full overload order/argument changes, inheritance, late class, churn, long names and worker bypass");return 0;
}
#endif
