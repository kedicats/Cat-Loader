#define main archived_bridge_main
#include "bridge_compat_test.c"
#undef main
#include <math.h>

typedef struct {
    Hdr header;void *cached;uint8_t gravity,kinematic,asleep,hooked;
    PTVector position,velocity,angular,impulse;PTQuaternion rotation;
    float speed;uint8_t unscaled;
} BodyFixture;
static int checks,handles,freed,vector_reads,vector_writes,pose_writes,sleep_writes,particle_writes;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"world test line %d: %s\n",__LINE__,#x);abort();}}while(0)
static uint32_t pin(void *o,int weak){(void)weak;assert(o);return ++handles;}
static void release(uint32_t h){assert(h);freed++;}
static void get_v(void *o,PTVector *v){vector_reads++;*v=((BodyFixture *)o)->velocity;}
static void get_a(void *o,PTVector *v){vector_reads++;*v=((BodyFixture *)o)->angular;}
static void get_p(void *o,PTVector *v){vector_reads++;*v=((BodyFixture *)o)->position;}
static void get_r(void *o,PTQuaternion *r){*r=((BodyFixture *)o)->rotation;}
static void set_v(void *o,PTVector *v){vector_writes++;((BodyFixture *)o)->velocity=*v;((BodyFixture *)o)->asleep=0;}
static void set_a(void *o,PTVector *v){vector_writes++;((BodyFixture *)o)->angular=*v;((BodyFixture *)o)->asleep=0;}
static void set_p(void *o,PTVector *v){pose_writes++;((BodyFixture *)o)->position=*v;}
static void set_r(void *o,PTQuaternion *r){pose_writes++;((BodyFixture *)o)->rotation=*r;}
static uint8_t gravity(void *o){return((BodyFixture *)o)->gravity;}
static uint8_t kinematic(void *o){return((BodyFixture *)o)->kinematic;}
static uint8_t sleeping(void *o){return((BodyFixture *)o)->asleep;}
static void set_gravity(void *o,uint8_t v){((BodyFixture *)o)->gravity=v;}
static void sleep_body(void *o){sleep_writes++;((BodyFixture *)o)->asleep=1;((BodyFixture *)o)->impulse=(PTVector){0};}
static void wake_body(void *o){((BodyFixture *)o)->asleep=0;}
static uint8_t unscaled(PTParticleModule *m){return((BodyFixture *)m->system)->unscaled;}
static void set_unscaled(PTParticleModule *m,uint8_t v){particle_writes++;((BodyFixture *)m->system)->unscaled=v;}
static float speed(PTParticleModule *m){return((BodyFixture *)m->system)->speed;}
static void set_speed(PTParticleModule *m,float v){particle_writes++;((BodyFixture *)m->system)->speed=v;}
static BodyFixture body(void){return(BodyFixture){.cached=(void *)1,.gravity=1,.position={5,0,0},.rotation={0,0,0,1},.speed=1.25f};}
static void push_body(BodyFixture *b){LObj *o=lua_newuserdatauv(g_L,sizeof *o,0);o->obj=b;o->h=0;luaL_setmetatable(g_L,MT_OBJ);}
static int add(BodyFixture *b,BodyFixture *enemy){
 lua_settop(g_L,0);lua_pushliteral(g_L,"body_add");push_body(b);if(enemy)push_body(enemy);else lua_pushnil(g_L);
 CHECK(pt_world_add(g_L)==1);int ok=lua_toboolean(g_L,-1);lua_settop(g_L,0);return ok;
}
static void physics(float dt){
 for(int i=0;i<pt_world.count;i++){
  BodyFixture *b=pt_world.bodies[i].rb;if(!b->cached||b->asleep||b->kinematic)continue;
  b->velocity=pt_vadd(b->velocity,b->impulse);b->impulse=(PTVector){0};
  b->position.x+=b->velocity.x*dt;b->position.y+=b->velocity.y*dt;b->position.z+=b->velocity.z*dt;
 }
}
static void step(void){pt_world_before();physics(.02f);pt_world_after();}
static MMethod main_method={.name="get_main",.nparams=0};
static MClass particle_class={.name="ParticleSystem",.methods=&main_method,.nm=1};
static MClass module_class={.name="MainModule",.vsize=sizeof(PTParticleModule)};
static int bad_layout;
static void *boxed_main(void *method,void *o,void **args,void **exception){
 (void)args;CHECK(method==&main_method);*exception=NULL;PTParticleModule module={bad_layout?NULL:o};return boxv(&module_class,&module);
}
static PTQuaternion shader_values[5];static int shader_writes;
static void shader_get(int id,PTQuaternion *v){*v=shader_values[id];}
static void shader_set(int id,PTQuaternion *v){shader_values[id]=*v;shader_writes++;}
int main(void){
 g_log=stdout;g_main_th_set=1;g_main_th=pthread_self();g_scope.id=7;pt.owner=7;pt.active=1;
 g_L=luaL_newstate();luaL_openlibs(g_L);luaL_newmetatable(g_L,MT_OBJ);lua_pop(g_L,1);
 A.gchandle_new=pin;A.gchandle_free=release;A.object_get_class=a_object_get_class;A.object_unbox=a_object_unbox;A.class_get_method_from_name=a_class_get_method_from_name;A.runtime_invoke=boxed_main;
 pt_world.ready=1;pt_world.cached_offset=offsetof(BodyFixture,cached);pt_world.hooked_offset=offsetof(BodyFixture,hooked);
 pt_world.get_velocity=get_v;pt_world.set_velocity=set_v;pt_world.get_angular=get_a;pt_world.set_angular=set_a;pt_world.get_position=get_p;pt_world.set_position=set_p;pt_world.get_rotation=get_r;pt_world.set_rotation=set_r;
 pt_world.get_gravity=gravity;pt_world.set_gravity=set_gravity;pt_world.get_kinematic=kinematic;pt_world.is_sleeping=sleeping;pt_world.sleep=sleep_body;pt_world.wake=wake_body;
 pt_world.particles_ready=1;pt_world.get_unscaled=unscaled;pt_world.set_unscaled=set_unscaled;pt_world.get_particle_speed=speed;pt_world.set_particle_speed=set_speed;
 BodyFixture b=body();b.velocity.x=10;b.angular.y=1;b.impulse.x=3;
 CHECK(add(&b,NULL));CHECK(!b.gravity&&!b.asleep&&b.velocity.x==0);CHECK(b.impulse.x==3);
 step();CHECK(b.asleep&&b.position.x==5);CHECK(pt_world.bodies[0].velocity.x==13);
 int writes=vector_writes,poses=pose_writes,reads=vector_reads;
 for(int i=0;i<100;i++){step();}CHECK(vector_writes==writes&&pose_writes==poses&&vector_reads==reads);
 b.velocity.x=5;b.impulse.x=2;b.asleep=0;step();CHECK(b.asleep&&b.position.x==5);CHECK(pt_world.bodies[0].velocity.x==20);
 pt_world_restore();CHECK(b.gravity&&!b.asleep&&b.velocity.x==20&&b.angular.y==1);CHECK(pt_world.count==0&&handles==freed);
 BodyFixture original_sleep=body();original_sleep.asleep=1;original_sleep.gravity=0;CHECK(add(&original_sleep,NULL));step();pt_world_restore();CHECK(original_sleep.asleep&&!original_sleep.gravity);
 BodyFixture k=body();k.kinematic=1;writes=vector_writes;CHECK(!add(&k,NULL));CHECK(vector_writes==writes&&k.gravity);
 BodyFixture dead=body();CHECK(add(&dead,NULL));dead.cached=NULL;pt_world_before();CHECK(pt_world.count==0&&handles==freed);
 BodyFixture tether=body(),enemy=body();enemy.hooked=1;tether.velocity.x=2;CHECK(add(&tether,&enemy));
 tether.velocity.x=2;tether.asleep=0;step();CHECK(!tether.asleep&&tether.position.x>5);CHECK(pt_world.bodies[0].tethered);
 enemy.hooked=0;step();CHECK(tether.asleep&&!pt_world.bodies[0].tethered);pt_world_restore();CHECK(tether.velocity.x==2);CHECK(handles==freed);
 /* Built-in unscaled player particles replace per-frame Lua Simulate. */
 BodyFixture particle=body();particle.header.klass=&particle_class;
 lua_settop(g_L,0);lua_pushliteral(g_L,"particle_add");push_body(&particle);CHECK(pt_world_particle_add(g_L)==1);CHECK(lua_toboolean(g_L,-1));lua_settop(g_L,0);
 CHECK(particle.unscaled&&particle.speed==1.25f);pt_world_particle_pause(1);CHECK(particle.speed==0);
 writes=particle_writes;for(int i=0;i<100;i++)pt_world_particle_pause(1);CHECK(particle_writes==writes);
 pt_world_particle_pause(0);CHECK(particle.speed==1.25f);pt_world_restore();CHECK(!particle.unscaled&&particle.speed==1.25f);CHECK(handles==freed);
 bad_layout=1;lua_settop(g_L,0);lua_pushliteral(g_L,"particle_add");push_body(&particle);CHECK(pt_world_particle_add(g_L)==1);CHECK(!lua_toboolean(g_L,-1));lua_settop(g_L,0);CHECK(!pt_world.particles_ready);
 /* Many sleeping actors: no velocity/pose writes or vector allocations
  * in the recurring physics path, while fixed dt itself stays unchanged. */
 BodyFixture *crowd=calloc(500,sizeof *crowd);CHECK(crowd!=NULL);
 for(int i=0;i<500;i++){crowd[i]=body();crowd[i].asleep=1;CHECK(add(&crowd[i],NULL));}
 writes=vector_writes;poses=pose_writes;reads=vector_reads;unsigned long skipped=pt_world.sleep_skips;
 for(int i=0;i<100;i++){step();}CHECK(vector_writes==writes&&pose_writes==poses&&vector_reads==reads);
 CHECK(pt_world.sleep_skips-skipped==100000);pt_world_restore();CHECK(handles==freed&&pt_world.count==0);
 /* Render-time world uniforms freeze without touching material colors. */
 pt.active=1;pt_shader.ready=1;pt_shader.hook=0;pt_shader.get_vector=shader_get;pt_shader.set_vector=shader_set;pt.get_time=NULL;
 for(int i=0;i<5;i++){pt_shader.ids[i]=i;shader_values[i]=(PTQuaternion){1.f+i,2.f+i,3.f+i,4.f+i};}
 PTQuaternion expected=shader_values[0];pt_shader_capture();shader_values[0].x=999;int sw=shader_writes;
 pt_shader_render(&g_hk[1]);CHECK(shader_writes==sw);pt_shader_render(&g_hk[0]);CHECK(shader_writes==sw+5);CHECK(shader_values[0].x==expected.x);
 CHECK(shader_values[3].x==0&&shader_values[3].y==0);pt_shader_restore();CHECK(shader_values[3].x==4&&shader_values[3].y==5);
 pt.active=0;sw=shader_writes;pt_shader_render(&g_hk[0]);CHECK(shader_writes==sw);pt_shader.ready=0;
 free(crowd);lua_close(g_L);g_L=NULL;
 printf("PASS native frozen bodies: %d assertions; 500 sleeping bodies x 100 physics steps, zero recurring vector/pose writes; host only\n",checks);return 0;
}
