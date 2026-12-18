#define _GNU_SOURCE
#include "ukmap_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include "third_party/miniz/miniz.h"

static int fail(char *e,size_t n,const char *message){if(n)snprintf(e,n,"%s",message);return 0;}
uint32_t uk_u32(const unsigned char *p){return(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
float uk_f32(const unsigned char *p){uint32_t bits=uk_u32(p);float f;memcpy(&f,&bits,4);return f;}
int uk_mesh_validate(const void *bytes,size_t size,UkMeshView *out,char *error,size_t cap){
    const unsigned char *p=bytes;
    if(!p||size<16||size>UKMAP_MAX_FILE||memcmp(p,"UKM1",4))return fail(error,cap,"bad mesh header/size");
    uint32_t vc=uk_u32(p+4),ic=uk_u32(p+8),sc=uk_u32(p+12);
    if(!vc||vc>1000000||!ic||ic>6000000||ic%3||!sc||sc>256)return fail(error,cap,"mesh count budget");
    uint64_t expected=16ull+8ull*sc+32ull*vc+4ull*ic;
    if(expected!=size)return fail(error,cap,"mesh byte count mismatch");
    uint32_t end=0;
    for(uint32_t i=0;i<sc;i++){
        uint32_t first=uk_u32(p+16+8*i),count=uk_u32(p+20+8*i);
        if(first!=end||count%3||(uint64_t)first+count>ic)return fail(error,cap,"bad submesh span");
        end=first+count;
    }
    if(end!=ic)return fail(error,cap,"incomplete mesh spans");
    const unsigned char *v=p+16+8*sc,*indices=v+32ull*vc;
    for(uint64_t i=0;i<(uint64_t)vc*8;i++){
        float f=uk_f32(v+i*4);
        if(!isfinite(f)||fabsf(f)>1000000.f)return fail(error,cap,"nonfinite/oversized mesh attribute");
    }
    for(uint32_t i=0;i<ic;i++)if(uk_u32(indices+4ull*i)>=vc)return fail(error,cap,"mesh index out of range");
    if(out){out->vertices=vc;out->indices=ic;out->submeshes=sc;out->spans=p+16;out->attributes=v;out->index_data=indices;}
    return 1;
}

/* FIPS 180-4 SHA-256; used for integrity, not as an authenticity signature. */
typedef struct{uint32_t h[8];uint64_t length;unsigned char block[64];size_t used;} Sha;
static uint32_t rr(uint32_t x,unsigned n){return(x>>n)|(x<<(32-n));}
static void sha_block(Sha*s,const unsigned char*b){
    static const uint32_t k[64]={
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64];for(int i=0;i<16;i++)w[i]=(uint32_t)b[i*4]<<24|(uint32_t)b[i*4+1]<<16|(uint32_t)b[i*4+2]<<8|b[i*4+3];
    for(int i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+(rr(x,7)^rr(x,18)^(x>>3))+w[i-7]+(rr(y,17)^rr(y,19)^(y>>10));}
    uint32_t a=s->h[0],c=s->h[2],b0=s->h[1],d=s->h[3],e=s->h[4],f=s->h[5],g=s->h[6],h=s->h[7];
    for(int i=0;i<64;i++){uint32_t t1=h+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^(~e&g))+k[i]+w[i];uint32_t t2=(rr(a,2)^rr(a,13)^rr(a,22))+((a&b0)^(a&c)^(b0&c));h=g;g=f;f=e;e=d+t1;d=c;c=b0;b0=a;a=t1+t2;}
    s->h[0]+=a;s->h[1]+=b0;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void sha_init(Sha*s){memset(s,0,sizeof*s);uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};memcpy(s->h,h,sizeof h);}
static void sha_update(Sha*s,const void*data,size_t n){const unsigned char*p=data;s->length+=(uint64_t)n;while(n){size_t k=64-s->used;if(k>n)k=n;memcpy(s->block+s->used,p,k);s->used+=k;p+=k;n-=k;if(s->used==64){sha_block(s,s->block);s->used=0;}}}
static void sha_end(Sha*s,char hex[65]){uint64_t bits=s->length*8;unsigned char tail[128]={0x80};size_t pad=s->used<56?56-s->used:120-s->used;for(int i=0;i<8;i++)tail[pad+i]=(unsigned char)(bits>>(56-8*i));sha_update(s,tail,pad+8);for(int i=0;i<8;i++)snprintf(hex+i*8,9,"%08x",s->h[i]);hex[64]=0;}
void uk_sha256(const void*data,size_t n,char hex[65]){Sha s;sha_init(&s);sha_update(&s,data,n);sha_end(&s,hex);}
int uk_sha256_file(const char*path,char hex[65],char*error,size_t cap){
    FILE*f=fopen(path,"rb");if(!f)return fail(error,cap,"cannot open file for SHA256");
    Sha s;sha_init(&s);unsigned char b[16384];size_t n;while((n=fread(b,1,sizeof b,f)))sha_update(&s,b,n);
    int ok=!ferror(f);fclose(f);if(!ok)return fail(error,cap,"SHA256 read failed");sha_end(&s,hex);return 1;
}
int uk_safe_path(const char*name,int directory){
    if(!name||!name[0]||strlen(name)>220||name[0]=='/')return 0;
    const char*part=name;
    for(const char*p=name;;p++){
        unsigned char c=(unsigned char)*p;
        if(c=='/'||!c){size_t n=(size_t)(p-part);if(!n){if(!c&&directory&&p>name&&p[-1]=='/')return 1;return 0;}
            if((n==1&&part[0]=='.')||(n==2&&part[0]=='.'&&part[1]=='.'))return 0;
            part=p+1;if(!c)break;
        }else if(c<=32||c>=127||c=='\\'||c==':')return 0;
    }return 1;
}
static int mkdir_chain(const char*root,const char*relative){
    char path[1400];int n=snprintf(path,sizeof path,"%s/%s",root,relative);if(n<0||(size_t)n>=sizeof path)return 0;
    for(char*p=path+strlen(root)+1;*p;p++)if(*p=='/'){*p=0;struct stat st;if(lstat(path,&st)==0){if(!S_ISDIR(st.st_mode))return 0;}else if(mkdir(path,0700)!=0)return 0;*p='/';}
    return 1;
}
static void remove_tree(const char*root){
    DIR*d=opendir(root);if(!d)return;struct dirent*ent;char path[1600];
    while((ent=readdir(d)))if(strcmp(ent->d_name,".")&&strcmp(ent->d_name,"..")){
        if(snprintf(path,sizeof path,"%s/%s",root,ent->d_name)>=(int)sizeof path)continue;
        struct stat st;if(lstat(path,&st)==0&&S_ISDIR(st.st_mode))remove_tree(path);else unlink(path);
    }
    closedir(d);rmdir(root);
}
int uk_import_archive(const char*archive,const char*maps_root,char*destination,size_t destcap,char*error,size_t cap){
    mz_zip_archive zip;memset(&zip,0,sizeof zip);char hash[65];
    struct stat ast;if(stat(archive,&ast)||ast.st_size<=0||(uint64_t)ast.st_size>UKMAP_MAX_TOTAL)return fail(error,cap,"archive byte budget");
    if(!uk_sha256_file(archive,hash,error,cap))return 0;
    char final[1400],stage[1400];snprintf(final,sizeof final,"%s/import_%.24s",maps_root,hash);
    snprintf(stage,sizeof stage,"%s/.import_%.24s_%ld",maps_root,hash,(long)getpid());
    struct stat st;
    if(lstat(final,&st)==0){if(!S_ISDIR(st.st_mode))return fail(error,cap,"cache destination is not a directory");snprintf(destination,destcap,"import_%.24s",hash);return 1;}
    if(!mz_zip_reader_init_file(&zip,archive,0))return fail(error,cap,"invalid ZIP central directory");
    uint32_t count=mz_zip_reader_get_num_files(&zip);uint64_t total=0;int manifest=0,scene=0,ok=0;
    char **names=calloc(count?count:1,sizeof(char*));
    if(!names||count>8192){fail(error,cap,"ZIP entry budget/allocation");goto done;}
    for(uint32_t i=0;i<count;i++){
        mz_zip_archive_file_stat z;
        if(!mz_zip_reader_file_stat(&zip,i,&z)||!uk_safe_path(z.m_filename,z.m_is_directory)) {fail(error,cap,"unsafe ZIP path");goto done;}
        if(z.m_is_directory)continue;
        unsigned mode=(z.m_external_attr>>16)&0170000;
        if((z.m_bit_flag&1)||!z.m_is_supported||(mode&&mode!=0100000)||z.m_uncomp_size>UKMAP_MAX_FILE){fail(error,cap,"unsupported ZIP entry/size");goto done;}
        const char*ext=strrchr(z.m_filename,'.');
        if(!ext||(strcmp(ext,".json")&&strcmp(ext,".ukmesh")&&strcmp(ext,".png")&&strcmp(ext,".jpg")&&strcmp(ext,".jpeg")&&strcmp(ext,".ogg")&&strcmp(ext,".wav")&&strcmp(ext,".pcm"))){fail(error,cap,"map contains non-data file");goto done;}
        total+=z.m_uncomp_size;if(total>UKMAP_MAX_TOTAL){fail(error,cap,"expanded ZIP budget");goto done;}
        for(uint32_t j=0;j<i;j++)if(names[j]&&!strcmp(names[j],z.m_filename)){fail(error,cap,"duplicate ZIP entry");goto done;}
        names[i]=strdup(z.m_filename);if(!names[i]){fail(error,cap,"ZIP allocation");goto done;}
        manifest+=!strcmp(z.m_filename,"manifest.json");scene+=!strcmp(z.m_filename,"scene.json");
    }
    if(manifest!=1||scene!=1){fail(error,cap,"map manifest/scene missing");goto done;}
    if(mkdir(stage,0700)!=0){fail(error,cap,"cannot create import staging directory");goto done;}
    for(uint32_t i=0;i<count;i++)if(names[i]){
        if(!mkdir_chain(stage,names[i])){fail(error,cap,"cannot create package subdirectory");goto cleanup;}
        size_t n=0;void*data=mz_zip_reader_extract_to_heap(&zip,i,&n,0);if(!data){fail(error,cap,"ZIP decompression/CRC failed");goto cleanup;}
        char target[1700];snprintf(target,sizeof target,"%s/%s",stage,names[i]);
        int fd=open(target,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
        if(fd<0){mz_free(data);fail(error,cap,"cannot create extracted file");goto cleanup;}
        size_t written=0;while(written<n){ssize_t w=write(fd,(char*)data+written,n-written);if(w<=0)break;written+=(size_t)w;}
        int closed=close(fd);mz_free(data);if(written!=n||closed){fail(error,cap,"incomplete extracted write");goto cleanup;}
    }
    if(rename(stage,final)){fail(error,cap,"cannot commit imported map");goto cleanup;}
    snprintf(destination,destcap,"import_%.24s",hash);ok=1;goto done;
cleanup:remove_tree(stage);
done:
    if(names){for(uint32_t i=0;i<count;i++)free(names[i]);free(names);}mz_zip_reader_end(&zip);return ok;
}
