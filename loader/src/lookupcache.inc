/* Immutable IL2CPP metadata only: no managed objects, Lua refs or code pointers.
 * Direct-mapped, bounded caches. Worker/native threads always use raw lookup.
 * Candidate lists preserve original ordering; argument compatibility is never
 * cached, since nil, strings and derived references change overload selection.
 */
#define ML_CACHE_NAME 160
#define ML_METHOD_CACHE_SIZE 2048
#define ML_FIELD_CACHE_SIZE 4096
#define ML_CLASS_CACHE_SIZE 512
#define ML_METHOD_CANDIDATES 16
typedef struct {void *klass;uint64_t hash;int argc,mode,count;char name[ML_CACHE_NAME];void *methods[ML_METHOD_CANDIDATES];} MLMethodCache;
typedef struct {void *klass,*field;uint64_t hash;char name[ML_CACHE_NAME];} MLFieldCache;
typedef struct {void *klass;uint64_t hash;char name[256];} MLClassCache;
static MLMethodCache ml_methods[ML_METHOD_CACHE_SIZE];
static MLFieldCache ml_fields[ML_FIELD_CACHE_SIZE];
static MLClassCache ml_classes[ML_CLASS_CACHE_SIZE];
/* Index only zero-argument getter names, including inherited ones.
 * A negative bit is conclusive. Positive bits always use exact matching. */
typedef struct {void *klass;uint64_t bits[8];} MLGetters;
static MLGetters ml_getters[256];
static pthread_t ml_cache_thread;
static int ml_cache_ready;
static uint64_t ml_method_hits,ml_field_hits,ml_class_hits,ml_cache_misses;
static void ml_cache_start(void){
    __atomic_store_n(&ml_cache_ready,0,__ATOMIC_RELEASE);
    memset(ml_getters,0,sizeof ml_getters);
    memset(ml_methods,0,sizeof ml_methods);memset(ml_fields,0,sizeof ml_fields);memset(ml_classes,0,sizeof ml_classes);
    ml_method_hits=ml_field_hits=ml_class_hits=ml_cache_misses=0;
    ml_cache_thread=pthread_self();__atomic_store_n(&ml_cache_ready,1,__ATOMIC_RELEASE);
}
static int ml_cache_allowed(void){
#ifdef ML_LOOKUP_CACHE_DISABLED
    return 0;
#else
    return __atomic_load_n(&ml_cache_ready,__ATOMIC_ACQUIRE)&&pthread_equal(pthread_self(),ml_cache_thread);
#endif
}
static uint64_t ml_key(void *klass,const char *name){
    uint64_t h=UINT64_C(1469598103934665603)^(uint64_t)(uintptr_t)klass;
    for(const unsigned char *p=(const unsigned char*)name;*p;p++){h^=*p;h*=UINT64_C(1099511628211);}return h;
}
static MLGetters *ml_getter_slot(void *klass){
    uintptr_t key=(uintptr_t)klass;
    return &ml_getters[((key>>4)^(key>>12))&255];
}
static int ml_getter_absent(void *klass,const char *key){
    if(!ml_cache_allowed())return 0;
    MLGetters *slot=ml_getter_slot(klass);
    if(slot->klass!=klass)return 0;
    uint64_t bit=ml_key(NULL,key);
    return !(slot->bits[(bit>>6)&7] & (UINT64_C(1)<<(bit&63)));
}
static MLMethodCache *ml_method_candidates(void *klass,const char *name,int argc,int mode){
    if(!ml_cache_allowed()||strlen(name)>=ML_CACHE_NAME)return NULL;
    uint64_t h=ml_key(klass,name)^(uint64_t)(unsigned)(argc+17)*131u^(uint64_t)(unsigned)(mode+2)*719u;
    MLMethodCache *entry=&ml_methods[h&(ML_METHOD_CACHE_SIZE-1)];
    if(entry->klass==klass&&entry->hash==h&&entry->argc==argc&&entry->mode==mode&&!strcmp(entry->name,name)){ml_method_hits++;return entry;}
    MLGetters *index=NULL;
    MLGetters building={0};
    if(!argc && !strncmp(name,"get_",4)){
        index=ml_getter_slot(klass);
        if(index->klass==klass)index=NULL;
    }
    ml_cache_misses++;entry->klass=NULL;int count=0;
    for(void *k=klass;k;k=A.class_get_parent(k)){
        void *it=NULL,*m;
        while((m=A.class_get_methods(k,&it))){
            const char *n=A.method_get_name(m);
            if(index && n && !strncmp(n,"get_",4)){
                uint64_t bit=ml_key(NULL,n+4);
                building.bits[(bit>>6)&7]|=UINT64_C(1)<<(bit&63);
            }
            if(!n||strcmp(n,name)||(int)A.method_get_param_count(m)!=argc||A.method_is_generic(m))continue;
            uint32_t flags=0;int st=(A.method_get_flags(m,&flags)&0x10)!=0;if(mode>=0&&st!=mode)continue;
            if(count==ML_METHOD_CANDIDATES)return NULL; /* never cache a truncated overload set */
            entry->methods[count++]=m;
        }
    }
    if(index){building.klass=klass;*index=building;}
    entry->hash=h;entry->argc=argc;entry->mode=mode;entry->count=count;memcpy(entry->name,name,strlen(name)+1);entry->klass=klass;
    return entry;
}
static void *ml_cached_field(void *klass,const char *name){
    if(!ml_cache_allowed()||strlen(name)>=ML_CACHE_NAME)return A.class_get_field_from_name(klass,name);
    uint64_t h=ml_key(klass,name);MLFieldCache *entry=&ml_fields[h&(ML_FIELD_CACHE_SIZE-1)];
    if(entry->klass==klass&&entry->hash==h&&!strcmp(entry->name,name)){ml_field_hits++;return entry->field;}
    ml_cache_misses++;void *field=A.class_get_field_from_name(klass,name);
    entry->klass=klass;entry->hash=h;entry->field=field;memcpy(entry->name,name,strlen(name)+1);return field;
}
static void *ml_cached_class(const char *name){
    if(!ml_cache_allowed()||strlen(name)>=sizeof ml_classes[0].name)return NULL;
    uint64_t h=ml_key(NULL,name);MLClassCache *entry=&ml_classes[h&(ML_CLASS_CACHE_SIZE-1)];
    if(entry->klass&&entry->hash==h&&!strcmp(entry->name,name)){ml_class_hits++;return entry->klass;}ml_cache_misses++;return NULL;
}
static void ml_remember_class(const char *name,void *klass){
    if(!klass||!ml_cache_allowed()||strlen(name)>=sizeof ml_classes[0].name)return;
    uint64_t h=ml_key(NULL,name);MLClassCache *entry=&ml_classes[h&(ML_CLASS_CACHE_SIZE-1)];
    entry->klass=klass;entry->hash=h;memcpy(entry->name,name,strlen(name)+1);
}
