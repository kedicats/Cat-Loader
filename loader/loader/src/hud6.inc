/* 6B GLES3: sample the actual HUD camera output at AfterEverything.
 * Keep the copy on the GPU. No managed pointers cross threads. */
#ifdef __ANDROID__
#define H6_GL(X) \
 X(void,GetIntegerv,int,int*) X(void,GetBooleanv,int,unsigned char*) \
 X(void,GenTextures,int,unsigned*) X(void,DeleteTextures,int,const unsigned*) \
 X(void,TexStorage2D,unsigned,int,unsigned,int,int) X(void,TexParameteri,unsigned,unsigned,int) \
 X(void,GenFramebuffers,int,unsigned*) X(void,DeleteFramebuffers,int,const unsigned*) \
 X(void,BindFramebuffer,unsigned,unsigned) X(unsigned,CheckFramebufferStatus,unsigned) \
 X(void,FramebufferTexture2D,unsigned,unsigned,unsigned,unsigned,int) \
 X(void,BlitFramebuffer,int,int,int,int,int,int,int,int,unsigned,unsigned) \
 X(unsigned,CreateShader,unsigned) X(void,ShaderSource,unsigned,int,const char**,const int*) \
 X(void,CompileShader,unsigned) X(void,GetShaderiv,unsigned,int,int*) X(void,DeleteShader,unsigned) \
 X(unsigned,CreateProgram,void) X(void,AttachShader,unsigned,unsigned) X(void,LinkProgram,unsigned) \
 X(void,GetProgramiv,unsigned,int,int*) X(void,DeleteProgram,unsigned) X(void,UseProgram,unsigned) \
 X(int,GetUniformLocation,unsigned,const char*) X(void,Uniform1i,int,int) \
 X(void,ActiveTexture,unsigned) X(void,BindTexture,unsigned,unsigned) X(void,BindSampler,unsigned,unsigned) \
 X(unsigned char,IsEnabled,unsigned) X(void,Disable,unsigned) X(void,Enable,unsigned) \
 X(void,ColorMask,unsigned char,unsigned char,unsigned char,unsigned char) X(void,DrawArrays,unsigned,int,int)
