/* Real per-mod Lua callbacks and bridge metadata paths; no Unity/GPU timing. */
#define ML_LOOKUP_TEST_EMBED 1
#include "lookup_cache_test.c"
static void *no_work(void *self,void **args,void **exception){(void)self;(void)args;(void)exception;return NULL;}
static int cmp_double(const void *a,const void *b){double x=*(double*)a,y=*(double*)b;return(x>y)-(x<y);}
static void frame(void){
    log_batch_begin();
    for(int i=0;i<g_nmods;i++){
        assert(g_mods[i].upd!=LUA_NOREF);lua_rawgeti(g_L,LUA_REGISTRYINDEX,g_mods[i].upd);lua_pushnumber(g_L,.016);
        assert(docall_owned(g_L,1,0,g_mods[i].owner,g_mods[i].name,"on_update")==LUA_OK);
    }
    log_batch_end();
}
int main(int argc,char **argv){
    int mods=argc>1?atoi(argv[1]):1,width=argc>2?atoi(argv[2]):64,frames=argc>3?atoi(argv[3]):400;
    const char *workload=argc>4?argv[4]:"bridge";assert(mods>=1&&mods<=32&&width>=1&&width<=1024&&frames>=10);
    bind_fixture();static MMethod methods[1025];static char names[1025][32];static MClass klass;
    for(int i=0;i<=width;i++){
        snprintf(names[i],sizeof names[i],i==width?"Work":"filler_%d",i);
        methods[i]=(MMethod){.methodPointer=no_work,.name=names[i],.ret=&T_void,.fn=no_work};
        if(i==width){methods[i].nparams=1;methods[i].params[0]=&T_i32;}
    }
    klass=(MClass){.ns="Test",.name="Benchmark",.parent=&C_Cam,.methods=methods,.nm=width+1};
    ((Hdr*)g_cam)->klass=&klass;push_obj(g_L,g_cam);lua_setglobal(g_L,"BENCH_OBJECT");
    const char *body=!strcmp(workload,"noop")?"function on_update(dt)end":
      !strcmp(workload,"logging")?"function on_update(dt)for i=1,8 do log('benchmark INFO')end end":
      !strcmp(workload,"errors")?"function on_update(dt)for i=1,8 do log('[ERROR] benchmark ERROR')end end":
      !strcmp(workload,"churn")?"local o=BENCH_OBJECT;local n=(tonumber(MOD_NAME:match('%d+'))or 0)*1000000;function on_update(dt)for i=1,16 do n=n+1;local v=o['missing_'..n]end end":
      !strcmp(workload,"alloc")?"local o=BENCH_OBJECT;function on_update(dt)for i=1,64 do local t={o.hp,i,dt};o:Work(t[1])end end":
      "local o=BENCH_OBJECT;function on_update(dt)for i=1,64 do local n=o.hp;o:Work(n)end;il2cpp.class('Test.Cam')end";
    for(int i=0;i<mods;i++){char name[32];snprintf(name,sizeof name,"bench%d",i);load_mod_ex(g_L,name,(const unsigned char*)body,strlen(body));}
    assert(g_nmods==mods);double cold=now_s();frame();cold=(now_s()-cold)*1e6;
    for(int i=0;i<50;i++)frame();
    unsigned long before=method_walks;double *samples=calloc((size_t)frames,sizeof(double));assert(samples);
    for(int f=0;f<frames;f++){
        double start=now_s();
        frame();samples[f]=(now_s()-start)*1e6;
    }
    qsort(samples,(size_t)frames,sizeof(double),cmp_double);
    printf("{\"mods\":%d,\"metadata_width\":%d,\"frames\":%d,\"workload\":\"%s\",\"p50_us\":%.3f,\"p95_us\":%.3f,\"p99_us\":%.3f,\"cold_frame_us\":%.3f,\"method_iterations\":%lu,\"lua_kib\":%d,\"cache_bytes\":%zu,\"callbacks\":%d}\n",
      mods,width,frames,workload,samples[frames/2],samples[(int)(frames*.95)],samples[(int)(frames*.99)],cold,method_walks-before,lua_gc(g_L,LUA_GCCOUNT),sizeof ml_methods+sizeof ml_fields+sizeof ml_classes+sizeof ml_getters,mods*frames);
    free(samples);lua_close(g_L);if(g_log)fclose(g_log);return 0;
}
