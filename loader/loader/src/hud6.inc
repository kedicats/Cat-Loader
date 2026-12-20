/* Unity 2021 GLES3. Both events execute in order on the render thread.
 * The first borrows the mask attachments until the second event only.
 * No Unity pointers cross threads. No readback or persistent framebuffer. */
#ifdef __ANDROID__
#define H6_GL(X) \
 X(void,GetIntegerv,int,int*) X(void,GetBooleanv,int,unsigned char*) \
 X(void,GetFramebufferAttachmentParameteriv,int,int,int,int*) \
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
        "if(length(r.rgb-m.rgb)>.29)edge=max(edge,.86);"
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
static int h6_texture(int attachment){
    int type=0,id=0;
    h6GetFramebufferAttachmentParameteriv(0x8CA9,attachment,0x8CD0,&type);
    if(type==0x1702)h6GetFramebufferAttachmentParameteriv(0x8CA9,attachment,0x8CD1,&id);
    return id;
}
static void h6_event(int event,void *unused){
    (void)unused;
    static void *context;
    static unsigned program;
    static int mask,depth,viewport[4],failed;
    void *current=h6Context();
    if(!current)return;
    if(context!=current){context=current;program=0;mask=0;failed=0;}
    if(failed)return;
    int fbo=0;
    h6GetIntegerv(0x8CA6,&fbo);
    if(!fbo){mask=0;return;}
    if(event==1){
        mask=h6_texture(0x8CE0);depth=h6_texture(0x8D00);
        h6GetIntegerv(0x0BA2,viewport);
        return;
    }
    int source=mask;mask=0;
    if(event!=2||!source||h6_texture(0x8CE0)==source)return;
    int vp[4];h6GetIntegerv(0x0BA2,vp);
    if(vp[0]||vp[1]||memcmp(vp,viewport,sizeof vp))return;
    if(!program && !(program=h6_program())){failed=1;return;}
    int old,active,tex[2],sampler[2];
    unsigned char write[4],enabled[6];
    const int cap[]={0x0B71,0x0B90,0x0BE2,0x0B44,0x0C11,0x8C89};
    h6GetIntegerv(0x8B8D,&old);h6GetIntegerv(0x84E0,&active);
    h6GetBooleanv(0x0C23,write);
    for(int i=0;i<6;i++){enabled[i]=h6IsEnabled(cap[i]);if(enabled[i])h6Disable(cap[i]);}
    h6ColorMask(1,1,1,1);
    h6UseProgram(program);
    for(int i=0;i<2;i++){
        h6ActiveTexture(0x84C0+i);h6GetIntegerv(0x8069,&tex[i]);h6GetIntegerv(0x8919,&sampler[i]);
        h6BindSampler(i,0);h6BindTexture(0x0DE1,i&&depth?depth:source);
    }
    h6Uniform1i(h6GetUniformLocation(program,"maskTex"),0);
    h6Uniform1i(h6GetUniformLocation(program,"depthTex"),1);
    h6Uniform1i(h6GetUniformLocation(program,"hasDepth"),depth!=0);
    h6DrawArrays(4,0,3);
    for(int i=0;i<2;i++){
        h6ActiveTexture(0x84C0+i);h6BindTexture(0x0DE1,tex[i]);h6BindSampler(i,sampler[i]);
    }
    h6ActiveTexture(active);h6UseProgram(old);
    h6ColorMask(write[0],write[1],write[2],write[3]);
    for(int i=0;i<6;i++)if(enabled[i])h6Enable(cap[i]);
}
#endif
