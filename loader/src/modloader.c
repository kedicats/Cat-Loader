// Copyright (c) 2026 Mister Cat.
// Licensed under GNU GPL version 3 only; additional terms under Sections 7(b)
// and 7(c) apply to material copyrighted by Mister Cat. See ATTRIBUTION.md.

// Ultrakill Cat Loader 1.8; full startup, no selectable stages.
// Based on supplied v0.11.3 C source; compatible Lua/IL2CPP API retained.

#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <math.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <ctype.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <fcntl.h>

#include "diagnostics.h"
#define ML_LOADER_VERSION "Ultrakill Cat Loader 1.8"
#if defined(__aarch64__) || (defined(__arm__) && defined(ML_ARMV7_HOOKS)) || defined(ML_RENDER_TEST)
#define ML_RENDER_HUD 1
#endif
#include "builtin_data.h"
#include "hookcore.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

int __android_log_print(int prio, const char *tag, const char *fmt, ...);

#define EXPORT __attribute__((visibility("default")))

/* ================= log / klasor / stage ================= */
static char g_pkg[256];
static char g_dir[600];
static FILE *g_log;
static pthread_mutex_t g_lk = PTHREAD_MUTEX_INITIALIZER;

static void mkdirs(const char *path) {
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0777); *p = '/'; }
    }
    mkdir(tmp, 0777);
}

#include "beta1_logging.inc"

static int setup_dir(void) {
    FILE *f = fopen("/proc/self/cmdline", "r");
    if (!f) return 0;
    size_t n = fread(g_pkg, 1, sizeof g_pkg - 1, f);
    fclose(f);
    g_pkg[n] = 0;
    const char *cands[] = {
        "/storage/emulated/0/Android/media/%s/ModLoader",
        "/storage/emulated/0/Android/data/%s/files/ModLoader",
    };
    for (int i = 0; i < 2; i++) {
        snprintf(g_dir, sizeof g_dir, cands[i], g_pkg);
        mkdirs(g_dir);
        char p[700];
        snprintf(p, sizeof p, "%s/modloader.log", g_dir);
        /* Constructor-only: discard the previous process's log once at startup. */
        g_log = fopen(p, "w");
        if (g_log) return 1;
    }
    return 0;
}



/* ================= il2cpp API ================= */
struct Api {
    void *(*resolve_icall)(const char *);
    int (*class_is_assignable_from)(void *, void *);
    void *(*domain_get)(void);
    void **(*domain_get_assemblies)(void *, size_t *);
    void *(*assembly_get_image)(void *);
    const char *(*image_get_name)(void *);
    size_t (*image_get_class_count)(void *);
    void *(*image_get_class)(void *, size_t);
    void *(*class_from_name)(void *, const char *, const char *);
    const char *(*class_get_name)(void *);
    const char *(*class_get_namespace)(void *);
    void *(*class_get_methods)(void *, void **);
    void *(*class_get_fields)(void *, void **);
    void *(*class_get_parent)(void *);
    void *(*class_get_type)(void *);
    void *(*class_from_type)(void *);
    void *(*class_get_method_from_name)(void *, const char *, int);
    void *(*class_get_field_from_name)(void *, const char *);
    void *(*class_get_static_field_data)(void *);
    void *(*class_get_element_class)(void *);
    int (*class_is_valuetype)(void *);
    int (*class_is_enum)(void *);
    int32_t (*class_value_size)(void *, uint32_t *);
    void (*runtime_class_init)(void *);
    const char *(*method_get_name)(void *);
    uint32_t (*method_get_param_count)(void *);
    void *(*method_get_param)(void *, uint32_t);
    void *(*method_get_return_type)(void *);
    uint32_t (*method_get_flags)(void *, uint32_t *);
    int (*method_is_generic)(void *);
    void *(*runtime_invoke)(void *, void *, void **, void **);
    const char *(*field_get_name)(void *);
    int (*field_get_flags)(void *);
    void *(*field_get_type)(void *);
    size_t (*field_get_offset)(void *);
    void *(*field_get_parent)(void *);
    int (*type_get_type)(void *);
    int (*type_is_byref)(void *);
    char *(*type_get_name)(void *);
    void *(*type_get_object)(void *);
    void *(*object_get_class)(void *);
    void *(*object_unbox)(void *);
    void *(*value_box)(void *, void *);
    void *(*string_new)(const char *);
    int32_t (*string_length)(void *);
    uint16_t *(*string_chars)(void *);
    uint32_t (*array_length)(void *);
    uint32_t (*array_object_header_size)(void);
    uint32_t (*gchandle_new)(void *, int);
    void (*gchandle_free)(uint32_t);
    void (*gc_wbarrier_set_field)(void *, void **, void *);
    void (*format_exception)(void *, char *, int);
    void (*free)(void *);
    void *(*thread_attach)(void *);
    void *(*object_new)(void *);
    void *(*array_new)(void *, uintptr_t);
    void (*field_static_get_value)(void *, void *);
};
static struct Api A;
static void *g_il2cpp;

#define X(f) { "il2cpp_" #f, offsetof(struct Api, f) }
static const struct { const char *n; size_t off; } API_TBL[] = {
    X(domain_get), X(domain_get_assemblies), X(assembly_get_image), X(image_get_name),
    X(image_get_class_count), X(image_get_class), X(class_from_name), X(class_get_name),
    X(class_get_namespace), X(class_get_methods), X(class_get_fields), X(class_get_parent),
    X(class_get_type), X(class_from_type), X(class_get_method_from_name),
    X(class_get_field_from_name), X(class_get_static_field_data), X(class_get_element_class),
    X(class_is_valuetype), X(class_is_enum), X(class_value_size), X(runtime_class_init),
    X(method_get_name), X(method_get_param_count), X(method_get_param),
    X(method_get_return_type), X(method_get_flags), X(method_is_generic), X(runtime_invoke),
    X(field_get_name), X(field_get_flags), X(field_get_type), X(field_get_offset),
    X(field_get_parent), X(type_get_type), X(type_is_byref), X(type_get_name),
    X(type_get_object), X(object_get_class), X(object_unbox), X(value_box), X(string_new),
    X(string_length), X(string_chars), X(array_length), X(array_object_header_size),
    X(gchandle_new), X(gchandle_free), X(gc_wbarrier_set_field), X(format_exception),
    X(free), X(thread_attach), X(object_new), X(array_new), X(field_static_get_value),
};
#undef X

static int resolve_api(void) {
    int ok = 1;
    /* Additive capability: old mods can still boot if a player omits this. */
    *(void **)(&A.resolve_icall) = dlsym(g_il2cpp, "il2cpp_resolve_icall");
    *(void **)(&A.class_is_assignable_from) = dlsym(g_il2cpp, "il2cpp_class_is_assignable_from");
    for (size_t i = 0; i < sizeof API_TBL / sizeof API_TBL[0]; i++) {
        void *p = dlsym(g_il2cpp, API_TBL[i].n);
        if (!p) { L_("Missing API: %s", API_TBL[i].n); ok = 0; }
        *(void **)((char *)&A + API_TBL[i].off) = p;
    }
    return ok;
}

/* Il2CppTypeEnum degerleri */
enum { T_VOID = 1, T_BOOL = 2, T_CHAR = 3, T_I1 = 4, T_U1 = 5, T_I2 = 6, T_U2 = 7, T_I4 = 8,
       T_U4 = 9, T_I8 = 10, T_U8 = 11, T_R4 = 12, T_R8 = 13, T_STRING = 14, T_VALUETYPE = 17,
       T_CLASS = 18, T_ARRAY = 20, T_GENERICINST = 21, T_I = 24, T_U = 25, T_OBJECT = 28,
       T_SZARRAY = 29 };

/* ================= tip yardimcilari ================= */
static int is_prim(int t) { return (t >= T_BOOL && t <= T_R8) || t == T_I || t == T_U; }

static int is_value_type(void *ty) {
    int t = A.type_get_type(ty);
    if (is_prim(t) || t == T_VALUETYPE) return 1;
    if (t == T_GENERICINST) {
        void *k = A.class_from_type(ty);
        return k && A.class_is_valuetype(k);
    }
    return 0;
}

static int is_ref_type_enum(int t) {
    return t == T_STRING || t == T_CLASS || t == T_OBJECT || t == T_ARRAY || t == T_SZARRAY;
}

/* tamamen float alanlardan olusan struct'lar (Vector2/3/4, Color, Quaternion, Rect...) */
static int fstruct_fields(void *k, void **out, int max) {
    int n = 0;
    void *it = NULL, *f;
    while ((f = A.class_get_fields(k, &it))) {
        if (A.field_get_flags(f) & 0x10) continue;
        if (A.type_get_type(A.field_get_type(f)) != T_R4) return -1;
        if (n >= max) return -1;
        out[n++] = f;
    }
    return n ? n : -1;
}

static int type_size(void *ty) {
    int t = A.type_get_type(ty);
    switch (t) {
    case T_BOOL: case T_I1: case T_U1: return 1;
    case T_CHAR: case T_I2: case T_U2: return 2;
    case T_I4: case T_U4: case T_R4: return 4;
    case T_I8: case T_U8: case T_R8: return 8;
    case T_I: case T_U: return sizeof(uintptr_t);
    default: break;
    }
    if (is_value_type(ty)) {
        void *k = A.class_from_type(ty);
        uint32_t al = 0;
        return k ? A.class_value_size(k, &al) : sizeof(uintptr_t);
    }
    return sizeof(uintptr_t);
}

/* ================= Lua <-> il2cpp deger donusumu ================= */
typedef struct { void *obj; uint32_t h; } LObj;
typedef struct { void *klass; } LCls;
#define MT_OBJ "il2cpp.obj"
#define MT_CLS "il2cpp.cls"

static void push_obj(lua_State *L, void *obj) {
    if (!obj) { lua_pushnil(L); return; }
    LObj *o = (LObj *)lua_newuserdatauv(L, sizeof(LObj), 0);
    o->obj = obj;
    o->h = A.gchandle_new(obj, 0);
    luaL_setmetatable(L, MT_OBJ);
}

static void push_cls(lua_State *L, void *klass) {
    if (!klass) { lua_pushnil(L); return; }
    LCls *c = (LCls *)lua_newuserdatauv(L, sizeof(LCls), 0);
    c->klass = klass;
    luaL_setmetatable(L, MT_CLS);
}

