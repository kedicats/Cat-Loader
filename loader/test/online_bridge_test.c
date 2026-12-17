/* Real bridge code with the existing managed-runtime boundary fixture. */
#define main old_bridge_main
#include "bridge_compat_test.c"
#undef main

static MClass color_array;
static MClass int_array;
static MClass nullable_float;
static MType nullable_type;
static void *exact_hurt(void *self,void **args,void **exc){(void)self;(void)exc;volatile void *keep=args;return (void *)keep;}
static void *get_kinematic(void *self,void **args,void **exc){(void)args;(void)exc;return boxv(&C_Bool,(char *)self+16);}
static void *get_gravity(void *self,void **args,void **exc){(void)args;(void)exc;return boxv(&C_Bool,(char *)self+17);}
static void *set_kinematic(void *self,void **args,void **exc){(void)exc;memcpy((char *)self+16,args[0],1);return NULL;}
static void *set_gravity(void *self,void **args,void **exc){(void)exc;memcpy((char *)self+17,args[0],1);return NULL;}
static int test_lifetime(lua_State *L) {
    online_clear_owner(g_scope.id);lua_settop(L,0);
    MField field={.name="m_CachedPtr",.type=&T_ptr,.off=16};MClass klass={.ns="Test",.name="RetiredComponent",.fields=&field,.nf=1};
    void **objects=calloc(10000,sizeof(void *));assert(objects);
    for(int i=0;i<10000;i++) {
        void *object=objects[i]=newobj(&klass,24);*(uintptr_t *)((char *)object+16)=42;
        lua_settop(L,0);push_obj(L,object);lua_pushboolean(L,1);lua_pushboolean(L,1);assert(l_online_replica(L)==1);
        lua_settop(L,1);lua_pushinteger(L,2);lua_pushinteger(L,0);assert(l_online_source(L)==1);
        *(uintptr_t *)((char *)object+16)=0;
    }
    online_sweep(ONLINE_REPLICA_SLOTS);
    for(int i=0;i<ONLINE_REPLICA_SLOTS;i++) {
        assert(!online_replicas[i].object||online_replicas[i].object==ONLINE_TOMBSTONE);
        assert(!online_sources[i].object||online_sources[i].object==ONLINE_TOMBSTONE);
    }
    lua_settop(L,0);for(int i=0;i<10000;i++)free(objects[i]);free(objects);return 0;
}
static void *optional_float(void *self,void **args,void **exc) {
    (void)self;(void)exc;float value=-1;
    if(*(uint8_t *)args[0])memcpy(&value,(char *)args[0]+4,sizeof value);
    return boxv(&C_F32,&value);
}
static int test_nullable_hook(lua_State *L) {
    HkArg a;int ni=1,nf=0;assert(!hk_classify_type(&nullable_type,&a,&ni,&nf,0));
    uint64_t xr[8]={0},dr[8]={0};uint8_t bytes[8]={1,0,0,0};float f=2.5;memcpy(bytes+4,&f,4);memcpy(&xr[1],bytes,8);
    hk_push_val(L,&a,xr,dr);assert(lua_tonumber(L,-1)==2.5);lua_pop(L,1);
    xr[1]=0;hk_push_val(L,&a,xr,dr);return 1;
}
static int test_guard_entry(lua_State *L) {
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;regs.d[0]=hk_bits(75.f);
    lua_pushboolean(L,hk_pre_c((unsigned)luaL_checkinteger(L,1),&regs)==NULL);return 1;
}
static int test_coroutine_entry(lua_State *L) {
    MField owner_field={.name="<>4__this",.type=&T_cam,.off=16};
    MClass iterator_class={.ns="Test",.name="Iterator",.fields=&owner_field,.nf=1};
    void *iterator=newobj(&iterator_class,24);memcpy((char *)iterator+16,&g_cam,sizeof g_cam);
    uint8_t result=0;HkRegs regs={0};regs.x[0]=(uintptr_t)iterator;regs.x[1]=(uintptr_t)&result;
    void *original=hk_pre_c((unsigned)luaL_checkinteger(L,1),&regs);
    lua_pushboolean(L,original==NULL&&result==1);free(iterator);return 1;
}
static int test_reentry(lua_State *L) {
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;regs.x[1]=2;regs.x[2]=3;
    int previous=g_in_tick;g_in_tick=1;
    hk_pre_c((unsigned)luaL_checkinteger(L,1),&regs);g_in_tick=previous;return 0;
}
static int test_owned_call(lua_State *L) {
    int owner=(int)luaL_checkinteger(L,1),top=lua_gettop(L);
    luaL_checktype(L,2,LUA_TFUNCTION);lua_pushvalue(L,2);
    if(docall_owned(L,0,LUA_MULTRET,owner,"reentry-fixture","test")!=LUA_OK)return lua_error(L);
    return lua_gettop(L)-top;
}
static int test_hook_dispatch(lua_State *L) {
    unsigned id=(unsigned)luaL_checkinteger(L,1);MLScope previous=g_scope;
    int tick=g_in_tick,nested=g_in_hook;g_scope.id=(int)luaL_checkinteger(L,2);
    g_in_tick=lua_toboolean(L,3);g_in_hook=lua_toboolean(L,4);
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;regs.x[1]=2;regs.x[2]=3;
    if(hk_pre_c(id,&regs))hk_post_c(id,&regs);
    g_scope=previous;g_in_tick=tick;g_in_hook=nested;return 0;
}
static int test_hook_owner(lua_State *L){lua_pushinteger(L,g_scope.id);return 1;}
static int test_retire_owner(lua_State *L){disable_owner_hooks(L,(int)luaL_checkinteger(L,1));return 0;}
static int test_target_entry(lua_State *L) {
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;
    if(hk_pre_c((unsigned)luaL_checkinteger(L,1),&regs)!=NULL){lua_pushnil(L);return 1;}
    for(int i=0;i<3;i++)lua_pushnumber(L,hk_f(regs.rd[i]));return 3;
}
static int test_source_entry(lua_State *L) {
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;
    unsigned id=(unsigned)luaL_checkinteger(L,1);hk_pre_c(id,&regs);
    l_online_damage_context(L);hk_post_c(id,&regs);return 1;
}
static int test_source_skip(lua_State *L) {
    HkRegs regs={0};regs.x[0]=(uintptr_t)g_cam;
    assert(hk_pre_c((unsigned)luaL_checkinteger(L,1),&regs)==NULL);
    return l_online_damage_context(L); /* ARM64 never invokes post after skip */
}
static int test_managed_explosion(lua_State *L) {
    unsigned parent_id=(unsigned)luaL_checkinteger(L,1),birth_id=(unsigned)luaL_checkinteger(L,2);
    HkRegs parent={0},birth={0},hurt={0};parent.x[0]=(uintptr_t)g_cam;
    int previous=g_in_tick;g_in_tick=1;
    assert(hk_pre_c(parent_id,&parent)!=NULL);
    void *child=newobj(&C_Cam,0x38);birth.x[0]=(uintptr_t)child;
    assert(hk_pre_c(birth_id,&birth)!=NULL);
    int top=lua_gettop(L);l_online_damage_context(L);lua_getfield(L,-1,"object");
    assert(((LObj *)luaL_checkudata(L,-1,MT_OBJ))->obj==child);lua_settop(L,top);
    hurt.x[0]=(uintptr_t)g_cam;
    assert(hk_pre_c(parent_id,&hurt)==NULL); /* remote-controller GetHurt filter */
    hk_post_c(birth_id,&birth);hk_post_c(parent_id,&parent);g_in_tick=previous;
    OnlineSource *record=online_source_record(child,0);if(record){A.gchandle_free(record->handle);memset(record,0,sizeof *record);record->object=ONLINE_TOMBSTONE;}
    free(child);return l_online_damage_context(L);
}
static void *wrong_reference_overload(void *self,void **args,void **exc) {
    (void)self;(void)args;(void)exc;int32_t value=201;return boxv(&C_I32,&value);
}
static void *right_reference_overload(void *self,void **args,void **exc) {
    (void)self;(void)args;(void)exc;int32_t value=202;return boxv(&C_I32,&value);
}
static void *online_array_new(void *element, uintptr_t n) {
    if (element != &C_Mode && element != &C_I32) return a_array_new(element, n);
    char *array = newobj(element==&C_Mode?&color_array:&int_array, 32 + 4 * n);
    *(uint32_t *)(array + 24) = (uint32_t)n;
    return array;
}

