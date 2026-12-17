/* Additive APIs for safe visual skeletons and runtime contracts.
 * Existing reflection/invocation APIs and the compatible API version stay intact.
 * No game offsets, network state, gameplay controllers or shared assets live here.
 */
static int online_cls_eq(lua_State *L) {
    LCls *a=luaL_testudata(L,1,MT_CLS),*b=luaL_testudata(L,2,MT_CLS);
    lua_pushboolean(L,a&&b&&a->klass==b->klass);return 1;
}

/* A typed reference array remains a managed object, so setters such as bones
 * and sharedMaterials can consume it without a lossy Lua-table conversion. */
static int l_online_array(lua_State *L) {
    LCls *element=luaL_checkudata(L,1,MT_CLS);luaL_checktype(L,2,LUA_TTABLE);
    size_t n=lua_rawlen(L,2),count=0;
#ifdef ML_RENDER_HUD
    int stride=0,scalar=0;
#endif
    if(n&&A.class_is_valuetype(element->klass)){
#ifdef ML_RENDER_HUD
        void *k=element->klass;
        uint32_t align=0;
        stride=A.class_value_size(k,&align);
        scalar=render_class(k,"System","Single")||render_class(k,"System","Int32");
        /* Only blittable types with known layouts, never a struct with GC references. */
        int allowed=scalar||render_class(k,"UnityEngine","Color")||render_class(k,"UnityEngine","Vector4")||
            render_class(k,"UnityEngine.Rendering","RenderTargetIdentifier");
        if(!allowed||stride<1||stride>64||(scalar&&stride!=4))return luaL_error(L,"array: unsupported value type");
#else
        return luaL_error(L,"array: nonempty value arrays require a specialized converter");
#endif
    }
    if(n>65536)return luaL_error(L,"array: too many elements");
    lua_pushnil(L);
    while(lua_next(L,2)) {
        if(!lua_isinteger(L,-2)||lua_tointeger(L,-2)<1||(size_t)lua_tointeger(L,-2)>n)
            return luaL_error(L,"array: dense numeric keys required");
        count++;lua_pop(L,1);
    }
    if(count!=n)return luaL_error(L,"array: holes are not allowed");
    void *array=A.array_new(element->klass,n);
    if(!array)return luaL_error(L,"array: allocation failed");
    push_obj(L,array); /* root before allocating/string conversion or errors */
    void **data=(void **)((char *)array+A.array_object_header_size());
    for(size_t i=0;i<n;i++) {
        lua_geti(L,2,(lua_Integer)i+1);
#ifdef ML_RENDER_HUD
        if(stride){
            _Alignas(8) unsigned char storage[64];
            if(scalar){
                if(render_class(element->klass,"System","Single")){float v=(float)luaL_checknumber(L,-1);memcpy(storage,&v,4);}
                else {int32_t v=(int32_t)luaL_checkinteger(L,-1);memcpy(storage,&v,4);}
            }else to_raw(L,-1,A.class_get_type(element->klass),storage);
            memcpy((char*)data+i*stride,storage,(size_t)stride);
            lua_pop(L,1);continue;
        }
#endif
        void *value=ref_from_lua(L,-1);
        if(!value||!managed_assignable(element->klass,A.object_get_class(value)))
            return luaL_error(L,"array: incompatible element %d",(int)i+1);
        A.gc_wbarrier_set_field(array,&data[i],value);lua_pop(L,1);
    }
    return 1;
}

static int l_online_class_of(lua_State *L) {
    LObj *object=luaL_checkudata(L,1,MT_OBJ);
    push_cls(L,A.object_get_class(object->obj));return 1;
}

static int l_online_method_info(lua_State *L) {
    LCls *c=luaL_checkudata(L,1,MT_CLS);const char *name=luaL_checkstring(L,2);
    int argc=(int)luaL_optinteger(L,3,-1),count=0;lua_newtable(L);
    for(void *k=c->klass;k&&count<512;k=A.class_get_parent(k)) {
        void *iterator=NULL,*method;
        while((method=A.class_get_methods(k,&iterator))&&count<512) {
            const char *mn=A.method_get_name(method);int pc=(int)A.method_get_param_count(method);
            if(!mn||(strcmp(name,"*")&&strcmp(mn,name))||(argc>=0&&argc!=pc)||A.method_is_generic(method))continue;
            lua_createtable(L,0,5);
            lua_pushstring(L,mn);lua_setfield(L,-2,"name");
            lua_pushinteger(L,pc);lua_setfield(L,-2,"argc");
            lua_pushboolean(L,*(void **)method!=NULL);lua_setfield(L,-2,"compiled");
            lua_pushboolean(L,A.type_get_type(A.method_get_return_type(method))==T_VOID);lua_setfield(L,-2,"void");
            uint32_t iflags=0;
            lua_pushboolean(L,(A.method_get_flags(method,&iflags)&0x10)!=0);lua_setfield(L,-2,"static");
            char signature[800];hk_sig(method,signature,sizeof signature);
            lua_pushstring(L,signature);lua_setfield(L,-2,"signature");
            lua_rawseti(L,-2,++count);
        }
        if(count)break; /* match the normal bridge's derived-before-base resolution */
    }
    return 1;
}

