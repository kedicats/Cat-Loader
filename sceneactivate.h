/* Call-only adapter shared with the ARM64 engine instruction regression. */
#ifndef ML_SCENE_ACTIVATE_H
#define ML_SCENE_ACTIVATE_H
#include <stdint.h>
#include <stddef.h>
typedef struct {
    void *(*manager)(void);void *(*lookup)(void*,int32_t);
    uint8_t (*activate)(void*,void*);void *vtable;
    uintptr_t vtable_low,vtable_high;
} MgNativeScene;
static int mg_native_ready(const MgNativeScene*b,void **manager){
    if(!b->manager||!b->lookup||!b->activate||!b->vtable)return 0;
    void *m=b->manager();if(!m)return 0;
    void **v=NULL;__builtin_memcpy(&v,m,sizeof v);
    uintptr_t at=(uintptr_t)v;
    if(at<b->vtable_low||at>b->vtable_high||b->vtable_high-at<3*sizeof(void*)||v[2]!=(void*)b->lookup)return 0;
    if(manager)*manager=m;
    return 1;
}
static int mg_native_activate(const MgNativeScene*b,int32_t handle){
    void *m=NULL;if(!mg_native_ready(b,&m))return 0;
    void *scene=b->lookup(m,handle);return scene?b->activate(m,scene)!=0:0;
}
#endif