#define H6_DECLARE(ret,n,...) static ret (*h6##n)(__VA_ARGS__);
H6_GL(H6_DECLARE)
#undef H6_DECLARE
static void *(*h6Context)(void);
static int h6_init(void) {
    static int ready;
    if(ready)return ready>0;
    ready=-1;
    void *lib=dlopen("libGLESv3.so",RTLD_NOW|RTLD_LOCAL);
    void *egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
    if(!lib||!egl||!(h6Context=dlsym(egl,"eglGetCurrentContext")))return 0;
#define H6_LOAD(ret,n,...) if(!(h6##n=dlsym(lib,"gl"#n)))return 0;
    H6_GL(H6_LOAD)
#undef H6_LOAD
    return (ready=1);
}
#undef H6_GL
static unsigned h6_program(void) {
    const char *src[]={
        "#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}",
        "#version 300 es\nprecision highp float;precision highp int;"
        "uniform highp sampler2D maskTex,depthTex;uniform bool hasDepth;out vec4 color;"
        "void main(){ivec2 p=ivec2(gl_FragCoord.xy),lim=textureSize(maskTex,0)-1;"
        "vec4 m=texelFetch(maskTex,p,0);if(m.a<.1)discard;"
        "float z=hasDepth?texelFetch(depthTex,p,0).r:0.;float edge=0.;"
        "for(int i=0;i<2;i++){ivec2 d=ivec2(i,1-i),a=max(p-d,ivec2(0)),b=min(p+d,lim);"
        "vec4 l=texelFetch(maskTex,a,0),r=texelFetch(maskTex,b,0);"
        "if(min(l.a,r.a)<.1)edge=1.;"
        "if(!hasDepth && length(r.rgb-m.rgb)>.45)edge=max(edge,.7);"
        "if(hasDepth){float u=texelFetch(depthTex,a,0).r,v=texelFetch(depthTex,b,0).r;"
        "float bend=abs(u+v-2.*z)/max(.0002,min(z,1.-z));"
        "edge=max(edge,smoothstep(.003,.025,bend));}}"
        "if(edge<.25)discard;color=vec4(vec3(.6+.4*edge),1.);}"};
    unsigned program=h6CreateProgram();
    if(!program)return 0;
    int ok=0;
    for(int i=0;i<2;i++){
        unsigned sh=h6CreateShader(i?0x8B30:0x8B31);
        if(!sh)goto fail;
        h6ShaderSource(sh,1,&src[i],NULL);h6CompileShader(sh);
        h6GetShaderiv(sh,0x8B81,&ok);
        if(ok)h6AttachShader(program,sh);
        h6DeleteShader(sh);
        if(!ok)goto fail;
    }
    h6LinkProgram(program);h6GetProgramiv(program,0x8B82,&ok);
    if(ok)return program;
fail:
    h6DeleteProgram(program);return 0;
}
static int h6_status;
#define H6_STATUS(n) __atomic_store_n(&h6_status,n,__ATOMIC_RELAXED)
static void h6_event(int event,void *unused){
    (void)unused;
    static void *context;
    static unsigned program,copy,images[2];
    static int maskLoc,depthLoc,hasLoc;
    static int size,format,failed;
    void *current=h6Context();
    if(!current){H6_STATUS(-1);return;}
    if(context!=current){context=current;program=copy=0;size=failed=0;}
    // Unity dispatches event zero on the graphics thread when the mod
    // unloads or its HUD camera is replaced, not on short weapon swaps.
    if(event==0){
        if(copy){h6DeleteFramebuffers(1,&copy);h6DeleteTextures(2,images);}
        if(program)h6DeleteProgram(program);
        program=copy=0;size=failed=0;H6_STATUS(0);
        return;
    }
    if(failed)return;
    int fbo=0,read=0,vp[4],bits=0,stencil=0;
    h6GetIntegerv(0x8CA6,&fbo);
    if(!fbo){H6_STATUS(-2);return;}
    int w=event>>16,h=event&65535;
    if(w<=0||h<=0||w>8192||h>8192)return;
    h6GetIntegerv(0x0BA2,vp);
    if(vp[0]||vp[1]||vp[2]!=w||vp[3]!=h){H6_STATUS(-3);return;}
    if(!program){
        program=h6_program();
        if(!program){failed=1;H6_STATUS(-4);return;}
        maskLoc=h6GetUniformLocation(program,"maskTex");
        depthLoc=h6GetUniformLocation(program,"depthTex");
        hasLoc=h6GetUniformLocation(program,"hasDepth");
    }
    h6GetIntegerv(0x8CAA,&read);
    h6GetIntegerv(0x0D56,&bits);h6GetIntegerv(0x0D57,&stencil);
    // Match the source depth format exactly, including packed stencil.
    int depth=bits==24?(stencil?0x88F0:0x81A6):bits==16?0x81A5:
              bits==32?(stencil?0x8CAD:0x8CAC):0;
    int old,active,tex[2],sampler[2];
    unsigned char write[4],enabled[6];
    const int cap[]={0x0B71,0x0B90,0x0BE2,0x0B44,0x0C11,0x8C89};
    h6GetIntegerv(0x8B8D,&old);h6GetIntegerv(0x84E0,&active);
    h6GetBooleanv(0x0C23,write);
    for(int i=0;i<6;i++){enabled[i]=h6IsEnabled(cap[i]);if(enabled[i])h6Disable(cap[i]);}

    for(int i=0;i<2;i++){
        h6ActiveTexture(0x84C0+i);h6GetIntegerv(0x8069,&tex[i]);h6GetIntegerv(0x8919,&sampler[i]);
        h6BindSampler(i,0);
    }
    // Resolve multisampling and renderbuffer-backed depth with a single blit.
    if(size!=event||format!=depth){
        if(copy){h6DeleteFramebuffers(1,&copy);h6DeleteTextures(2,images);}
        h6GenFramebuffers(1,&copy);h6GenTextures(2,images);
        h6BindFramebuffer(0x8CA9,copy);
        for(int i=0;i<(depth?2:1);i++){
            h6BindTexture(0x0DE1,images[i]);
            h6TexStorage2D(0x0DE1,1,i?depth:0x8058,w,h);
            h6TexParameteri(0x0DE1,0x2801,0x2600);h6TexParameteri(0x0DE1,0x2800,0x2600);
            h6FramebufferTexture2D(0x8CA9,i?0x8D00:0x8CE0,0x0DE1,images[i],0);
        }
        size=event;format=depth;
    }else h6BindFramebuffer(0x8CA9,copy);
    if(!copy||h6CheckFramebufferStatus(0x8CA9)!=0x8CD5){
        H6_STATUS(-5);h6BindFramebuffer(0x8CA9,fbo);goto restore;
    }
    h6BindFramebuffer(0x8CA8,fbo);
    h6BlitFramebuffer(0,0,w,h,0,0,w,h,0x4000|(depth?0x0100:0),0x2600);
    h6BindFramebuffer(0x8CA8,read);h6BindFramebuffer(0x8CA9,fbo);
    h6ColorMask(1,1,1,1);h6UseProgram(program);
    h6BindTexture(0x0DE1,images[depth?1:0]);
    h6ActiveTexture(0x84C0);h6BindTexture(0x0DE1,images[0]);
    h6Uniform1i(maskLoc,0);
    h6Uniform1i(depthLoc,1);
    h6Uniform1i(hasLoc,depth!=0);
    h6DrawArrays(4,0,3);
    H6_STATUS(depth?2:1);
restore:
    for(int i=0;i<2;i++){
        h6ActiveTexture(0x84C0+i);h6BindTexture(0x0DE1,tex[i]);h6BindSampler(i,sampler[i]);
    }
    h6ActiveTexture(active);h6UseProgram(old);
    h6ColorMask(write[0],write[1],write[2],write[3]);
    for(int i=0;i<6;i++)if(enabled[i])h6Enable(cap[i]);
}
#endif
