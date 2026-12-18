/* Owned native replica gates. No Lua callbacks on frozen AI/coroutine frames.
 * Properties are resolved from metadata and restored on leave/mod failure.
 */
#define ONLINE_REPLICA_SLOTS 8192
typedef struct {const char *name;int floating;union {uint8_t boolean;float number;} value;} OnlineProperty;
typedef struct {void *object;uint32_t handle;int owner,kind,count;OnlineProperty properties[3];} OnlineReplica;
static OnlineReplica online_replicas[ONLINE_REPLICA_SLOTS];
static int online_allow_owner,online_allow_depth;
typedef struct {void *transform,*head;uint32_t handle,head_handle;int owner,valid,grounded;float pos[3],velocity[3],forward[3],right[3],head_height;} OnlineTarget;
static OnlineTarget online_targets[6];
static int online_target_intercept(Hook *,HkRegs *);
static void online_sweep(unsigned);
typedef struct {void *object;uint32_t handle;int owner,from,target;} OnlineSource;
static OnlineSource online_sources[ONLINE_REPLICA_SLOTS];
typedef struct {HkRegs *registers;OnlineSource source;} OnlineSourceFrame;
static OnlineSourceFrame online_source_stack[128];
static int online_source_depth;
#define ONLINE_TOMBSTONE ((void *)(uintptr_t)1)

