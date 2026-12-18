/* Input is a posed Unity mesh, never an address supplied by a script.
 * Classify the original triangles once. OutlinePx compares a single bit,
 * so neighboring surfaces must differ in at least one of the mask passes. */
typedef struct {float x,y,z;} HudPoint;
typedef struct {int a,b,face;} HudEdge;
typedef struct {int parent,first,code;HudPoint normal;} HudFace;
typedef struct {int other,next;} HudLink;
static int hud_root(HudFace *f,int i){
    while(f[i].parent!=i){f[i].parent=f[f[i].parent].parent;i=f[i].parent;}
    return i;
}
static int hud_cmp(const void *x,const void *y){
    const HudEdge *a=x,*b=y;
    return a->a==b->a?a->b-b->b:a->a-b->a;
}
static HudPoint hud_normal(HudPoint a,HudPoint b,HudPoint c){
    HudPoint u={b.x-a.x,b.y-a.y,b.z-a.z},v={c.x-a.x,c.y-a.y,c.z-a.z};
    HudPoint n={u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    float len=sqrtf(n.x*n.x+n.y*n.y+n.z*n.z);
    if(len>0){n.x/=len;n.y/=len;n.z/=len;}
    return n;
}
static int hud_groups(lua_State *L,const HudPoint *v,int nv,const int32_t *idx,int ni,HudFace **out){
    if(nv<3||nv>8192||ni<6||ni>24576||ni%3)return 0;
    int nf=ni/3;
    HudFace *f=lua_newuserdatauv(L,sizeof(*f)*nf,0);
    HudEdge *edges=lua_newuserdatauv(L,sizeof(*edges)*ni,0);
    HudLink *links=lua_newuserdatauv(L,sizeof(*links)*ni*2,0);
    int *weld=lua_newuserdatauv(L,sizeof(int)*nv,0);
    /* Match duplicate positions at UV seams without modifying the mesh. */
    unsigned cap=8;
    while(cap<(unsigned)nv*2)cap*=2;
    int *slots=lua_newuserdatauv(L,sizeof(int)*cap,0);
    memset(slots,0,sizeof(int)*cap);
    for(int i=0;i<nv;i++){
        uint32_t bits[3];
        memcpy(bits,&v[i],sizeof bits);
        for(int k=0;k<3;k++)if((bits[k]<<1)==0)bits[k]=0;
        uint32_t h=bits[0]*73856093u ^ bits[1]*19349663u ^ bits[2]*83492791u;
        h^=h>>16;
        unsigned p=h&(cap-1);
        while(slots[p]){
            HudPoint a=v[slots[p]-1];
            if(a.x==v[i].x&&a.y==v[i].y&&a.z==v[i].z)break;
            p=(p+1)&(cap-1);
        }
        if(!slots[p])slots[p]=i+1;
        weld[i]=slots[p]-1;
    }
    for(int i=0;i<nf;i++){
        const int32_t *t=idx+3*i;
        for(int k=0;k<3;k++)if(t[k]<0||t[k]>=nv)return 0;
        f[i]=(HudFace){i,-1,-1,hud_normal(v[t[0]],v[t[1]],v[t[2]])};
        for(int k=0;k<3;k++){
            int a=weld[t[k]],b=weld[t[(k+1)%3]];
            edges[3*i+k]=(HudEdge){a<b?a:b,a<b?b:a,i};
        }
    }
    qsort(edges,ni,sizeof(*edges),hud_cmp);
    for(int i=1;i<ni;i++){
        if(hud_cmp(edges+i-1,edges+i))continue;
        int a=edges[i-1].face,b=edges[i].face;
        HudPoint u=f[a].normal,w=f[b].normal;
        int shared=0;
        for(int j=0;j<3;j++)for(int k=0;k<3;k++)shared+=idx[3*a+j]==idx[3*b+k];
        /* A shared index does not guarantee a smooth fold. Keep shallow
         * indexed bends joined but retain the original UV seam tolerance. */
        float cosine=u.x*w.x+u.y*w.y+u.z*w.z;
        if(cosine>(shared>=2 ? .8660254f : .9998f))
            f[hud_root(f,b)].parent=hud_root(f,a);
    }
    int used=0;
    for(int i=1;i<ni;i++){
        if(hud_cmp(edges+i-1,edges+i))continue;
        int a=hud_root(f,edges[i-1].face),b=hud_root(f,edges[i].face);
        if(a==b)continue;
        links[used]=(HudLink){b,f[a].first};f[a].first=used++;
        links[used]=(HudLink){a,f[b].first};f[b].first=used++;
    }
    int passes=1;
    for(int i=0;i<nf;i++)if(i==f[i].parent){
        int cost[8]={0};
        for(int j=f[i].first;j>=0;j=links[j].next){
            int c=f[links[j].other].code;
            if(c>=0)cost[c]++;
        }
        int best=0;
        for(int j=1;j<8;j++)if(cost[j]<cost[best])best=j;
        f[i].code=best;
        if(best>=4)passes=3;
        else if(best>=2&&passes<2)passes=2;
    }
    for(int i=0;i<nf;i++)f[i].code=f[hud_root(f,i)].code;
    /* Retain the two primary bits. Reuse the high bit for secondary
     * folds, keeping it fixed wherever it already separates hard faces.
     * Recycle scratch space after the strong regions have been colored. */
    for(int i=0;i<nf;i++){f[i].parent=i;f[i].first=-1;}
    for(int i=1;i<ni;i++){
        if(hud_cmp(edges+i-1,edges+i))continue;
        int a=edges[i-1].face,b=edges[i].face;
        if(f[a].code!=f[b].code)continue;
        HudPoint u=f[a].normal,w=f[b].normal;
        /* Ignore triangulation diagonals and nearly flat animation noise. */
        if(u.x*w.x+u.y*w.y+u.z*w.z>.9945219f)
            f[hud_root(f,b)].parent=hud_root(f,a);
    }
    int strong=used;
    used=0;
    for(int i=1;i<ni;i++){
        if(hud_cmp(edges+i-1,edges+i))continue;
        int a=hud_root(f,edges[i-1].face),b=hud_root(f,edges[i].face);
        if(a==b)continue;
        int diff=(f[a].code^f[b].code)&7;
        if(diff==4){f[a].code|=8;f[b].code|=8;}
        if(diff)continue;
        links[used]=(HudLink){b,f[a].first};f[a].first=used++;
        links[used]=(HudLink){a,f[b].first};f[b].first=used++;
    }
    if(!strong&&!used)return 0;
    /* Two bounded sweeps favor the greatest number of visible folds.
     * No extra full-screen pass beyond the existing three-bit limit. */
    if(used)for(int sweep=0;sweep<2;sweep++)for(int i=0;i<nf;i++){
        if(f[i].first<0||(f[i].code&8))continue;
        int gain=0;
        for(int j=f[i].first;j>=0;j=links[j].next)
            gain+=((f[links[j].other].code^f[i].code)&4)?-1:1;
        if(gain>0){f[i].code^=4;passes=3;}
    }
    for(int i=0;i<nf;i++)f[i].code=f[hud_root(f,i)].code&7;
    *out=f;
    return passes;
}
static void *hud_array(lua_State *L,int at,const char *ns,const char *name,int stride){
    LObj *o=luaL_checkudata(L,at,MT_OBJ);
    void *klass=A.object_get_class(o->obj);
    if(A.type_get_type(A.class_get_type(klass))!=T_SZARRAY)
        luaL_error(L,"Expected a one-dimensional HUD mesh array");
    void *element=A.class_get_element_class(klass);
    uint32_t align=0;
    if(!element||!render_class(element,ns,name)||!A.class_is_valuetype(element)||
       A.class_value_size(element,&align)!=stride)luaL_error(L,"Invalid HUD mesh array");
    return o->obj;
}
static int hud_surface_masks(lua_State *L){
    void *points=hud_array(L,1,"UnityEngine","Vector3",12);
    void *indices=hud_array(L,2,"System","Int32",4);
    int nv=A.array_length(points),ni=A.array_length(indices);
    size_t off=A.array_object_header_size();
    const int32_t *idx=(int32_t*)((char*)indices+off);
    HudFace *faces=NULL;
    int passes=hud_groups(L,(HudPoint*)((char*)points+off),nv,idx,ni,&faces);
    if(!passes)return 0;
    void *element=A.class_get_element_class(A.object_get_class(indices));
    lua_createtable(L,passes,0);
    for(int b=0;b<passes;b++){
        int n=0;
        for(int i=0;i<ni/3;i++)if(faces[i].code&(1<<b))n+=3;
        void *array=A.array_new(element,n);
        if(!array)return luaL_error(L,"HUD mask allocation failed");
        push_obj(L,array);
        int32_t *dst=(int32_t*)((char*)array+off);
        for(int i=0;i<ni/3;i++)if(faces[i].code&(1<<b)){
            memcpy(dst,idx+3*i,3*sizeof(*dst));dst+=3;
        }
        lua_rawseti(L,-2,b+1);
    }
    return 1;
}
