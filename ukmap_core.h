#ifndef UKMAP_CORE_H
#define UKMAP_CORE_H
#include <stddef.h>
#include <stdint.h>
#define UKMAP_MAX_FILE (64u*1024u*1024u)
#define UKMAP_MAX_TOTAL (256u*1024u*1024u)
typedef struct {
    uint32_t vertices,indices,submeshes;
    const unsigned char *spans,*attributes,*index_data;
} UkMeshView;
uint32_t uk_u32(const unsigned char *p);
float uk_f32(const unsigned char *p);
int uk_mesh_validate(const void *bytes,size_t size,UkMeshView *view,char *error,size_t cap);
void uk_sha256(const void *bytes,size_t size,char hex[65]);
int uk_sha256_file(const char *path,char hex[65],char *error,size_t cap);
int uk_safe_path(const char *name,int directory);
int uk_import_archive(const char *archive,const char *maps_root,char *destination,size_t destcap,char *error,size_t cap);
#endif