static OnlineReplica *online_record(void *object,int create) {
    size_t first=((uintptr_t)object>>4)&(ONLINE_REPLICA_SLOTS-1);OnlineReplica *empty=NULL;
    for(size_t n=0;n<ONLINE_REPLICA_SLOTS;n++) {
        OnlineReplica *r=&online_replicas[(first+n)&(ONLINE_REPLICA_SLOTS-1)];
        if(r->object==object)return r;
        if(r->object==ONLINE_TOMBSTONE&&!empty)empty=r;
        if(!r->object)return create?(empty?empty:r):NULL;
    }
    return create?empty:NULL;
}
static int online_alive(void *object) {
    void *k=A.object_get_class(object),*field=A.class_get_field_from_name(k,"m_CachedPtr");
    if(!field)return 1;
    void *cached=NULL;memcpy(&cached,(char *)object+A.field_get_offset(field),sizeof cached);return cached!=NULL;
}
static void *online_method(void *object,const char *name,int count) {
    for(void *k=A.object_get_class(object);k;k=A.class_get_parent(k)) {
        void *method=A.class_get_method_from_name(k,name,count);
        if(method&&*(void **)method)return method;
    }
    return NULL;
}
static int online_set_property(void *object,const char *name,int floating,const void *value) {
    char setter[96];snprintf(setter,sizeof setter,"set_%s",name);
    void *method=online_method(object,setter,1);if(!method)return 0;
    void *args[1]={(void *)value},*exc=NULL;
    A.runtime_invoke(method,object,args,&exc);(void)floating;return exc==NULL;
}
static int online_capture(OnlineReplica *r,const char *name,int floating,float desired) {
    char getter[96];snprintf(getter,sizeof getter,"get_%s",name);
    void *method=online_method(r->object,getter,0),*exc=NULL;
    if(!method||r->count>=3)return 0;
    void *boxed=A.runtime_invoke(method,r->object,NULL,&exc);if(exc||!boxed)return 0;
    OnlineProperty *p=&r->properties[r->count];p->name=name;p->floating=floating;
    memcpy(&p->value,A.object_unbox(boxed),floating?sizeof(float):sizeof(uint8_t));
    r->count++;
    if(floating)return online_set_property(r->object,name,1,&desired);
    uint8_t boolean=desired!=0;return online_set_property(r->object,name,0,&boolean);
}
static void online_restore(OnlineReplica *r) {
    void *object=r->object;if(!object||object==ONLINE_TOMBSTONE)return;
    if(online_alive(object))for(int i=r->count-1;i>=0;i--) {
        OnlineProperty *p=&r->properties[i];online_set_property(object,p->name,p->floating,&p->value);
    }
    if(r->handle)A.gchandle_free(r->handle);
    memset(r,0,sizeof *r);r->object=ONLINE_TOMBSTONE;
}
static void online_clear_owner(int owner) {
    online_source_depth=0;
    for(int i=0;i<ONLINE_REPLICA_SLOTS;i++)if(online_sources[i].owner==owner) {
        if(online_sources[i].handle)A.gchandle_free(online_sources[i].handle);
        memset(&online_sources[i],0,sizeof online_sources[i]);online_sources[i].object=ONLINE_TOMBSTONE;
    }
    for(int i=0;i<6;i++)if(online_targets[i].owner==owner) {
        if(online_targets[i].handle)A.gchandle_free(online_targets[i].handle);
        if(online_targets[i].head_handle)A.gchandle_free(online_targets[i].head_handle);
        memset(&online_targets[i],0,sizeof online_targets[i]);
    }
    /* Physics/animation is usable before AI OnEnable runs again. */
    for(int pass=0;pass<2;pass++)for(int i=0;i<ONLINE_REPLICA_SLOTS;i++) {
        OnlineReplica *r=&online_replicas[i];
        if(r->owner==owner&&r->object&&r->object!=ONLINE_TOMBSTONE&&((r->kind==3)==pass))online_restore(r);
    }
}
static int online_is_mono(void *klass) {
    for(void *k=klass;k;k=A.class_get_parent(k))
        if(!strcmp(A.class_get_name(k),"MonoBehaviour")&&!strcmp(A.class_get_namespace(k),"UnityEngine"))return 1;
    return 0;
}
static int l_online_replica(lua_State *L) {
    LObj *object=luaL_checkudata(L,1,MT_OBJ);luaL_checktype(L,2,LUA_TBOOLEAN);
    OnlineReplica *r=online_record(object->obj,lua_toboolean(L,2));
    if(!lua_toboolean(L,2)) {
        if(r&&r->owner==g_scope.id)online_restore(r);
        lua_pushboolean(L,1);return 1;
    }
    if(!r){online_sweep(ONLINE_REPLICA_SLOTS);r=online_record(object->obj,1);}
    if(!r)return luaL_error(L,"replica registry full");
    if(r->object==object->obj){lua_pushboolean(L,r->owner==g_scope.id);return 1;}
    memset(r,0,sizeof *r);r->object=object->obj;r->owner=g_scope.id;r->handle=A.gchandle_new(object->obj,0);
    void *klass=A.object_get_class(object->obj);const char *name=A.class_get_name(klass),*ns=A.class_get_namespace(klass);
    int ok=1;
    if(!strcmp(ns,"UnityEngine")&&!strcmp(name,"Rigidbody")) {
        r->kind=1;ok=online_capture(r,"isKinematic",0,1)&&online_capture(r,"useGravity",0,0);
    }else if(!strcmp(ns,"UnityEngine")&&!strcmp(name,"Animator")) {
        r->kind=2;ok=online_capture(r,"speed",1,0);
    }else if(!strcmp(name,"NavMeshAgent")&&!strcmp(ns,"UnityEngine.AI")) {
        r->kind=1;ok=online_capture(r,"enabled",0,0);
    }else if(online_is_mono(klass)&&!lua_toboolean(L,3)) {
        r->kind=3;ok=online_capture(r,"enabled",0,0);
    }
    if(!ok){online_restore(r);return luaL_error(L,"replica property binding missing for %s",name);}
    lua_pushboolean(L,1);return 1;
}
static int l_online_replica_clear(lua_State *L) {online_clear_owner(g_scope.id);lua_pushboolean(L,1);return 1;}
static int l_online_replica_scope(lua_State *L) {
    luaL_checktype(L,1,LUA_TFUNCTION);
    if(online_allow_depth&&online_allow_owner!=g_scope.id)return luaL_error(L,"replica_scope owner conflict");
    int arguments=lua_gettop(L),previous_owner=online_allow_owner;
    online_allow_owner=g_scope.id;online_allow_depth++;
    lua_pushvalue(L,1);for(int i=2;i<=arguments;i++)lua_pushvalue(L,i);
    int status=lua_pcall(L,arguments-1,LUA_MULTRET,0);
    online_allow_depth--;online_allow_owner=previous_owner;
    if(status!=LUA_OK)return lua_error(L);
    return lua_gettop(L)-arguments;
}