static double online_hue(double r,double g,double b,double max,double delta) {
    if(delta<1e-9)return 0;
    double hue=(max==r?(g-b)/delta:(max==g?2+(b-r)/delta:4+(r-g)/delta))*60;
    return hue<0?hue+360:hue;
}
static void online_rgb(double hue,double saturation,double value,uint8_t *pixel) {
    double c=value*saturation,h=hue/60,x=c*(1-fabs(fmod(h,2)-1)),m=value-c;
    double r=0,g=0,b=0;
    if(h<1){r=c;g=x;}else if(h<2){r=x;g=c;}else if(h<3){g=c;b=x;}
    else if(h<4){g=x;b=c;}else if(h<5){r=x;b=c;}else{r=c;b=x;}
    pixel[0]=(uint8_t)floor((r+m)*255+.5);
    pixel[1]=(uint8_t)floor((g+m)*255+.5);
    pixel[2]=(uint8_t)floor((b+m)*255+.5);
}

/* Copy Color32[] and remap ONLY blue armor. Preserve alpha, yellow lenses,
 * desaturated metal and each selected pixel's original brightness/saturation. */
static int l_online_recolor_pixels(lua_State *L) {
    LObj *source=luaL_checkudata(L,1,MT_OBJ);
    void *element=A.class_get_element_class(A.object_get_class(source->obj));uint32_t alignment=0;
    if(!element||!A.class_is_valuetype(element)||A.class_value_size(element,&alignment)!=4||
       strcmp(A.class_get_name(element),"Color32")||strcmp(A.class_get_namespace(element),"UnityEngine"))
        return luaL_error(L,"recolor_pixels: UnityEngine.Color32[] required");
    double r=luaL_checknumber(L,2),g=luaL_checknumber(L,3),b=luaL_checknumber(L,4);
    if(!isfinite(r)||!isfinite(g)||!isfinite(b)||r<0||g<0||b<0||r>1||g>1||b>1)
        return luaL_error(L,"recolor_pixels: finite RGB values in 0..1 required");
    uint32_t n=A.array_length(source->obj);
    if(n>4194304)return luaL_error(L,"recolor_pixels: texture exceeds pixel budget");
    void *copy=A.array_new(element,n);if(!copy)return luaL_error(L,"recolor_pixels: allocation failed");
    push_obj(L,copy);
    uint8_t *pixels=(uint8_t *)copy+A.array_object_header_size();
    memcpy(pixels,(char *)source->obj+A.array_object_header_size(),(size_t)n*4);
    double max=fmax(r,fmax(g,b)),min=fmin(r,fmin(g,b)),hue=online_hue(r,g,b,max,max-min);
    for(uint32_t i=0;i<n;i++) {
        uint8_t *p=pixels+4*i;double pr=p[0]/255.,pg=p[1]/255.,pb=p[2]/255.;
        double value=fmax(pr,fmax(pg,pb)),low=fmin(pr,fmin(pg,pb)),delta=value-low;
        double saturation=value>0?delta/value:0;
        double original_hue=online_hue(pr,pg,pb,value,delta);
        if(saturation>=.20&&original_hue>=195&&original_hue<=265&&pb>pr*1.10)
            online_rgb(hue,saturation,value,p);
    }
    return 1;
}

static char online_game_build_id[129];
static int online_elf_id(struct dl_phdr_info *info,size_t size,void *unused) {
    (void)size;(void)unused;
    if(!info->dlpi_name||!strstr(info->dlpi_name,"libil2cpp.so"))return 0;
    for(int i=0;i<info->dlpi_phnum;i++) {
        const ElfW(Phdr) *ph=&info->dlpi_phdr[i];if(ph->p_type!=PT_NOTE)continue;
        const unsigned char *notes=(void *)(info->dlpi_addr+ph->p_vaddr);
        size_t at=0,length=(size_t)ph->p_memsz;
        while(at+sizeof(ElfW(Nhdr))<=length) {
            ElfW(Nhdr) note;memcpy(&note,notes+at,sizeof note);at+=sizeof note;
            size_t names=((size_t)note.n_namesz+3)&~(size_t)3;
            size_t desc=((size_t)note.n_descsz+3)&~(size_t)3;
            if(names>length-at||desc>length-at-names)break;
            if(note.n_type==NT_GNU_BUILD_ID&&note.n_namesz>=3&&note.n_descsz>0&&note.n_descsz<=64&&
               !memcmp(notes+at,"GNU",3)) {
                for(uint32_t j=0;j<note.n_descsz;j++)snprintf(online_game_build_id+2*j,3,"%02x",notes[at+names+j]);
                return 1;
            }
            at+=names+desc;
        }
    }
    return 0;
}
static int l_online_game_info(lua_State *L) {
    lua_createtable(L,0,6);
    lua_pushliteral(L,ML_LOADER_VERSION);lua_setfield(L,-2,"loader_version");
    lua_pushliteral(L,"online1");lua_setfield(L,-2,"bridge");
    lua_pushliteral(L,"per-listener-v1");lua_setfield(L,-2,"hook_reentry_policy");
    if(!online_game_build_id[0])dl_iterate_phdr(online_elf_id,NULL);
    if(online_game_build_id[0]){lua_pushstring(L,online_game_build_id);lua_setfield(L,-2,"il2cpp_build_id");}
    if(A.resolve_icall) {
        const char *bindings[]={"get_buildGUID","get_version","get_unityVersion"};
        const char *keys[]={"build_guid","version","unity_version"};
        for(int i=0;i<3;i++) {
            char binding[160];snprintf(binding,sizeof binding,"UnityEngine.Application::%s",bindings[i]);
            void *(*getter)(void)=(void *(*)(void))A.resolve_icall(binding);
            if(getter){void *value=getter();if(value){push_il2str(L,value);lua_setfield(L,-2,keys[i]);}}
        }
    }
    return 1;
}

#include "onlinereplica.inc"
