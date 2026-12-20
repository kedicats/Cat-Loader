#include <math.h>
/* Native render-time world clock; never walk materials or touch their colors.
 * Unity rewrites builtin shader constants per camera, so freeze after its
 * real onPreRender callbacks, not just during a Lua Update callback. */
static int pt_native_hook(void *,void *,int,int,int,char *,size_t);
static struct {
 int ready,hook,captured,ids[5];PTQuaternion saved[5],frozen[5];
 int (*property_id)(void *);void (*get_vector)(int,PTQuaternion *),(*set_vector)(int,PTQuaternion *);
 unsigned long render_updates;
} pt_shader={.hook=-1};
static void pt_shader_capture(void) {
 if(!pt_shader.ready||!pt.active||pt_shader.captured)return;
 const float t=pt.get_time?pt.get_time():0;
 for(int i=0;i<5;i++){pt_shader.get_vector(pt_shader.ids[i],&pt_shader.saved[i]);pt_shader.frozen[i]=pt_shader.saved[i];}
 PTQuaternion *time=&pt_shader.frozen[0];
 if(time->x==0&&time->y==0&&time->z==0&&time->w==0)*time=(PTQuaternion){t/20,t,t*2,t*3};
 PTQuaternion *s=&pt_shader.frozen[1],*c=&pt_shader.frozen[2];
 if(s->x==0&&s->y==0&&s->z==0&&s->w==0)*s=(PTQuaternion){sinf(t/8),sinf(t/4),sinf(t/2),sinf(t)};
 if(c->x==0&&c->y==0&&c->z==0&&c->w==0)*c=(PTQuaternion){cosf(t/8),cosf(t/4),cosf(t/2),cosf(t)};
 /* A finite zero delta avoids 1/0 shader inputs while the world is stopped. */
 pt_shader.frozen[3]=(PTQuaternion){0};
 if(pt_shader.frozen[4].x==0&&pt_shader.frozen[4].y==0&&pt_shader.frozen[4].z==0)pt_shader.frozen[4]=(PTQuaternion){t,sinf(t),cosf(t),0};
 pt_shader.captured=1;
}
static void pt_shader_restore(void) {
 if(!pt_shader.captured)return;
 for(int i=0;i<5;i++)pt_shader.set_vector(pt_shader.ids[i],&pt_shader.saved[i]);
 pt_shader.captured=0;
}
static void pt_shader_render(Hook *h) {
 if(!pt.active||!pt_shader.captured||pt_shader.hook<0||h!=&g_hk[pt_shader.hook])return;
 for(int i=0;i<5;i++)pt_shader.set_vector(pt_shader.ids[i],&pt_shader.frozen[i]);
 pt_shader.render_updates++;
}
static int pt_shader_prepare(lua_State *L) {
 if(pt_shader.ready){pt_shader_capture();lua_pushboolean(L,1);return 1;}
 if(!A.resolve_icall||!A.string_new)return pt_error(L,"shader clock resolver unavailable");
 *(void **)(&pt_shader.property_id)=A.resolve_icall("UnityEngine.Shader::PropertyToID");
 *(void **)(&pt_shader.get_vector)=A.resolve_icall("UnityEngine.Shader::GetGlobalVectorImpl_Injected");
 *(void **)(&pt_shader.set_vector)=A.resolve_icall("UnityEngine.Shader::SetGlobalVectorImpl_Injected");
 if(!pt_shader.property_id||!pt_shader.get_vector||!pt_shader.set_vector)return pt_error(L,"shader clock icalls unavailable");
 void *klass=find_class("UnityEngine.Camera");void *mi=klass?A.class_get_method_from_name(klass,"FireOnPreRender",1):NULL;char error[200];
 if(!mi)return pt_error(L,"Camera.FireOnPreRender unavailable");
 int id=pt_native_hook(mi,*(void **)mi,0,0,g_scope.id,error,sizeof error);
 if(id<0){klass=find_class("PostProcessV2_Handler");mi=klass?A.class_get_method_from_name(klass,"OnPreRenderCallback",1):NULL;if(mi)id=pt_native_hook(mi,*(void **)mi,0,0,g_scope.id,error,sizeof error);}
 if(id<0)return pt_error(L,error);
 const char *names[]={"_Time","_SinTime","_CosTime","unity_DeltaTime","_TimeParameters"};
 for(int i=0;i<5;i++)pt_shader.ids[i]=pt_shader.property_id(A.string_new(names[i]));
 pt_shader.hook=id;pt_shader.ready=1;pt_shader_capture();lua_pushboolean(L,1);return 1;
}
