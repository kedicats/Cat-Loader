/* Profile validation uses a separately supplied, unmodified 8c2 libunity.so. */
#define ML_LOOKUP_TEST_EMBED 1
#include "lookup_cache_test.c"
static void verify_image(const char *path){
    FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);assert(size>64&&size<64*1024*1024);
    unsigned char *raw=malloc((size_t)size);assert(raw&&fread(raw,1,size,f)==(size_t)size);fclose(f);
    Elf64_Ehdr *eh=(void*)raw;assert(eh->e_phoff+eh->e_phnum*sizeof(Elf64_Phdr)<(size_t)size);Elf64_Phdr *ph=(void*)(raw+eh->e_phoff);size_t total=0;
    for(int i=0;i<eh->e_phnum;i++)if(ph[i].p_type==PT_LOAD){assert(ph[i].p_offset+ph[i].p_filesz<=(size_t)size);size_t end=ph[i].p_vaddr+ph[i].p_memsz;assert(end<64*1024*1024);if(end>total)total=end;}
    unsigned char *image=calloc(total,1);assert(image);
    for(int i=0;i<eh->e_phnum;i++)if(ph[i].p_type==PT_LOAD)memcpy(image+ph[i].p_vaddr,raw+ph[i].p_offset,ph[i].p_filesz);
    Elf64_Ehdr *mapped=(void*)image;Elf64_Phdr *mp=(void*)(image+mapped->e_phoff);MgNativeScene out;
    EXPECT(mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));
    EXPECT((uintptr_t)out.manager==(uintptr_t)image+0x5e2bac);EXPECT((uintptr_t)out.activate==(uintptr_t)image+0x5e3ce8);
    image[0x5e3ce8]^=1;EXPECT(!mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));image[0x5e3ce8]^=1;
    unsigned char id[]={0x2a,0x6a,0xa8,0xca,0x1a,0x4d,0xd3,0x0f};unsigned char *found=NULL;
    for(size_t i=0;i+sizeof id<=total;i++)if(!memcmp(image+i,id,sizeof id)){found=image+i;break;}
    assert(found);
    *found^=1;EXPECT(!mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));*found^=1;
    for(int i=0;i<mapped->e_phnum;i++)if(mp[i].p_type==PT_LOAD&&(mp[i].p_flags&PF_X)){
        uint32_t flags=mp[i].p_flags;mp[i].p_flags&=~PF_X;EXPECT(!mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));mp[i].p_flags=flags;
    }
    mapped->e_machine=EM_X86_64;EXPECT(!mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));mapped->e_machine=EM_AARCH64;
    EXPECT(mg_native_profile((uintptr_t)image,mp,mapped->e_phnum,&out));free(image);free(raw);
    puts("PASS actual 8c2 ELF profile, build-ID/code tamper rejection, architecture and RX range checks");
}
int main(int argc,char**argv){
    unsigned char bytes[128]={0};Elf64_Phdr ph={.p_type=PT_LOAD,.p_flags=PF_R,.p_memsz=sizeof bytes};MgNativeScene out;
    EXPECT(!mg_native_profile((uintptr_t)bytes,&ph,1,&out));EXPECT(!mg_native_profile(0,&ph,1,&out));
    EXPECT(!mg_native_range(UINTPTR_MAX-4,&ph,1,2,9,PF_R));EXPECT(!mg_native_profile((uintptr_t)bytes,&ph,129,&out));
    if(argc>1)verify_image(argv[1]);
    if(failures)return 1;
    puts("PASS invalid/truncated/overflowing native profiles are rejected without engine calls");return 0;
}
