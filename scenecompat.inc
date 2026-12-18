/* Stripped 8c2 SceneManager binding. Calls the engine's existing setter, never
 * writes scene state. GNU build ID + complete function hashes + RX ranges
 * must all match. Other players retain managed/registered-icall paths. */
#include "sceneactivate.h"
static MgNativeScene g_native_scene;
static char g_native_scene_id[129];
static int mg_native_range(uintptr_t base,const ElfW(Phdr)*p,size_t count,uintptr_t rva,size_t length,unsigned flags){
    if(!length||rva>UINTPTR_MAX-base||length>UINTPTR_MAX-base-rva)return 0;
    for(size_t i=0;i<count;i++)if(p[i].p_type==PT_LOAD&&(p[i].p_flags&flags)==flags&&
        rva>=p[i].p_vaddr&&rva-p[i].p_vaddr<=p[i].p_memsz&&length<=p[i].p_memsz-(rva-p[i].p_vaddr))return 1;
    return 0;
}
static int mg_native_id(uintptr_t base,const ElfW(Phdr)*p,size_t count,char id[129]){
    id[0]=0;if(count>128)return 0;
    for(size_t i=0;i<count;i++)if(p[i].p_type==PT_NOTE&&p[i].p_memsz<=1048576&&
        mg_native_range(base,p,count,p[i].p_vaddr,p[i].p_memsz,PF_R)){
        const unsigned char *n=(void*)(base+p[i].p_vaddr);size_t at=0,length=p[i].p_memsz;
        while(length-at>=sizeof(ElfW(Nhdr))){
            ElfW(Nhdr) h;memcpy(&h,n+at,sizeof h);at+=sizeof h;
            size_t names=((size_t)h.n_namesz+3)&~(size_t)3,desc=((size_t)h.n_descsz+3)&~(size_t)3;
            if(names>length-at||desc>length-at-names)break;
            if(h.n_type==NT_GNU_BUILD_ID&&h.n_namesz==4&&!memcmp(n+at,"GNU\0",4)&&h.n_descsz>0&&h.n_descsz<=64){
                for(size_t j=0;j<h.n_descsz;j++)snprintf(id+2*j,3,"%02x",n[at+names+j]);
                return 1;
            }at+=names+desc;
        }
    }
    return 0;
}
static int mg_native_profile(uintptr_t base,const ElfW(Phdr)*p,size_t count,MgNativeScene*out){
#ifdef __arm__
    const unsigned elf_class=ELFCLASS32,machine=EM_ARM;
    const uintptr_t entry_mode=1,vtable=0xe6739c;
    const char *build="cd5f23ac4f29bcfe";
    static const struct{uintptr_t rva;size_t length;const char*hash;}code[]={
        {0x306f34,12,"f555ea78bce8dfeceebdc41d9003126f3af1011d6108506979bb53b71e6be07b"},
        {0x308122,70,"fbe1891d120c8ba7c868dd38eda552b1e820719eb50dcd19b278dea6ad92e1a8"},
        {0x307b76,58,"b46172b74dd2657b82932676ba54f371760f1e7ae5c2045216684d265c111433"}};
#else
    const unsigned elf_class=ELFCLASS64,machine=EM_AARCH64;
    const uintptr_t entry_mode=0,vtable=0x1332de0;
    const char *build="2a6aa8ca1a4dd30f";
    static const struct{uintptr_t rva;size_t length;const char*hash;}code[]={
        {0x5e2bac,12,"ab3a922185269459ef669a12ce59be34ba2f0623f65bb071b230b12bb6aed5be"},
        {0x5e45d8,96,"9a68b6d6ba9e5ed41c64014129f2fe853676ef357e897ab5335a76b0c8ce9e9c"},
        {0x5e3ce8,112,"936ce40edbf0d52b982ee314147eb79f306980d496ddfa3b257a5650231d9364"}};
#endif
    memset(out,0,sizeof*out);char id[129];
    if(!base||count>128||!mg_native_range(base,p,count,0,sizeof(ElfW(Ehdr)),PF_R))return 0;
    const ElfW(Ehdr)*eh=(void*)base;
    if(memcmp(eh->e_ident,ELFMAG,SELFMAG)||eh->e_ident[EI_CLASS]!=elf_class||
        eh->e_ident[EI_DATA]!=ELFDATA2LSB||eh->e_machine!=machine||eh->e_type!=ET_DYN||
        !mg_native_id(base,p,count,id)||strcmp(id,build))return 0;
    for(size_t i=0;i<sizeof code/sizeof code[0];i++){
        char hash[65];if(!mg_native_range(base,p,count,code[i].rva,code[i].length,PF_R|PF_X))return 0;
        uk_sha256((void*)(base+code[i].rva),code[i].length,hash);if(strcmp(hash,code[i].hash))return 0;
    }
    if(!mg_native_range(base,p,count,vtable,3*sizeof(void*),PF_R))return 0;
    out->manager=(void*(*)(void))((base+code[0].rva)|entry_mode);out->lookup=(void*(*)(void*,int32_t))((base+code[1].rva)|entry_mode);
    out->activate=(uint8_t(*)(void*,void*))((base+code[2].rva)|entry_mode);out->vtable=(void*)(base+vtable);
    for(size_t i=0;i<count;i++)if(p[i].p_type==PT_LOAD&&vtable>=p[i].p_vaddr&&vtable-p[i].p_vaddr<p[i].p_memsz){
        if(p[i].p_vaddr>UINTPTR_MAX-base||p[i].p_memsz>UINTPTR_MAX-base-p[i].p_vaddr){memset(out,0,sizeof*out);return 0;}
        out->vtable_low=base+p[i].p_vaddr;out->vtable_high=out->vtable_low+p[i].p_memsz;
    }
    return 1;
}
static int mg_native_module(struct dl_phdr_info*info,size_t size,void*opaque){
    (void)size;(void)opaque;const char*n=info->dlpi_name;size_t len=n?strlen(n):0;
    if(len<11||strcmp(n+len-11,"libunity.so"))return 0;
    mg_native_id(info->dlpi_addr,info->dlpi_phdr,info->dlpi_phnum,g_native_scene_id);
    MgNativeScene found;
    if(!mg_native_profile(info->dlpi_addr,info->dlpi_phdr,info->dlpi_phnum,&found)||!mg_native_ready(&found,NULL))return 0;
    g_native_scene=found;return 1;
}
static void mg_native_bind(void){
    if(mg_native_ready(&g_native_scene,NULL))return;
    memset(&g_native_scene,0,sizeof g_native_scene);
#if defined(__aarch64__) || defined(__arm__)
    dl_iterate_phdr(mg_native_module,NULL);
#endif
}
