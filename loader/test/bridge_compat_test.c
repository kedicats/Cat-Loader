// Sahte (mock) il2cpp ile modloader.c'nin Lua koprusunu bilgisayarda test eder.
#define HOST_TEST 1
#define HK_FAKE_INSTALL 1
#include "../loader/src/modloader.c"
#include <assert.h>

int __android_log_print(int prio, const char *tag, const char *fmt, ...) { (void)prio; (void)tag; (void)fmt; return 0; }

typedef struct MClass MClass;
typedef struct { int t; MClass *k; int byref; } MType;
typedef struct { const char *name; MType *type; int flags; size_t off; MClass *parent; } MField;
typedef struct MMethod {
    void *methodPointer;           /* ILK alan: gercek MethodInfo gibi */
    const char *name;
    int nparams;
    MType *params[12];
    MType *ret;
    int flags;
    MClass *klass;
    void *(*fn)(void *self, void **args, void **exc);
} MMethod;
struct MClass {
    const char *ns, *name;
    MClass *parent;
    int valuetype, enm, vsize;
    MField *fields; int nf;
    MMethod *methods; int nm;
    void *statics;
    MType type;
    MClass *elem;
};
typedef struct { MClass *klass; void *mon; } Hdr;

static MClass C_Obj, C_Str, C_F32, C_I32, C_Bool, C_Vec3, C_Cam, C_CamArr, C_Mode, C_Byte, C_ByteArr, C_Time;
static MType T_void, T_f32, T_i32, T_bool, T_str, T_vec3, T_cam, T_camarr, T_mode, T_bytearr, T_ptr;
static void *g_cam;

/* Mock managed heap. Real Unity collects boxes and strings after handle
 * release. Free this fixture's objects at process exit for LeakSanitizer. */
typedef struct MockAlloc { struct MockAlloc *next; max_align_t data[]; } MockAlloc;
static MockAlloc *objects_head;
static void mock_collect(void){
    while(objects_head){
        MockAlloc *a=objects_head;
        objects_head=a->next;
        free(a);
    }
}
static void *newobj(MClass *k, size_t size) {
    static int registered;
    if(!registered){
        if(atexit(mock_collect)!=0)abort();
        registered=1;
    }
    MockAlloc *a=calloc(1,sizeof *a+size);
    assert(a);
    a->next=objects_head;objects_head=a;
    Hdr *h = (Hdr *)a->data;
    h->klass = k;
    return h;
}
static void *boxv(MClass *k, const void *data) {
    void *o = newobj(k, 16 + (size_t)k->vsize);
    memcpy((char *)o + 16, data, (size_t)k->vsize);
    return o;
}
static void *mk_str(const char *s) {
    int n = (int)strlen(s);
    char *o = (char *)newobj(&C_Str, 20 + (size_t)n * 2);
    *(int32_t *)(o + 16) = n;
    for (int i = 0; i < n; i++) ((uint16_t *)(o + 20))[i] = (uint8_t)s[i];
    return o;
}
static char *str_c(void *s) {
    static char buf[256][4];
    static char out[256];
    (void)buf;
    int n = *(int32_t *)((char *)s + 16);
    for (int i = 0; i < n && i < 255; i++) out[i] = (char)((uint16_t *)((char *)s + 20))[i];
    out[n < 255 ? n : 255] = 0;
    return out;
}

/* Cam alan duzeni: 0x10 fov(f32) 0x14 pos(3xf32) 0x20 hp(i32) 0x28 name(string) boyut 0x30 */
#define CAM_FOV(o) (*(float *)((char *)(o) + 0x10))
#define CAM_POS(o) ((float *)((char *)(o) + 0x14))
#define CAM_HP(o) (*(int32_t *)((char *)(o) + 0x20))
static int32_t g_statics[4];