static int online_intercept(Hook *hook,HkRegs *registers) {
    if(!g_main_th_set||!pthread_equal(pthread_self(),g_main_th))return 0;
    if(hook->online_target_mode&&online_target_intercept(hook,registers))return 1;
    OnlineReplica *owner=NULL;
    if(hook->online_coroutine) {
        void *iterator=(void *)(uintptr_t)registers->x[0];
        if(!iterator)return 0;
        void *klass=A.object_get_class(iterator);
        const char *fields[]={"<>4__this","$this","__this"};
        for(size_t i=0;i<sizeof fields/sizeof fields[0]&&!owner;i++) {
            void *field=A.class_get_field_from_name(klass,fields[i]);
            if(field&&!(A.field_get_flags(field)&0x10)) {
                int type=A.type_get_type(A.field_get_type(field));
                if(type==T_CLASS||type==T_OBJECT||(type==T_GENERICINST&&!is_value_type(A.field_get_type(field)))) {
                    void *component=NULL;memcpy(&component,(char *)iterator+A.field_get_offset(field),sizeof component);
                    if(component)owner=online_record(component,0);
                }
            }
        }
        if(!owner||(online_allow_depth&&online_allow_owner==owner->owner))return 0;
        uint8_t *result=(void *)(uintptr_t)registers->x[1];if(!result)return 0;
        *result=1;return 1; /* preserve iterator state until original authority is restored */
    }
    if(!hook->online_guard||hook->is_static)return 0;
    owner=online_record((void *)(uintptr_t)registers->x[0],0);
    if(!owner||(online_allow_depth&&online_allow_owner==owner->owner))return 0;
    memset(registers->rx,0,sizeof registers->rx);memset(registers->rd,0,sizeof registers->rd);return 1;
}
static int online_guard_noop(lua_State *L) {(void)L;return 0;}
static int l_online_replica_guard(lua_State *L) {
    LCls *c=luaL_checkudata(L,1,MT_CLS);const char *name=luaL_checkstring(L,2);int count=(int)luaL_checkinteger(L,3);
    int coroutine_mode=lua_type(L,4)==LUA_TSTRING&&!strcmp(lua_tostring(L,4),"coroutine");
    void *method=A.class_get_method_from_name(c->klass,name,count);
    if(!method||!*(void **)method){lua_pushnil(L);lua_pushliteral(L,"guard target unavailable");return 2;}
    int id=-1;
    for(int i=0;i<g_nhk;i++)if(g_hk[i].code==*(void **)method){id=i;break;}
    if(id<0) {
        lua_settop(L,3);lua_pushcfunction(L,online_guard_noop);lua_pushnil(L);
        int result=l_hook(L);if(result!=1)return result;
        id=(int)lua_tointeger(L,-1);
    }else lua_pushinteger(L,id);
    Hook *hook=&g_hk[id];
    for(int i=0;i<hook->npre;i++)if(hook->pre[i]!=LUA_NOREF) {
        lua_rawgeti(L,LUA_REGISTRYINDEX,hook->pre[i]);int ours=lua_tocfunction(L,-1)==online_guard_noop;lua_pop(L,1);
        if(ours){luaL_unref(L,LUA_REGISTRYINDEX,hook->pre[i]);hook->pre[i]=LUA_NOREF;}
    }
    if(!listener_count(hook->pre,hook->npre))hook->npre=0;
    if(hook->ret.kind!=HKA_VOID){lua_pop(L,1);lua_pushnil(L);lua_pushliteral(L,"replica guards require void methods");return 2;}
    if(coroutine_mode)hook->online_coroutine=1;else hook->online_guard=1;
    return 1;
}
static int l_online_hook_reentry(lua_State *L) {
    int id=(int)luaL_checkinteger(L,1);luaL_checktype(L,2,LUA_TBOOLEAN);
    if(id<0||id>=g_nhk)return luaL_error(L,"invalid hook identity");
    Hook *hook=&g_hk[id];int ours=0;
    if(g_scope.id<=0)return luaL_error(L,"hook owner mismatch");
    for(int i=0;i<hook->npre;i++)if(hook->pre[i]!=LUA_NOREF) {
        if(hook->pre_owner[i]==g_scope.id){hook->pre_reentry[i]=lua_toboolean(L,2);ours=1;}
    }
    for(int i=0;i<hook->npost;i++)if(hook->post[i]!=LUA_NOREF) {
        if(hook->post_owner[i]==g_scope.id){hook->post_reentry[i]=lua_toboolean(L,2);ours=1;}
    }
    if(!ours)return luaL_error(L,"hook owner mismatch");
    lua_pushboolean(L,1);return 1;
}

