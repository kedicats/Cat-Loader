/* Frozen dynamic bodies remain dynamic for native parries/forces. Sleep
 * idle bodies instead of rewriting every pose and waking all PhysX actors.
 * Unity binding names and Object fields are resolved at runtime, no offsets
 * from another APK are used. All calls execute on Unity's main thread.
 */
typedef struct {float x,y,z;} PTVector;
typedef struct {float x,y,z,w;} PTQuaternion;
typedef struct {
    void *rb,*eid;uint32_t rb_handle,eid_handle;
    PTVector position,velocity,angular;PTQuaternion rotation;
    uint8_t gravity,asleep,tethered;
} PTFrozenBody;
typedef struct {void *system;} PTParticleModule;
typedef struct {void *object;uint32_t handle;uint8_t unscaled,paused;float pause_speed;} PTPlayerParticle;
static struct {
    int ready,particles_ready,count,particle_count,paused;
    size_t cached_offset,hooked_offset;
    PTFrozenBody bodies[2048];PTPlayerParticle particles[512];
    void (*get_velocity)(void *,PTVector *),(*set_velocity)(void *,PTVector *);
    void (*get_angular)(void *,PTVector *),(*set_angular)(void *,PTVector *);
    void (*get_position)(void *,PTVector *),(*set_position)(void *,PTVector *);
    void (*get_rotation)(void *,PTQuaternion *),(*set_rotation)(void *,PTQuaternion *);
    uint8_t (*get_gravity)(void *),(*get_kinematic)(void *),(*is_sleeping)(void *);
    void (*set_gravity)(void *,uint8_t),(*sleep)(void *),(*wake)(void *);
    uint8_t (*get_unscaled)(PTParticleModule *);
    void (*set_unscaled)(PTParticleModule *,uint8_t);
    float (*get_particle_speed)(PTParticleModule *);
    void (*set_particle_speed)(PTParticleModule *,float);
    unsigned long visits,sleep_skips,active_updates,pose_writes,peak;
    double physics_ms,body_ms;
} pt_world;
static int pt_world_alive(void *object) {
    void *cached=NULL;if(!object)return 0;
    memcpy(&cached,(char *)object+pt_world.cached_offset,sizeof cached);return cached!=NULL;
}
static PTVector pt_vadd(PTVector a,PTVector b){return(PTVector){a.x+b.x,a.y+b.y,a.z+b.z};}
static int pt_vector_changed(PTVector a,PTVector b){return a.x!=b.x||a.y!=b.y||a.z!=b.z;}
static int pt_quat_changed(PTQuaternion a,PTQuaternion b){return a.x!=b.x||a.y!=b.y||a.z!=b.z||a.w!=b.w;}
static void pt_world_particle_pause(int paused) {
    if(!pt_world.particles_ready)return;
    if(pt_world.paused==paused)return;
    pt_world.paused=paused;
    for(int i=0;i<pt_world.particle_count;i++) {
        PTPlayerParticle *p=&pt_world.particles[i];if(!pt_world_alive(p->object))continue;
        PTParticleModule module={p->object};
        if(paused&&!p->paused){p->pause_speed=pt_world.get_particle_speed(&module);pt_world.set_particle_speed(&module,0);p->paused=1;}
        else if(!paused&&p->paused){pt_world.set_particle_speed(&module,p->pause_speed);p->paused=0;}
    }
}
static void pt_world_restore(void) {
    if(!pt_world.ready)return;
    for(int i=0;i<pt_world.count;i++) {
        PTFrozenBody *b=&pt_world.bodies[i];
        if(pt_world_alive(b->rb)) {
            if(!pt_world.get_kinematic(b->rb)&&!b->tethered) {
                PTVector v,a;pt_world.get_velocity(b->rb,&v);pt_world.get_angular(b->rb,&a);
                b->velocity=pt_vadd(b->velocity,v);b->angular=pt_vadd(b->angular,a);
                pt_world.set_velocity(b->rb,&b->velocity);pt_world.set_angular(b->rb,&b->angular);
                if(b->asleep&&!pt_vector_changed(b->velocity,(PTVector){0})&&!pt_vector_changed(b->angular,(PTVector){0}))pt_world.sleep(b->rb);
                else pt_world.wake(b->rb);
            }
            pt_world.set_gravity(b->rb,b->gravity);
        }
        if(b->rb_handle)A.gchandle_free(b->rb_handle);
        if(b->eid_handle)A.gchandle_free(b->eid_handle);
    }
    pt_world.count=0;pt_world_particle_pause(0);
    for(int i=0;i<pt_world.particle_count;i++) {
        PTPlayerParticle *p=&pt_world.particles[i];
        if(pt_world_alive(p->object)){PTParticleModule module={p->object};pt_world.set_unscaled(&module,p->unscaled);}
        if(p->handle)A.gchandle_free(p->handle);
    }
    pt_world.particle_count=0;pt_world.paused=0;
}
static int pt_world_prepare(lua_State *L) {
    if(pt_world.ready){lua_pushboolean(L,1);return 1;}
    if(!A.resolve_icall)return pt_error(L,"Rigidbody icall resolver absent");
    void *object_class=find_class("UnityEngine.Object"),*enemy_class=find_class("EnemyIdentifier");
    void *cached=object_class?A.class_get_field_from_name(object_class,"m_CachedPtr"):NULL;
    void *hooked=enemy_class?A.class_get_field_from_name(enemy_class,"hooked"):NULL;
    if(!cached||!hooked)return pt_error(L,"native object/whiplash fields unavailable");
    if(A.type_get_type(A.field_get_type(hooked))!=T_BOOL)return pt_error(L,"whiplash field type unsupported");
    pt_world.cached_offset=A.field_get_offset(cached);pt_world.hooked_offset=A.field_get_offset(hooked);
    if(pt_world.cached_offset<sizeof(void *)*2||pt_world.cached_offset>1024)return pt_error(L,"native object field layout unsupported");
#define PT_RB(member,name) do {*(void **)(&pt_world.member)=A.resolve_icall("UnityEngine.Rigidbody::" name);if(!pt_world.member)return pt_error(L,"Rigidbody binding absent: " name);}while(0)
    PT_RB(get_velocity,"get_velocity_Injected");PT_RB(set_velocity,"set_velocity_Injected");
    PT_RB(get_angular,"get_angularVelocity_Injected");PT_RB(set_angular,"set_angularVelocity_Injected");
    PT_RB(get_position,"get_position_Injected");PT_RB(set_position,"set_position_Injected");
    PT_RB(get_rotation,"get_rotation_Injected");PT_RB(set_rotation,"set_rotation_Injected");
    PT_RB(get_gravity,"get_useGravity");PT_RB(set_gravity,"set_useGravity");PT_RB(get_kinematic,"get_isKinematic");
    PT_RB(is_sleeping,"IsSleeping");PT_RB(sleep,"Sleep");PT_RB(wake,"WakeUp");
#undef PT_RB
    /* MainModule is a single managed ParticleSystem reference in this Unity
     * ABI. If that contract/binding is absent Lua uses its cached fallback. */
    void *main_module=find_class("MainModule");uint32_t alignment=0;
    if(main_module&&A.class_is_valuetype(main_module)&&A.class_value_size(main_module,&alignment)==sizeof(PTParticleModule)) {
        *(void **)(&pt_world.get_unscaled)=A.resolve_icall("UnityEngine.ParticleSystem/MainModule::get_useUnscaledTime_Injected");
        *(void **)(&pt_world.set_unscaled)=A.resolve_icall("UnityEngine.ParticleSystem/MainModule::set_useUnscaledTime_Injected");
        *(void **)(&pt_world.get_particle_speed)=A.resolve_icall("UnityEngine.ParticleSystem/MainModule::get_simulationSpeed_Injected");
        *(void **)(&pt_world.set_particle_speed)=A.resolve_icall("UnityEngine.ParticleSystem/MainModule::set_simulationSpeed_Injected");
        pt_world.particles_ready=pt_world.get_unscaled&&pt_world.set_unscaled&&pt_world.get_particle_speed&&pt_world.set_particle_speed;
    }
    pt_world.ready=1;lua_pushboolean(L,1);return 1;
}
static int pt_world_add(lua_State *L) {
    if(!pt_world.ready||!pt.active)return pt_error(L,"body registry requires active prepared clock");
    LObj *o=luaL_checkudata(L,2,MT_OBJ);void *rb=o->obj;
    if(!pt_world_alive(rb)||pt_world.get_kinematic(rb)){lua_pushboolean(L,0);return 1;}
    for(int i=0;i<pt_world.count;i++)if(pt_world.bodies[i].rb==rb){lua_pushboolean(L,1);return 1;}
    if(pt_world.count>=2048)return pt_error(L,"frozen body budget exceeded");
    PTFrozenBody *b=&pt_world.bodies[pt_world.count++];memset(b,0,sizeof *b);b->rb=rb;b->rb_handle=A.gchandle_new(rb,0);
    LObj *enemy=luaL_testudata(L,3,MT_OBJ);if(enemy&&enemy->obj){b->eid=enemy->obj;b->eid_handle=A.gchandle_new(enemy->obj,0);}
    b->gravity=pt_world.get_gravity(rb);b->asleep=pt_world.is_sleeping(rb);
    pt_world.get_position(rb,&b->position);pt_world.get_rotation(rb,&b->rotation);
    pt_world.get_velocity(rb,&b->velocity);pt_world.get_angular(rb,&b->angular);
    pt_world.set_gravity(rb,0);PTVector zero={0};pt_world.set_velocity(rb,&zero);pt_world.set_angular(rb,&zero);
    /* Preserve forces already queued this frame; the first Simulate applies
     * them before after() captures their velocity and sleeps the actor. */
    if(b->asleep)pt_world.sleep(rb);
    if((unsigned long)pt_world.count>pt_world.peak)pt_world.peak=pt_world.count;
    lua_pushboolean(L,1);return 1;
}
static int pt_world_particle_add(lua_State *L) {
    if(!pt_world.particles_ready||!pt.active){lua_pushboolean(L,0);return 1;}
    LObj *o=luaL_checkudata(L,2,MT_OBJ);if(!pt_world_alive(o->obj)){lua_pushboolean(L,0);return 1;}
    for(int i=0;i<pt_world.particle_count;i++)if(pt_world.particles[i].object==o->obj){
        PTParticleModule module={o->obj};if(!pt_world.get_unscaled(&module))pt_world.set_unscaled(&module,1);
        lua_pushboolean(L,1);return 1;
    }
    if(pt_world.particle_count>=512)return pt_error(L,"player particle budget exceeded");
    if(pt_world.particle_count==0) {
        /* Verify the actual boxed MainModule reference layout before using
         * the equivalent local struct with injected Unity bindings. */
        void *k=A.object_get_class(o->obj),*method=A.class_get_method_from_name(k,"get_main",0),*exception=NULL;
        void *boxed=method?A.runtime_invoke(method,o->obj,NULL,&exception):NULL,*reference=NULL;
        if(boxed&&!exception)memcpy(&reference,A.object_unbox(boxed),sizeof reference);
        if(reference!=o->obj){pt_world.particles_ready=0;lua_pushboolean(L,0);return 1;}
    }
    PTPlayerParticle *p=&pt_world.particles[pt_world.particle_count++];memset(p,0,sizeof *p);p->object=o->obj;p->handle=A.gchandle_new(o->obj,0);
    PTParticleModule module={o->obj};p->unscaled=pt_world.get_unscaled(&module);pt_world.set_unscaled(&module,1);
    if(pt_world.paused){p->pause_speed=pt_world.get_particle_speed(&module);pt_world.set_particle_speed(&module,0);p->paused=1;}
    lua_pushboolean(L,1);return 1;
}
static void pt_world_remove(int index) {
    PTFrozenBody *b=&pt_world.bodies[index];
    if(b->rb_handle)A.gchandle_free(b->rb_handle);
    if(b->eid_handle)A.gchandle_free(b->eid_handle);
    pt_world.bodies[index]=pt_world.bodies[--pt_world.count];
}
static void pt_world_before(void) {
    for(int i=0;i<pt_world.count;i++) {
        PTFrozenBody *b=&pt_world.bodies[i];if(!pt_world_alive(b->rb)){pt_world_remove(i--);continue;}pt_world.visits++;
        int hooked=pt_world_alive(b->eid)&&*((uint8_t *)b->eid+pt_world.hooked_offset);
        if(hooked) {
            b->tethered=1;pt_world.get_position(b->rb,&b->position);pt_world.get_rotation(b->rb,&b->rotation);
            pt_world.get_velocity(b->rb,&b->velocity);pt_world.get_angular(b->rb,&b->angular);continue;
        }
        if(b->tethered){b->tethered=0;b->velocity=(PTVector){0};b->angular=(PTVector){0};pt_world.get_position(b->rb,&b->position);pt_world.get_rotation(b->rb,&b->rotation);}
        if(pt_world.is_sleeping(b->rb)){pt_world.sleep_skips++;continue;}
        if(pt_world.get_kinematic(b->rb))continue;
        if(pt_world.get_gravity(b->rb))pt_world.set_gravity(b->rb,0);
        PTVector v,a,zero={0};pt_world.get_velocity(b->rb,&v);pt_world.get_angular(b->rb,&a);
        b->velocity=pt_vadd(b->velocity,v);b->angular=pt_vadd(b->angular,a);
        pt_world.set_velocity(b->rb,&zero);pt_world.set_angular(b->rb,&zero);
        /* Keep awake until Simulate: AddForce has a pending PhysX force
         * accumulator which Sleep would discard before it is applied. */
    }
}
static void pt_world_after(void) {
    for(int i=0;i<pt_world.count;i++) {
        PTFrozenBody *b=&pt_world.bodies[i];if(!pt_world_alive(b->rb)){pt_world_remove(i--);continue;}if(b->tethered)continue;
        if(pt_world.is_sleeping(b->rb)){pt_world.sleep_skips++;continue;}
        if(pt_world.get_kinematic(b->rb))continue;
        PTVector v,a,p,zero={0};PTQuaternion r;
        pt_world.get_velocity(b->rb,&v);pt_world.get_angular(b->rb,&a);b->velocity=pt_vadd(b->velocity,v);b->angular=pt_vadd(b->angular,a);
        pt_world.get_position(b->rb,&p);pt_world.get_rotation(b->rb,&r);
        pt_world.set_velocity(b->rb,&zero);pt_world.set_angular(b->rb,&zero);
        if(pt_vector_changed(p,b->position)){pt_world.set_position(b->rb,&b->position);pt_world.pose_writes++;}
        if(pt_quat_changed(r,b->rotation)){pt_world.set_rotation(b->rb,&b->rotation);pt_world.pose_writes++;}
        pt_world.sleep(b->rb);pt_world.active_updates++;
    }
}