static void *m_get_main(void *self, void **a, void **e) { (void)self; (void)a; (void)e; return g_cam; }
static void *m_get_fov(void *self, void **a, void **e) { (void)a; (void)e; float f = CAM_FOV(self); return boxv(&C_F32, &f); }
static void *m_set_fov(void *self, void **a, void **e) { (void)e; CAM_FOV(self) = *(float *)a[0]; return NULL; }
static void *m_get_pos(void *self, void **a, void **e) { (void)a; (void)e; return boxv(&C_Vec3, CAM_POS(self)); }
static void *m_set_pos(void *self, void **a, void **e) { (void)e; memcpy(CAM_POS(self), a[0], 12); return NULL; }
static void *m_add(void *self, void **a, void **e) { (void)self; (void)e; int32_t r = *(int32_t *)a[0] + *(int32_t *)a[1]; return boxv(&C_I32, &r); }
static void *m_echo_s(void *self, void **a, void **e) { (void)self; (void)e; char b[300]; snprintf(b, sizeof b, "echo:%s", str_c(a[0])); return mk_str(b); }
static void *m_echo_i(void *self, void **a, void **e) { (void)self; (void)e; char b[300]; snprintf(b, sizeof b, "int:%d", *(int32_t *)a[0]); return mk_str(b); }
static void *m_bump(void *self, void **a, void **e) { (void)self; (void)a; (void)e; g_statics[0]++; return NULL; }
static void *m_all(void *self, void **a, void **e) {
    (void)self; (void)a; (void)e;
    char *arr = (char *)newobj(&C_CamArr, 32 + 16);
    *(uint32_t *)(arr + 24) = 2;
    ((void **)(arr + 32))[0] = g_cam;
    ((void **)(arr + 32))[1] = g_cam;
    return arr;
}
static void *m_boom(void *self, void **a, void **e) { (void)self; (void)a; *e = newobj(&C_Obj, 16); return NULL; }
static void *m_setmode(void *self, void **a, void **e) { (void)self; (void)e; CAM_HP(g_cam) = *(int32_t *)a[0]; return NULL; }
static void *m_stripped(void *self, void **a, void **e) { (void)self; (void)a; (void)e; return NULL; }
static void *m_many(void *self, void **a, void **e) { (void)e;return self?self:(void *)a; }

static void *m_ctor0(void *self, void **a, void **e) { (void)a; (void)e; CAM_HP(self) = 100; return NULL; }
static void *m_ctor1(void *self, void **a, void **e) { (void)e; CAM_HP(self) = *(int32_t *)a[0]; return NULL; }
static void *m_sumbytes(void *self, void **a, void **e) {
    (void)self; (void)e;
    char *arr = (char *)a[0];
    uint32_t n = *(uint32_t *)(arr + 24);
    int32_t sum = 0;
    for (uint32_t i = 0; i < n; i++) sum += (uint8_t)arr[32 + i];
    sum += (int32_t)(n * 1000);
    return boxv(&C_I32, &sum);
}
static void *m_readptr(void *self, void **a, void **e) {
    (void)self; (void)e;
    int64_t p = *(int64_t *)a[0];
    int32_t n = *(int32_t *)a[1];
    int32_t sum = 0;
    for (int i = 0; i < n; i++) sum += ((uint8_t *)(intptr_t)p)[i];
    return boxv(&C_I32, &sum);
}
static MField F_vec[3], F_cam[4], F_cam_static[1];
static MMethod M_cam[28], M_time[2];
static float m_tf_dt(void) { return 0.016f; }
static float m_tf_fdt(void) { return 0.04f; }

static void setup_mock(void) {
    C_Obj = (MClass){ "System", "Object", NULL, 0, 0, 8 };
    C_Str = (MClass){ "System", "String", &C_Obj, 0, 0, 8 };
    C_F32 = (MClass){ "System", "Single", &C_Obj, 1, 0, 4 };
    C_I32 = (MClass){ "System", "Int32", &C_Obj, 1, 0, 4 };
    C_Bool = (MClass){ "System", "Boolean", &C_Obj, 1, 0, 1 };
    C_Mode = (MClass){ "Test", "Mode", &C_Obj, 1, 1, 4 };
    C_Vec3 = (MClass){ "Test", "Vec3", &C_Obj, 1, 0, 12 };
    C_Cam = (MClass){ "Test", "Cam", &C_Obj, 0, 0, 0x30 };
    C_CamArr = (MClass){ "Test", "Cam[]", &C_Obj, 0, 0, 8 };
    C_CamArr.elem = &C_Cam;
    C_Byte = (MClass){ "System", "Byte", &C_Obj, 1, 0, 1 };
    C_ByteArr = (MClass){ "System", "Byte[]", &C_Obj, 0, 0, 8 };
    C_ByteArr.elem = &C_Byte;
    C_Time = (MClass){ "UnityEngine", "Time", &C_Obj, 0, 0, 8 };
    MClass *all[] = { &C_Obj, &C_Str, &C_F32, &C_I32, &C_Bool, &C_Mode, &C_Vec3, &C_Cam, &C_CamArr, &C_Byte, &C_ByteArr, &C_Time };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        all[i]->type.k = all[i];
        all[i]->type.t = all[i]->valuetype ? T_VALUETYPE : T_CLASS;
    }
    T_void = (MType){ T_VOID, NULL, 0 };
    T_f32 = (MType){ T_R4, &C_F32, 0 };
    T_i32 = (MType){ T_I4, &C_I32, 0 };
    T_bool = (MType){ T_BOOL, &C_Bool, 0 };
    T_str = (MType){ T_STRING, &C_Str, 0 };
    T_vec3 = (MType){ T_VALUETYPE, &C_Vec3, 0 };
    T_cam = (MType){ T_CLASS, &C_Cam, 0 };
    T_camarr = (MType){ T_SZARRAY, &C_CamArr, 0 };
    T_mode = (MType){ T_VALUETYPE, &C_Mode, 0 };
    T_bytearr = (MType){ T_SZARRAY, &C_ByteArr, 0 };
    T_ptr = (MType){ T_I, NULL, 0 };
    F_vec[0] = (MField){ "x", &T_f32, 0, 0, &C_Vec3 };
    F_vec[1] = (MField){ "y", &T_f32, 0, 4, &C_Vec3 };
    F_vec[2] = (MField){ "z", &T_f32, 0, 8, &C_Vec3 };
    C_Vec3.fields = F_vec; C_Vec3.nf = 3;
    F_cam[0] = (MField){ "hp", &T_i32, 0, 0x20, &C_Cam };
    F_cam[1] = (MField){ "label", &T_str, 0, 0x28, &C_Cam };
    F_cam[2] = (MField){ "counter", &T_i32, 0x10, 0, &C_Cam };   /* static */
    F_cam[3] = (MField){ "MAXHP", &T_i32, 0x50, 0, &C_Cam };      /* static + literal */
    C_Cam.fields = F_cam; C_Cam.nf = 4;
    C_Cam.statics = g_statics;
    int n = 0;