static float online_target_number(lua_State *L,const char *key,float fallback) {
    lua_getfield(L,2,key);float value=lua_isnil(L,-1)?fallback:(float)luaL_checknumber(L,-1);lua_pop(L,1);
    if(!isfinite(value))luaL_error(L,"nonfinite target %s",key);
    return value;
}
static int l_online_player_target(lua_State *L) {
    LObj *tr=luaL_checkudata(L,1,MT_OBJ);luaL_checktype(L,2,LUA_TTABLE);
    int slot=(int)online_target_number(L,"slot",0);if(slot<1||slot>6)return luaL_error(L,"target slot outside room");
    OnlineTarget *t=&online_targets[slot-1];
    if(t->transform&&t->owner!=g_scope.id)return luaL_error(L,"target owner conflict");
    if(t->transform!=tr->obj) {
        if(t->handle)A.gchandle_free(t->handle);
        if(t->head_handle)A.gchandle_free(t->head_handle);
        memset(t,0,sizeof *t);t->owner=g_scope.id;t->transform=tr->obj;t->handle=A.gchandle_new(tr->obj,0);
        lua_getfield(L,2,"head_transform");LObj *head=luaL_testudata(L,-1,MT_OBJ);
        if(head){t->head=head->obj;t->head_handle=A.gchandle_new(head->obj,0);}lua_pop(L,1);
    }
    t->pos[0]=online_target_number(L,"x",0);t->pos[1]=online_target_number(L,"y",0);t->pos[2]=online_target_number(L,"z",0);
    t->velocity[0]=online_target_number(L,"vx",0);t->velocity[1]=online_target_number(L,"vy",0);t->velocity[2]=online_target_number(L,"vz",0);
    float yaw=online_target_number(L,"yaw",0)*0.01745329252f,pitch=online_target_number(L,"pitch",0)*0.01745329252f;
    t->forward[0]=sinf(yaw)*cosf(pitch);t->forward[1]=-sinf(pitch);t->forward[2]=cosf(yaw)*cosf(pitch);
    t->right[0]=cosf(yaw);t->right[1]=0;t->right[2]=-sinf(yaw);
    t->head_height=online_target_number(L,"head",1.4f);
    lua_getfield(L,2,"valid");t->valid=lua_isnil(L,-1)||lua_toboolean(L,-1);lua_pop(L,1);
    lua_getfield(L,2,"grounded");t->grounded=lua_toboolean(L,-1);lua_pop(L,1);
    lua_pushboolean(L,1);return 1;
}
static int l_online_target_guard(lua_State *L) {
    LCls *c=luaL_checkudata(L,1,MT_CLS);const char *name=luaL_checkstring(L,2);int argc=(int)luaL_checkinteger(L,3);
    const char *mode=luaL_checkstring(L,4);const char *names[]={"position","head","forward","right","velocity","transform","head_transform","grounded","valid"};
    int mode_id=0;for(int i=0;i<9;i++)if(!strcmp(mode,names[i]))mode_id=i+1;
    if(!mode_id)return luaL_error(L,"unknown target guard mode");
    void *field=A.class_get_field_from_name(c->klass,"targetTransform");
    if(!field||(A.field_get_flags(field)&0x10))return luaL_error(L,"targetTransform instance field unavailable");
    int type=A.type_get_type(A.field_get_type(field));
    if(type!=T_CLASS&&type!=T_OBJECT)return luaL_error(L,"targetTransform must be managed reference");
    void *method=A.class_get_method_from_name(c->klass,name,argc);
    if(!method||!*(void **)method){lua_pushnil(L);lua_pushliteral(L,"target getter unavailable");return 2;}
    int id=-1;for(int i=0;i<g_nhk;i++)if(g_hk[i].code==*(void **)method){id=i;break;}
    if(id<0) {
        lua_settop(L,3);lua_pushcfunction(L,online_guard_noop);lua_pushnil(L);
        int result=l_hook(L);if(result!=1)return result;id=(int)lua_tointeger(L,-1);
        Hook *h=&g_hk[id];
        for(int i=0;i<h->npre;i++)if(h->pre[i]!=LUA_NOREF){lua_rawgeti(L,LUA_REGISTRYINDEX,h->pre[i]);int ours=lua_tocfunction(L,-1)==online_guard_noop;lua_pop(L,1);if(ours){luaL_unref(L,LUA_REGISTRYINDEX,h->pre[i]);h->pre[i]=LUA_NOREF;}}
        if(!listener_count(h->pre,h->npre))h->npre=0;
    }else lua_pushinteger(L,id);
    Hook *h=&g_hk[id];
    /* Vector3 must really be a three-float HFA; do not fabricate register layouts. */
    if(mode_id<=5&&(h->ret.kind!=HKA_HFA||h->ret.nreg!=3))return luaL_error(L,"target getter requires Vector3 return");
    h->online_target_mode=mode_id;h->online_target_offset=A.field_get_offset(field);return 1;
}
static int online_target_intercept(Hook *h,HkRegs *regs) {
    void *self=(void *)(uintptr_t)regs->x[0],*transform=NULL;if(!self)return 0;
    memcpy(&transform,(char *)self+h->online_target_offset,sizeof transform);
    OnlineTarget *t=NULL;for(int i=0;i<6;i++)if(transform&&online_targets[i].transform==transform){t=&online_targets[i];break;}
    if(!t)return 0;
    int mode=h->online_target_mode;float vector[3];
    if(mode<=5) {
        const float *source=mode==3?t->forward:mode==4?t->right:mode==5?t->velocity:t->pos;
        memcpy(vector,source,sizeof vector);if(mode==2)vector[1]+=t->head_height;
        for(int i=0;i<3;i++){uint32_t bits;memcpy(&bits,&vector[i],sizeof bits);regs->rd[i]=bits;}
    }else regs->rx[0]=mode==6?(uintptr_t)t->transform:mode==7?(uintptr_t)(t->head?t->head:t->transform):mode==8?t->grounded:t->valid;
    return 1;
}