static void push_il2str(lua_State *L, void *s) {
    if (!s) { lua_pushnil(L); return; }
    int n = A.string_length(s);
    const uint16_t *u = A.string_chars(s);
    char *buf = (char *)malloc((size_t)n * 3 + 1);
    int o = 0;
    for (int i = 0; i < n; i++) {
        uint32_t c = u[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (u[i + 1] - 0xDC00);
            i++;
        }
        if (c < 0x80) buf[o++] = (char)c;
        else if (c < 0x800) { buf[o++] = (char)(0xC0 | (c >> 6)); buf[o++] = (char)(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) {
            buf[o++] = (char)(0xE0 | (c >> 12)); buf[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            buf[o++] = (char)(0x80 | (c & 0x3F));
        } else {
            buf[o++] = (char)(0xF0 | (c >> 18)); buf[o++] = (char)(0x80 | ((c >> 12) & 0x3F));
            buf[o++] = (char)(0x80 | ((c >> 6) & 0x3F)); buf[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    lua_pushlstring(L, buf, (size_t)o);
    free(buf);
}

static int klass_is_string(void *k) {
    const char *n = A.class_get_name(k), *ns = A.class_get_namespace(k);
    return n && ns && !strcmp(n, "String") && !strcmp(ns, "System");
}

/* herhangi bir nesne referansini Lua'ya cevir (string -> Lua string, dizi -> tablo) */
static void push_ref(lua_State *L, void *o, int expect_array) {
    if (!o) { lua_pushnil(L); return; }
    void *k = A.object_get_class(o);
    if (k && klass_is_string(k)) { push_il2str(L, o); return; }
    if (expect_array && k) {
        void *ek = A.class_get_element_class(k);
        if (ek && !A.class_is_valuetype(ek)) {
            uint32_t n = A.array_length(o);
            void **el = (void **)((char *)o + A.array_object_header_size());
            lua_createtable(L, (int)n, 0);
            for (uint32_t i = 0; i < n; i++) {
                push_ref(L, el[i], 0);
                lua_rawseti(L, -2, (lua_Integer)i + 1);
            }
            return;
        }
    }
    push_obj(L, o);
}

static void push_raw(lua_State *,void *,void *);
static int nullable_layout(void *klass,void **value_type,size_t *value_offset) {
    const char *ns=A.class_get_namespace(klass),*name=A.class_get_name(klass);
    if(!ns||strcmp(ns,"System")||!name||strncmp(name,"Nullable`1",10))return 0;
    void *has=A.class_get_field_from_name(klass,"hasValue"),*value=A.class_get_field_from_name(klass,"value");
    if(!has||!value||(A.field_get_flags(has)&0x10)||(A.field_get_flags(value)&0x10))return 0;
    size_t base=A.field_get_offset(has),offset=A.field_get_offset(value);
    if(A.type_get_type(A.field_get_type(has))!=T_BOOL||offset<base||offset-base>=56)return 0;
    *value_type=A.field_get_type(value);*value_offset=offset-base;return 1;
}
static void push_struct(lua_State *L, void *k, void *p) {
    void *nullable_type;size_t nullable_offset;
    if(nullable_layout(k,&nullable_type,&nullable_offset)) {
        if(!*(uint8_t *)p)lua_pushnil(L);else push_raw(L,nullable_type,(char *)p+nullable_offset);return;
    }
    if (A.class_is_enum(k)) {
        uint32_t al = 0;
        int sz = A.class_value_size(k, &al);
        lua_Integer v = 0;
        switch (sz) {
        case 1: v = *(int8_t *)p; break;
        case 2: v = *(int16_t *)p; break;
        case 8: v = *(int64_t *)p; break;
        default: v = *(int32_t *)p; break;
        }
        lua_pushinteger(L, v);
        return;
    }
    void *fl[16];
    int n = fstruct_fields(k, fl, 16);
    if (n > 0) {
        lua_createtable(L, 0, n);
        for (int i = 0; i < n; i++) {
            lua_pushnumber(L, (lua_Number)((float *)p)[i]);
            lua_setfield(L, -2, A.field_get_name(fl[i]));
        }
        return;
    }
    push_obj(L, A.value_box(k, p)); /* baska struct: kutulanmis nesne olarak ver */
}

/* p: tipin bellekteki degerinin adresi */
static void push_raw(lua_State *L, void *ty, void *p) {
    int t = A.type_get_type(ty);
    switch (t) {
    case T_BOOL: lua_pushboolean(L, *(uint8_t *)p); return;
    case T_CHAR: lua_pushinteger(L, *(uint16_t *)p); return;
    case T_I1: lua_pushinteger(L, *(int8_t *)p); return;
    case T_U1: lua_pushinteger(L, *(uint8_t *)p); return;
    case T_I2: lua_pushinteger(L, *(int16_t *)p); return;
    case T_U2: lua_pushinteger(L, *(uint16_t *)p); return;
    case T_I4: lua_pushinteger(L, *(int32_t *)p); return;
    case T_U4: lua_pushinteger(L, *(uint32_t *)p); return;
    case T_I8: lua_pushinteger(L, *(int64_t *)p); return;
    case T_U8: lua_pushinteger(L, (lua_Integer)*(uint64_t *)p); return;
    case T_I: lua_pushinteger(L, *(intptr_t *)p); return;
    case T_U: lua_pushinteger(L, (lua_Integer)*(uintptr_t *)p); return;
    case T_R4: lua_pushnumber(L, (lua_Number)*(float *)p); return;
    case T_R8: lua_pushnumber(L, *(double *)p); return;
    case T_STRING: push_il2str(L, *(void **)p); return;
    case T_VALUETYPE: case T_GENERICINST: {
        void *k = A.class_from_type(ty);
        if (!k) { lua_pushnil(L); return; }
        if (A.class_is_valuetype(k)) push_struct(L, k, p);
        else push_ref(L, *(void **)p, 0);
        return;
    }
    case T_CLASS: case T_OBJECT: push_ref(L, *(void **)p, 0); return;
    case T_ARRAY: case T_SZARRAY: push_ref(L, *(void **)p, 1); return;
    default: lua_pushnil(L); return;
    }
}

static void *ref_from_lua(lua_State *L, int idx) {
    int lt = lua_type(L, idx);
    if (lt == LUA_TNIL || lt == LUA_TNONE) return NULL;
    LObj *o = (LObj *)luaL_testudata(L, idx, MT_OBJ);
    if (o) return o->obj;
    LCls *c = (LCls *)luaL_testudata(L, idx, MT_CLS);
    if (c) return A.type_get_object(A.class_get_type(c->klass)); /* System.Type */
    if (lt == LUA_TSTRING) return A.string_new(lua_tostring(L, idx));
    luaL_error(L, "Cannot convert this argument to an il2cpp object (type: %s)", luaL_typename(L, idx));
    return NULL;
}

static int managed_assignable(void *expected,void *actual) {
    if(A.class_is_assignable_from)return A.class_is_assignable_from(expected,actual);
    for(void *k=actual;k;k=A.class_get_parent(k))if(k==expected)return 1;
    return 0;
}

static void *typed_reference(lua_State *L,int index,void *type) {
    void *value=ref_from_lua(L,index),*expected=A.class_from_type(type);
    if(value&&expected&&!managed_assignable(expected,A.object_get_class(value)))
        luaL_error(L,"incompatible managed reference: expected %s",A.class_get_name(expected));
    return value;
}

static int reference_compat(lua_State *L,int index,void *type) {
    if(lua_isnil(L,index))return 1;
    void *expected=A.class_from_type(type);
    LObj *object=luaL_testudata(L,index,MT_OBJ);
    if(object)return !expected||managed_assignable(expected,A.object_get_class(object->obj));
    if(expected) {
        const char *ns=A.class_get_namespace(expected),*name=A.class_get_name(expected);
        if(ns&&!strcmp(ns,"System")) {
            if(luaL_testudata(L,index,MT_CLS))return !strcmp(name,"Type")||!strcmp(name,"Object");
            if(lua_type(L,index)==LUA_TSTRING)return !strcmp(name,"String")||!strcmp(name,"Object");
        }
    }
    return 0;
}

/* Lua degerini tipin bellek bicimine yaz (out en az 64 bayt) */
#ifdef ML_RENDER_HUD
static int render_class(void *k,const char *ns,const char *name) {
    if(!k)return 0;
    const char *actual=A.class_get_name(k),*space=A.class_get_namespace(k);
    return actual&&space&&!strcmp(actual,name)&&!strcmp(space,ns);
}
#endif
static void to_raw(lua_State *L, int idx, void *ty, void *out) {
    int t = A.type_get_type(ty);
    memset(out, 0, 64);
    switch (t) {
    case T_BOOL:
#ifdef ML_RENDER_HUD
        if(lua_type(L,idx)==LUA_TNUMBER){*(uint8_t *)out=lua_tonumber(L,idx)!=0;return;}
#endif
        *(uint8_t *)out = lua_toboolean(L, idx) ? 1 : 0; return;
    case T_CHAR: case T_U2: *(uint16_t *)out = (uint16_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_I1: *(int8_t *)out = (int8_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_U1: *(uint8_t *)out = (uint8_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_I2: *(int16_t *)out = (int16_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_I4: *(int32_t *)out = (int32_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_U4: *(uint32_t *)out = (uint32_t)(int64_t)luaL_checknumber(L, idx); return;
    case T_I8: case T_U8: *(int64_t *)out = lua_isinteger(L, idx) ? lua_tointeger(L, idx) : (int64_t)luaL_checknumber(L, idx); return;
    case T_I: *(intptr_t *)out = (intptr_t)(lua_isinteger(L, idx) ? lua_tointeger(L, idx) : (int64_t)luaL_checknumber(L, idx)); return;
    case T_U: *(uintptr_t *)out = (uintptr_t)(lua_isinteger(L, idx) ? lua_tointeger(L, idx) : (int64_t)luaL_checknumber(L, idx)); return;
    case T_R4: *(float *)out = (float)luaL_checknumber(L, idx); return;
    case T_R8: *(double *)out = (double)luaL_checknumber(L, idx); return;
    case T_STRING:
        *(void **)out = lua_isnil(L, idx) ? NULL : A.string_new(luaL_checkstring(L, idx));
        return;
    case T_VALUETYPE: case T_GENERICINST: {
        void *k = A.class_from_type(ty);
        if (!k) luaL_error(L, "Could not resolve type");
        if (!A.class_is_valuetype(k)) { *(void **)out = typed_reference(L, idx, ty); return; }
        uint32_t al = 0;
        int sz = A.class_value_size(k, &al);
        void *nullable_type;size_t nullable_offset;
        if(nullable_layout(k,&nullable_type,&nullable_offset)) {
            if(sz>64)luaL_error(L,"nullable value too large");
            if(!lua_isnil(L,idx)) {
                char value[64];to_raw(L,idx,nullable_type,value);
                uint32_t value_alignment=0;void *value_class=A.class_from_type(nullable_type);
                int value_size=value_class?A.class_value_size(value_class,&value_alignment):0;
                if(value_size<1||nullable_offset+(size_t)value_size>(size_t)sz)luaL_error(L,"nullable layout invalid");
                *(uint8_t *)out=1;memcpy((char *)out+nullable_offset,value,(size_t)value_size);
            }
            return;
        }
        if (A.class_is_enum(k)) {
            int64_t v = (int64_t)luaL_checknumber(L, idx);
            memcpy(out, &v, sz > 8 ? 8 : sz);   /* little-endian: kucuk boyutlar icin dogru */
            return;
        }
        LObj *bo = (LObj *)luaL_testudata(L, idx, MT_OBJ);
        if (bo) {
#ifdef ML_RENDER_HUD
            if (A.object_get_class(bo->obj)!=k) luaL_error(L,"Expected boxed %s",A.class_get_name(k));
#endif
            if (sz <= 0 || sz > 64) luaL_error(L, "Invalid struct size (%d bytes)", sz);
            memcpy(out, A.object_unbox(bo->obj), sz);
            return;
        }
        void *fl[16];
        int n = fstruct_fields(k, fl, 16);
        if (n > 0 && lua_istable(L, idx)) {
            int ai = lua_absindex(L, idx);
            for (int i = 0; i < n; i++) {
                lua_getfield(L, ai, A.field_get_name(fl[i]));
                if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_geti(L, ai, i + 1); }
                float fallback=0;
#ifdef ML_RENDER_HUD
                if(i==3&&lua_isnil(L,-1)&&render_class(k,"UnityEngine","Color"))fallback=1;
#endif
                ((float *)out)[i] = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : fallback;
                lua_pop(L, 1);
            }
            return;
        }
        luaL_error(L, "Unsupported struct type: %s (pass a table: {x=..,y=..,z=..})", A.class_get_name(k));
        return;
    }
    case T_CLASS: case T_OBJECT: case T_ARRAY: case T_SZARRAY:
        *(void **)out = typed_reference(L, idx, ty);
        return;
    default:
        luaL_error(L, "Unsupported parameter type (%d)", t);
    }
}

/* asiri yukleme secimi icin: bu Lua argumani bu parametreye uyar mi */
static int arg_compat(lua_State *L, int idx, void *ty) {
    if (A.type_is_byref(ty)) return 0;
    int t = A.type_get_type(ty), lt = lua_type(L, idx);
    if (t == T_BOOL) return lt == LUA_TBOOLEAN;
    if (is_prim(t)) return lt == LUA_TNUMBER;
    if (t == T_STRING) return lt == LUA_TSTRING || lt == LUA_TNIL;
    if (t == T_VALUETYPE || t == T_GENERICINST) {
        void *k = A.class_from_type(ty);
        if (!k) return 0;
        if (!A.class_is_valuetype(k)) return reference_compat(L,idx,ty);
        void *nullable_type;size_t nullable_offset;
        if(nullable_layout(k,&nullable_type,&nullable_offset))return lt==LUA_TNIL||arg_compat(L,idx,nullable_type);
        if (A.class_is_enum(k)) return lt == LUA_TNUMBER;
#ifdef ML_RENDER_HUD
        if (lt == LUA_TTABLE) {void *fields[16];return fstruct_fields(k,fields,16)>0;}
        LObj *box=luaL_testudata(L,idx,MT_OBJ);
        return box&&A.object_get_class(box->obj)==k;
#else
        if (lt == LUA_TTABLE) return 1;
        return luaL_testudata(L, idx, MT_OBJ) != NULL;
#endif
    }
    if (is_ref_type_enum(t)) {
        return reference_compat(L,idx,ty);
    }
    return 0;
}

/* ================= alan / metot arama ve cagirma ================= */
#include "lookupcache.inc"
static void *find_method(lua_State *L, void *klass, const char *name, int argc, int firstarg,
                         int want_static, int *any_out) {
    MLMethodCache *cached=ml_method_candidates(klass,name,argc,want_static);
    if(cached){
        if(any_out)*any_out=cached->count!=0;
        for(int n=0;n<cached->count;n++){
            void *m=cached->methods[n];int compatible=1;
            for(int i=0;i<argc&&compatible;i++)compatible=arg_compat(L,firstarg+i,A.method_get_param(m,(uint32_t)i));
            if(compatible)return m;
        }
        return cached->count?cached->methods[0]:NULL;
    }
    void *fallback = NULL;
    for (void *k = klass; k; k = A.class_get_parent(k)) {
        void *it = NULL, *m;
        while ((m = A.class_get_methods(k, &it))) {
            const char *mn = A.method_get_name(m);
            if (!mn || strcmp(mn, name) != 0) continue;
            if ((int)A.method_get_param_count(m) != argc) continue;
            if (A.method_is_generic(m)) continue;
            uint32_t ifl = 0;
            int st = (A.method_get_flags(m, &ifl) & 0x10) != 0;
            if (want_static >= 0 && st != want_static) continue;
            if (!fallback) fallback = m;
            int ok = 1;
            for (int i = 0; i < argc && ok; i++)
                ok = arg_compat(L, firstarg + i, A.method_get_param(m, (uint32_t)i));
            if (ok) { if (any_out) *any_out = 1; return m; }
        }
    }
    if (any_out) *any_out = fallback != NULL;
    return fallback;   /* uyan yoksa ilk isim+argc eslesmesi; hata mesaji orada cikar */
}

static int invoke_method(lua_State *L, void *m, void *obj, int firstarg, int is_static) {
    uint32_t pc = A.method_get_param_count(m);
    char buf[12][64];
    void *args[12];
    if (pc > 12) return luaL_error(L, "At most 12 parameters are supported");
    if (*(void **)m == NULL)
        return luaL_error(L, "Method code is unavailable in this build (stripped): %s", A.method_get_name(m));
    for (uint32_t i = 0; i < pc; i++) {
        void *ty = A.method_get_param(m, i);
        if (A.type_is_byref(ty)) return luaL_error(L, "ref/out parameters are unsupported");
        to_raw(L, firstarg + (int)i, ty, buf[i]);
        args[i] = is_value_type(ty) ? (void *)buf[i] : *(void **)buf[i];
    }
    void *exc = NULL;
    void *ret = A.runtime_invoke(m, is_static ? NULL : obj, args, &exc);
    if (exc) {
        char msg[600];
        msg[0] = 0;
        A.format_exception(exc, msg, sizeof msg);
        return luaL_error(L, "il2cpp exception (%s): %s", A.method_get_name(m), msg);
    }
    void *rt = A.method_get_return_type(m);
    int t = A.type_get_type(rt);
    if (t == T_VOID) return 0;
    if (is_value_type(rt)) {
        if (!ret) { lua_pushnil(L); return 1; }
        push_raw(L, rt, A.object_unbox(ret));
    } else {
        push_raw(L, rt, &ret);
    }
    return 1;
}

static void *find_field(void *klass, const char *name) {
    return ml_cached_field(klass, name);
}

static void *field_addr(void *obj, void *f) {
    if (A.field_get_flags(f) & 0x10) {
        size_t off = A.field_get_offset(f);
        if ((int32_t)off == -1) return NULL;          /* thread-static: guvenle okunamaz */
        void *pc = A.field_get_parent(f);
        A.runtime_class_init(pc);
        void *sd = A.class_get_static_field_data(pc);
        return sd ? (char *)sd + off : NULL;
    }
    return (char *)obj + A.field_get_offset(f);
}

/* const (literal) alan degerini Lua'ya it (enum uyeleri vb.) */
static int push_literal(lua_State *L, void *f) {
    char tmp[64];
    memset(tmp, 0, sizeof tmp);
    A.field_static_get_value(f, tmp);
    push_raw(L, A.field_get_type(f), tmp);
    return 1;
}

static int read_field(lua_State *L, void *obj, void *f) {
    if (A.field_get_flags(f) & 0x40) return push_literal(L, f);
    if (!(A.field_get_flags(f) & 0x10) && !obj) return luaL_error(L, "Object missing");
    void *addr = field_addr(obj, f);
    if (!addr) return luaL_error(L, "Cannot read field (thread-static?): %s", A.field_get_name(f));
    push_raw(L, A.field_get_type(f), addr);
    return 1;
}

static int write_field(lua_State *L, void *obj, void *f, int validx) {
    if (A.field_get_flags(f) & 0x40) return luaL_error(L, "Cannot write a const (literal) field");
    void *ty = A.field_get_type(f);
    char tmp[64];
    to_raw(L, validx, ty, tmp);
    void *addr = field_addr(obj, f);
    if (!addr) return luaL_error(L, "Cannot write field (thread-static?): %s", A.field_get_name(f));
    if (is_value_type(ty)) memcpy(addr, tmp, (size_t)type_size(ty));
    else if (A.field_get_flags(f) & 0x10) *(void **)addr = *(void **)tmp;
    else A.gc_wbarrier_set_field(obj, (void **)addr, *(void **)tmp);
    return 0;
}

/* bagli metot kapanisi: upvalue1 = sinif(lightud) veya nesne(userdata), 2 = isim, 3 = static mi */
#ifdef ML_RENDER_HUD
#include "render_events.inc"
#endif
static int call_bound(lua_State *L) {
    int is_static = (int)lua_tointeger(L, lua_upvalueindex(3));
    const char *name = lua_tostring(L, lua_upvalueindex(2));
    void *klass = NULL, *obj = NULL;
    if (is_static) klass = lua_touserdata(L, lua_upvalueindex(1));
    else {
        LObj *o = (LObj *)lua_touserdata(L, lua_upvalueindex(1));
        obj = o->obj;
        klass = A.object_get_class(obj);
    }
    int n = lua_gettop(L), first = 1;
    if (n >= 1) {   /* obj:Metot(...) ve obj.Metot(...) ikisini de destekle */
        LObj *so = (LObj *)luaL_testudata(L, 1, MT_OBJ);
        LCls *sc = (LCls *)luaL_testudata(L, 1, MT_CLS);
        if ((!is_static && so && so->obj == obj) || (is_static && sc && sc->klass == klass)) first = 2;
    }
    int argc = n - first + 1;
#ifdef ML_RENDER_HUD
    if(argc && lua_type(L,first)==LUA_TSTRING) {
        if(argc==1 && (!strcmp(name,"GetFloat")||!strcmp(name,"HasFloat")||!strcmp(name,"HasColor")) &&
           render_class(klass,"UnityEngine","MaterialPropertyBlock")) {
            render_property_id(L,first);
        } else if(argc==2 && !strcmp(name,"SetKeyword") && lua_isboolean(L,first+1) &&
                  (render_class(klass,"UnityEngine","Material")||render_class(klass,"UnityEngine","Shader"))) {
            name=lua_toboolean(L,first+1)?"EnableKeyword":"DisableKeyword";
            argc=1;
        }
    }
#endif
    int any = 0;
    void *m = find_method(L, klass, name, argc, first, is_static ? 1 : -1, &any);
#if defined(ML_GAME_6B) && defined(ML_RENDER_HUD)
    /* Unity's legacy GetInt/SetInt access float-backed material values.
     * Never map true integer shader properties onto the float API. */
    int as_int=0;
    if(!m && !is_static && argc==1 && !strcmp(name,"FindChild") && render_class(klass,"UnityEngine","Transform"))
        m=find_method(L,klass,"Find",1,first,0,NULL);
    if(!m && !is_static && argc==1 && !strcmp(name,"GetInt") && render_class(klass,"UnityEngine","Material")){
        m=find_method(L,klass,"GetFloat",1,first,0,NULL);
        as_int=1;
    }
    if(!m && !is_static && argc==2 && !strcmp(name,"SetInt") && render_class(klass,"UnityEngine","Material"))
        m=find_method(L,klass,"SetFloat",2,first,0,NULL);
#endif
    if (!m) return luaL_error(L, "%s.%s: no method with %d parameters", A.class_get_name(klass), name, argc);
    uint32_t ifl = 0;
    int st = (A.method_get_flags(m, &ifl) & 0x10) != 0;
    int results=invoke_method(L,m,obj,first,st);
#if defined(ML_GAME_6B) && defined(ML_RENDER_HUD)
    if(as_int && results==1 && lua_isnumber(L,-1)){
        double value=lua_tonumber(L,-1);
        if(value>=INT_MIN && value<=INT_MAX){lua_pop(L,1);lua_pushinteger(L,(int)value);}
    }
#endif
#ifdef ML_RENDER_HUD
    if(render_owner && g_scope.id>render_owner && !st && (argc==1 || argc==2) &&
       !strcmp(name,"SetPropertyBlock") && (render_class(klass,"UnityEngine","MeshRenderer") ||
       render_class(klass,"UnityEngine","SkinnedMeshRenderer") || render_class(klass,"UnityEngine","Renderer"))){
        lua_pushliteral(L,"@block");
        int tag=lua_gettop(L);
        if(argc==1)lua_pushinteger(L,-1);
        render_event(L,lua_upvalueindex(1),tag,argc==1?tag+1:first+1);
        lua_settop(L,tag-1);
    }
    if(g_scope.id>render_owner && render_owner && name[0]=='L' && !strcmp(name,"LoadImage") &&
       results==1 && lua_toboolean(L,-1) && st && argc>=2 && render_class(klass,"UnityEngine","ImageConversion"))
        render_event(L,first,0,0);
    if(g_scope.id>render_owner && render_owner && !st &&
        ((argc==2 && !strcmp(name,"SetTexture") &&
          (lua_type(L,first)==LUA_TNUMBER || (lua_type(L,first)==LUA_TSTRING && !strcmp(lua_tostring(L,first),"_MainTex")))) ||
         (argc==1 && !strcmp(name,"set_mainTexture"))) && render_class(klass,"UnityEngine","Material"))
        render_binding(L,lua_upvalueindex(1),first+argc-1);
    if(g_scope.id>render_owner && render_owner && argc==2 && !st && name[0]=='S' &&
       (!strcmp(name,"SetFloat")||!strcmp(name,"SetInt")||!strcmp(name,"SetInteger")) && render_class(klass,"UnityEngine","Material") &&
       (lua_type(L,first)==LUA_TNUMBER || (lua_type(L,first)==LUA_TSTRING && !strcmp(lua_tostring(L,first),"_Outline"))))
        render_event(L,lua_upvalueindex(1),first,first+1);
#endif
    return results;
}

static void push_bound(lua_State *L,void *klass_or_idx,int is_static) {
    if (is_static) lua_pushlightuserdata(L, klass_or_idx);
    else lua_pushvalue(L, 1);
    lua_pushvalue(L,2); /* retain the existing __index key */
    lua_pushinteger(L, is_static);
    lua_pushcclosure(L, call_bound, 3);
}

static int try_getter(lua_State *L, void *klass, const char *key, void *obj, int is_static) {
    if(ml_getter_absent(klass,key))return -1;
    char gn[200]="get_";
    size_t len=strlen(key);
    if(len>=sizeof gn-4)return -1;
    memcpy(gn+4,key,len+1);
    int any = 0;
    void *m = find_method(L, klass, gn, 0, 1, is_static ? 1 : -1, &any);
    if (!m) return -1;
    return invoke_method(L, m, obj, 1, is_static ? 1 : (A.method_get_flags(m, &(uint32_t){0}) & 0x10) != 0);
}

/* ---- nesne metatablosu ---- */
static int obj_index(lua_State *L) {
    LObj *o = (LObj *)luaL_checkudata(L, 1, MT_OBJ);
    if (lua_type(L, 2) != LUA_TSTRING) { lua_pushnil(L); return 1; }
    const char *key = lua_tostring(L, 2);
    void *klass = A.object_get_class(o->obj);
    void *f = find_field(klass, key);
    if (f) return read_field(L, o->obj, f);
    int r = try_getter(L, klass, key, o->obj, 0);
    if (r >= 0) return r;
    push_bound(L,NULL,0);
    return 1;
}

static int obj_newindex(lua_State *L) {
    LObj *o = (LObj *)luaL_checkudata(L, 1, MT_OBJ);
    const char *key = luaL_checkstring(L, 2);
    void *klass = A.object_get_class(o->obj);
    void *f = find_field(klass, key);
    if (f) return write_field(L, o->obj, f, 3);
    char sn[200];
    snprintf(sn, sizeof sn, "set_%s", key);
    int any = 0;
    void *m = find_method(L, klass, sn, 1, 3, -1, &any);
    if (!m) return luaL_error(L, "%s: field/property '%s' not found", A.class_get_name(klass), key);
    invoke_method(L, m, o->obj, 3, 0);
#ifdef ML_RENDER_HUD
    if(render_owner && g_scope.id>render_owner && !strcmp(key,"mainTexture") && render_class(klass,"UnityEngine","Material"))
        render_binding(L,1,3);
#endif
    return 0;
}

static int obj_tostring(lua_State *L) {
    LObj *o = (LObj *)luaL_checkudata(L, 1, MT_OBJ);
    void *k = A.object_get_class(o->obj);
    lua_pushfstring(L, "%s@%p", k ? A.class_get_name(k) : "?", o->obj);
    return 1;
}

static int obj_gc(lua_State *L) {
    LObj *o = (LObj *)luaL_checkudata(L, 1, MT_OBJ);
    if (o->h) { A.gchandle_free(o->h); o->h = 0; }
    return 0;
}

static int obj_eq(lua_State *L) {
    LObj *a = (LObj *)luaL_testudata(L, 1, MT_OBJ), *b = (LObj *)luaL_testudata(L, 2, MT_OBJ);
    lua_pushboolean(L, a && b && a->obj == b->obj);
    return 1;
}

/* ---- sinif metatablosu (statik erisim) ---- */
static int cls_index(lua_State *L) {
    LCls *c = (LCls *)luaL_checkudata(L, 1, MT_CLS);
    if (lua_type(L, 2) != LUA_TSTRING) { lua_pushnil(L); return 1; }
    const char *key = lua_tostring(L, 2);
    void *f = find_field(c->klass, key);
    if (f && (A.field_get_flags(f) & 0x10)) return read_field(L, NULL, f);
    int r = try_getter(L, c->klass, key, NULL, 1);
    if (r >= 0) return r;
    push_bound(L,c->klass,1);
    return 1;
}

static int cls_newindex(lua_State *L) {
    LCls *c = (LCls *)luaL_checkudata(L, 1, MT_CLS);
    const char *key = luaL_checkstring(L, 2);
    void *f = find_field(c->klass, key);
    if (f && (A.field_get_flags(f) & 0x10)) return write_field(L, NULL, f, 3);
    char sn[200];
    snprintf(sn, sizeof sn, "set_%s", key);
    int any = 0;
    void *m = find_method(L, c->klass, sn, 1, 3, 1, &any);
    if (!m) return luaL_error(L, "%s: static field/property '%s' not found", A.class_get_name(c->klass), key);
    invoke_method(L, m, NULL, 3, 1);
    return 0;
}

static int cls_tostring(lua_State *L) {
    LCls *c = (LCls *)luaL_checkudata(L, 1, MT_CLS);
    lua_pushfstring(L, "Class<%s.%s>", A.class_get_namespace(c->klass), A.class_get_name(c->klass));
    return 1;
}

/* ---- il2cpp.* fonksiyonlari ---- */
static void *find_class(const char *full) {
    void *cached=ml_cached_class(full);if(cached)return cached;
    char ns[256], nm[256];
    const char *dot = strrchr(full, '.');
    if (dot) {
        size_t nl = (size_t)(dot - full);
        if (nl >= sizeof ns) return NULL;
        memcpy(ns, full, nl); ns[nl] = 0;
        snprintf(nm, sizeof nm, "%s", dot + 1);
    } else { ns[0] = 0; snprintf(nm, sizeof nm, "%s", full); }
    void *dom = A.domain_get();
    size_t cnt = 0;
    void **asms = A.domain_get_assemblies(dom, &cnt);
    for (size_t i = 0; i < cnt; i++) {
        void *img = A.assembly_get_image(asms[i]);
        void *k = img ? A.class_from_name(img, ns, nm) : NULL;
        if (k) {ml_remember_class(full,k);return k;}
    }
    return NULL;
}

static int l_class(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    void *k = find_class(name);
    if (!k) { lua_pushnil(L); lua_pushfstring(L, "Class not found: %s", name); return 2; }
    push_cls(L, k);
    return 1;
}

static void log_type_name(char *dst, size_t cap, void *ty) {
    char *n = A.type_get_name(ty);
    snprintf(dst, cap, "%s", n ? n : "?");
    if (n) A.free(n);
}

/* ---- dump altyapisi: fp==NULL ise modloader.log'a, degilse dosyaya yazar ---- */
static void dsink(FILE *fp, const char *fmt, ...) {
    char buf[1100];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (fp) { fputs(buf, fp); fputc('\n', fp); } else L_("%s", buf);
}

static void literal_text(void *f, char *dst, size_t cap) {
    dst[0] = 0;
    void *ty = A.field_get_type(f);
    int t = A.type_get_type(ty);
    char tmp[64];
    memset(tmp, 0, sizeof tmp);
    if (t == T_VALUETYPE) {
        void *k = A.class_from_type(ty);
        if (!k || !A.class_is_enum(k)) return;
        A.field_static_get_value(f, tmp);
        uint32_t al = 0;
        int sz = A.class_value_size(k, &al);
        long long v = sz == 1 ? *(int8_t *)tmp : sz == 2 ? *(int16_t *)tmp : sz == 8 ? *(int64_t *)tmp : *(int32_t *)tmp;
        snprintf(dst, cap, " = %lld", v);
        return;
    }
    if (!is_prim(t)) return;
    A.field_static_get_value(f, tmp);
    switch (t) {
    case T_BOOL: case T_U1: snprintf(dst, cap, " = %u", *(uint8_t *)tmp); break;
    case T_I1: snprintf(dst, cap, " = %d", *(int8_t *)tmp); break;
    case T_I2: snprintf(dst, cap, " = %d", *(int16_t *)tmp); break;
    case T_U2: case T_CHAR: snprintf(dst, cap, " = %u", *(uint16_t *)tmp); break;
    case T_I4: snprintf(dst, cap, " = %d", *(int32_t *)tmp); break;
    case T_U4: snprintf(dst, cap, " = %u", *(uint32_t *)tmp); break;
    case T_I8: snprintf(dst, cap, " = %lld", (long long)*(int64_t *)tmp); break;
    case T_U8: snprintf(dst, cap, " = %llu", (unsigned long long)*(uint64_t *)tmp); break;
    case T_I: snprintf(dst, cap, " = %lld", (long long)*(intptr_t *)tmp); break;
    case T_U: snprintf(dst, cap, " = %llu", (unsigned long long)*(uintptr_t *)tmp); break;
    case T_R4: snprintf(dst, cap, " = %g", (double)*(float *)tmp); break;
    case T_R8: snprintf(dst, cap, " = %g", *(double *)tmp); break;
    default: break;
    }
}

static void dump_class(FILE *fp, void *k0, int parents) {
    int depth = 0;
    int maxd = parents ? 4 : 1;
    for (void *k = k0; k && depth < maxd; k = A.class_get_parent(k), depth++) {
        void *par = A.class_get_parent(k);
        dsink(fp, "%s=== %s.%s%s%s%s%s ===", depth ? "  " : "", A.class_get_namespace(k), A.class_get_name(k),
              par ? " : " : "", par ? A.class_get_name(par) : "",
              A.class_is_enum(k) ? "  [enum]" : (A.class_is_valuetype(k) ? "  [struct]" : ""), "");
        void *it = NULL, *f;
        while ((f = A.class_get_fields(k, &it))) {
            char tn[200], lit[80];
            int fl = A.field_get_flags(f);
            log_type_name(tn, sizeof tn, A.field_get_type(f));
            lit[0] = 0;
            if (fl & 0x40) literal_text(f, lit, sizeof lit);
            dsink(fp, "  [alan] %s %s%s%s%s", tn, A.field_get_name(f), lit,
                  (fl & 0x10) ? "  (static)" : "", (fl & 0x40) ? "  (const)" : "");
        }
        it = NULL;
        void *m;
        while ((m = A.class_get_methods(k, &it))) {
            char line[900], tn[200];
            log_type_name(tn, sizeof tn, A.method_get_return_type(m));
            int o = snprintf(line, sizeof line, "  [metot] %s %s(", tn, A.method_get_name(m));
            uint32_t pc = A.method_get_param_count(m);
            for (uint32_t i = 0; i < pc && o < 700; i++) {
                log_type_name(tn, sizeof tn, A.method_get_param(m, i));
                o += snprintf(line + o, sizeof line - (size_t)o, "%s%s", i ? ", " : "", tn);
            }
            uint32_t ifl = 0;
            int st = (A.method_get_flags(m, &ifl) & 0x10) != 0;
            snprintf(line + o, sizeof line - (size_t)o, ")%s%s", st ? "  (static)" : "", *(void **)m ? "" : "  (STRIPPED)");
            dsink(fp, "%s", line);
        }
    }
}

static int l_dump(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    void *k0 = find_class(name);
    if (!k0) return luaL_error(L, "Class not found: %s", name);
    L_("DUMP %s", name);
    dump_class(NULL, k0, 1);
    return 0;
}

/* goreli yol -> <ModLoader>/dumps/<yol>; dosyayi ekleme modunda acar */
static FILE *open_out(const char *path) {
    char full[900];
    if (path[0] == '/') snprintf(full, sizeof full, "%s", path);
    else snprintf(full, sizeof full, "%s/dumps/%s", g_dir, path);
    char dir[900];
    snprintf(dir, sizeof dir, "%s", full);
    char *sl = strrchr(dir, '/');
    if (sl) { *sl = 0; mkdirs(dir); }
    return fopen(full, "a");
}

static int ci_contains(const char *h, const char *n);

static int is_generated_name(const char *n) {
    return n[0] == '<' || strstr(n, "__") || strchr(n, '`');
}

/* il2cpp.dump_to(yol, "Class" [, ebeveynler_de]) */
static int l_dump_to(lua_State *L) {
    const char *path = luaL_checkstring(L, 1), *name = luaL_checkstring(L, 2);
    int parents = lua_toboolean(L, 3);
    void *k = find_class(name);
    if (!k) { lua_pushboolean(L, 0); return 1; }
    FILE *fp = open_out(path);
    if (!fp) return luaL_error(L, "Could not open file: %s", path);
    dump_class(fp, k, parents);
    fputc('\n', fp);
    fclose(fp);
    lua_pushboolean(L, 1);
    return 1;
}

/* il2cpp.dump_match(yol, "alt-metin" [, "assembly-filtresi" [, ebeveynler_de]]) -> kac sinif yazildi */
static int l_dump_match(lua_State *L) {
    const char *path = luaL_checkstring(L, 1), *sub = luaL_checkstring(L, 2);
    const char *asmf = luaL_optstring(L, 3, "Assembly-CSharp");
    int parents = lua_toboolean(L, 4);
    FILE *fp = open_out(path);
    if (!fp) return luaL_error(L, "Could not open file: %s", path);
    void *dom = A.domain_get();
    size_t cnt = 0, found = 0;
    void **asms = A.domain_get_assemblies(dom, &cnt);
    for (size_t i = 0; i < cnt && found < 120; i++) {
        void *img = A.assembly_get_image(asms[i]);
        if (!img) continue;
        const char *an = A.image_get_name(img);
        if (asmf[0] && !(an && ci_contains(an, asmf))) continue;
        size_t cc = A.image_get_class_count(img);
        for (size_t j = 0; j < cc && found < 120; j++) {
            void *k = A.image_get_class(img, j);
            const char *n = k ? A.class_get_name(k) : NULL;
            if (!n || is_generated_name(n) || !ci_contains(n, sub)) continue;
            L_("DUMP_MATCH %s -> %s.%s", sub, A.class_get_namespace(k), n);
            dump_class(fp, k, parents);
            fputc('\n', fp);
            found++;
        }
    }
    fclose(fp);
    lua_pushinteger(L, (lua_Integer)found);
    return 1;
}

/* il2cpp.list_classes(yol [, "assembly-filtresi"]) -> sinif sayisi (her satir: ns.Ad : Ebeveyn [asm]) */
static int l_list_classes(lua_State *L) {
    const char *path = luaL_checkstring(L, 1);
    const char *asmf = luaL_optstring(L, 2, "");
    FILE *fp = open_out(path);
    if (!fp) return luaL_error(L, "Could not open file: %s", path);
    void *dom = A.domain_get();
    size_t cnt = 0, total = 0;
    void **asms = A.domain_get_assemblies(dom, &cnt);
    for (size_t i = 0; i < cnt; i++) {
        void *img = A.assembly_get_image(asms[i]);
        if (!img) continue;
        const char *an = A.image_get_name(img);
        if (asmf[0] && !(an && ci_contains(an, asmf))) continue;
        size_t cc = A.image_get_class_count(img);
        fprintf(fp, "#### %s (%zu classes)\n", an ? an : "?", cc);
        for (size_t j = 0; j < cc && total < 60000; j++) {
            void *k = A.image_get_class(img, j);
            const char *n = k ? A.class_get_name(k) : NULL;
            if (!n || n[0] == '<') continue;
            void *par = A.class_get_parent(k);
            fprintf(fp, "%s%s%s%s%s%s\n", A.class_get_namespace(k)[0] ? A.class_get_namespace(k) : "", A.class_get_namespace(k)[0] ? "." : "", n,
                    par ? " : " : "", par ? A.class_get_name(par) : "",
                    A.class_is_enum(k) ? "  [enum]" : (A.class_is_valuetype(k) ? "  [struct]" : ""));
            total++;
        }
    }
    fclose(fp);
    lua_pushinteger(L, (lua_Integer)total);
    return 1;
}

/* il2cpp.inspect(nesne) -> {alan=deger} (ornek alanlari, ebeveynler dahil)
   il2cpp.inspect(sinif) -> {alan=deger} (statik ve const alanlar; enum uyeleri) */
static int l_inspect(lua_State *L) {
    LObj *o = (LObj *)luaL_testudata(L, 1, MT_OBJ);
    LCls *c = (LCls *)luaL_testudata(L, 1, MT_CLS);
    if (!o && !c) return luaL_error(L, "inspect: pass an object or class");
    void *k = o ? A.object_get_class(o->obj) : c->klass;
    lua_newtable(L);
    int tidx = lua_gettop(L);
    int depth = 0;
    for (void *cl = k; cl && depth < 8; cl = A.class_get_parent(cl), depth++) {
        void *it = NULL, *f;
        while ((f = A.class_get_fields(cl, &it))) {
            int fl = A.field_get_flags(f);
            int is_static = (fl & 0x10) != 0;
            if (c ? !is_static : is_static) continue;
            const char *nm = A.field_get_name(f);
            lua_getfield(L, tidx, nm);
            int ex = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (ex) continue;
            if (fl & 0x40) { push_literal(L, f); }
            else {
                void *addr = field_addr(o ? o->obj : NULL, f);
                if (!addr) continue;
                push_raw(L, A.field_get_type(f), addr);
            }
            lua_setfield(L, tidx, nm);
        }
    }
    return 1;
}

static int ci_contains(const char *h, const char *n) {
    size_t nl = strlen(n);
    if (!nl) return 1;
    for (; *h; h++) {
        size_t i = 0;
        while (i < nl && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)n[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int l_search(lua_State *L) {
    const char *sub = luaL_checkstring(L, 1);
    void *dom = A.domain_get();
    size_t cnt = 0, found = 0;
    void **asms = A.domain_get_assemblies(dom, &cnt);
    for (size_t i = 0; i < cnt && found < 200; i++) {
        void *img = A.assembly_get_image(asms[i]);
        if (!img) continue;
        size_t cc = A.image_get_class_count(img);
        for (size_t j = 0; j < cc && found < 200; j++) {
            void *k = A.image_get_class(img, j);
            const char *n = k ? A.class_get_name(k) : NULL;
            if (n && ci_contains(n, sub)) {
                L_("SEARCH %s.%s  [%s]", A.class_get_namespace(k), n, A.image_get_name(img));
                found++;
            }
        }
    }
    lua_pushinteger(L, (lua_Integer)found);
    return 1;
}

/* il2cpp.new(sinif, ...) : nesne olustur + .ctor cagir */
static int l_new(lua_State *L) {
    LCls *c = (LCls *)luaL_checkudata(L, 1, MT_CLS);
    void *obj = A.object_new(c->klass);
    if (!obj) return luaL_error(L, "Could not create object: %s", A.class_get_name(c->klass));
    push_obj(L, obj);                        /* GC handle hemen alinir */
    int objidx = lua_gettop(L);
    int argc = objidx - 2;
    void *m = NULL, *fallback = NULL, *it = NULL, *mm;
    while ((mm = A.class_get_methods(c->klass, &it))) {
        const char *mn = A.method_get_name(mm);
        if (!mn || strcmp(mn, ".ctor") != 0) continue;
        if ((int)A.method_get_param_count(mm) != argc) continue;
        uint32_t ifl = 0;
        if (A.method_get_flags(mm, &ifl) & 0x10) continue;
        if (!fallback) fallback = mm;
        int ok = 1;
        for (int i = 0; i < argc && ok; i++) ok = arg_compat(L, 2 + i, A.method_get_param(mm, (uint32_t)i));
        if (ok) { m = mm; break; }
    }
    if (!m) m = fallback;
    if (!m) {
        if (argc == 0) return 1;             /* ctor yoksa ham nesne */
        return luaL_error(L, "%s: no .ctor with %d parameters", A.class_get_name(c->klass), argc);
    }
    invoke_method(L, m, obj, 2, 0);
    lua_pushvalue(L, objidx);
    return 1;
}

/* il2cpp.read_bytes(yol) -> byte[] nesnesi  (Texture2D.LoadImage vb. icin) */
static int l_read_bytes(lua_State *L) {
    const char *path = luaL_checkstring(L, 1);
    FILE *f = fopen(path, "rb");
    if (!f) { lua_pushnil(L); lua_pushfstring(L, "Could not open file: %s", path); return 2; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || sz > 64 * 1024 * 1024) { fclose(f); return luaL_error(L, "File too large/invalid"); }
    void *bk = find_class("System.Byte");
    if (!bk) { fclose(f); return luaL_error(L, "System.Byte not found"); }
    void *arr = A.array_new(bk, (uintptr_t)sz);
    if (!arr) { fclose(f); return luaL_error(L, "Could not create byte[]"); }
    push_obj(L, arr);                        /* once koru, sonra doldur */
    size_t rd = fread((char *)arr + A.array_object_header_size(), 1, (size_t)sz, f);
    fclose(f);
    if ((long)rd != sz) return luaL_error(L, "Could not read the entire file");
    lua_pushinteger(L, sz);
    return 2;
}

/* Lua full userdata is non-moving. Anchor each returned buffer through
 * on_stop (including scene changes), then let the owning VM reclaim it. */
static char ml_buffers;
static void ml_drop_buffers(lua_State *L,int owner) {
    if(lua_rawgetp(L,LUA_REGISTRYINDEX,&ml_buffers)==LUA_TTABLE){
        lua_pushnil(L);lua_rawseti(L,-2,owner);
    }
    lua_pop(L,1);
}
static int l_read_ptr(lua_State *L) {
    const char *path=luaL_checkstring(L,1);
    struct stat st;
    if(stat(path,&st)!=0){lua_pushnil(L);lua_pushfstring(L,"Could not open file: %s",path);return 2;}
    if(!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>64*1024*1024)
        return luaL_error(L,"File too large/invalid");
    size_t sz=(size_t)st.st_size;
    if(lua_rawgetp(L,LUA_REGISTRYINDEX,&ml_buffers)!=LUA_TTABLE){
        lua_pop(L,1);lua_newtable(L);lua_pushvalue(L,-1);
        lua_rawsetp(L,LUA_REGISTRYINDEX,&ml_buffers);
    }
    int owner=g_scope.id;
    if(lua_rawgeti(L,-1,owner)!=LUA_TTABLE){
        lua_pop(L,1);lua_newtable(L);lua_pushvalue(L,-1);lua_rawseti(L,-3,owner);
    }
    void *buf=lua_newuserdatauv(L,sz,0);
    FILE *f=fopen(path,"rb");
    if(!f){lua_pushnil(L);lua_pushfstring(L,"Could not open file: %s",path);return 2;}
    int ok=fread(buf,1,sz,f)==sz && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(!ok)return luaL_error(L,"Read error");
    lua_rawseti(L,-2,(lua_Integer)lua_rawlen(L,-2)+1);
    lua_pushinteger(L,(lua_Integer)(uintptr_t)buf);
    lua_pushinteger(L,(lua_Integer)sz);
    return 2;
}

/* ================= UDP agi (v0.11) =================
 * Sorun (Android): telefonda hem mobil veri hem Wi-Fi/hotspot varken tek "0.0.0.0" soketinin paketleri, Android'in
 * ag secimi yuzunden mobil veriye (ya da yanlis arayuze) gidebiliyor; yayin (broadcast) paketleri de yanlis arayuzden cikiyor.
 * Cozum katmanlari:
 *   1) Joker soket (0.0.0.0:port): yayin paketlerini alir, eslesen arayuz yoksa yedek gonderici.
 *   2) Her uygun arayuz (wlan0, ap0, swlan0, rndis0, tun0 ...) icin ayri soket: arayuzun IP'sine baglanir.
 *      Hedef IP hangi alt agdaysa o arayuzun soketinden gonderilir; yayin her arayuzden ayri ayri cikar.
 *   3) Arayuz soketine SO_BINDTODEVICE denenir (cekirdek izin veriyorsa paketler kesin o arayuzden cikar).
 *   4) Izin yoksa, Wi-Fi gibi arayuzler icin android_setsocknetwork ile soket dogru Android agina baglanir
 *      (netId, hedef alt agda kaynak adres secilen ag taranarak bulunur; izin gerekmez).
 * Her adim modloader.log'a yazilir; il2cpp.net_info() sayaclari ve hata kodlarini verir. */
#define NS_MAX 8
typedef struct {
    int fd;
    char name[24];
    uint32_t ip, mask;          /* ana bilgisayar bayt sirasi */
    int dev, deverr;            /* SO_BINDTODEVICE basarili mi / hata kodu */
    int netid;                  /* android_setsocknetwork ile baglanan ag (0 = yok) */
    int nbtried;                /* ag baglama denendi mi */
    unsigned long tx, rx, txerr;
    int lasterr;
} NetIf;

static int g_sock = -1;         /* joker soket */
static int g_port;
static NetIf g_if[NS_MAX];
static int g_nif;
static unsigned long g_tx, g_rx, g_txerr;
static int g_lasterr;
static int g_errlog;
static double g_sync_t;
static int g_rr;
static int g_opt_dev = 1, g_opt_netbind = 1, g_opt_ifsock = 1;

typedef int (*setsocknet_fn)(uint64_t, int);
static setsocknet_fn g_setsocknet;
static int g_setsocknet_init;

static double mono_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void u32_str(uint32_t v, char *out, size_t n) {
    snprintf(out, n, "%u.%u.%u.%u", (v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255);
}

static int mask_bits(uint32_t m) {
    int b = 0;
    while (m & 0x80000000u) { b++; m <<= 1; }
    return b;
}

/* mobil veri / sanal / bos arayuzler: soket acma */
static int if_skip(const char *n, unsigned flags) {
    if (flags != 0 && !(flags & IFF_UP)) return 1;
#ifndef HOST_TEST
    if (flags & IFF_LOOPBACK) return 1;
#endif
    static const char *bad[] = { "rmnet", "r_rmnet", "ccmni", "v4-", "clat", "dummy", "ifb", "ip6", "sit", "wwan", "pdp", "seth", "ppp", NULL };
    for (int i = 0; bad[i]; i++) if (!strncmp(n, bad[i], strlen(bad[i]))) return 1;
    return 0;
}

/* Wi-Fi istemci arayuzu mu? (ag baglama sadece bunlar icin denenir; hotspot arayuzu "ap0/swlan0" bir Android agi degildir) */
static int if_wifi_client(const char *n) {
    return !strncmp(n, "wlan", 4) || !strncmp(n, "eth", 3);
}

static int net_enum(NetIf *out, int max) {
    struct ifaddrs *ifa = NULL, *p;
    int n = 0;
    if (getifaddrs(&ifa) != 0) return 0;
    for (p = ifa; p && n < max; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET || !p->ifa_name) continue;
        if (if_skip(p->ifa_name, p->ifa_flags)) continue;
        uint32_t ip = ntohl(((struct sockaddr_in *)p->ifa_addr)->sin_addr.s_addr);
        uint32_t mask = p->ifa_netmask ? ntohl(((struct sockaddr_in *)p->ifa_netmask)->sin_addr.s_addr) : 0xffffff00u;
        if ((ip >> 24) == 169 && ((ip >> 16) & 255) == 254) continue;      /* link-local */
        memset(&out[n], 0, sizeof(NetIf));
        out[n].fd = -1;
        snprintf(out[n].name, sizeof out[n].name, "%s", p->ifa_name);
        out[n].ip = ip; out[n].mask = mask;
        n++;
    }
    freeifaddrs(ifa);
    return n;
}

/* ---- Android agina baglama (android_setsocknetwork) ---- */
static void netapi_init(void) {
    if (g_setsocknet_init) return;
    g_setsocknet_init = 1;
    void *h = dlopen("libandroid.so", RTLD_NOW);
    if (h) g_setsocknet = (setsocknet_fn)dlsym(h, "android_setsocknetwork");
    L_("NET: android_setsocknetwork %s", g_setsocknet ? "available" : "unavailable (network binding disabled)");
}

/* netId'li gecici soket: hedef alt agdaki bir adrese baglaninca kaynak adres arayuzun IP'si mi? */
static int netid_matches(const NetIf *n, int netid) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return 0;
    uint64_t h = ((uint64_t)(unsigned)netid << 32) | 0xcafed00dULL;
    int ok = 0;
    if (g_setsocknet(h, s) == 0) {
        struct sockaddr_in d, me;
        socklen_t ml = sizeof me;
        memset(&d, 0, sizeof d);
        d.sin_family = AF_INET;
        d.sin_port = htons(9);
        uint32_t host = ((n->ip & ~n->mask) == 1u) ? 2u : 1u;
        d.sin_addr.s_addr = htonl((n->ip & n->mask) | host);
        if (connect(s, (struct sockaddr *)&d, sizeof d) == 0 && getsockname(s, (struct sockaddr *)&me, &ml) == 0)
            ok = (ntohl(me.sin_addr.s_addr) == n->ip);
    }
    close(s);
    return ok;
}

static int netbind_find(const NetIf *n, int lo, int hi) {
    for (int id = lo; id < hi; id++) if (netid_matches(n, id)) return id;
    return 0;
}

static void net_try_netbind(NetIf *n) {
    if (n->nbtried) return;
    n->nbtried = 1;
    if (!g_opt_netbind || n->dev || !if_wifi_client(n->name)) return;
    netapi_init();
    if (!g_setsocknet) return;
    double t0 = mono_now();
    int id = netbind_find(n, 100, 2100);
    double dt = mono_now() - t0;
    if (id && g_setsocknet(((uint64_t)(unsigned)id << 32) | 0xcafed00dULL, n->fd) == 0) {
        n->netid = id;
        L_("NET: %s -> Android network bound (netId=%d, scan %.0f ms)", n->name, id, dt * 1000);
    } else {
        L_("NET: no Android network for %s (scanned netId 100-2099, %.0f ms); using default routing", n->name, dt * 1000);
    }
}

static void net_unbind(NetIf *n) {
    if (n->netid && g_setsocknet) {
        g_setsocknet(0ULL, n->fd);                  /* NETWORK_UNSPECIFIED */
        L_("NET: removed network binding for %s (send error)", n->name);
        n->netid = 0;
    }
}

static int net_open_if(NetIf *n) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { n->lasterr = errno; return -1; }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    n->dev = 0; n->deverr = 0;
    if (g_opt_dev) {
        if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, n->name, (socklen_t)strlen(n->name) + 1) == 0) n->dev = 1;
        else n->deverr = errno;
    }
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(n->ip);
    a.sin_port = htons((uint16_t)g_port);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0) { n->lasterr = errno; close(fd); return -1; }
    n->fd = fd;
    return 0;
}

static void net_sync(void) {
    NetIf cur[NS_MAX];
    int nc = net_enum(cur, NS_MAX);
    int changed = 0;
    for (int i = 0; i < g_nif; ) {
        int keep = 0;
        for (int j = 0; j < nc; j++) {
            if (cur[j].fd == -1 && cur[j].ip == g_if[i].ip && !strcmp(cur[j].name, g_if[i].name)) { cur[j].fd = -2; keep = 1; break; }
        }
        if (!keep) {
            char s[24]; u32_str(g_if[i].ip, s, sizeof s);
            L_("NET: interface disappeared: %s %s", g_if[i].name, s);
            close(g_if[i].fd);
            g_if[i] = g_if[--g_nif];
            changed = 1;
        } else i++;
    }
    for (int j = 0; j < nc && g_nif < NS_MAX; j++) {
        if (cur[j].fd != -1) continue;
        NetIf *n = &cur[j];
        char s[24]; u32_str(n->ip, s, sizeof s);
        if (net_open_if(n) != 0) {
            L_("NET: could not open socket %s %s/%d: errno=%d (%s)", n->name, s, mask_bits(n->mask), n->lasterr, strerror(n->lasterr));
            continue;
        }
        net_try_netbind(n);
        L_("NET: interface %s %s/%d -> socket ready (device binding: %s, network: %s)", n->name, s, mask_bits(n->mask),
           n->dev ? "yes" : (g_opt_dev ? "no" : "disabled"), n->netid ? "yes" : "unavailable");
        if (!n->dev && g_opt_dev && n->deverr) L_("NET: %s SO_BINDTODEVICE rejected: errno=%d (%s)", n->name, n->deverr, strerror(n->deverr));
        g_if[g_nif++] = *n;
        changed = 1;
    }
    if (changed) L_("NET: %d interface sockets active", g_nif);
    g_sync_t = mono_now();
}

static void net_maybe_sync(void) {
    if (g_opt_ifsock && mono_now() - g_sync_t > 3.0) net_sync();
}

static void net_close_all(void) {
    if (g_sock >= 0) { close(g_sock); g_sock = -1; }
    for (int i = 0; i < g_nif; i++) if (g_if[i].fd >= 0) close(g_if[i].fd);
    g_nif = 0;
}

/* il2cpp.net_open(port) -> true | nil, hata */
static int l_net_open(lua_State *L) {
    int port = (int)luaL_checkinteger(L, 1);
    net_close_all();
    g_port = port;
    g_tx = g_rx = g_txerr = 0; g_lasterr = 0; g_errlog = 0; g_rr = 0;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { lua_pushnil(L); lua_pushfstring(L, "socket: %s", strerror(errno)); return 2; }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        int e = errno;
        L_("NET: wildcard socket bind error port=%d errno=%d (%s)", port, e, strerror(e));
        lua_pushnil(L); lua_pushfstring(L, "bind: %s", strerror(e)); close(fd); return 2;
    }
    g_sock = fd;
    L_("NET: port %d opened (wildcard socket ready)", port);
    if (g_opt_ifsock) net_sync(); else L_("NET: interface sockets disabled (net_option)");
    lua_pushboolean(L, 1);
    return 1;
}

static NetIf *pick_if(uint32_t dip) {
    NetIf *best = NULL;
    for (int i = 0; i < g_nif; i++) {
        NetIf *n = &g_if[i];
        if (n->mask == 0xffffffffu || n->ip == dip) continue;
        if ((dip & n->mask) != (n->ip & n->mask)) continue;
        if (!best || n->mask > best->mask) best = n;
    }
    return best;
}

static void net_err(NetIf *n, const char *dst, int e) {
    g_txerr++; g_lasterr = e;
    if (n) { n->txerr++; n->lasterr = e; }
    if (g_errlog < 12) {
        g_errlog++;
        L_("NET: send error destination=%s interface=%s errno=%d (%s)", dst, n ? n->name : "wildcard", e, strerror(e));
    }
}

static ssize_t net_tx(NetIf *n, const char *dst, uint32_t dip, int port, const char *data, size_t len) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(dip);
    int fd = n ? n->fd : g_sock;
    ssize_t r = sendto(fd, data, len, 0, (struct sockaddr *)&a, sizeof a);
    if (r < 0) {
        int e = errno;
        net_err(n, dst, e);
        if (n && n->netid && (e == ENETUNREACH || e == ENONET || e == EPERM || e == EACCES || e == EHOSTUNREACH)) net_unbind(n);
        return -1;
    }
    if (n) n->tx++;
    return r;
}

/* il2cpp.net_send(ip, port, veri) -> gonderilen bayt | nil, hata
 *   255.255.255.255: her arayuzden (sinirli + yonlendirilmis yayin)   |   ayni alt agdaki IP: o arayuzun soketinden */
static int l_net_send(lua_State *L) {
    const char *ip = luaL_checkstring(L, 1);
    int port = (int)luaL_checkinteger(L, 2);
    size_t len;
    const char *data = luaL_checklstring(L, 3, &len);
    if (g_sock < 0) { lua_pushnil(L); lua_pushstring(L, "Socket is not open"); return 2; }
    struct in_addr ia;
    if (inet_pton(AF_INET, ip, &ia) != 1) { lua_pushnil(L); lua_pushstring(L, "Invalid IP"); return 2; }
    net_maybe_sync();
    uint32_t dip = ntohl(ia.s_addr);
    ssize_t ok = -1;
    if (dip == 0xffffffffu && g_nif > 0) {
        for (int i = 0; i < g_nif; i++) {
            NetIf *n = &g_if[i];
            if (n->mask == 0xffffffffu) continue;
            ssize_t r = net_tx(n, ip, 0xffffffffu, port, data, len);
            uint32_t bc = n->ip | ~n->mask;
            ssize_t r2 = bc != 0xffffffffu ? net_tx(n, ip, bc, port, data, len) : -1;
            if (r >= 0 || r2 >= 0) ok = (ssize_t)len;
        }
        if (ok < 0) { ssize_t r = net_tx(NULL, ip, dip, port, data, len); if (r >= 0) ok = r; }
    } else {
        NetIf *n = pick_if(dip);
        if (n) {
            ssize_t r = net_tx(n, ip, dip, port, data, len);
            if (r >= 0) ok = r;
        }
        if (ok < 0) {                                  /* arayuz yok ya da gonderim basarisiz: joker soketle dene */
            ssize_t r = net_tx(NULL, ip, dip, port, data, len);
            if (r >= 0) ok = r;
        }
    }
    if (ok < 0) { lua_pushnil(L); lua_pushstring(L, strerror(g_lasterr)); return 2; }
    g_tx++;
    lua_pushinteger(L, ok);
    return 1;
}

/* il2cpp.net_recv() -> veri, kaynak_ip, kaynak_port, arayuz | nil (bekleyen yok) */
static int l_net_recv(lua_State *L) {
    if (g_sock < 0) return 0;
    net_maybe_sync();
    char buf[1500];
    int total = 1 + g_nif;
    for (int k = 0; k < total; k++) {
        int idx = (g_rr + k) % total;
        NetIf *n = idx == 0 ? NULL : &g_if[idx - 1];
        int fd = n ? n->fd : g_sock;
        struct sockaddr_in a;
        socklen_t al = sizeof a;
        ssize_t r = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&a, &al);
        if (r < 0) continue;
        g_rr = (idx + 1) % total;
        g_rx++;
        if (n) n->rx++;
        char ip[64];
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
        lua_pushlstring(L, buf, (size_t)r);
        lua_pushstring(L, ip);
        lua_pushinteger(L, ntohs(a.sin_port));
        lua_pushstring(L, n ? n->name : "*");
        return 4;
    }
    return 0;
}

static int l_net_close(lua_State *L) {
    (void)L;
    net_close_all();
    return 0;
}

/* il2cpp.net_info() -> { port=, tx=, rx=, txerr=, lasterr=, lasterr_s=, netapi=, ifs={ {name=,ip=,mask=,dev=,deverr=,netid=,tx=,rx=,txerr=,err=} } } */
static int l_net_info(lua_State *L) {
    lua_newtable(L);
    lua_pushinteger(L, g_port); lua_setfield(L, -2, "port");
    lua_pushboolean(L, g_sock >= 0); lua_setfield(L, -2, "open");
    lua_pushinteger(L, (lua_Integer)g_tx); lua_setfield(L, -2, "tx");
    lua_pushinteger(L, (lua_Integer)g_rx); lua_setfield(L, -2, "rx");
    lua_pushinteger(L, (lua_Integer)g_txerr); lua_setfield(L, -2, "txerr");
    lua_pushinteger(L, g_lasterr); lua_setfield(L, -2, "lasterr");
    lua_pushstring(L, g_lasterr ? strerror(g_lasterr) : ""); lua_setfield(L, -2, "lasterr_s");
    lua_pushboolean(L, g_setsocknet != NULL); lua_setfield(L, -2, "netapi");
    lua_newtable(L);
    for (int i = 0; i < g_nif; i++) {
        NetIf *n = &g_if[i];
        char s[24];
        lua_newtable(L);
        lua_pushstring(L, n->name); lua_setfield(L, -2, "name");
        u32_str(n->ip, s, sizeof s); lua_pushstring(L, s); lua_setfield(L, -2, "ip");
        lua_pushinteger(L, mask_bits(n->mask)); lua_setfield(L, -2, "bits");
        lua_pushboolean(L, n->dev); lua_setfield(L, -2, "dev");
        lua_pushinteger(L, n->deverr); lua_setfield(L, -2, "deverr");
        lua_pushinteger(L, n->netid); lua_setfield(L, -2, "netid");
        lua_pushinteger(L, (lua_Integer)n->tx); lua_setfield(L, -2, "tx");
        lua_pushinteger(L, (lua_Integer)n->rx); lua_setfield(L, -2, "rx");
        lua_pushinteger(L, (lua_Integer)n->txerr); lua_setfield(L, -2, "txerr");
        lua_pushinteger(L, n->lasterr); lua_setfield(L, -2, "err");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "ifs");
    return 1;
}

/* il2cpp.net_option(ad, deger) -> onceki deger.  ad: "dev" (SO_BINDTODEVICE), "netbind" (ag baglama), "ifsock" (arayuz soketleri).
 * Degisiklik bir sonraki net_open'da gecerli olur. */
static int l_net_option(lua_State *L) {
    const char *k = luaL_checkstring(L, 1);
    int *p = !strcmp(k, "dev") ? &g_opt_dev : !strcmp(k, "netbind") ? &g_opt_netbind : !strcmp(k, "ifsock") ? &g_opt_ifsock : NULL;
    if (!p) return luaL_error(L, "Unknown option: %s", k);
    lua_pushinteger(L, *p);
    if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) *p = (int)luaL_checkinteger(L, 2);
    return 1;
}

/* il2cpp.net_ips() -> {"192.168.43.1 (wlan1)", ...} (loopback haric) */
static int l_net_ips(lua_State *L) {
    lua_newtable(L);
    struct ifaddrs *ifa = NULL, *p;
    if (getifaddrs(&ifa) != 0) return 1;
    int i = 1;
    for (p = ifa; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        char ip[64];
        inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, ip, sizeof ip);
        if (!strncmp(ip, "127.", 4)) continue;
        lua_pushfstring(L, "%s (%s)", ip, p->ifa_name ? p->ifa_name : "?");
        lua_rawseti(L, -2, i++);
    }
    freeifaddrs(ifa);
    return 1;
}

static int l_log(lua_State *L) {
    int n = lua_gettop(L);
    char buf[1800];
    size_t o = 0;
    buf[0] = 0;
    for (int i = 1; i <= n && o < sizeof buf - 8; i++) {
        size_t len;
        const char *s = luaL_tolstring(L, i, &len);
        if (i > 1) buf[o++] = '\t';
        if (len > sizeof buf - o - 2) len = sizeof buf - o - 2;
        memcpy(buf + o, s, len);
        o += len;
        buf[o] = 0;
        lua_pop(L, 1);
    }
    Lx_(legacy_level(buf),g_scope.name,g_scope.phase,"[lua] %s",buf);
    return 0;
}

/* ================= mod yukleme + her kare tick ================= */
static void pt_abort_owner(lua_State *,int);
static void pt_release_owner(lua_State *,int);
static void mg_release_owner(int);
static void pt_watchdog(lua_State *);
static void *runtime_body_code(void *);
#include "beta1_mods.inc"

/* ================= genel metot kancasi (Lua: il2cpp.hook) =================
 * il2cpp.hook(sinif, "Metot", argc|nil, pre|nil, post|nil [, "imza"])  -> id | nil, hata
 *   pre(self, p1..pn)        : nil -> orijinal calisir
 *                              "skip" [, value] -> skip original, return value (ignored for void)
 *                              "args", {[i]=yeni_deger,...} -> orijinal degistirilmis argumanlarla calisir
 *   post(self, ret, p1..pn)  : bir deger dondururse donus degeri onunla degisir
 * Yalnizca ana thread'de ve Lua'nin kendi il2cpp cagrilarinin DISINDA tetiklenir (kendi eylemlerin
 * kancayi tetiklemez). Yigin argumani gerektiren metotlar (cok parametre) reddedilir.
 */
enum { HKA_INT = 0, HKA_F32, HKA_F64, HKA_HFA, HKA_SKIP, HKA_VOID, HKA_SMALL };
typedef struct {
    uint8_t kind, reg, nreg;
#ifdef __arm__
    uint8_t word, size;
#endif
    void *ty, *klass;
} HkArg;
typedef struct {
    int used;
    void *mi, *code, *orig;
    char name[96];
    int nparam, is_static, self_vt;
    HkArg arg[12];
    HkArg ret;
#ifdef __arm__
    uint8_t arm_words, arm_sret;
#endif
    int npre, npost, pre[4], post[4];
    int pre_owner[4],post_owner[4];
    uint8_t pre_reentry[4],post_reentry[4];
    char pre_source[4][64],post_source[4][64];
    int errs;
    int maps_guard;
    int pt_scope,pt_owner,pt_getter,pt_reentrant,pt_setup,pt_named;
    int online_guard,online_coroutine;
    int online_target_mode;size_t online_target_offset;
    int online_source_guard,online_source_coroutine;
    unsigned long hits, fired;
    void (*cpre)(HkRegs *, int *);      /* C duzeyi dinleyici (kendi kendine sinama) */
    void (*cpost)(HkRegs *);
} Hook;
static Hook g_hk[HK_MAX];
static int g_nhk;
static int g_in_hook;
static pthread_t g_main_th;
static _Atomic int g_main_th_set;
static void online_clear_owner(int owner);
static int online_intercept(Hook *,HkRegs *);
static void online_source_enter(Hook *,HkRegs *);
static void online_source_leave(HkRegs *);

static int pt_getter(Hook *,HkRegs *);
static void pt_enter(Hook *,HkRegs *);
static void pt_leave(Hook *,HkRegs *);

static int mapguard_active(void);
static int mapguard_intercept(Hook*,HkRegs*);

static int hk_can_dispatch(void) {
    if(!g_main_th_set || !pthread_equal(pthread_self(),g_main_th))return 0;
    return g_lua_state==1 && g_L && !g_in_tick && !g_in_hook;
}

#ifdef __arm__
static void *hk_arm_direct(unsigned index);
#include "hook_armv7_abi.inc"
#else
/* tek tip icin yazmac siniflandirmasi; ni/nf: kullanilan tamsayi/float yazmac sayaci */
static const char *hk_classify_type(void *ty, HkArg *a, int *ni, int *nf, int is_ret) {
    a->ty = ty; a->klass = NULL; a->nreg = 1;
    if (!is_ret && A.type_is_byref(ty)) { a->kind = HKA_SKIP; a->reg = (uint8_t)*ni; (*ni)++; return NULL; }
    int t = A.type_get_type(ty);
    if (t == T_VOID) { a->kind = HKA_VOID; return NULL; }
    if (t == T_R4 || t == T_R8) {
        a->kind = t == T_R4 ? HKA_F32 : HKA_F64; a->reg = (uint8_t)*nf; (*nf)++; return NULL;
    }
    int vt = (t == T_VALUETYPE) || (t == T_GENERICINST && is_value_type(ty));
    if (vt) {
        void *k = A.class_from_type(ty);
        if (!k) return "Could not resolve type";
        a->klass = k;
        if (A.class_is_enum(k)) { a->kind = HKA_INT; a->reg = (uint8_t)*ni; (*ni)++; return NULL; }
        void *fl[8];
        int n = fstruct_fields(k, fl, 4);
        if (n > 0 && n <= 4) { a->kind = HKA_HFA; a->reg = (uint8_t)*nf; a->nreg = (uint8_t)n; *nf += n; return NULL; }
        uint32_t al = 0;
        int sz = A.class_value_size(k, &al);
        a->kind = sz>0&&sz<=16?HKA_SMALL:HKA_SKIP; a->reg = (uint8_t)*ni;
        a->nreg = (uint8_t)(sz > 16 ? 1 : (sz + 7) / 8);
        if (is_ret) { a->reg = 0; return NULL; }   /* struct donusu: x8 / x0,x1 - degistirilmez */
        *ni += a->nreg;
        return NULL;
    }
    if (is_prim(t) || is_ref_type_enum(t) || t == T_GENERICINST) {
        a->kind = HKA_INT; a->reg = (uint8_t)*ni; (*ni)++; return NULL;
    }
    return "Unsupported type";
}

static const char *hk_classify(Hook *h, void *m) {
    int ni = h->is_static ? 0 : 1, nf = 0;
    for (int i = 0; i < h->nparam; i++) {
        const char *e = hk_classify_type(A.method_get_param(m, (uint32_t)i), &h->arg[i], &ni, &nf, 0);
        if (e) return e;
    }
    ni++;                                   /* MethodInfo* son arguman */
    if (ni > 16 || nf > 8) return "Stack argument limit exceeded (16 integer / 8 float slots)";
    int ri = 0, rf = 0;
    return hk_classify_type(A.method_get_return_type(m), &h->ret, &ri, &rf, 1);
}
#endif

static void hk_push_val(lua_State *L, const HkArg *a, const uint64_t *xr, const uint64_t *dr) {
    switch (a->kind) {
    case HKA_INT: push_raw(L, a->ty, (void *)&xr[a->reg]); break;
    case HKA_F32: case HKA_F64: push_raw(L, a->ty, (void *)&dr[a->reg]); break;
    case HKA_HFA: {
        float f[4];
        for (int j = 0; j < a->nreg && j < 4; j++) memcpy(&f[j], &dr[a->reg + j], 4);
        push_struct(L, a->klass, f);
        break;
    }
    case HKA_SMALL:
#ifdef __arm__
        { uint32_t words[4]; hk_arm_unpack(words, xr+a->reg, a->nreg); push_struct(L,a->klass,words); }
#else
        push_struct(L,a->klass,(void *)&xr[a->reg]);
#endif
        break;
    default: lua_pushnil(L); break;
    }
}

/* Lua degerini yazmaca yaz (xr/dr: hedef yazmac dizileri) */
static void hk_set_val(lua_State *L, int idx, const HkArg *a, uint64_t *xr, uint64_t *dr) {
    char buf[64];
    switch (a->kind) {
    case HKA_INT: { to_raw(L, idx, a->ty, buf); uint64_t v; memcpy(&v, buf, 8); xr[a->reg] = v; break; }
    case HKA_F32: { to_raw(L, idx, a->ty, buf); uint32_t v; memcpy(&v, buf, 4); dr[a->reg] = v; break; }
    case HKA_F64: { to_raw(L, idx, a->ty, buf); uint64_t v; memcpy(&v, buf, 8); dr[a->reg] = v; break; }
    case HKA_HFA: {
        to_raw(L, idx, a->ty, buf);
        for (int j = 0; j < a->nreg && j < 4; j++) { uint32_t v; memcpy(&v, buf + 4 * j, 4); dr[a->reg + j] = v; }
        break;
    }
    case HKA_SMALL: {
        to_raw(L,idx,a->ty,buf);uint32_t alignment=0;int size=A.class_value_size(a->klass,&alignment);
        if(size>0&&size<=16) {
#ifdef __arm__
            uint32_t words[4]; memcpy(words,buf,sizeof words); hk_arm_pack(xr+a->reg,words,a->nreg);
#else
            memcpy(&xr[a->reg],buf,(size_t)size);
#endif
        }
        break;
    }
    default: break;
    }
}

static void hk_push_self(lua_State *L, Hook *h, HkRegs *r) {
    if (h->is_static || h->self_vt || !r->x[0]) lua_pushnil(L);
    else push_obj(L, (void *)(uintptr_t)r->x[0]);
}

#include "beta1_hooks.inc"

static void hk_fail(Hook *h, lua_State *L, const char *what) {
    h->errs++;
    L_("HOOK %s: %s ERROR (%d):\n%s", h->name, what, h->errs, lua_tostring(L, -1) ? lua_tostring(L, -1) : "?");
    if (h->errs >= 3) { h->npre = h->npost = 0; L_("HOOK %s: 3 errors; listeners disabled", h->name); }
}

void *hk_pre_c(unsigned idx, HkRegs *r) {
    Hook *h = &g_hk[idx < HK_MAX ? idx : 0];
    void *orig = h->orig;
    __atomic_add_fetch(&h->hits, 1, __ATOMIC_RELAXED);
    if(online_intercept(h,r))return NULL;
    if(pt_getter(h,r))return NULL;
    if(mapguard_intercept(h,r))return NULL;
    int skip = 0;
    if (h->cpre) { h->cpre(r, &skip); __atomic_add_fetch(&h->fired,1,__ATOMIC_RELAXED); if(!skip){online_source_enter(h,r);pt_enter(h,r);}return skip ? NULL : orig; }
    if(!g_main_th_set || !pthread_equal(pthread_self(),g_main_th)){online_source_enter(h,r);pt_enter(h,r);return orig;}
    int dispatch=hk_can_dispatch(),owned_reentry=hk_owned_reentry(h,g_scope.id);
    int reentrant=((h->pt_reentrant&&h->npre<=1&&h->npost<=1)||owned_reentry)&&g_main_th_set&&pthread_equal(pthread_self(),g_main_th)&&g_L&&g_lua_state==1&&!g_in_hook;
    if (!h->npre || (!dispatch&&!reentrant)) {online_source_enter(h,r);pt_enter(h,r);return orig;}
    lua_State *L = g_L;
    int top = lua_gettop(L);
    g_in_hook = 1;
    lua_pushcfunction(L, hk_pre_lua);
    lua_pushlightuserdata(L, h);
    lua_pushlightuserdata(L, r);
    lua_pushinteger(L,!dispatch&&owned_reentry?g_scope.id:0);
    if (docall(L, 3, 1) != LUA_OK) hk_fail(h, L, "pre");
    else skip = lua_toboolean(L, -1);
    lua_settop(L, top);
    g_in_hook = 0;
    __atomic_add_fetch(&h->fired,1,__ATOMIC_RELAXED);
    if(!skip){online_source_enter(h,r);pt_enter(h,r);}
    return skip ? NULL : orig;
}

void hk_post_c(unsigned idx, HkRegs *r) {
    Hook *h = &g_hk[idx < HK_MAX ? idx : 0];
    online_source_leave(r);
    pt_leave(h,r);
    if(h->maps_guard && mapguard_active())return;
    if (h->cpost) { h->cpost(r); return; }
    if(!g_main_th_set || !pthread_equal(pthread_self(),g_main_th))return;
    int dispatch=hk_can_dispatch(),owned_reentry=hk_owned_reentry(h,g_scope.id);
    int reentrant=((h->pt_reentrant&&h->npre<=1&&h->npost<=1)||owned_reentry)&&g_main_th_set&&pthread_equal(pthread_self(),g_main_th)&&g_L&&g_lua_state==1&&!g_in_hook;
    if (!h->npost || (!dispatch&&!reentrant)) return;
    lua_State *L = g_L;
    int top = lua_gettop(L);
    g_in_hook = 1;
    lua_pushcfunction(L, hk_post_lua);
    lua_pushlightuserdata(L, h);
    lua_pushlightuserdata(L, r);
    lua_pushinteger(L,!dispatch&&owned_reentry?g_scope.id:0);
    if (docall(L, 3, 0) != LUA_OK) hk_fail(h, L, "post");
    lua_settop(L, top);
    g_in_hook = 0;
}

/* "T1,T2" bicimli imza */
static void hk_sig(void *m, char *out, size_t n) {
    out[0] = 0;
    size_t o = 0;
    uint32_t pc = A.method_get_param_count(m);
    for (uint32_t i = 0; i < pc && o + 2 < n; i++) {
        char *tn = A.type_get_name(A.method_get_param(m, i));
        o += (size_t)snprintf(out + o, n - o, "%s%s", i ? "," : "", tn ? tn : "?");
        if (tn) A.free(tn);
    }
}

#include "beta1_allocation.inc"

#define HK_ERR(...) do { char _m[1600]; snprintf(_m, sizeof _m, __VA_ARGS__); lua_pushnil(L); lua_pushstring(L, _m); L_("HOOK: %s", _m); return 2; } while (0)

static int l_hook(lua_State *L) {
    LCls *c = (LCls *)luaL_testudata(L, 1, MT_CLS);
    if (!c) return luaL_error(L, "hook: first argument must be a class (il2cpp.class(...))");
    const char *name = luaL_checkstring(L, 2);
    int argc = lua_isnoneornil(L, 3) ? -1 : (int)luaL_checkinteger(L, 3);
    const char *sig = lua_isnoneornil(L, 6) ? NULL : luaL_checkstring(L, 6);
    if (lua_isnoneornil(L, 4) && lua_isnoneornil(L, 5)) return luaL_error(L, "hook: provide a pre or post function");
    if (!lua_isnoneornil(L, 4)) luaL_checktype(L, 4, LUA_TFUNCTION);
    if (!lua_isnoneornil(L, 5)) luaL_checktype(L, 5, LUA_TFUNCTION);
    void *found = NULL, *seen_sig[8];
    int nfound = 0;
    char all[1100];
    all[0] = 0;
    for (void *k = c->klass; k && !found; k = A.class_get_parent(k)) {
        void *it = NULL, *m;
        while ((m = A.class_get_methods(k, &it))) {
            const char *mn = A.method_get_name(m);
            if (!mn || strcmp(mn, name) != 0) continue;
            if (A.method_is_generic(m)) continue;
            if (argc >= 0 && (int)A.method_get_param_count(m) != argc) continue;
            char sg[300];
            hk_sig(m, sg, sizeof sg);
            if (sig && strcmp(sig, sg) != 0) continue;
            if (nfound < 8) seen_sig[nfound] = m;
            if (strlen(all) < 450) { strcat(all, nfound ? " | (" : "("); strcat(all, sg); strcat(all, ")"); }
            nfound++;
        }
        if (nfound) break;
    }
    if (nfound == 0) HK_ERR("%s.%s not found (argc=%d)", A.class_get_name(c->klass), name, argc);
    if (nfound > 1) HK_ERR("%s.%s is ambiguous, %d overloads: %s -> specify argc or signature", A.class_get_name(c->klass), name, nfound, all);
    found = seen_sig[0];
    void *code = *(void **)found;
    if (!code) HK_ERR("%s.%s code unavailable (stripped/abstract)", A.class_get_name(c->klass), name);
    for (int i = 0; i < g_nhk; i++) if (g_hk[i].code == code) {
        if (hk_alloc_listeners(L, &g_hk[i], 4, 5) != 0) HK_ERR("%s: at most 4 listeners", g_hk[i].name);
        L_("HOOK %s: listener added (id %d)", g_hk[i].name, i);
        lua_pushinteger(L, i);
        return 1;
    }
    if (g_nhk >= HK_MAX) HK_ERR("At most %d hooks", HK_MAX);
    Hook *h = &g_hk[g_nhk];
    memset(h, 0, sizeof *h);
    h->mi = found; h->code = code;
    h->nparam = (int)A.method_get_param_count(found);
    if (h->nparam > 12) HK_ERR("Too many parameters (%d)", h->nparam);
    uint32_t ifl = 0;
    h->is_static = (A.method_get_flags(found, &ifl) & 0x10) != 0;
    h->self_vt = A.class_is_valuetype(c->klass) ? 1 : 0;
    snprintf(h->name, sizeof h->name, "%s.%s", A.class_get_name(c->klass), name);
    const char *ce = hk_classify(h, found);
    if (ce) HK_ERR("%s: %s", h->name, ce);
    char ierr[200];
    if (hk_install(code, (unsigned)g_nhk, &h->orig, ierr, sizeof ierr) != 0) HK_ERR("%s: installation failed: %s", h->name, ierr);
    if (hk_alloc_listeners(L, h, 4, 5) != 0) HK_ERR("%s: could not add listener", h->name);
    h->used = 1;
    L_("HOOK %s installed (id %d, code=%p, parameters=%d, %s)", h->name, g_nhk, code, h->nparam, h->is_static ? "static" : "instance");
    lua_pushinteger(L, g_nhk++);
    return 1;
}

#include "timebridge.inc"

static int l_unhook(lua_State *L) {
    int id = (int)luaL_checkinteger(L, 1);
    if (id < 0 || id >= g_nhk) return 0;
    Hook *h = &g_hk[id];
    for (int i = 0; i < h->npre; i++) luaL_unref(L, LUA_REGISTRYINDEX, h->pre[i]);
    for (int i = 0; i < h->npost; i++) luaL_unref(L, LUA_REGISTRYINDEX, h->post[i]);
    h->npre = h->npost = 0;      /* yama kalir; yalnizca dinleyiciler kapanir */
    memset(h->pre_reentry,0,sizeof h->pre_reentry);memset(h->post_reentry,0,sizeof h->post_reentry);
    return 0;
}

/* il2cpp.hook_info(id) -> {name=, hits=, fired=, errs=, pre=, post=}; id yoksa kanca sayisi */
static int l_hook_info(lua_State *L) {
    if (lua_isnoneornil(L, 1)) { lua_pushinteger(L, g_nhk); return 1; }
    int id = (int)luaL_checkinteger(L, 1);
    if (id < 0 || id >= g_nhk) return 0;
    Hook *h = &g_hk[id];
    lua_createtable(L, 0, 6);
    lua_pushstring(L, h->name); lua_setfield(L, -2, "name");
    lua_pushinteger(L, (lua_Integer)__atomic_load_n(&h->hits, __ATOMIC_RELAXED)); lua_setfield(L, -2, "hits");
    lua_pushinteger(L, (lua_Integer)__atomic_load_n(&h->fired,__ATOMIC_RELAXED)); lua_setfield(L, -2, "fired");
    lua_pushinteger(L, h->errs); lua_setfield(L, -2, "errs");
    lua_pushinteger(L,listener_count(h->pre,h->npre));lua_setfield(L,-2,"pre");
    lua_pushinteger(L,listener_count(h->post,h->npost));lua_setfield(L,-2,"post");
    return 1;
}

/* ---- kendi kendine sinama: kendi .so'muzdaki bir fonksiyonu kancalar (oyuna dokunmaz) ---- */
static volatile int g_st_calls;
static volatile int g_st_mode;            /* 0 gozle, 1 arguman degistir, 2 atla */
static uint64_t g_st_seen_x0, g_st_seen_x1; static double g_st_seen_d0;
static uint64_t g_st_post_ret;
__attribute__((noinline, used)) static long hk_selftest_fn(long a, double b, int c, long d) {
    g_st_calls++;
    long r = a * 3 + c;
    r += (long)(b * 10.0);
    for (int i = 0; i < 4; i++) r += (d >> i) & 1;
    return r + g_st_calls * 0;
}
static long (*volatile g_st_fn)(long, double, int, long) = hk_selftest_fn;
#ifdef HK_FAKE_INSTALL
static unsigned g_st_idx;
static long hk_st_host(long a, double b, int c, long d) {      /* yalnizca bilgisayar testi: kancali cagriyi taklit eder */
    HkRegs r;
    memset(&r, 0, sizeof r);
    r.x[0] = (uint64_t)a; r.x[1] = (uint64_t)(uint32_t)c; r.x[2] = (uint64_t)d; memcpy(&r.d[0], &b, 8);
    void *o = hk_pre_c(g_st_idx, &r);
    if (!o) return (long)r.rx[0];
    double b2; memcpy(&b2, &r.d[0], 8);
    long ret = hk_selftest_fn((long)r.x[0], b2, (int)r.x[1], (long)r.x[2]);
    r.rx[0] = (uint64_t)ret;
    hk_post_c(g_st_idx, &r);
    return (long)r.rx[0];
}
#endif
static void hk_st_pre(HkRegs *r, int *skip) {
#ifdef __arm__
    const unsigned c_lane = 4;
#else
    const unsigned c_lane = 1;
#endif
    g_st_seen_x0 = r->x[0]; g_st_seen_x1 = r->x[c_lane]; memcpy(&g_st_seen_d0, &r->d[0], 8);
    if (g_st_mode == 1) r->x[c_lane] = 100;                /* c: 7 -> 100 */
    if (g_st_mode == 2) { r->rx[0] = 4242; *skip = 1; }
}
static void hk_st_post(HkRegs *r) { g_st_post_ret = r->rx[0]; }

static int g_st_done = -1;               /* -1 yapilmadi, 0 basarisiz, 1 basarili */
static char g_st_msg[300];
static int l_hook_selftest(lua_State *L) {
    char msg[300];
    if (g_st_done >= 0) {      /* ikinci kez kancalanamaz (yama kendi kodunu yeniden yazar) */
        lua_pushboolean(L, g_st_done);
        lua_pushstring(L, g_st_msg);
        return 2;
    }
    long base = g_st_fn(5, 2.5, 7, 3);      /* 15+7+25+2 = 49 */
    int ok = (base == 49);
    if (!ok) { snprintf(msg, sizeof msg, "Unexpected baseline result: %ld", base); goto done; }
    if (g_nhk >= HK_MAX) { snprintf(msg, sizeof msg, "No hook slot available"); ok = 0; goto done; }
    Hook *h = &g_hk[g_nhk];
    memset(h, 0, sizeof *h);
    snprintf(h->name, sizeof h->name, "SELFTEST");
    h->code = (void *)hk_selftest_fn;
#ifdef __arm__
    h->is_static = 1; h->nparam = 4; h->arm_words = 6;
    h->arg[0] = (HkArg){.kind=HKA_INT,.word=0,.reg=0,.size=4};
    h->arg[1] = (HkArg){.kind=HKA_F64,.word=2,.reg=0,.size=8};
    h->arg[2] = (HkArg){.kind=HKA_INT,.word=4,.reg=4,.size=4};
    h->arg[3] = (HkArg){.kind=HKA_INT,.word=5,.reg=5,.size=4};
    h->ret = (HkArg){.kind=HKA_INT,.size=4};
#endif
    char ierr[200];
    if (hk_install(h->code, (unsigned)g_nhk, &h->orig, ierr, sizeof ierr) != 0) {
        snprintf(msg, sizeof msg, "Installation failed: %s", ierr); ok = 0; goto done;
    }
    h->cpre = hk_st_pre; h->cpost = hk_st_post; h->used = 1;
#ifdef HK_FAKE_INSTALL
    g_st_idx = (unsigned)g_nhk; g_st_fn = hk_st_host;
#endif
    g_nhk++;
    L_("HOOKTEST: hook installed; invoking");
    g_st_mode = 0;
    long r0 = g_st_fn(5, 2.5, 7, 3);
    /* gozlem degerleri sonraki cagrilarda ezilir: simdi al */
    int seen_ok = (g_st_seen_x0 == 5 && g_st_seen_x1 == 7 && g_st_seen_d0 == 2.5 && g_st_post_ret == 49);
    L_("HOOKTEST: observe: result=%ld (expected 49) x0=%llu x1=%llu d0=%.2f post=%llu", r0, (unsigned long long)g_st_seen_x0, (unsigned long long)g_st_seen_x1, g_st_seen_d0, (unsigned long long)g_st_post_ret);
    g_st_mode = 1;
    long r1 = g_st_fn(5, 2.5, 7, 3);
    L_("HOOKTEST: modify argument: result=%ld (expected 142)", r1);
    g_st_mode = 2;
    int c1 = g_st_calls;
    long r2 = g_st_fn(5, 2.5, 7, 3);
    int skip_ok = (g_st_calls == c1);      /* atlandiysa orijinal calismadi */
    L_("HOOKTEST: skip: result=%ld (expected 4242), original executed: %s", r2, skip_ok ? "no" : "YES (error)");
    g_st_mode = 0;
    long r3 = g_st_fn(1, 1.0, 2, 0);       /* 3+2+10+0 = 15 */
    L_("HOOKTEST: restored: result=%ld (expected 15)", r3);
    L_("HOOKTEST: conditions: r0=%d observed=%d r1=%d r2=%d skipped=%d r3=%d", r0 == 49, seen_ok, r1 == 142, r2 == 4242, skip_ok, r3 == 15);
    ok = (r0 == 49 && seen_ok && r1 == 142 && r2 == 4242 && skip_ok && r3 == 15);
    snprintf(msg, sizeof msg, ok ? "OK" : "RESULTS DIFFER FROM EXPECTED (see log)");
done:
    g_st_done = ok ? 1 : 0;
    snprintf(g_st_msg, sizeof g_st_msg, "%s", msg);
    L_("HOOKTEST: %s: %s", ok ? "PASSED" : "FAILED", msg);
    lua_pushboolean(L, ok);
    lua_pushstring(L, msg);
    return 2;
}


#include "mapbridge.inc"
#include "onlinebridge.inc"

#ifdef __arm__
static void *hk_arm_direct(unsigned index) {
    Hook *hook = &g_hk[index];
    if (!hook->orig || hook->cpre || hook->cpost || hook->maps_guard) return NULL;
    if (pt_main()) {
        if (hook->pt_scope || hook->pt_getter || hook->pt_setup || hook->pt_named ||
            pt_shader.hook == (int)index || hook->online_guard || hook->online_coroutine ||
            hook->online_target_mode || hook->online_source_guard) return NULL;
        if (hook->npre || hook->npost) {
            if (g_lua_state == 1 && g_L && !g_in_hook &&
                (!g_in_tick || hook->pt_reentrant || hk_owned_reentry(hook, g_scope.id)) &&
                (listener_count(hook->pre, hook->npre) || listener_count(hook->post, hook->npost))) return NULL;
        }
    }
    __atomic_add_fetch(&hook->hits, 1, __ATOMIC_RELAXED);
    return hook->orig;
}
#endif

static const luaL_Reg obj_mt[] = {
    { "__index", obj_index }, { "__newindex", obj_newindex }, { "__tostring", obj_tostring },
    { "__gc", obj_gc }, { "__eq", obj_eq }, { NULL, NULL } };
static const luaL_Reg cls_mt[] = {
    { "__index", cls_index }, { "__newindex", cls_newindex }, { "__tostring", cls_tostring },
    { "__eq", online_cls_eq }, { NULL, NULL } };
static const luaL_Reg il2cpp_lib[] = {
    { "player_time", l_player_time },
    { "array", l_online_array }, { "class_of", l_online_class_of },
    { "method_info", l_online_method_info }, { "recolor_pixels", l_online_recolor_pixels },
    { "game_info", l_online_game_info },
    { "replica", l_online_replica }, { "replica_clear", l_online_replica_clear },
    { "replica_guard", l_online_replica_guard }, { "replica_scope", l_online_replica_scope },
    { "hook_reentry", l_online_hook_reentry },
    { "player_target", l_online_player_target }, { "target_guard", l_online_target_guard },
    { "source", l_online_source }, { "source_guard", l_online_source_guard },
    { "damage_context", l_online_damage_context }, { "source_frame", l_online_source_frame },
    { "class", l_class }, { "dump", l_dump }, { "search", l_search }, { "new", l_new },
    { "dump_to", l_dump_to }, { "dump_match", l_dump_match }, { "list_classes", l_list_classes }, { "inspect", l_inspect },
    { "read_bytes", l_read_bytes }, { "net_open", l_net_open }, { "net_send", l_net_send },
    { "net_recv", l_net_recv }, { "net_close", l_net_close }, { "net_ips", l_net_ips }, { "net_info", l_net_info },
    { "net_option", l_net_option }, { "read_ptr", l_read_ptr },
    { "hook", l_hook }, { "unhook", l_unhook }, { "hook_info", l_hook_info }, { "hook_selftest", l_hook_selftest },
    { NULL, NULL } };

#include "beta1_init.inc"

/* ================= kancalar (MethodInfo.methodPointer degisimi) ================= */
#define NHOOK 4
static void (*g_orig[NHOOK])(void *, const void *);
#define DEFHOOK(i) static void hook_##i(void *s, const void *m) { g_orig[i](s, m); tick(); }
DEFHOOK(0) DEFHOOK(1) DEFHOOK(2) DEFHOOK(3)
static void (*const g_hooks[NHOOK])(void *, const void *) = { hook_0, hook_1, hook_2, hook_3 };

/* MethodInfo.Update may already point at our tick wrapper. Clock scopes
 * belong to the game's body; Lua mod updates must run after that scope ends. */
static void *runtime_body_code(void *code) {
    for(int i=0;i<NHOOK;i++)if(code==(void *)g_hooks[i]&&g_orig[i])return(void *)g_orig[i];
    return code;
}

static int patch_slot(void *mi, void (*hook)(void *, const void *), int idx, const char *label) {
    void **slot = (void **)mi;
    void *orig = __atomic_load_n(slot,__ATOMIC_ACQUIRE);
    if (!orig) { L_("HOOK: %s.Update code missing (stripped)", label); return 0; }
    long ps = sysconf(_SC_PAGESIZE);
    if(ps<=0 || (ps&(ps-1)))return 0;
    void *page = (void *)((uintptr_t)slot & ~(uintptr_t)(ps - 1));
    if (mprotect(page, (size_t)ps, PROT_READ | PROT_WRITE) != 0) {
        L_("HOOK: mprotect failed errno=%d", errno);
        return 0;
    }
    g_orig[idx] = (void (*)(void *, const void *))orig;
    __atomic_store_n(slot, (void *)hook, __ATOMIC_SEQ_CST);
    L_("HOOK: %s.Update hooked (slot %d, original=%p)", label, idx, orig);
    return 1;
}

static void install_runtime_hooks(void) {
    static const char *cands[] = { "NewMovement", "CheatsController", "CameraController", "OptionsManager" };
    void *seen[NHOOK] = { 0 };
    int used = 0;
    for (int i = 0; i < 4 && used < NHOOK; i++) {
        void *k = find_class(cands[i]);
        if (!k) { L_("HOOK: class missing: %s", cands[i]); continue; }
        void *mi = A.class_get_method_from_name(k, "Update", 0);
        if (!mi) { L_("HOOK: %s.Update(0) missing", cands[i]); continue; }
        int dup = 0;
        for (int j = 0; j < used; j++) if (seen[j] == mi) dup = 1;
        if (dup) continue;
        if (patch_slot(mi, g_hooks[used], used, cands[i])) seen[used++] = mi;
    }
    if(used)L_("HOOK: %d hooks installed; Lua will start on the main thread at the first Update",used);
    else Lx_(ML_ERROR,"loader","hooks","No Update hooks installed; Lua and mods could not start");
}

/* ================= worker ================= */
static int lua_log_test(lua_State *L) { return l_log(L); }

static void lua_smoke(void) {
    lua_State *L = luaL_newstate();
    if (!L) { L_("LUA: could not create state"); return; }
    lua_pushcfunction(L,open_libraries);
    if(docall(L,0,0)!=LUA_OK){L_("ERROR: could not open Lua libraries");lua_close(L);return;}
    lua_pushcfunction(L, lua_log_test);
    lua_setglobal(L, "log");
    if (luaL_dostring(L, "log('Lua running: '.._VERSION)") != 0) L_("LUA ERROR: %s", lua_tostring(L, -1));
    lua_close(L);
}

static int ml_ready(size_t n,size_t *previous,double *since,double now){
    if(n<2 || n>=100000 || n!=*previous){
        *previous=n;*since=now;return 0;
    }
    return now-*since>=2.0;
}
static void *worker(void *arg) {
    (void)arg;
    L_("STEP worker started (full loader)");
    L_("STEP Lua smoke test");lua_smoke();

    L_("STEP waiting for libil2cpp.so");
    for (int i = 0; i < 2400 && !g_il2cpp; i++) {
        g_il2cpp = dlopen("libil2cpp.so", RTLD_NOW | RTLD_NOLOAD);
        if (!g_il2cpp) usleep(50 * 1000);
    }
    if (!g_il2cpp) { L_("ERROR: libil2cpp.so did not load within 120 seconds"); return NULL; }
    L_("STEP resolving API");
    if (!resolve_api()) { L_("ERROR: required il2cpp functions missing"); return NULL; }

    /* domain_get can create a domain. Never call it as a probe.
     * Both supported runtimes export the non-creating corlib accessor. */
    void *(*corlib)(void)=dlsym(g_il2cpp,"il2cpp_get_corlib");
    void (*detach)(void *)=dlsym(g_il2cpp,"il2cpp_thread_detach");
    if(!corlib || !detach){L_("Missing runtime readiness exports");return NULL;}
    double deadline=now_s()+120,stable=0;
    size_t previous=0;
    void *unity=NULL;
    while(now_s()<deadline){
        if(!unity)unity=dlopen("libunity.so",RTLD_NOW|RTLD_NOLOAD);
        size_t n=0;
        if(unity && corlib())A.domain_get_assemblies(NULL,&n);
        if(ml_ready(n,&previous,&stable,now_s()))break;
        usleep(100000);
    }
    if(unity)dlclose(unity);
    if(now_s()>=deadline){L_("IL2CPP/Unity readiness timeout; hooks skipped");return NULL;}
    void *domain=A.domain_get();
    void *thread=domain?A.thread_attach(domain):NULL;
    if(!thread){L_("Runtime thread attach failed");return NULL;}
    install_runtime_hooks();
    detach(thread);
    return NULL;
}


#ifndef HOST_TEST
__attribute__((constructor)) EXPORT static void modloader_init(void) {
    int directory_ok=setup_dir();
    L_("=== " ML_LOADER_VERSION " === constructor started (package: %s)",g_pkg);
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
    L_("ABI: armeabi-v7a | built-in ARM/Thumb address hooks");
#endif
    if(!directory_ok)Lx_(ML_WARNING,"loader","io","Could not open modloader.log; Android logcat remains active");
    read_settings();
    L_("directory: %s | full loader | console=%d | settings=" ML_SETTINGS_FILE " (live console settings)",g_dir,g_console_enabled);
    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&at, 1 << 20);
    int thread_error=pthread_create(&th,&at,worker,NULL);
    pthread_attr_destroy(&at);
    if(thread_error)Lx_(ML_ERROR,"loader","worker","Could not start worker: %s",strerror(thread_error));
}
#endif
