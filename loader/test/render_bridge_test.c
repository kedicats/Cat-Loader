/* Exercise ARM64 rendering marshaling on the host IL2CPP fixture. */
#define ML_RENDER_TEST 1
#define ML_LOOKUP_TEST_EMBED 1
#include "lookup_cache_test.c"
static MClass color,mat,shader,mpb,rend;
static float value, rgba[4];static int word,pass,route,slot;
static void *bb(int v){uint8_t b=v;return boxv(&C_Bool,&b);}
#define F(n) static void *n(void *o,void**a,void**e)
F(pid){int v=73;return boxv(&C_I32,&v);}
F(loaded){return bb(1);}
F(sf){value=*(float*)a[1];return NULL;}
F(gf){return boxv(&C_F32,&value);}
F(sc){memcpy(rgba,a[1],16);return NULL;}
F(gc){return boxv(&color,rgba);}
F(en){word=1;return NULL;} F(dis){word=0;return NULL;} F(kw){return bb(word);}
F(sp){pass=*(uint8_t*)a[1];return NULL;} F(gp){return bb(pass);}
F(bp){route=1;return NULL;} F(bi){route=2;slot=*(int*)a[1];return NULL;}
F(mode){return boxv(&C_Mode,a[0]);}
F(bad){route=90;return NULL;} F(ok){route=3;return NULL;}
static MMethod methods[120]; static int n;
static int counter[2];
static void* invoke(void *m,void*o,void**a,void**e){
 MMethod *x=m;
 if(x->nparams && x->params[0]==&T_i32){counter[1]++;assert(*(int*)a[0]==73);}
 if(x->nparams && x->params[0]==&T_str){counter[0]++;assert(a_string_length(a[0])>0);}
 return a_runtime_invoke(m,o,a,e);
}
#define ADD(label,f,ret,pc,...) do{methods[n++]=(MMethod){(void*)f,label,pc,{__VA_ARGS__},ret,st,k,f};k->nm++;}while(0)
static void api(MClass*k,const char*name,int st){
 *k=(MClass){"UnityEngine",name,&C_Obj,0,0,32};k->type=(MType){T_CLASS,k,0}; k->methods=&methods[n];
 if(k==&shader){ADD("PropertyToID",pid,&T_i32,1,&T_str);}
 if(k==&rend){
  ADD("GetPropertyBlock",bp,&T_void,1,&mpb.type);
  ADD("GetPropertyBlock",bi,&T_void,2,&mpb.type,&T_i32);
  ADD("SetPropertyBlock",bp,&T_void,1,&mpb.type);
  ADD("SetPropertyBlock",bi,&T_void,2,&mpb.type,&T_i32);
  ADD("Mode",mode,&T_mode,1,&T_mode);
  ADD(".ctor",bad,&T_void,4,&T_i32,&T_i32,&T_mode,&T_mode);
  ADD(".ctor",ok,&T_void,4,&T_i32,&T_i32,&T_mode,&T_bool);return;
 }
 for(int i=0;i<2;i++){
  MType *t=i?&T_i32:&T_str;
  ADD(st?"SetGlobalFloat":"SetFloat",sf,&T_void,2,t,&T_f32);
  if(k!=&mpb||i) { ADD(st?"GetGlobalFloat":"GetFloat",gf,&T_f32,1,t); }
  ADD(st?"SetGlobalColor":"SetColor",sc,&T_void,2,t,&color.type);
  ADD(st?"GetGlobalColor":"GetColor",gc,&color.type,1,t);
 }
 if(k==&mat){
  ADD("SetTexture",ok,&T_void,2,&T_str,&T_cam);
  ADD("set_mainTexture",ok,&T_void,1,&T_cam);
  ADD("EnableKeyword",en,&T_void,1,&T_str); ADD("DisableKeyword",dis,&T_void,1,&T_str);
  ADD("IsKeywordEnabled",kw,&T_bool,1,&T_str);
  ADD("GetShaderPassEnabled",gp,&T_bool,1,&T_str);ADD("SetShaderPassEnabled",sp,&T_void,2,&T_str,&T_bool);
  static MType byref; byref=color.type; byref.byref=1;
  ADD("SetKeyword",bad,&T_void,2,&byref,&T_bool);
 }
}
static void run(const char *test){if(luaL_dostring(g_L,test)){fprintf(stderr,"%s\n",lua_tostring(g_L,-1));exit(2);}}
static MClass rti,rtarr,cb,img;
static void *fake_array(void*k,uintptr_t n){
 void *obj=a_array_new(k,n);if(k==&rti)((Hdr*)obj)->klass=&rtarr;return obj;
}
F(twoTargets){
 assert(a_array_length(a[0])==2);
 int *p=(int*)((char*)a[0]+32);
 assert(p[0]==101&&p[10]==102&&*(int*)a[1]==103);route=7;return NULL;
}
int main(){
 bind_fixture(); A.runtime_invoke=invoke;
 color=(MClass){"UnityEngine","Color",&C_Obj,1,0,16}; color.type=(MType){T_VALUETYPE,&color,0};
 MField fields[4];char *keys[]={"r","g","b","a"};for(int i=0;i<4;i++)fields[i]=(MField){keys[i],&T_f32,0,4*i,&color};
 color.fields=fields;color.nf=4;
 api(&mat,"Material",0);api(&shader,"Shader",16);api(&mpb,"MaterialPropertyBlock",0);api(&rend,"Renderer",0);
 lua_State*L=g_L;
#ifndef ML_GAME_6B
 /* Two triangles form a planar quad split at a UV seam. The third
  * folds up at a hard edge. Only the latter should get another bit. */
 HudPoint xyz[]={{0,0,0},{1,0,0},{0,1,0},{0,1,0},{1,0,0},{1,1,0},
                 {0,0,0},{0,1,0},{0,0,1}};
 int32_t ids[]={0,1,2,3,4,5,6,7,8};
 HudFace *surfaces=NULL;
 int top=lua_gettop(L);
 HudPoint fold[]={{0,0,0},{1,0,0},{0,1,0},{1,1,0.05f}};
 int32_t indexed[]={0,1,2,2,1,3};
 assert(!hud_groups(L,fold,4,indexed,6,&surfaces));
 fold[3].z=.22f;
 assert(hud_groups(L,fold,4,indexed,6,&surfaces)==3);
 assert((surfaces[0].code^surfaces[1].code)==4);
 fold[3].z=1;
 assert(hud_groups(L,fold,4,indexed,6,&surfaces)==1);
 assert(surfaces[0].code!=surfaces[1].code);
 lua_settop(L,top);
 assert(hud_groups(L,xyz,9,ids,9,&surfaces)==1);
 assert(surfaces[0].code==surfaces[1].code && surfaces[0].code!=surfaces[2].code);
 assert(hud_groups(L,xyz,9,ids,6,&surfaces)==0);
 assert(hud_groups(L,xyz,8,ids,9,&surfaces)==0);
 assert(hud_groups(L,xyz,9,ids,8,&surfaces)==0);
 lua_settop(L,top);
 MClass vec={"UnityEngine","Vector3",&C_Obj,1,0,12};
 MClass va={"UnityEngine","Vector3[]",&C_Obj},ia={"System","Int32[]",&C_Obj};
 va.elem=&vec;ia.elem=&C_I32;
 va.type=(MType){T_SZARRAY,&va,0};ia.type=(MType){T_SZARRAY,&ia,0};
 char *v=a_array_new(&vec,9),*ix=a_array_new(&C_I32,9);
 ((Hdr*)v)->klass=&va;((Hdr*)ix)->klass=&ia;
 memcpy(v+32,xyz,sizeof xyz);memcpy(ix+32,ids,sizeof ids);
 lua_pushcfunction(L,hud_surface_masks);push_obj(L,v);push_obj(L,ix);
 assert(lua_pcall(L,2,1,0)==LUA_OK && lua_rawlen(L,-1)==1);
 lua_rawgeti(L,-1,1);
 LObj *result=luaL_checkudata(L,-1,MT_OBJ);
 assert(a_array_length(result->obj)==3 && !memcmp((char*)result->obj+32,ids+6,12));
 lua_settop(L,top);
 lua_pushcfunction(L,hud_surface_masks);push_obj(L,g_cam);push_obj(L,ix);
 assert(lua_pcall(L,2,1,0)!=LUA_OK);lua_settop(L,top);
 puts("PASS folded mesh, planar seam, typed index buffers, malformed input");
#endif
 push_cls(L,&shader);lua_setglobal(L,"s");push_cls(L,&rend);lua_setglobal(L,"rclass");push_cls(L,&C_F32);lua_setglobal(L,"single");push_cls(L,&C_Cam);lua_setglobal(L,"ref");
 push_obj(L,g_cam);lua_setglobal(L,"cam");
 push_obj(L,a_object_new(&mat));lua_setglobal(L,"m");push_obj(L,a_object_new(&mpb));lua_setglobal(L,"b");push_obj(L,a_object_new(&rend));lua_setglobal(L,"r");
 run("for i=1,16 do local k=i%2==0 and 73 or '_Test'; local c={r=.25,g=.5,b=.75,a=1};"
 "m:SetFloat(k,1.25);assert(m:GetFloat(k)==1.25);m:SetColor(k,c); local x=m:GetColor(k);assert(x.r==.25 and x.g==.5 and x.b==.75 and x.a==1);"
 "s.SetGlobalFloat(k,-.125);assert(s.GetGlobalFloat(k)==-.125);s.SetGlobalColor(k,{1,0,.5,.75});assert(s.GetGlobalColor(k).a==.75);"
 "b:SetFloat(k,4);assert(b:GetFloat(73)==4);b:SetColor(k,c);assert(b:GetColor(k).b==.75);end");
 printf("PASS float/color roundtrips for material, global and block. Managed dispatch string=%d id=%d\n",counter[0],counter[1]);
 run("m:EnableKeyword('KW');assert(m:IsKeywordEnabled('KW'));m:DisableKeyword('KW');assert(not m:IsKeywordEnabled('KW'));m:SetShaderPassEnabled('P',true);assert(m:GetShaderPassEnabled('P'));m:SetShaderPassEnabled('P',false);assert(not m:GetShaderPassEnabled('P'));assert(r:Mode(4)==4)");
 run("r:GetPropertyBlock(b)");assert(route==1);run("r:SetPropertyBlock(b,2)");assert(route==2 && slot==2);
 run("r:SetPropertyBlock(b)");assert(route==1);run("r:GetPropertyBlock(b,0)");assert(route==2&&slot==0);
 run("il2cpp.new(rclass,73,2,4,false)");assert(route==3);
 puts("PASS string keyword, pass bool, enum, per-renderer and indexed MPB and enum/bool ctor routing");

#ifdef ML_GAME_6B
 run("m:SetFloat('_Legacy',-3.75);assert(m:GetInt('_Legacy')==-3); m:SetFloat('_Legacy',4)");
#endif
 g_all[11]=&shader;
 run("assert(b:GetFloat('_Outline')==4);m:SetKeyword('KW',true);assert(m:IsKeywordEnabled('KW'));m:SetKeyword('KW',false);assert(not m:IsKeywordEnabled('KW'));assert(not pcall(function()m:SetKeyword({},true)end));assert(il2cpp.array(single,{.5}));assert(il2cpp.array(ref,{cam}))");
 run("m:SetColor('_Color',{r=1,g=1,b=1});assert(m:GetColor('_Color').a==1);m:SetColor('_Color',{r=1,a=0});assert(m:GetColor('_Color').a==0);m:SetShaderPassEnabled('P',0);assert(not m:GetShaderPassEnabled('P'))");
 puts("PASS MPB ID, string keyword, float array, RGB defaults, alpha zero and numeric false");
 A.array_new=fake_array;
 rti=(MClass){"UnityEngine.Rendering","RenderTargetIdentifier",&C_Obj,1,0,40};
 rti.type=(MType){T_VALUETYPE,&rti,0};
 rtarr=(MClass){"UnityEngine.Rendering","RenderTargetIdentifier[]",&C_Obj};rtarr.elem=&rti;rtarr.type=(MType){T_SZARRAY,&rtarr,0};
 MField fields2[1]={{"index",&T_i32,0,0,&rti}};rti.fields=fields2;rti.nf=1;
 MClass *k=&cb;int st=0;
 *k=(MClass){"UnityEngine.Rendering","CommandBuffer",&C_Obj,0,0,32};k->methods=&methods[n];
 ADD("SetRenderTarget",bad,&T_void,2,&rti.type,&rti.type);
 ADD("SetRenderTarget",twoTargets,&T_void,2,&rtarr.type,&rti.type);
 push_cls(L,&rti);lua_setglobal(L,"rti");push_obj(L,a_object_new(&cb));lua_setglobal(L,"cb");
 for(int i=1;i<=3;i++){int v[10]={100+i};push_raw(L,&rti.type,v);char nm[16];snprintf(nm,sizeof nm,"rt%d",i);lua_setglobal(L,nm);}
 run("cb:SetRenderTarget(il2cpp.array(rti,{rt1,rt2}),rt3);assert(not pcall(function()il2cpp.array(rti,{cam})end))");
 assert(route==7);
 k=&img;st=16;
 *k=(MClass){"UnityEngine","ImageConversion",&C_Obj,0,0,32};k->methods=&methods[n];
 ADD("LoadImage",loaded,&T_bool,2,&T_cam,&T_cam);
 push_cls(L,k);lua_setglobal(L,"images");
 lua_pushcfunction(L,render_take);lua_setglobal(L,"take");
#ifdef ML_GAME_6B
 assert(render_owner==0);
 lua_close(L);return 0;
#endif
 assert(render_owner>0);
 g_scope.id=render_owner+1;
 run("r:SetPropertyBlock(b);r:SetPropertyBlock(b,2);local q=take();assert(#q==2 and q[1][2]==r and q[1][3]=='@block' and q[1][4]==-1 and q[2][4]==2)");
 run("assert(images.LoadImage(cam,cam));m:SetFloat('_Outline',1);local events=take();assert(#events==2 and events[1][2]==cam and events[2][2]==m and events[2][3]=='_Outline' and events[2][4]==1 and take()==nil)");
 run("m:SetTexture('_MainTex',cam);m.mainTexture=cam;m:SetTexture('_Other',cam);local ev=take();assert(#ev==2);for _,v in ipairs(ev)do assert(v[2]==m and v[3]=='@primary' and v[4]==cam)end");
 run("for i=1,300 do m:SetFloat('_Outline',i) end;local ev=take();assert(#ev==300 and ev[300][4]==300)");
 puts("PASS main slot assignments, setter and exclusion of unrelated texture changes");
 puts("PASS typed MRT stride, boxed type checks, overload routing and live render dispatch");
 lua_close(L);return 0;
}