static OnlineSource *online_source_record(void *object,int create) {
    size_t first=((uintptr_t)object>>4)&(ONLINE_REPLICA_SLOTS-1);OnlineSource *empty=NULL;
    for(size_t n=0;n<ONLINE_REPLICA_SLOTS;n++) {
        OnlineSource *s=&online_sources[(first+n)&(ONLINE_REPLICA_SLOTS-1)];
        if(s->object==object)return s;
        if(s->object==ONLINE_TOMBSTONE&&!empty)empty=s;
        if(!s->object)return create?(empty?empty:s):NULL;
    }
    return create?empty:NULL;
}
static int l_online_source(lua_State *L) {
    LObj *object=luaL_checkudata(L,1,MT_OBJ);
    if(lua_isnoneornil(L,2)) {
        OnlineSource *previous=online_source_record(object->obj,0);
        if(previous&&previous->owner==g_scope.id) {
            if(previous->handle)A.gchandle_free(previous->handle);
            memset(previous,0,sizeof *previous);previous->object=ONLINE_TOMBSTONE;
        }
        lua_pushboolean(L,1);return 1;
    }
    int from=(int)luaL_checkinteger(L,2),target=(int)luaL_optinteger(L,3,0);
    if(from<0||from>6||target<0||target>6)return luaL_error(L,"source outside room");
    OnlineSource *s=online_source_record(object->obj,1);
    if(!s){online_sweep(ONLINE_REPLICA_SLOTS);s=online_source_record(object->obj,1);}
    if(!s)return luaL_error(L,"source registry full");
    if(s->object==object->obj&&s->owner!=g_scope.id)return luaL_error(L,"source owner conflict");
    if(s->object!=object->obj) {
        memset(s,0,sizeof *s);s->object=object->obj;s->handle=A.gchandle_new(object->obj,0);s->owner=g_scope.id;
    }
    s->from=from;s->target=target;lua_pushboolean(L,1);return 1;
}
static void online_sweep(unsigned budget) {
    static unsigned cursor;
    while(budget--) {
        unsigned i=cursor++&(ONLINE_REPLICA_SLOTS-1);OnlineSource *s=&online_sources[i];OnlineReplica *r=&online_replicas[i];
        if(r->object&&r->object!=ONLINE_TOMBSTONE&&!online_alive(r->object))online_restore(r);
        if(s->object&&s->object!=ONLINE_TOMBSTONE&&!online_alive(s->object)) {
            if(s->handle)A.gchandle_free(s->handle);
            memset(s,0,sizeof *s);s->object=ONLINE_TOMBSTONE;
        }
    }
}
static int l_online_source_frame(lua_State *L) {(void)L;online_source_depth=0;online_sweep(128);return 0;}
static int l_online_damage_context(lua_State *L) {
    if(!online_source_depth){lua_pushnil(L);return 1;}
    OnlineSource *s=&online_source_stack[online_source_depth-1].source;
    lua_createtable(L,0,3);lua_pushinteger(L,s->from);lua_setfield(L,-2,"from");
    lua_pushinteger(L,s->target);lua_setfield(L,-2,"target");push_obj(L,s->object);lua_setfield(L,-2,"object");return 1;
}
static int l_online_source_guard(lua_State *L) {
    LCls *c=luaL_checkudata(L,1,MT_CLS);const char *name=luaL_checkstring(L,2);int argc=(int)luaL_checkinteger(L,3);
    int coroutine=lua_type(L,4)==LUA_TSTRING&&!strcmp(lua_tostring(L,4),"coroutine");
    void *method=A.class_get_method_from_name(c->klass,name,argc);
    if(!method||!*(void **)method){lua_pushnil(L);lua_pushliteral(L,"source callback unavailable");return 2;}
    int id=-1;for(int i=0;i<g_nhk;i++)if(g_hk[i].code==*(void **)method){id=i;break;}
    if(id<0) {
        lua_settop(L,3);lua_pushcfunction(L,online_guard_noop);lua_pushnil(L);
        int result=l_hook(L);if(result!=1)return result;id=(int)lua_tointeger(L,-1);
        Hook *h=&g_hk[id];
        for(int i=0;i<h->npre;i++)if(h->pre[i]!=LUA_NOREF){lua_rawgeti(L,LUA_REGISTRYINDEX,h->pre[i]);int ours=lua_tocfunction(L,-1)==online_guard_noop;lua_pop(L,1);if(ours){luaL_unref(L,LUA_REGISTRYINDEX,h->pre[i]);h->pre[i]=LUA_NOREF;}}
        if(!listener_count(h->pre,h->npre))h->npre=0;
    }else lua_pushinteger(L,id);
    g_hk[id].online_source_guard=1;g_hk[id].online_source_coroutine=coroutine;return 1;
}
static void online_source_enter(Hook *hook,HkRegs *regs) {
    if(!hook->online_source_guard||!g_main_th_set||!pthread_equal(pthread_self(),g_main_th)||online_source_depth>=128)return;
    void *object=(void *)(uintptr_t)regs->x[0];if(!object)return;
    if(hook->online_source_coroutine) {
        void *k=A.object_get_class(object),*field=A.class_get_field_from_name(k,"<>4__this");
        if(!field)field=A.class_get_field_from_name(k,"$this");
        if(!field)return;
        memcpy(&object,(char *)object+A.field_get_offset(field),sizeof object);
    }
    OnlineSource *s=online_source_record(object,0);if(!s)return;
    online_source_stack[online_source_depth++]=(OnlineSourceFrame){.registers=regs,.source=*s};
}
static void online_source_leave(HkRegs *regs) {
    if(!g_main_th_set||!pthread_equal(pthread_self(),g_main_th))return;
    for(int i=online_source_depth-1;i>=0;i--)if(online_source_stack[i].registers==regs){online_source_depth=i;break;}
}