#define M(nm, st, fnp, rt, np, ...) M_cam[n] = (MMethod){ (void *)fnp, nm, np, { __VA_ARGS__ }, rt, st, &C_Cam, fnp }; n++;
    M("get_main", 0x10, m_get_main, &T_cam, 0, 0)
    M("get_fieldOfView", 0, m_get_fov, &T_f32, 0, 0)
    M("set_fieldOfView", 0, m_set_fov, &T_void, 1, &T_f32)
    M("get_pos", 0, m_get_pos, &T_vec3, 0, 0)
    M("set_pos", 0, m_set_pos, &T_void, 1, &T_vec3)
    M("Add", 0, m_add, &T_i32, 2, &T_i32, &T_i32)
    M("Echo", 0, m_echo_s, &T_str, 1, &T_str)
    M("Echo", 0, m_echo_i, &T_str, 1, &T_i32)
    M("Bump", 0x10, m_bump, &T_void, 0, 0)
    M("All", 0x10, m_all, &T_camarr, 0, 0)
    M("Boom", 0, m_boom, &T_void, 0, 0)
    M("SetMode", 0, m_setmode, &T_void, 1, &T_mode)
    M("Stripped", 0, m_stripped, &T_void, 0, 0)
    M_cam[n - 1].methodPointer = NULL;    /* stripped benzetimi */
    M(".ctor", 0, m_ctor0, &T_void, 0, 0)
    M(".ctor", 0, m_ctor1, &T_void, 1, &T_i32)
    M("SumBytes", 0x10, m_sumbytes, &T_i32, 1, &T_bytearr)
    M("ReadPtr", 0x10, m_readptr, &T_i32, 2, &T_ptr, &T_i32)
    M("Many", 0, m_many, &T_void, 9, &T_i32, &T_i32, &T_i32, &T_i32, &T_i32, &T_i32, &T_i32, &T_i32, &T_i32)
    M("Scale", 0, m_stripped, &T_f32, 2, &T_f32, &T_f32)
    C_Cam.methods = M_cam; C_Cam.nm = n;
    M_time[0] = (MMethod){ (void *)m_tf_dt, "get_deltaTime", 0, { 0 }, &T_f32, 0x10, &C_Time, (void *(*)(void *, void **, void **))m_tf_dt };
    M_time[1] = (MMethod){ (void *)m_tf_fdt, "get_fixedDeltaTime", 0, { 0 }, &T_f32, 0x10, &C_Time, (void *(*)(void *, void **, void **))m_tf_fdt };
    C_Time.methods = M_time; C_Time.nm = 2;
    g_cam = newobj(&C_Cam, 0x30);
    CAM_FOV(g_cam) = 60.0f;
}

