-- Simulate the camera and property combinations observed on the ARM64 device.
local t,created,destroyed,adds,removes,draws,cbCount=0,0,0,0,0,0,0
local events,missing,dead,logs={},false,false,{}
local function object(o)
 t=t+1; o.m_CachedPtr=t; o.GetInstanceID=function(self)return self.m_CachedPtr end
 return o
end
local function tex(w,h)
 local x=object{width=w,height=h}
 function x:IsCreated()return not self.released end
 function x:Release()self.released=true end
 function x:Create()return not missing end
 return x
end
local sh=object{name="ULTRAKILL/Master",isSupported=true}
local outline=object{name="ULTRAKILL/OutlinePx",isSupported=true}
local image=tex(256,256)
local root=object{}
local transform={root={gameObject=root}}
local go={layer=13,activeInHierarchy=true}
local mat=object{mainTexture=image,shader=sh}
function mat:GetFloat(k)assert(k=="_CullMode");return 2 end
local r=object{enabled=true,gameObject=go,sharedMesh=object{subMeshCount=1},sharedMaterials={mat}}
local otherGo={layer=13,activeInHierarchy=false}
local other=object{enabled=true,gameObject=otherGo,sharedMesh=r.sharedMesh,sharedMaterials={mat}}
local scans=0
local detached
function root:GetComponentsInChildren(k,inactive)
 assert(k=="Renderer");scans=scans+1
 local candidates={}
 for _,v in ipairs({r,other}) do
  if inactive or v.gameObject.activeInHierarchy then candidates[#candidates+1]=v end
 end
 return candidates
end
local hand=object{enabled=true,gameObject={layer=13,activeInHierarchy=true},sharedMesh=r.sharedMesh,sharedMaterials={mat}}
local handRoot=object{GetComponentsInChildren=function()return {hand}end}
local simulateMissingDistance=false
local camera=object{enabled=true,gameObject={activeInHierarchy=true},transform=transform,cullingMask=8192}
function camera:AddCommandBuffer(event,cb)
 assert(event==20 and not self.buffer and cb.blit and not cb.destroyed)
 self.buffer=cb; adds=adds+1
end
function camera:RemoveCommandBuffer(event,cb)
 assert(event==20 and self.buffer==cb)
 self.buffer=nil;removes=removes+1
end
local p=object{hudCam=camera,enabled=true,gameObject={activeInHierarchy=true},mainTex=tex(1539,720),
 depthBuffer=tex(1539,720),outlinePx=outline,outlineMat=object{GetColor=function()return {r=1,g=1,b=1,a=1}end}}
local scene={CurrentScene="uk_construct"}
local identifier={op_Implicit=function(x)return {ref=x}end}
local C={SceneHelper=scene,["UnityEngine.Shader"]={PropertyToID=function()return 73 end},
 ["UnityEngine.Rendering.RenderTargetIdentifier"]=identifier,["UnityEngine.SystemInfo"]={supportedRenderTargetCount=8},
 ["UnityEngine.Object"]={Destroy=function(x)
  assert(x.owned and x.m_CachedPtr~=0);x.m_CachedPtr=0;destroyed=destroyed+1 end}}
il2cpp={class=function(n)return C[n] or (n:gsub("^UnityEngine%.",""))end,
 find_objects=function(n)assert(n=="PostProcessV2_Handler");return {p}end,
 find_object=function(n)if n=="FistControl" then return detached end end,
 array=function(k,v)assert(k==identifier and #v==2);return v end}
local stencil,failRear=true,false
local shadows=0
local function commandBuffer()
 cbCount=cbCount+1
 local cb={}
 function cb:Clear()self.blit=false;self.passes={};self.bits={};self.groups=0;self.steps={} end
 function cb:SetRenderTarget(colors,depth)
  if colors.ref and depth.ref~=p.depthBuffer then
   assert(self.private and depth.ref.depth==24 and colors.ref==p.mainTex)
   self.shadowTarget=true
   return
  end
  self.shadowTarget=false
  if self.name=="Cat Loader / HUD surfaces" and not colors.ref then
   assert(depth.ref==colors[1].ref and depth.ref.depth==24)
   self.private=true
  else assert(depth.ref==p.depthBuffer);self.private=false end
  if colors.ref then assert(colors.ref==p.mainTex)
  else assert(colors[1].ref.owned and colors[2].ref.owned);self.mask=colors[2].ref;self.groups=self.groups+1 end
 end
 function cb:ClearRenderTarget(depth,color,value)assert((not depth or self.private) and color and value.a==0);if depth then self.occluder=nil end end
 function cb:DrawRenderer(renderer,m,i,j)
  local key=renderer:GetInstanceID()..":"..i
  self.bits[key]=(self.bits[key] or 0) | (1 << (self.groups-1))
  self.last=renderer
  assert(renderer.gameObject.layer==13 and i>=0 and i<(renderer.sharedMesh or renderer.gameObject:GetComponent("MeshFilter").sharedMesh).subMeshCount and j==0 and m~=mat and m.shader==sh)
  assert(m.ENEMY and m._Outline==1 and m._ZWrite==0)
  draws=draws+1
 end
 function cb:Blit(mask,output,m,pass)
  assert(mask.owned and mask~=output.ref and m.shader==outline)
  if #self.passes==0 then self.primary=m._OutlineColor end
  self.tint=m._OutlineColor
  table.insert(self.passes,pass)
  if pass==3 or pass==2 then
   assert(output.ref==p.mainTex and m._OutlinesEnabled==1)
   if pass==3 then assert(mask==self.mask)
   else assert(math.abs(m._OutlineDistance-math.min(15,p.distance)*256/255)<.001 and mask==self.lastTarget) end
   self.blit=true
  else
   assert(output.ref.owned)
   if pass==0 then assert(mask==self.mask)
   else
    assert(pass==1 and mask==self.lastTarget)
    table.insert(self.steps,m._TestDistance)
   end
   self.lastTarget=output.ref
  end
 end
 function cb:Dispose()assert(camera.buffer~=self);cbCount=cbCount-1 end
 return cb
end
function il2cpp.new(c,a,b,d)
 if c=="Rendering.CommandBuffer" then return commandBuffer() end
 if c=="MaterialPropertyBlock" then return {
    HasFloat=function(self,k)return k==73 and self.v~=nil end,
    GetFloat=function(self,k)return self.v end} end
 local x
 if c=="RenderTexture" then assert(d==0 or d==24);x=tex(a,b);x.depth=d
 else
  assert(c=="Material")
  if a==mat then
   local copy=object{shader=sh,owned=true,mainTexture=image}
   function copy:EnableKeyword(k)self[k]=true end
   function copy:IsKeywordEnabled(k)return self[k]end
   function copy:SetInt(k,v)self[k]=v end
   function copy:SetFloat(k,v)self[k]=v end
   function copy:SetColor(k,v)self[k]=v end
   function copy:SetTexture(k,v)self[k]=v end
   function copy:GetTexture(k)return self[k]end
   function copy:GetFloat(k)return self[k]end
   created=created+1
   return copy
  end
  x=object{shader=a,passCount=a==outline and 4 or 1}
  function x:SetFloat(k,v)self[k]=v end
  function x:GetFloat(k)if k=="_TestDistance" and simulateMissingDistance then return 0 end;return self[k]end
  function x:SetColor(k,v)self[k]=v end
  function x:EnableKeyword(k)self[k]=true end
  function x:DisableKeyword(k)self[k]=false end
  function x:IsKeywordEnabled(k)return self[k]end
 end
 x.owned=true;created=created+1;return x
end
function _take_render_events()local e=events;events=nil;return e end
function _render_owner_alive(n)return n==8 and not dead end
function log(s)logs[#logs+1]=s end
dofile("loader/builtin/render.lua")
local function run(n)for i=1,n do on_update(.05) end end
run(30);assert(adds==0 and created==0)
events={{8,image}};run(30);assert(adds==0 and created==0)
go.layer=30;events={{8,mat,"@primary",image}};run(30);assert(adds==0)
go.layer=13;run(60);assert(adds==1 and draws==1 and removes==0,logs[#logs])
assert(not mat.ENEMY and not mat._Outline)
r.enabled=false;run(6);assert(adds==removes)
r.enabled=true;run(12);assert(adds==2 and created==4)
events={{8,mat,73,0}};run(5);assert(adds==removes)
events={{8,mat,"_Outline",1}};run(10);assert(adds==3)
p.mainTex=tex(1600,900);p.depthBuffer=tex(1600,900);run(5);assert(adds==4 and destroyed==4)
scene.CurrentScene="Other";run(6);assert(adds==5 and cbCount==1)
dead=true;run(10);assert(created==destroyed and adds==removes and cbCount==0)
dead=false;missing=true;events={{8,image},{8,mat,"@primary",image}};run(5)
assert(logs[#logs]:match("allocation failed") and created==destroyed and cbCount==0)
missing=false;run(55);assert(cbCount==1)
-- Switches in the 100 ms sampling window used to leave a detached silhouette.
local start=scans
for i=1,10 do on_update(.011) end
assert(scans-start<=2,"idle scene scanned on every frame")
scene.CurrentScene="Swap";on_update(.12)
go.activeInHierarchy=false
on_update(.011)
assert(not camera.buffer,"hidden model still draws a silhouette")
otherGo.activeInHierarchy=true
on_update(.011)
assert(camera.buffer and camera.buffer.last==other,"late outline after drawing next model")
otherGo.activeInHierarchy=false;go.activeInHierarchy=true
on_update(.011)
assert(camera.buffer and camera.buffer.last==r,"one-tick swap still draws previous renderer")
r.enabled=false;on_update(.011);assert(not camera.buffer)
r.enabled=true;on_update(.011);assert(camera.buffer)
r.forceRenderingOff=true;on_update(.011);assert(not camera.buffer)
r.forceRenderingOff=false;on_update(.011);assert(camera.buffer)
go.layer=30;on_update(.011);assert(not camera.buffer)
go.layer=13;on_update(.011);assert(camera.buffer)
events={{8,mat,73,0}};on_update(.011);assert(not camera.buffer)
events={{8,mat,73,1}};on_update(.011);assert(camera.buffer)
for i=1,60 do
 go.activeInHierarchy=i%2==0;otherGo.activeInHierarchy=not go.activeInHierarchy
 on_update(.011)
 assert(camera.buffer.last==(go.activeInHierarchy and r or other) and cbCount==1)
end
-- Parts sharing the same skin still have distinct visible edges.
otherGo.activeInHierarchy=true;on_update(.011)
assert(camera.buffer.groups==2 and table.concat(camera.buffer.passes)=="33","part outlines merged")
local before=adds
for i=1,36 do on_update(.011) end
assert(adds==before,"stable draw list was rebuilt")
r.sharedMesh.subMeshCount=6
r.sharedMaterials={mat,mat,mat,mat,mat,mat}
local oldDraws=draws
on_update(.12)
assert(camera.buffer.groups==3 and draws-oldDraws<=12,"pass budget exceeded")
local codes={}
for _,code in pairs(camera.buffer.bits) do
 assert(not codes[code],"touching parts share identical masks")
 codes[code]=true
end
for i=1,7 do assert(codes[i],"missing slot") end
r.sharedMesh.subMeshCount=14
for i=7,14 do r.sharedMaterials[i]=mat end
on_update(.12)
assert(camera.buffer.groups==4)
local all={}
for _,code in pairs(camera.buffer.bits)do assert(not all[code]);all[code]=true end
for i=1,15 do assert(all[i])end
r.sharedMesh.subMeshCount=1;r.sharedMaterials={mat}
function r:HasPropertyBlock()return self.override~=nil end
function r:GetPropertyBlock(block,index)block.v=index==nil and self.override or nil;block.isEmpty=block.v==nil end
r.override=0;events={{8,r,"@block",-1}};on_update(.011)
assert(camera.buffer.groups==1 and camera.buffer.last==other)
r.override=1;events={{8,r,"@block",-1}};on_update(.011)
assert(camera.buffer.groups==2)
r.override=nil;events={{8,r,"@block",-1}};on_update(.011)
detached=object{transform={root={gameObject=handRoot}}}
scene.CurrentScene="Detached";on_update(.12)
assert(camera.buffer.groups==2 and camera.buffer.bits[hand:GetInstanceID()..":0"])
detached=nil;scene.CurrentScene="Return";on_update(.12)
p.distance=4;on_update(.12)
assert(table.concat(camera.buffer.passes)=="011111233")
assert(table.concat(camera.buffer.steps,",")=="8,4,2,1,0.5")
otherGo.activeInHierarchy=false;on_update(.011)
assert(table.concat(camera.buffer.passes)=="0111112")
p.distance=99;on_update(.12)
assert(table.concat(camera.buffer.passes)=="0111112")
p.distance=1;on_update(.12)
assert(table.concat(camera.buffer.passes)=="3")
simulateMissingDistance=true;p.distance=3;scene.CurrentScene="UnsupportedUniform";on_update(.12)
assert(camera.buffer and table.concat(camera.buffer.passes)=="3")
simulateMissingDistance=false
local live=created-destroyed
local badSource=object{shader=sh,HasProperty=function()return true end}
function mat:HasProperty(k)return k=="_EmissiveTex" or k=="_EmissiveColor" or k=="_UseAlbedoAsEmissive" end
local emissive=tex(256,256)
local color={r=.7,g=.8,b=1,a=1}
local custom=assert(il2cpp.emissive_material(mat,emissive,color))
assert(custom.EMISSIVE and custom._EmissiveTex==emissive and custom._UseAlbedoAsEmissive==0)
assert(custom._EmissiveColor==color and custom.mainTexture==image and not mat.EMISSIVE and not mat._EmissiveTex)
C["UnityEngine.Object"].Destroy(custom)
assert(not il2cpp.emissive_material(mat,nil))
assert(not il2cpp.emissive_material(badSource,emissive))
assert(created-destroyed==live,"failed emission clone leaked")
assert(not il2cpp.emissive_material(object{shader=outline},emissive))
r.m_CachedPtr=0;on_update(.011);assert(not camera.buffer)
on_shutdown();assert(cbCount==0 and created==destroyed and adds==removes)
print("PASS separate part outlines, distance chain and fallback, emissive clone, 60 fast swaps, forced visibility, cached idle scans, native HUD routing, no stock activation, camera isolation, explicit overrides, reuse, resize, level change, mod unload, allocation failure and recovery")

-- A non-readable, animated, single-slot mesh must still produce an
-- interior pass. Its cached indices must follow subsequent poses.
local oldNew,oldAdd,oldRemove=il2cpp.new,camera.AddCommandBuffer,camera.RemoveCommandBuffer
local detail,topology,poses,inner=nil,0,0,0
function camera:AddCommandBuffer(event,cb)
 if cb.name=="Cat Loader / HUD surfaces" then assert(not detail);detail=cb
 else oldAdd(self,event,cb) end
end
function camera:RemoveCommandBuffer(event,cb)
 if cb==detail then detail=nil else oldRemove(self,event,cb) end
end
local imported=object{vertexCount=6,name="Arm",isReadable=false,subMeshCount=1}
r.sharedMesh=imported;r.m_CachedPtr=777;r.localToWorldMatrix={m03=-15.845}
local preRender,hookCalls,renderFrame=nil,0,0
function il2cpp.hook(k,name,n,pre,post)
 assert(k=="Camera" and name=="FireOnPreRender" and n==1 and not pre)
 hookCalls=hookCalls+1;preRender=post;return 0
end
r.transform=object{}
function r:BakeMesh(mesh,scale)
 assert(mesh~=imported and renderFrame==poses+1)
 -- 8D BakeMesh(false) strips only translation and rotation. Test a
 -- world-space point so applying parent scale twice cannot pass.
 local m=self.transform.localToWorldMatrix
 mesh.y=scale and .375/m.m11 or .375
 mesh.z=scale and -.25/m.m22 or -.25
 poses=poses+1;mesh.pose=poses;mesh.vertexCount=6
end
local bake=r.BakeMesh
function il2cpp.new(c,...)
 if c=="Mesh" then
  created=created+1
  local m=object{owned=true,isReadable=true,vertices={}}
  function m:GetTriangles(i)assert(i==0 or i==1);return {0,1,2,3,4,5}end
  function m:SetTriangles(t,i,calc)assert(i>=1 and i<=7 and #t==3 and not calc)end
  return m
 end
 local x=oldNew(c,...)
 if c=="Rendering.CommandBuffer" then
  function x:DrawMesh(mesh,matrix,mask,slot,pass)
   if self.shadowTarget then
    if failRear then error("simulated rear draw failure") end
    assert(mask.shader==sh and self.occluder==mesh.pose and slot<2 and pass==0)
    assert(mask._Color.b==1 and mask._Color.g<mask._Color.r and mask._VertexColors==0)
    assert(mask._ZWrite==0 and mask._FOG_OFF and not mask.VERTEX_LIGHTING)
    assert(not stencil or (mask._Stencil==0 and mask._StencilComp==3 and mask._StencilOp==0))
    local src=r.transform.localToWorldMatrix
    local scale=stencil and 1 or 3
    local z=src.m03-camera.cameraToWorldMatrix.m03
    local dy=math.abs(camera.projectionMatrix.m11)
    assert(matrix.m00==scale and matrix.m03==camera.cameraToWorldMatrix.m03+scale*z)
    assert(math.abs((matrix.m23/scale-src.m23)*dy/z-.062)<.00001)
    assert(math.abs(matrix.m20/scale*dy-.062)<.00001)
    shadows=shadows+1
    return
   end
   assert(matrix==r.transform.localToWorldMatrix and mesh.pose==poses and mask.ENEMY and pass==0)
   if mask._ZWrite==1 then assert(self.private and slot<=1 and mask._Stencil==1 and mask._StencilOp==2);self.occluder=mesh.pose;return end
   assert(slot<=7 and self.occluder==mesh.pose and mask._ZWrite==0)
   assert(matrix.m03==renderFrame)
   assert(math.abs(mesh.y*matrix.m11-.375)<1e-6 and math.abs(mesh.z*matrix.m22+.25)<1e-6,
          "double-scaled HUD mask")
   if slot==1 then inner=inner+1 end
  end
 end
 return x
end
function _hud_surface_masks(v,i)assert(#i==6);topology=topology+1;return {{0,1,2},{3,4,5},{0,1,2}}end
events={{8,image},{8,mat,"@primary",image}};scene.CurrentScene="Detail";p.distance=1
go.activeInHierarchy=true;otherGo.activeInHierarchy=false
for i=1,10 do
 r.transform.localToWorldMatrix={m03=-1}
 on_update(i==1 and .3 or .05)
 assert(preRender and hookCalls==1 and inner==i-1,logs[#logs])
 preRender(nil,nil,object{})
 assert(poses==i-1,"unrelated camera triggered a bake")
 -- The rig and its non-uniformly scaled HUD parent move after Update.
 renderFrame=i
 r.transform.localToWorldMatrix={m03=i,m11=i%2==0 and 18.785 or 1.5,m22=i%2==0 and 21.45 or 1.7}
 preRender(nil,nil,camera)
end
assert(camera.buffer and detail and topology==1 and poses==10 and inner==10,logs[#logs])
assert(detail.passes[1]==3 and imported.subMeshCount==1)
assert(detail.primary.a==1 and camera.buffer.tint.a==1 and detail.tint.a==.6 and #detail.passes==3)
p.outlineMat.GetColor=function()return {r=.35,g=.4,b=.95,a=.8}end
on_update(.12)
assert(detail.tint.r==1) -- captured by the mock on the previous draw
go.activeInHierarchy=false;preRender(nil,nil,camera)
assert(inner==10 and not detail.blit,"late hide left stale contours")
go.activeInHierarchy=true;renderFrame=11;r.transform.localToWorldMatrix.m03=11;preRender(nil,nil,camera)
assert(poses==11 and inner==11 and topology==1)
assert(detail.tint.r==.35 and detail.tint.b==.95 and detail.primary.a==.8 and detail.tint.a==.8*.6)
go.activeInHierarchy=false;on_update(.01);assert(not camera.buffer and not detail)
go.activeInHierarchy=true;renderFrame=12;r.transform.localToWorldMatrix.m03=12
on_update(.12);preRender(nil,nil,camera)
assert(topology==1 and inner==12,"swap rebuilt topology")
go.activeInHierarchy=false;on_update(.01)
function r:BakeMesh()error("bake unavailable")end
go.activeInHierarchy=true;on_update(.12);preRender(nil,nil,camera)
assert(camera.buffer and not detail,"skinning failure must preserve native silhouette")
on_shutdown();assert(cbCount==0 and created==destroyed)
preRender(nil,nil,camera);assert(inner==12 and cbCount==0 and hookCalls==1)
print("PASS HUD pre-render timing, single application of nonuniform rig scale, cached topology, late hide, native mask fallback and cleanup")

-- Some builds cannot install the static camera hook. Check both fallback
-- paths with a fresh loader environment and a live weapon.
for _,fallback in ipairs({true,false}) do
 local callback
 function il2cpp.hook(k,name,n,pre,post)
  if k=="Camera" then error("camera hook unavailable") end
  assert(k=="PostProcessV2_Handler" and name=="OnPreRenderCallback" and n==1 and not pre)
  if fallback then callback=post;return 1 end
  error("handler unavailable")
 end
 r.BakeMesh=bake
 renderFrame=poses+1
 r.transform.localToWorldMatrix.m03=renderFrame
 dofile("loader/builtin/render.lua")
 events={{8,image},{8,mat,"@primary",image}}
 on_update(.2)
 if callback then callback(p,nil,camera) end
 assert(camera.buffer and (detail~=nil)==fallback,logs[#logs])
 on_shutdown();assert(cbCount==0 and created==destroyed)
end
print("PASS camera hook fallback and native silhouette without hooks")

-- 8D GreenArm and Hook share a VertexLit texture on a detached root.
local mobile=object{name="Mobile/VertexLit",isSupported=true}
local green=object{shader=mobile,mainTexture=image}
local hookRoot=object{GetComponentsInChildren=function()return {r}end}
local hookArm=object{transform={root={gameObject=hookRoot}}}
function root:GetComponentsInChildren()return {}end
function il2cpp.find_object(k)if k=="HookArm" then return hookArm end end
C["UnityEngine.Shader"].Find=function(n)assert(n=="ULTRAKILL/Master");return sh end
function il2cpp.hook(_,_,_,_,post)preRender=post;return 0 end
r.sharedMaterials={green}
renderFrame=poses+1;r.transform.localToWorldMatrix.m03=renderFrame
dofile("loader/builtin/render.lua")
events={{8,image},{8,green,"@primary",image}}
on_update(.2);preRender(nil,nil,camera)
assert(camera.buffer and detail and poses==renderFrame and green.shader==mobile)
on_shutdown();assert(cbCount==0 and created==destroyed)

-- A rigid readable attachment is copied once and follows its transform.
local filter=object{sharedMesh=imported}
function go:GetComponent(k)assert(k=="MeshFilter");return filter end
imported.isReadable=true;r.sharedMesh=nil
local copies=0
C["UnityEngine.Object"].Instantiate=function(src)
 assert(src==imported);copies=copies+1
 local mesh=il2cpp.new("Mesh")
 mesh.vertexCount=src.vertexCount;mesh.pose=poses
 mesh.y=.375/r.transform.localToWorldMatrix.m11;mesh.z=-.25/r.transform.localToWorldMatrix.m22
 return mesh
end
dofile("loader/builtin/render.lua")
events={{8,image},{8,green,"@primary",image}}
on_update(.2);preRender(nil,nil,camera);preRender(nil,nil,camera)
assert(camera.buffer and detail and copies==1 and imported.subMeshCount==1,logs[#logs])
on_shutdown();assert(cbCount==0 and created==destroyed)
print("PASS detached Whiplash, private Master mask, static attachment reuse")

-- Weapon + firing arm + fist + extended Whiplash, above the old total cap.
local group,bakes={},0
for i,n in ipairs({1384,197,1906,2896,2507,150}) do
 local part=object{enabled=true,gameObject=go,transform=r.transform,
   sharedMesh=object{vertexCount=n,subMeshCount=1},sharedMaterials={i>=5 and green or mat}}
 function part:BakeMesh(mesh,useScale)
  assert(useScale);bakes=bakes+1;mesh.vertexCount=n;mesh.pose=poses
  mesh.y=.375/self.transform.localToWorldMatrix.m11;mesh.z=-.25/self.transform.localToWorldMatrix.m22
 end
 group[i]=part
end
function hookRoot:GetComponentsInChildren()return group end
dofile("loader/builtin/render.lua")
events={{8,image},{8,green,"@primary",image},{8,mat,"@primary",image}}
on_update(.2);preRender(nil,nil,camera)
assert(bakes==#group and detail and #detail.passes==3,logs[#logs])
on_shutdown();assert(cbCount==0 and created==destroyed)
print("PASS combined 9040-vertex loadout, three detail passes")

-- Two active material slots must not cause duplicate animation bakes.
local multi=group[1]
multi.sharedMaterials={mat,mat}
multi.sharedMesh.subMeshCount=2
group={multi}
local before=bakes
dofile("loader/builtin/render.lua")
events={{8,image},{8,mat,"@primary",image}}
for i=1,60 do on_update(.016);preRender(nil,nil,camera) end
assert(bakes-before==60 and detail and #detail.passes==3,logs[#logs])
on_shutdown();assert(cbCount==0 and created==destroyed)
print("PASS 60 bakes for 60 dual-slot frames")

-- Camera right points along world Z. Both slots must follow camera movement.
C["UnityEngine.Shader"].Find=function(n)assert(n=="ULTRAKILL/Master");return sh end
local rt={SupportsStencil=function(t)assert(t.depth==24);return stencil end}
C["UnityEngine.RenderTexture"]=rt
local make=il2cpp.new
function il2cpp.new(k,...)return make(k==rt and "RenderTexture" or k,...)end
camera.cameraToWorldMatrix={m00=0,m10=0,m20=1,m02=-1,m12=0,m22=0,m03=0,m13=0,m23=0}
camera.projectionMatrix={m32=-1,m11=1}
local m=r.transform.localToWorldMatrix
m.m00,m.m01,m.m02,m.m10,m.m12,m.m13,m.m20,m.m21,m.m23=1,0,0,0,0,0,0,0,2
for _,supported in ipairs({true,false}) do
 stencil=supported
 shadows=0;before=bakes
 dofile("loader/builtin/render.lua")
 events={{8,image},{8,mat,"@primary",image}}
 failRear=true
 on_update(.016);preRender(nil,nil,camera)
 assert(shadows==0 and camera.buffer and #detail.passes==3 and logs[#logs]:match("simulated rear"))
 failRear=false
 for i=1,10 do
  camera.cameraToWorldMatrix.m03=renderFrame-i
  camera.projectionMatrix.m11=1+i/10
  on_update(i==1 and 1.1 or .016);preRender(nil,nil,camera)
  assert(shadows==2*i and bakes-before==i+1 and #detail.passes==3,logs[#logs])
 end
 on_shutdown();assert(cbCount==0 and created==destroyed)
end
print("PASS rear stencil and depth paths, retry, FOV, dual-slot reuse and cleanup")