int main(void) {
    setup_mock();
    MField target_fields[5];memcpy(target_fields,C_Cam.fields,4*sizeof(MField));
    target_fields[4]=(MField){.name="targetTransform",.type=&T_cam,.off=0x30,.parent=&C_Cam};
    C_Cam.fields=target_fields;C_Cam.nf=5;
    void *previous_cam=g_cam;g_cam=newobj(&C_Cam,0x38);memcpy(g_cam,previous_cam,0x30);free(previous_cam);
    memcpy((char *)g_cam+0x30,&g_cam,sizeof g_cam);
    MClass *classes[12] = {&C_Obj,&C_Str,&C_F32,&C_I32,&C_Bool,&C_Mode,&C_Vec3,&C_Cam,&C_CamArr,&C_Byte,&C_ByteArr,&C_Time};
    memcpy(g_all, classes, sizeof classes);
#define S(f) A.f = a_##f
    S(domain_get); S(domain_get_assemblies); S(assembly_get_image); S(image_get_name);
    S(image_get_class_count); S(image_get_class); S(class_from_name); S(class_get_name);
    S(class_get_namespace); S(class_get_methods); S(class_get_fields); S(class_get_parent);
    S(class_get_type); S(class_from_type); S(class_get_method_from_name); S(class_get_field_from_name);
    S(class_get_static_field_data); S(class_get_element_class); S(class_is_valuetype); S(class_is_enum);
    S(class_value_size); S(runtime_class_init); S(method_get_name); S(method_get_param_count);
    S(method_get_param); S(method_get_return_type); S(method_get_flags); S(method_is_generic);
    S(runtime_invoke); S(field_get_name); S(field_get_flags); S(field_get_type); S(field_get_offset);
    S(field_get_parent); S(type_get_type); S(type_is_byref); S(type_get_name); S(type_get_object);
    S(object_get_class); S(object_unbox); S(value_box); S(string_new); S(string_length); S(string_chars);
    S(array_length); S(array_object_header_size); S(gchandle_new); S(gchandle_free);
    S(gc_wbarrier_set_field); S(format_exception); S(free); S(thread_attach); S(object_new); S(field_static_get_value);
#undef S
    C_Mode.ns="UnityEngine"; C_Mode.name="Color32"; C_Mode.enm=0; C_Mode.vsize=4;
    color_array=(MClass){.ns="UnityEngine",.name="Color32[]",.parent=&C_Obj,.elem=&C_Mode};
    int_array=(MClass){.ns="System",.name="Int32[]",.parent=&C_Obj,.elem=&C_I32};
    A.array_new=online_array_new;
    MField optional_fields[2]={{.name="hasValue",.type=&T_bool,.off=16},{.name="value",.type=&T_f32,.off=20}};
    nullable_float=(MClass){.ns="System",.name="Nullable`1",.valuetype=1,.vsize=8,.fields=optional_fields,.nf=2};
    nullable_type=(MType){T_GENERICINST,&nullable_float,0};nullable_float.type=nullable_type;
    MField bool_fields[2]={{.name="hasValue",.type=&T_bool,.off=16},{.name="value",.type=&T_bool,.off=17}};
    MClass nullable_bool={.ns="System",.name="Nullable`1",.valuetype=1,.vsize=2,.fields=bool_fields,.nf=2};
    MType bool_type={T_GENERICINST,&nullable_bool,0};nullable_bool.type=bool_type;
    MMethod overloads[5]={
      {.methodPointer=(void *)wrong_reference_overload,.name="ReferenceOverload",.nparams=1,.params={&C_Time.type},.ret=&T_i32,.flags=0x10,.fn=wrong_reference_overload},
      {.methodPointer=(void *)right_reference_overload,.name="ReferenceOverload",.nparams=1,.params={&C_Cam.type},.ret=&T_i32,.flags=0x10,.fn=right_reference_overload},
      {.methodPointer=(void *)m_stripped,.name="InvokeMoveNext",.nparams=2,.params={&T_cam,&T_ptr},.ret=&T_void,.flags=0x10,.fn=m_stripped},
      {.methodPointer=(void *)optional_float,.name="Optional",.nparams=1,.params={&nullable_type},.ret=&T_f32,.flags=0x10,.fn=optional_float},
      {.methodPointer=(void *)exact_hurt,.name="GetHurt",.nparams=7,.params={&T_i32,&T_bool,&nullable_type,&bool_type,&bool_type,&nullable_type,&bool_type},.ret=&T_void,.fn=exact_hurt},
    };
    C_Time.methods=overloads;C_Time.nm=5;
    MMethod physics_methods[4]={
      {.methodPointer=(void *)get_kinematic,.name="get_isKinematic",.ret=&T_bool,.fn=get_kinematic},
      {.methodPointer=(void *)get_gravity,.name="get_useGravity",.ret=&T_bool,.fn=get_gravity},
      {.methodPointer=(void *)set_kinematic,.name="set_isKinematic",.ret=&T_void,.nparams=1,.params={&T_bool},.fn=set_kinematic},
      {.methodPointer=(void *)set_gravity,.name="set_useGravity",.ret=&T_void,.nparams=1,.params={&T_bool},.fn=set_gravity}};
    MClass rigidbody_class={.ns="UnityEngine",.name="Rigidbody",.methods=physics_methods,.nm=4};
    void *rigidbody=newobj(&rigidbody_class,24);*((uint8_t *)rigidbody+17)=1;
    lua_State *L=luaL_newstate(); luaL_openlibs(L);
    luaL_newmetatable(L,MT_OBJ);luaL_setfuncs(L,obj_mt,0);lua_pop(L,1);
    luaL_newmetatable(L,MT_CLS);luaL_setfuncs(L,cls_mt,0);lua_pop(L,1);
    luaL_newlib(L,il2cpp_lib);lua_setglobal(L,"il2cpp");
    g_L=L;g_lua_state=1;g_main_th_set=1;g_main_th=pthread_self();g_scope.id=7;
    lua_pushcfunction(L,test_guard_entry);lua_setglobal(L,"test_guard_entry");
    lua_pushcfunction(L,test_coroutine_entry);lua_setglobal(L,"test_coroutine_entry");
    lua_pushcfunction(L,test_reentry);lua_setglobal(L,"test_reentry");
    lua_pushcfunction(L,test_owned_call);lua_setglobal(L,"test_owned_call");
    lua_pushcfunction(L,test_hook_dispatch);lua_setglobal(L,"test_hook_dispatch");
    lua_pushcfunction(L,test_hook_owner);lua_setglobal(L,"test_hook_owner");
    lua_pushcfunction(L,test_retire_owner);lua_setglobal(L,"test_retire_owner");
    lua_pushcfunction(L,test_target_entry);lua_setglobal(L,"test_target_entry");
    lua_pushcfunction(L,test_source_entry);lua_setglobal(L,"test_source_entry");
    lua_pushcfunction(L,test_source_skip);lua_setglobal(L,"test_source_skip");
    lua_pushcfunction(L,test_managed_explosion);lua_setglobal(L,"test_managed_explosion");
    lua_pushcfunction(L,test_nullable_hook);lua_setglobal(L,"test_nullable_hook");
    lua_pushcfunction(L,test_lifetime);lua_setglobal(L,"test_lifetime");
    push_obj(L,rigidbody);lua_setglobal(L,"rigidbody");
    assert(luaL_loadbuffer(L,(const char *)BI_NETLIB,BI_NETLIB_len,"embedded netlib")==LUA_OK);
    lua_call(L,0,1);lua_setglobal(L,"embedded_net");
    const uint8_t input[16]={20,40,160,255, 120,120,120,80, 250,220,10,200, 2,4,8,0};
    void *pixels=online_array_new(&C_Mode,4);memcpy((char *)pixels+32,input,sizeof input);
    push_obj(L,pixels);lua_setglobal(L,"pixels");
    int status=luaL_dostring(L,
      "assert(type(il2cpp.array)=='function', 'typed reference array bridge missing')\n"
      "local C=il2cpp.class('Test.Cam'); local cam=C.main\n"
      "refs=il2cpp.array(C,{cam,cam}); empty=il2cpp.array(C,{})\n"
      "empty_values=il2cpp.array(il2cpp.class('System.Int32'),{})\n"
      "assert(not pcall(il2cpp.array,C,{cam,'wrong reference'}),'array must reject wrong element types')\n"
      "assert(not pcall(il2cpp.array,C,{[1]=cam,[3]=cam}),'sparse arrays must be rejected')\n"
      "assert(not pcall(il2cpp.array,C,{cam,extra=cam}),'array metadata keys must not be ignored')\n"
      "assert(il2cpp.class_of(cam)==C,'native component class must be available')\n"
      "assert(il2cpp.class('UnityEngine.Time').ReferenceOverload(cam)==202,'wrong managed reference overload selected')\n"
      "assert(not pcall(il2cpp.class('UnityEngine.Time').ReferenceOverload,'invalid'),'incompatible reference must never enter native code')\n"
      "local methods=il2cpp.method_info(C,'Echo',1);assert(#methods==2 and methods[1].compiled and methods[1].argc==1)\n"
      "assert(not il2cpp.method_info(C,'Stripped',0)[1].compiled)\n"
      "assert(#il2cpp.method_info(C,'Unknown',0)==0)\n"
      "assert(type(il2cpp.recolor_pixels)=='function','color32 palette bridge missing')\n"
      "recolored=il2cpp.recolor_pixels(pixels,1,0,0)\n"
      "assert(not pcall(il2cpp.recolor_pixels,refs,1,0,0),'reference array cannot be treated as pixels')\n"
      "assert(not pcall(il2cpp.recolor_pixels,pixels,0/0,0,0),'nonfinite palette components rejected')\n"
      "assert(type(il2cpp.game_info())=='table','runtime build info missing')\n");
    if(!status)status=luaL_dostring(L,
      "local T=il2cpp.class('UnityEngine.Time')\n"
      "assert(T.Optional(2.5)==2.5 and T.Optional(nil)==-1,'nullable native damage arguments lost')\n"
      "assert(not pcall(T.Optional,false));assert(test_nullable_hook()==nil)\n");
    if(!status)status=luaL_dostring(L,
      "assert(il2cpp.hook(il2cpp.class('UnityEngine.Time'),'GetHurt',7,function()end),'exact7-arg nullable GetHurt/MethodInfo ABI refused')\n"
      "assert(not rigidbody.isKinematic and rigidbody.useGravity)\n"
      "assert(il2cpp.replica(rigidbody,true));assert(rigidbody.isKinematic and not rigidbody.useGravity)\n"
      "il2cpp.replica(rigidbody,false);assert(not rigidbody.isKinematic and rigidbody.useGravity,'offline physical properties not restored')\n");
    if(!status)status=luaL_dostring(L,
      "assert(type(il2cpp.replica)=='function','owned replica/coroutine guard missing')\n"
      "local C=il2cpp.class('Test.Cam');local cam=C.main\n"
      "local id=assert(il2cpp.replica_guard(C,'set_fieldOfView',1))\n"
      "assert(not test_guard_entry(id));assert(il2cpp.replica(cam,true,true));assert(test_guard_entry(id))\n"
      "il2cpp.replica_scope(function()assert(not test_guard_entry(id))end)\n"
      "assert(not pcall(il2cpp.replica_scope,function()error('expected')end));assert(test_guard_entry(id))\n"
      "local co=assert(il2cpp.replica_guard(il2cpp.class('UnityEngine.Time'),'InvokeMoveNext',2,'coroutine'))\n"
      "assert(test_coroutine_entry(co),'replica-owned coroutine must wait without advancing')\n"
      "il2cpp.replica(cam,false);assert(not test_guard_entry(id)and not test_coroutine_entry(co))\n"
      "assert(il2cpp.replica(cam,true,true));il2cpp.replica_clear();assert(not test_guard_entry(id))\n"
      "reentries=0;local hook=assert(il2cpp.hook(C,'Add',2,function()reentries=reentries+1 end))\n"
      "test_reentry(hook);assert(reentries==0);assert(il2cpp.hook_reentry(hook,true))\n"
      "test_reentry(hook);assert(reentries==1,'native damage callbacks must be available inside owned managed calls')\n");
    if(!status)status=luaL_dostring(L,
      "local C=il2cpp.class('Test.Cam');local cam=C.main\n"
      "local getter=assert(il2cpp.target_guard(C,'get_pos',0,'head'))\n"
      "assert(test_target_entry(getter)==nil)\n"
      "assert(il2cpp.player_target(cam,{slot=6,x=10,y=20,z=30,head=1.4}))\n"
      "local x,y,z=test_target_entry(getter);assert(x==10 and math.abs(y-21.4)<0.0001 and z==30,'native EnemyTarget head/slot6 binding')\n"
      "il2cpp.replica_clear();assert(test_target_entry(getter)==nil,'leave must release native target registry')\n");
    if(!status)status=luaL_dostring(L,
      "local C=il2cpp.class('Test.Cam');local cam=C.main\n"
      "local guard=assert(il2cpp.source_guard(C,'Add',2));assert(test_source_entry(guard)==nil)\n"
      "assert(il2cpp.source(cam,0,6));local source=test_source_entry(guard)\n"
      "assert(source.from==0 and source.target==6,'AI native singleton damage lost sixth player provenance')\n"
      "assert(il2cpp.damage_context()==nil,'native provenance leaked out of callback')\n"
      "il2cpp.source(cam,2,0);assert(test_source_entry(guard).from==2)\n"
      "il2cpp.hook(C,'Add',2,function()return 'skip' end)\n"
      "assert(test_source_skip(guard)==nil,'skipped native method leaked enemy damage context')\n"
      "il2cpp.source(cam,nil);assert(il2cpp.damage_context()==nil)\n"
      "il2cpp.replica_clear();assert(test_source_entry(guard)==nil)\n");
    if(!status)status=luaL_dostring(L,
      "local f=function()end;embedded_net.on('contract',f)\n"
      "assert(embedded_net.on('contract',function()end)==f,'embedded netlib must preserve existing handler when wrapping')\n");
    if(!status)status=luaL_dostring(L,
      "local C=il2cpp.class('Test.Cam');local T=il2cpp.class('UnityEngine.Time');local cam=C.main\n"
      "il2cpp.source(cam,2,0)\n"
      "local parent=assert(il2cpp.source_guard(T,'GetHurt',7))\n"
      "managed_hits=0;local hurt=assert(il2cpp.hook(T,'GetHurt',7,function()local c=il2cpp.damage_context();if c then assert(c.from==2);managed_hits=managed_hits+1;return 'skip' end end));il2cpp.hook_reentry(hurt,true)\n"
      "local birth=assert(il2cpp.hook(C,'set_fieldOfView',1,function(self)local p=assert(il2cpp.damage_context());assert(p.from==2);il2cpp.source(self,p.from,p.target)end));il2cpp.hook_reentry(birth,true)\n"
      "il2cpp.source_guard(C,'set_fieldOfView',1)\n"
      "assert(test_managed_explosion(parent,birth)==nil and managed_hits==1,'managed explosion lost child registration / delegated native damage context')\n"
      "test_lifetime() --10000 destroyed replicas/sources in one persistent scene\n");
    if(!status)status=luaL_dostring(L,
      "local C=il2cpp.class('Test.Cam');local id=assert(il2cpp.source_guard(C,'Add',2));il2cpp.unhook(id)\n"
      "local n={p7=0,q7=0,p8=0,q8=0,p9=0,q9=0,new7=0}\n"
      "local function add(owner) test_owned_call(owner,function() assert(il2cpp.hook(C,'Add',2,function()assert(test_hook_owner()==owner);n['p'..owner]=n['p'..owner]+1 end,function()assert(test_hook_owner()==owner);n['q'..owner]=n['q'..owner]+1 end)==id)end)end\n"
      "add(7);test_owned_call(7,function()assert(il2cpp.hook_reentry(id,true))end);add(8)\n"
      "test_hook_dispatch(id,7,true);assert(n.p7==1 and n.q7==1 and n.p8==0 and n.q8==0,'reentry ran a foreign listener')\n"
      "test_owned_call(8,function()assert(il2cpp.hook_reentry(id,true))end)\n"
      "test_hook_dispatch(id,8,true);assert(n.p8==1 and n.q8==1 and n.p7==1,'second owner cannot opt into shared reentry')\n"
      "test_hook_dispatch(id,7,true);assert(n.p7==2 and n.q7==2 and n.p8==1,'second owner overwrote first owner permission')\n"
      "test_hook_dispatch(id,0,false);assert(n.p7==3 and n.q7==3 and n.p8==2 and n.q8==2,'normal native dispatch lost shared listeners')\n"
      "test_hook_dispatch(id,7,false);assert(n.p7==4 and n.q7==4 and n.p8==3 and n.q8==3,'normal owned scope was filtered as managed reentry')\n"
      "test_owned_call(9,function()assert(not pcall(il2cpp.hook_reentry,id,true),'unrelated owner gained hook permission')end)\n"
      "test_owned_call(7,function()assert(il2cpp.hook(C,'Add',2,function()n.new7=n.new7+1 end)==id)end)\n"
      "test_hook_dispatch(id,7,true);assert(n.new7==0,'new listener inherited an older listener permission')\n"
      "test_owned_call(7,function()assert(il2cpp.hook_reentry(id,true))end);test_hook_dispatch(id,7,true);assert(n.new7==1)\n"
      "test_retire_owner(8);add(9);test_hook_dispatch(id,9,true);assert(n.p9==0 and n.q9==0,'reused listener slots inherited foreign reentry')\n"
      "test_owned_call(9,function()assert(il2cpp.hook_reentry(id,true))end);test_hook_dispatch(id,9,true);assert(n.p9==1 and n.q9==1)\n"
      "test_owned_call(7,function()assert(il2cpp.hook_reentry(id,false))end);local p7=n.p7;test_hook_dispatch(id,7,true);assert(n.p7==p7)\n"
      "test_hook_dispatch(id,9,true);assert(n.p9==2 and n.q9==2,'disabling another owner changed our permission')\n"
      "test_hook_dispatch(id,9,true,true);assert(n.p9==2 and n.q9==2,'nested Lua hook recursion was enabled')\n"
      "assert(il2cpp.game_info().hook_reentry_policy=='per-listener-v1')\n"
      "print('PASS shared hook reentry: per-listener owner isolation, independent opt-in, normal dispatch, retirement/reuse and recursion gate')\n");
    if(status){fprintf(stderr,"FAIL online bridge: %s\n",lua_tostring(L,-1));return 1;}
    lua_getglobal(L,"refs"); LObj *refs=luaL_checkudata(L,-1,MT_OBJ);
    assert(A.array_length(refs->obj)==2 && ((void **)((char *)refs->obj+32))[0]==g_cam);
    lua_getglobal(L,"empty"); assert(A.array_length(((LObj *)luaL_checkudata(L,-1,MT_OBJ))->obj)==0);
    lua_getglobal(L,"empty_values"); LObj *ints=luaL_checkudata(L,-1,MT_OBJ);
    assert(A.array_length(ints->obj)==0 && A.class_get_element_class(A.object_get_class(ints->obj))==&C_I32);
    lua_getglobal(L,"recolored"); LObj *colored=luaL_checkudata(L,-1,MT_OBJ);
    assert(colored->obj!=pixels && !memcmp((char *)pixels+32,input,sizeof input));
    const uint8_t expected[16]={160,20,20,255, 120,120,120,80, 250,220,10,200, 8,2,2,0};
    assert(!memcmp((char *)colored->obj+32,expected,sizeof expected));
    lua_close(L);
    puts("PASS online_bridge typed arrays, metadata and original-palette copy");
    return 0;
}