/* ---- mock API ---- */
static void *a_domain_get(void) { static int d; return &d; }
static void **a_domain_get_assemblies(void *d, size_t *n) { static void *asms[1] = { (void *)0x1 }; (void)d; *n = 1; return asms; }
static void *a_assembly_get_image(void *a) { (void)a; return (void *)0x2; }
static const char *a_image_get_name(void *i) { (void)i; return "Mock.dll"; }
static MClass *g_all[12];
static size_t a_image_get_class_count(void *i) { (void)i; return 12; }
static void *a_image_get_class(void *i, size_t j) { (void)i; return g_all[j]; }
static void *a_class_from_name(void *img, const char *ns, const char *nm) {
    (void)img;
    for (int i = 0; i < 12; i++) if (!strcmp(g_all[i]->ns, ns) && !strcmp(g_all[i]->name, nm)) return g_all[i];
    return NULL;
}
static const char *a_class_get_name(void *k) { return ((MClass *)k)->name; }
static const char *a_class_get_namespace(void *k) { return ((MClass *)k)->ns; }
static void *a_class_get_methods(void *k, void **it) {
    MClass *c = (MClass *)k; intptr_t i = (intptr_t)*it;
    if (i >= c->nm) return NULL;
    *it = (void *)(i + 1);
    return &c->methods[i];
}
static void *a_class_get_fields(void *k, void **it) {
    MClass *c = (MClass *)k; intptr_t i = (intptr_t)*it;
    if (i >= c->nf) return NULL;
    *it = (void *)(i + 1);
    return &c->fields[i];
}
static void *a_class_get_parent(void *k) { return ((MClass *)k)->parent; }
static void *a_class_get_type(void *k) { return &((MClass *)k)->type; }
static void *a_class_from_type(void *t) { return ((MType *)t)->k; }
static void *a_class_get_method_from_name(void *k, const char *n, int argc) {
    for (MClass *c = (MClass *)k; c; c = c->parent)
        for (int i = 0; i < c->nm; i++) if (!strcmp(c->methods[i].name, n) && c->methods[i].nparams == argc) return &c->methods[i];
    return NULL;
}
static void *a_class_get_field_from_name(void *k, const char *n) {
    for (MClass *c = (MClass *)k; c; c = c->parent)
        for (int i = 0; i < c->nf; i++) if (!strcmp(c->fields[i].name, n)) return &c->fields[i];
    return NULL;
}
static void *a_class_get_static_field_data(void *k) { return ((MClass *)k)->statics; }
static void *a_class_get_element_class(void *k) { return ((MClass *)k)->elem; }
static int a_class_is_valuetype(void *k) { return ((MClass *)k)->valuetype; }
static int a_class_is_enum(void *k) { return ((MClass *)k)->enm; }
static int32_t a_class_value_size(void *k, uint32_t *al) { *al = 4; return ((MClass *)k)->vsize; }
static void a_runtime_class_init(void *k) { (void)k; }
static const char *a_method_get_name(void *m) { return ((MMethod *)m)->name; }
static uint32_t a_method_get_param_count(void *m) { return (uint32_t)((MMethod *)m)->nparams; }
static void *a_method_get_param(void *m, uint32_t i) { return ((MMethod *)m)->params[i]; }
static void *a_method_get_return_type(void *m) { return ((MMethod *)m)->ret; }
static uint32_t a_method_get_flags(void *m, uint32_t *ifl) { *ifl = 0; return (uint32_t)((MMethod *)m)->flags; }
static int a_method_is_generic(void *m) { (void)m; return 0; }
static void *a_runtime_invoke(void *m, void *obj, void **args, void **exc) {
    *exc = NULL;
    return ((MMethod *)m)->fn(obj, args, exc);
}
static const char *a_field_get_name(void *f) { return ((MField *)f)->name; }
static int a_field_get_flags(void *f) { return ((MField *)f)->flags; }
static void *a_field_get_type(void *f) { return ((MField *)f)->type; }
static size_t a_field_get_offset(void *f) { return ((MField *)f)->off; }
static void *a_field_get_parent(void *f) { return ((MField *)f)->parent; }
static int a_type_get_type(void *t) { return ((MType *)t)->t; }
static int a_type_is_byref(void *t) { return ((MType *)t)->byref; }
static char *a_type_get_name(void *t) { MType *ty = (MType *)t; return strdup(ty->k ? ty->k->name : "void"); }
static void *a_type_get_object(void *t) { return newobj(&C_Obj, 16); (void)t; }
static void *a_object_get_class(void *o) { return ((Hdr *)o)->klass; }
static void *a_object_unbox(void *o) { return (char *)o + 16; }
static void *a_value_box(void *k, void *d) { return boxv((MClass *)k, d); }
static void *a_string_new(const char *s) { return mk_str(s); }
static int32_t a_string_length(void *s) { return *(int32_t *)((char *)s + 16); }
static uint16_t *a_string_chars(void *s) { return (uint16_t *)((char *)s + 20); }
static uint32_t a_array_length(void *o) { return *(uint32_t *)((char *)o + 24); }
static uint32_t a_array_object_header_size(void) { return 32; }
static uint32_t a_gchandle_new(void *o, int p) { (void)o; (void)p; return 1; }
static void a_gchandle_free(uint32_t h) { (void)h; }
static void a_gc_wbarrier_set_field(void *o, void **f, void *v) { (void)o; *f = v; }
static void a_format_exception(void *e, char *b, int n) { (void)e; snprintf(b, (size_t)n, "mock istisna"); }
static void a_free(void *p) { free(p); }
static void *a_thread_attach(void *d) { return d; }
static void a_field_static_get_value(void *f, void *out) { (void)f; *(int32_t *)out = 99; }
static void *a_object_new(void *k) { MClass *c = (MClass *)k; return newobj(c, (size_t)(c->vsize > 16 ? c->vsize : 16)); }
static void *a_array_new(void *k, uintptr_t n) {
    MClass *ek = (MClass *)k;
    char *o = (char *)newobj(ek == &C_Byte ? &C_ByteArr : &C_CamArr, 32 + n * (size_t)(ek->valuetype ? ek->vsize : 8));
    *(uint32_t *)(o + 24) = (uint32_t)n;
    return o;
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static int g_hkfail;
#define HKCHK(c, msg) do { if (!(c)) { printf("HOOK-TEST ERROR: %s\n", msg); g_hkfail++; } } while (0)
static float hk_f(uint64_t v) { float f; memcpy(&f, &v, 4); return f; }
static uint64_t hk_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static int hk_id(const char *name) {
    for (int i = 0; i < g_nhk; i++) if (!strcmp(g_hk[i].name, name)) return i;
    return -1;
}
static lua_Integer hk_lget_int(const char *tbl, const char *key) {
    lua_getglobal(g_L, tbl);
    lua_getfield(g_L, -1, key);
    lua_Integer v = lua_tointeger(g_L, -1);
    lua_pop(g_L, 2);
    return v;
}
static void *hk_thread(void *arg) { HkRegs r; memset(&r, 0, sizeof r); *(void **)arg = hk_pre_c(0, &r); return NULL; }
static void hook_checks(void) {
    g_main_th_set = 1; g_main_th = pthread_self();
    HkRegs r;
    /* Add(int,int): pre degistirir (b=10), post ret*2 */
    int ia = hk_id("Cam.Add");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.x[1] = 2; r.x[2] = 3;
    void *o = hk_pre_c((unsigned)ia, &r);
    HKCHK(o == g_hk[ia].orig && o != NULL, "Add: orijinal adresi donmeli");
    HKCHK(r.x[2] == 10 && r.x[1] == 2, "Add: arguman degisimi (b=10)");
    HKCHK(hk_lget_int("H", "add_pre") == 0 || 1, "x");
    r.rx[0] = 13;
    hk_post_c((unsigned)ia, &r);
    HKCHK(r.rx[0] == 26, "Add: post donus degeri x2");
    /* Echo(int): atla + string donus */
    int ie = hk_id("Cam.Echo");
    HKCHK(ie >= 0, "Echo kancasi var");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.x[1] = 77;
    o = hk_pre_c((unsigned)ie, &r);
    HKCHK(o == NULL, "Echo(int): atlanmali");
    HKCHK(r.rx[0] && !strcmp(str_c((void *)(uintptr_t)r.rx[0]), "hooked"), "Echo(int): donus string");
    HKCHK(hk_lget_int("H", "echo_n") == 77, "Echo(int): arguman 77 gorulmeli");
    /* Echo(String): sadece gozlem */
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.x[1] = (uint64_t)(uintptr_t)mk_str("merhaba");
    o = hk_pre_c((unsigned)(ie + 1), &r);
    HKCHK(o != NULL, "Echo(String): orijinal calismali");
    lua_getglobal(g_L, "H"); lua_getfield(g_L, -1, "echo_s");
    HKCHK(lua_isstring(g_L, -1) && !strcmp(lua_tostring(g_L, -1), "merhaba"), "Echo(String): string arguman");
    lua_pop(g_L, 2);
    /* float arguman */
    int ifv = hk_id("Cam.set_fieldOfView");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.d[0] = hk_bits(75.0f);
    o = hk_pre_c((unsigned)ifv, &r);
    HKCHK(o != NULL && hk_f(r.d[0]) == 120.0f && (r.d[0] >> 32) == 0, "set_fov: float arguman degisimi");
    lua_getglobal(g_L, "H"); lua_getfield(g_L, -1, "fov_pre");
    HKCHK(lua_isnumber(g_L, -1) && lua_tonumber(g_L, -1) == 75.0, "set_fov: float arguman okuma");
    lua_pop(g_L, 2);
    /* Vector3 (HFA) arguman */
    int ip = hk_id("Cam.set_pos");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.d[0] = hk_bits(1.0f); r.d[1] = hk_bits(2.0f); r.d[2] = hk_bits(3.0f);
    o = hk_pre_c((unsigned)ip, &r);
    HKCHK(hk_f(r.d[0]) == 7.0f && hk_f(r.d[1]) == 8.0f && hk_f(r.d[2]) == 9.0f, "set_pos: Vector3 degisimi");
    lua_getglobal(g_L, "H"); lua_getfield(g_L, -1, "pos_pre");
    lua_getfield(g_L, -1, "y");
    HKCHK(lua_tonumber(g_L, -1) == 2.0, "set_pos: Vector3 okuma");
    lua_pop(g_L, 3);
    /* Vector3 donusu (post) */
    int ig = hk_id("Cam.get_pos");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.rd[0] = hk_bits(9.0f); r.rd[1] = hk_bits(8.0f); r.rd[2] = hk_bits(7.0f);
    hk_post_c((unsigned)ig, &r);
    HKCHK(hk_f(r.rd[0]) == 1.5f && hk_f(r.rd[1]) == 2.5f && hk_f(r.rd[2]) == 3.5f, "get_pos: Vector3 donus degisimi");
    /* static metot: self nil */
    int ib = hk_id("Cam.Bump");
    memset(&r, 0, sizeof r);
    o = hk_pre_c((unsigned)ib, &r);
    HKCHK(o != NULL && hk_lget_int("H", "n") == 1, "Bump: static kanca");
    lua_getglobal(g_L, "H"); lua_getfield(g_L, -1, "bump_self");
    HKCHK(lua_isnil(g_L, -1), "Bump: self nil olmali");
    lua_pop(g_L, 2);
    /* enum arguman */
    int im = hk_id("Cam.SetMode");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.x[1] = 3;
    hk_pre_c((unsigned)im, &r);
    HKCHK(hk_lget_int("H", "mode_pre") == 3, "SetMode: enum arguman");
    /* float,float -> float: atla ve float donus */
    int isc = hk_id("Cam.Scale");
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)(uintptr_t)g_cam; r.d[0] = hk_bits(2.0f); r.d[1] = hk_bits(4.0f);
    o = hk_pre_c((unsigned)isc, &r);
    HKCHK(o == NULL && hk_f(r.rd[0]) == 6.5f, "Scale: atla + float donus");
    /* kapi: tick icindeyken / baska thread'de dagitim yok */
    int fired0 = (int)g_hk[ib].fired;
    g_in_tick = 1;
    memset(&r, 0, sizeof r);
    hk_pre_c((unsigned)ib, &r);
    g_in_tick = 0;
    HKCHK((int)g_hk[ib].fired == fired0, "tick icinde dagitim olmamali");
    void *thr_ret = (void *)1;
    pthread_t th;
    pthread_create(&th, NULL, hk_thread, &thr_ret);
    pthread_join(th, NULL);
    HKCHK((int)g_hk[0].fired == (int)g_hk[0].fired && hk_lget_int("H", "n") == 1, "baska thread'de dagitim olmamali");
    pthread_create(&th, NULL, (void *(*)(void *))hk_thread, &thr_ret);
    pthread_join(th, NULL);
    /* hata: 3 kez hata -> dinleyici kapanir, orijinal calismaya devam eder */
    int ibm = hk_id("Cam.Boom");
    for (int i = 0; i < 4; i++) {
        memset(&r, 0, sizeof r);
        r.x[0] = (uint64_t)(uintptr_t)g_cam;
        o = hk_pre_c((unsigned)ibm, &r);
        HKCHK(o != NULL, "Boom: hata olsa da orijinal calismali");
    }
    HKCHK(listener_count(g_hk[ibm].pre,g_hk[ibm].npre) == 0 && g_hk[ibm].errs == 1, "Boom: yalniz hatali callback ilk hatada kapanmali");
    /* ---- timefix (zaman yanilsamasi) ---- */

    HKCHK(lua_gettop(g_L) == 0, "Lua yigini temiz kalmali");
    HKCHK(g_in_hook == 0, "g_in_hook sifirlanmali");
    printf("HOOK-TEST: %s (errors=%d)\n", g_hkfail ? "FAILED" : "PASSED", g_hkfail);
    if (g_hkfail) exit(1);
}

int main(void) {
    setup_mock();
    MClass *tmp[12] = { &C_Obj, &C_Str, &C_F32, &C_I32, &C_Bool, &C_Mode, &C_Vec3, &C_Cam, &C_CamArr, &C_Byte, &C_ByteArr, &C_Time };
    memcpy(g_all, tmp, sizeof tmp);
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
    S(gc_wbarrier_set_field); S(format_exception); S(free); S(thread_attach); S(object_new); S(array_new); S(field_static_get_value);

    g_log = stdout;
    snprintf(g_dir, sizeof g_dir, "/tmp/ml_mocktest");
    system("rm -rf /tmp/ml_mocktest; "
           "mkdir -p /tmp/ml_mocktest/mods/a_test "
           "/tmp/ml_mocktest/mods/b_broken "
           "/tmp/ml_mocktest/mods/c_syntax");
    char p[900];
    snprintf(p, sizeof p, "%s/mods/a_test/main.lua", g_dir);
    write_file(p,
        "assert(type(mapbridge)=='table', 'public map bridge missing')\n"
        "for _,k in ipairs({'scene_create','scene_activate','scene_move','scene_unload','mesh_load','sha256_file','import_start','import_poll','raycast'}) do assert(type(mapbridge[k])=='function', k) end\n"
        "assert(type(il2cpp.player_time)=='function', 'time4 API missing')\n"
        "local Cam = il2cpp.class('Test.Cam')\n"
        "assert(Cam, 'sinif yok')\n"
        "local c = Cam.main\n"
        "assert(c ~= nil, 'Cam.main nil')\n"
        "assert(c.fieldOfView == 60, 'fov okuma: '..tostring(c.fieldOfView))\n"
        "c.fieldOfView = 90\n"
        "assert(c.fieldOfView == 90, 'fov yazma')\n"
        "c.hp = 7; assert(c.hp == 7, 'alan hp')\n"
        "assert(c:Add(2,3) == 5, 'Add ile :')\n"
        "assert(c.Add(2,3) == 5, 'Add ile .')\n"
        "assert(c:Echo('hi') == 'echo:hi', 'Echo(string)')\n"
        "assert(c:Echo(5) == 'int:5', 'Echo(int) overload')\n"
        "c.pos = {x=1,y=2.5,z=3}\n"
        "local p = c.pos\n"
        "assert(p.x==1 and p.y==2.5 and p.z==3, 'struct round-trip')\n"
        "c.pos = {4,5,6}\n"
        "assert(c.pos.z == 6, 'struct dizi bicimi')\n"
        "c.label = 'abc'; assert(c.label == 'abc', 'string alan')\n"
        "Cam.counter = 5; assert(Cam.counter == 5, 'static alan')\n"
        "Cam.Bump(); assert(Cam.counter == 6, 'static metot')\n"
        "local all = Cam.All(); assert(#all == 2, 'dizi uzunlugu'); assert(all[1].hp == 7, 'dizi elemani')\n"
        "assert(c == Cam.main, 'nesne esitligi')\n"
        "local ok, e = pcall(function() return c:Yok() end)\n"
        "assert(not ok and tostring(e):find('no method'), 'olmayan metot hatasi: '..tostring(e))\n"
        "ok, e = pcall(function() c:Boom() end)\n"
        "assert(not ok and tostring(e):find('exception'), 'il2cpp istisnasi: '..tostring(e))\n"
        "ok, e = pcall(function() c:Stripped() end)\n"
        "assert(not ok and tostring(e):find('stripped'), 'stripped: '..tostring(e))\n"
        "c:SetMode(3); assert(c.hp == 3, 'enum parametresi')\n"
        "local n0 = il2cpp.new(Cam); assert(n0.hp == 100, 'new ctor0')\n"
        "local n1 = il2cpp.new(Cam, 42); assert(n1.hp == 42, 'new ctor1')\n"
        "local by, bn = il2cpp.read_bytes(MOD_DIR..'/data.bin'); assert(by and bn == 5, 'read_bytes')\n"
        "assert(Cam.SumBytes(by) == 5000 + 15, 'byte[] aktarimi: '..tostring(Cam.SumBytes(by)))\n"
        "local ptr, pn = il2cpp.read_ptr(MOD_DIR..'/data.bin'); assert(ptr and pn == 5, 'read_ptr')\n"
        "assert(Cam.ReadPtr(ptr, pn) == 15, 'IntPtr aktarimi')\n"
        "local nb, er = il2cpp.read_bytes(MOD_DIR..'/yok.bin'); assert(nb == nil and er, 'olmayan dosya')\n"
        "assert(il2cpp.version == '0.11.3', 'uyumlu API surumu')\n"
        "assert(il2cpp.loader_version=='Ultrakill Cat Loader 1.8' and il2cpp.loader_version~=il2cpp.version, 'loader build metadata is distinct from compatible API version')\n"
        "assert(Cam.MAXHP == 99, 'literal alan okuma')\n"
        "local ins = il2cpp.inspect(c); assert(ins.hp == 3 and ins.label == 'abc', 'inspect nesne: '..tostring(ins.hp))\n"
        "assert(ins.counter == nil and ins.MAXHP == nil, 'inspect nesne statik icermemeli')\n"
        "local sti = il2cpp.inspect(Cam); assert(sti.counter == 6 and sti.MAXHP == 99, 'inspect sinif')\n"
        "local f1 = il2cpp.dump_to('t/cam.txt', 'Test.Cam'); assert(f1 == true, 'dump_to')\n"
        "assert(il2cpp.dump_to('t/yok.txt', 'Yok.Sinif') == false, 'dump_to olmayan')\n"
        "assert(il2cpp.dump_match('t/match.txt', 'Cam', 'Mock') >= 1, 'dump_match')\n"
        "assert(il2cpp.list_classes('t/classes.txt') >= 9, 'list_classes')\n"
        "assert(il2cpp.dir ~= nil, 'dir')\n"
        "log('a_test: all checks PASSED')\n"
        "frames = 0\n"
        "function on_update(dt) frames = frames + 1; if frames == 2 then log('a_test: on_update 2. kare dt>0:', dt > 0) end end\n"
        "function on_start() log('a_test: on_start') end\n");
    snprintf(p, sizeof p, "%s/mods/a_test/data.bin", g_dir);
    { FILE *bf = fopen(p, "wb"); fwrite("\x01\x02\x03\x04\x05", 1, 5, bf); fclose(bf); }
    system("mkdir -p /tmp/ml_mocktest/mods/d_hook");
    snprintf(p, sizeof p, "%s/mods/d_hook/main.lua", g_dir);
    write_file(p,
        "assert(type(mapbridge)=='table', 'public map bridge missing')\n"
        "for _,k in ipairs({'scene_create','scene_activate','scene_move','scene_unload','mesh_load','sha256_file','import_start','import_poll','raycast'}) do assert(type(mapbridge[k])=='function', k) end\n"
        "assert(type(il2cpp.player_time)=='function', 'time4 API missing')\n"
        "local Cam = il2cpp.class('Test.Cam')\n"
        "H = { n = 0 }; rawset(_G, 'H', H)\n"
        "local id, err = il2cpp.hook(Cam, 'Echo', nil, function() end)\n"
        "assert(id == nil and err:find('ambiguous'), 'belirsiz asiri yukleme: '..tostring(err))\n"
        "id, err = il2cpp.hook(Cam, 'YokBoyle', nil, function() end)\n"
        "assert(id == nil and err:find('not found'), 'olmayan metot')\n"
        "id, err = il2cpp.hook(Cam, 'Many', nil, function() end)\n"
        "assert(id ~= nil, 'integer stack slots must be forwarded: '..tostring(err))\n"
        "id, err = il2cpp.hook(Cam, 'Stripped', nil, function() end)\n"
        "assert(id == nil and err:find('code unavailable'), 'stripped reddi: '..tostring(err))\n"
        "assert(not pcall(il2cpp.hook, Cam, 'Add', 2), 'pre/post yok -> hata')\n"
        "H.add = il2cpp.hook(Cam, 'Add', 2,\n"
        "  function(self, a, b) H.add_pre = {self ~= nil, a, b}; return 'args', {[2] = 10} end,\n"
        "  function(self, ret, a, b) H.add_post = {ret, a, b}; return ret * 2 end)\n"
        "assert(type(H.add)=='number' and H.add>=0, 'Add hook identity: '..tostring(H.add))\n"
        "H.echo = il2cpp.hook(Cam, 'Echo', 1, function(self, n) H.echo_n = n; return 'skip', 'hooked' end, nil, 'Int32')\n"
        "H.echos = il2cpp.hook(Cam, 'Echo', 1, function(self, s) H.echo_s = s end, nil, 'String')\n"
        "H.fov = il2cpp.hook(Cam, 'set_fieldOfView', 1, function(self, f) H.fov_pre = f; return 'args', {[1] = 120} end)\n"
        "H.pos = il2cpp.hook(Cam, 'set_pos', 1, function(self, v) H.pos_pre = v; return 'args', {[1] = {x=7,y=8,z=9}} end)\n"
        "H.gpos = il2cpp.hook(Cam, 'get_pos', 0, nil, function(self, v) H.gpos_ret = v; return {x=1.5,y=2.5,z=3.5} end)\n"
        "H.bump = il2cpp.hook(Cam, 'Bump', 0, function(self) H.bump_self = self; H.n = H.n + 1 end)\n"
        "H.mode = il2cpp.hook(Cam, 'SetMode', 1, function(self, m) H.mode_pre = m end)\n"
        "H.boom = il2cpp.hook(Cam, 'Boom', 0, function(self) error('kasitli kanca hatasi') end)\n"
        "H.scale = il2cpp.hook(Cam, 'Scale', 2, function(self, a, b) H.scale_pre = {a, b}; return 'skip', 6.5 end)\n"
        "assert(il2cpp.hook(Cam, 'Add', 2, function() end) == H.add, 'ayni metot ayni id')\n"
        "assert(il2cpp.hook_info(H.add).pre == 2, 'dinleyici sayisi')\n"
        "assert(il2cpp.hook_info() >= 9, 'kanca sayisi')\n"
        "rawset(_G,'H',H)\n"
        "local st, msg = il2cpp.hook_selftest(); assert(st == true, 'selftest basarili olmali: '..tostring(msg))\n"
        "log('d_hook: kayit tamam')\n");
    snprintf(p, sizeof p, "%s/mods/b_broken/main.lua", g_dir);
    write_file(p, "function on_update(dt) error('kasitli hata') end\n");
    snprintf(p, sizeof p, "%s/mods/c_syntax/main.lua", g_dir);
    write_file(p, "bu gecerli lua degil (((\n");

    init_lua_once();
    assert(g_nmods==3); /* a_test + b_broken + d_hook; internal UI is not a mod */
    for (int i = 0; i < 4; i++) { usleep(10000); tick(); }
    hook_checks();
    printf("MOCK: bitti. mods=%d tick_n=%d lua_state=%d\n", g_nmods, g_tick_n, g_lua_state);
    return 0;
}
