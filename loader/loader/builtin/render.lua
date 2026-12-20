-- Android 8D. The world camera has an assist target, but the HUD camera
-- renders straight to the color buffer. Use the game's own Master mask and
-- OutlinePx pass on that camera. Never mutate a game's material or renderer.
local C = setmetatable({}, {__index=function(t,n)
    local k=assert(il2cpp.class("UnityEngine."..n),n)
    rawset(t,n,k)
    return k
end})
local EVENT=20 -- CameraEvent.AfterEverything, before the virtual camera
local textures,explicit,blocks={},{},{}
local scratchBlock
local pending,ring,cursor={},{},0
local ctx,post,scene,outlineId,roots
local watched={}
local controllers={"NewMovement","GunControl","FistControl","HookArm"}
local untilCheck,untilDiscovery,elapsed=0,0,0
local lastError,announced
local function alive(o)
    if not o or type(o)=="function" then return false end
    local ptr=o.m_CachedPtr
    return type(ptr)=="number" and ptr~=0
end
local function id(o) return o:GetInstanceID() end
local function destroy(x)
    if x then pcall(function() C.Object.Destroy(x) end) end
end
-- Authors supply the actual light map. The caller owns the returned copy.
-- No synthesized map, inherited albedo emission, or edits to shared materials.
function il2cpp.emissive_material(source,lightMap,color)
    local copy
    local ok,err=pcall(function()
        assert(alive(source) and alive(lightMap),"expected a live material and emission texture")
        local sh=source.shader
        assert(alive(sh) and sh.name=="ULTRAKILL/Master" and sh.isSupported,"Master required")
        assert(source:HasProperty("_EmissiveTex") and source:HasProperty("_UseAlbedoAsEmissive")
            and (not color or source:HasProperty("_EmissiveColor")),"emission properties unavailable")
        copy=il2cpp.new(C.Material,source)
        copy:EnableKeyword("EMISSIVE")
        copy:SetInt("_UseAlbedoAsEmissive",0)
        copy:SetTexture("_EmissiveTex",lightMap)
        if color then copy:SetColor("_EmissiveColor",color) end
        assert(copy:IsKeywordEnabled("EMISSIVE") and copy:GetTexture("_EmissiveTex")==lightMap and
               copy:GetFloat("_UseAlbedoAsEmissive")==0,"emission binding failed")
    end)
    if not ok then destroy(copy);return nil,tostring(err) end
    return copy
end
local maskMaterial
-- OutlinePx reads a binary mask. Submesh silhouettes alone miss hard
-- edges inside a single skinned hand or weapon. Use only its own triangles.
local function clearDetail(a)
    if a.detailCB then
        local cb=a.detailCB
        pcall(function()cb:Clear()end)
        if a.detailAttached then
            pcall(function()a.cam:RemoveCommandBuffer(EVENT,cb)end)
        end
        pcall(function()cb:Dispose()end)
    end
    for _,v in pairs(a.surfaces or {}) do destroy(v.mesh) end
    a.surfaces=nil;a.detailCB=nil;a.detailAttached=nil;a.detailDraws=nil
end
local function visible(r,go)
    return go.activeInHierarchy and r.enabled and go.layer==13 and r.forceRenderingOff~=true
end
local function pose(s,v)
    local r=v.r
    local group=s.group
    if not group.posed and (not alive(r) or not visible(r,v.go) or (v.filter or r).sharedMesh~=v.mesh) then return false end
    local mesh=group.mesh
    if not mesh then
        if v.skinned then
            mesh=il2cpp.new(C.Mesh)
            group.mesh=mesh
            if mesh.MarkDynamic then mesh:MarkDynamic() end
        else
            mesh=C.Object.Instantiate(v.mesh)
            assert(alive(mesh) and mesh~=v.mesh,"cannot copy static mesh")
            group.mesh=mesh
        end
    end
    -- All slots of a renderer share a single pose. Keep imported submeshes
    -- intact and append disjoint ranges for their private mask indices.
    if not group.posed then
        if v.skinned then r:BakeMesh(mesh,true) end
        group.matrix=assert(r.transform.localToWorldMatrix,"missing mesh transform")
        if not group.sized or v.skinned then
            mesh.subMeshCount=group.count
            group.sized=true
        end
        group.posed=true
    end
    s.mesh=mesh
    s.matrix=group.matrix
    if not s.indices then
        assert(mesh.vertexCount==v.mesh.vertexCount and mesh.isReadable,"unreadable bake")
        -- Cache only topology. The camera context owns a bounded ring,
        -- never a previous weapon's pose, renderer or command buffer.
        local key=id(v.mesh).."/"..v.slot.."/"..mesh.vertexCount
        local cache=ctx.topology
        local hit=cache[key]
        if hit and hit.source==v.mesh then
            s.indices=hit.indices
        else
            s.indices=_hud_surface_masks(mesh.vertices,mesh:GetTriangles(v.slot))
            if not s.indices then return nil end
            local pos=(cache.pos or 0)%24+1
            if cache[pos] then cache[cache[pos]]=nil end
            cache.pos=pos;cache[pos]=key
            cache[key]={source=v.mesh,indices=s.indices}
        end
        s.material=maskMaterial(ctx,v.sh,v.cull)
    end
    -- A rigid attachment only needs a new world matrix after its first draw.
    if not v.skinned and s.uploaded then return true end
    for i,tri in ipairs(s.indices) do mesh:SetTriangles(tri,s.first+i-1,false) end
    s.uploaded=true
    return true
end
-- Keep the silhouette and primary boundaries at full native opacity.
-- Only the high bit carries the softer fold accents.
local function setFoldTint(m,c)
    m:SetColor("_OutlineColor",{r=c.r,g=c.g,b=c.b,a=c.a*.6})
end
-- Reuse the loaded 8D Master. Its unlit, fog-off variant multiplies
-- _Color by the default white texture. Keep this material private.
local function initRear(a,sh)
    local ok,supported=pcall(C.RenderTexture.SupportsStencil,a.targets[1])
    local stencil=ok and supported==true
    local m=il2cpp.new(C.Material,sh)
    a.rear=m
    m:DisableKeyword("VERTEX_LIGHTING")
    m:DisableKeyword("_FOG_ON")
    m:DisableKeyword("_FOG_TRANSPARENT")
    m:EnableKeyword("_FOG_OFF")
    m:SetFloat("_VertexColors",0)
    m:SetFloat("_ZWrite",0)
    m:SetFloat("_CullMode",0)
    m:SetColor("_Color",{r=.85,g=.79,b=1,a=1})
    if stencil then
        -- Equal to background (0), Keep. Only the private prepass writes 1.
        m:SetFloat("_Stencil",0)
        m:SetFloat("_StencilComp",3)
        m:SetFloat("_StencilOp",0)
    end
    a.rearStencil=stencil
end

-- Shear along camera right by a fraction of clip W. The offset stays
-- proportional to screen height across FOV, model scale and distance.
local function shiftPose(g,m,c,k,scale)
    local d=g.rearMatrix or {m30=0,m31=0,m32=0,m33=1}
    local x,y,z=m.m03-c.m03,m.m13-c.m13,m.m23-c.m23
    local u=k*(c.m02*m.m00+c.m12*m.m10+c.m22*m.m20)
    local v=k*(c.m02*m.m01+c.m12*m.m11+c.m22*m.m21)
    local w=k*(c.m02*m.m02+c.m12*m.m12+c.m22*m.m22)
    local t=k*(c.m02*x+c.m12*y+c.m22*z)
    d.m00,d.m01,d.m02=m.m00*scale+c.m00*u,m.m01*scale+c.m00*v,m.m02*scale+c.m00*w
    d.m10,d.m11,d.m12=m.m10*scale+c.m10*u,m.m11*scale+c.m10*v,m.m12*scale+c.m10*w
    d.m20,d.m21,d.m22=m.m20*scale+c.m20*u,m.m21*scale+c.m20*v,m.m22*scale+c.m20*w
    d.m03,d.m13,d.m23=c.m03+x*scale+c.m00*t,c.m13+y*scale+c.m10*t,c.m23+z*scale+c.m20*t
    g.rearMatrix=d
    g.shifted=true
end
local rearAnnounced
local function rear(a,cb,list)
    local c=a.cam.cameraToWorldMatrix
    local p=a.cam.projectionMatrix
    if not c or not p then return end
    assert(p.m32~=0 and p.m11~=0,"invalid perspective HUD projection")
    if not a.rear then initRear(a,list[1].sh) end
    -- On depth-only targets move the copy behind the model, preserving
    -- projected size. With stencil the original depth range is unchanged.
    local scale=a.rearStencil and 1 or 3
    local k=.062*scale*p.m32/math.abs(p.m11)
    cb:SetRenderTarget(a.output,a.private[1])
    for _,v in ipairs(list) do
        local s=v.surface
        if s and s.ready then
            local g=s.group
            if not g.shifted then shiftPose(g,s.matrix,c,k,scale) end
            cb:DrawMesh(s.mesh,g.rearMatrix,a.rear,v.slot,0)
        end
    end
    if not rearAnnounced then
        log("HUD rear recorded: Master / "..(a.rearStencil and "stencil" or "depth"))
        rearAnnounced=true
    end
    return true
end
local function drawDetails(a)
    local list=a.detailDraws
    if not list or a.detailFailed then return end
    local maxPass=0
    local cb=a.detailCB
    if cb and not a.cleared then cb:Clear() end
    a.cleared=false
    for _,group in pairs(a.surfaces) do group.posed=false;group.shifted=false end
    for _,v in ipairs(list) do
        local s=v.surface
        if s then s.ready=false end
        if s and not s.failed then
            local ok,ready=pcall(pose,s,v)
            if ok and ready then
                s.ready=true;maxPass=math.max(maxPass,#s.indices)
            elseif not ok or ready==nil then
                if not ok then log("HUD surfaces skipped: "..tostring(ready)) end
                s.indices=nil;s.failed=true
            end
        end
    end
    if maxPass==0 then return end
    if maxPass==3 and not a.foldComposite then
        local m=il2cpp.new(C.Material,a.shader)
        a.foldComposite=m
        m:SetFloat("_DebugOutlineData",0)
        m:SetFloat("_OutlinesEnabled",1)
        setFoldTint(m,a.color or {r=1,g=1,b=1,a=1})
    end
    if not cb then
        cb=il2cpp.new(C["Rendering.CommandBuffer"])
        a.detailCB=cb
        cb.name="Cat Loader / HUD surfaces"
        cb:Clear()
    end
    -- The live skin and CPU bake can differ by a depth ULP. Use the
    -- exact same posed vertices for visibility and surface bits. Keep
    -- the HUD depth read-only and preserve occlusion between parts.
    cb:SetRenderTarget(a.colors,a.private[1])
    cb:ClearRenderTarget(true,true,{r=0,g=0,b=0,a=0})
    for _,v in ipairs(list) do
        local s=v.surface
        if s and s.ready then
            cb:DrawMesh(s.mesh,s.matrix,v.depthMaterial,v.slot,0)
        elseif alive(v.r) and visible(v.r,v.go) then
            cb:DrawRenderer(v.r,v.depthMaterial,v.slot,0)
        end
    end
    if not a.retryRear or elapsed>=a.retryRear then
        local ok,drawn=pcall(rear,a,cb,list)
        if not ok then
            if not a.retryRear then log("HUD rear pass: "..tostring(drawn)) end
            a.retryRear=elapsed+1
            if a.rearStencil==nil then destroy(a.rear);a.rear=nil end
        else
            a.retryRear=nil
        end
        if not ok or drawn then cb:SetRenderTarget(a.colors,a.private[1]) end
    end
    for i=1,maxPass do
        if i>1 then cb:SetRenderTarget(a.colors,a.private[1]) end
        cb:ClearRenderTarget(false,true,{r=0,g=0,b=0,a=0})
        for _,v in ipairs(list) do
            local s=v.surface
            if s and s.ready and s.indices[i] then
                cb:DrawMesh(s.mesh,s.matrix,s.material,s.first+i-1,0)
            end
        end
        cb:Blit(a.targets[2],a.output,i==3 and a.foldComposite or a.composite,3)
    end
    cb:SetRenderTarget(a.output,a.z)
    if not a.detailAttached then
        a.cam:AddCommandBuffer(EVENT,cb)
        a.detailAttached=true
        -- Composite the bright outer boundary last, over the rear layer.
        a.cam:RemoveCommandBuffer(EVENT,a.cb)
        a.cam:AddCommandBuffer(EVENT,a.cb)
    end
end
-- Static Camera.FireOnPreRender post hooks receive (nil, result, camera).
-- Sample after LateUpdate and animation, just before this camera consumes
-- its command buffers. Never draw an Update-time pose with a later view.
local renderHook
local function beforeRender(_,_,cam)
    local a=ctx
    if not a or cam~=a.cam or not a.attached or not a.detailDraws then return end
    local drawn,why=pcall(drawDetails,a)
    if not drawn then
        clearDetail(a);a.detailFailed=true
        log("HUD surface pass unavailable: "..tostring(why))
    end
end
local function prepareDetail(a,draws)
    if not _hud_surface_masks or a.detailFailed then return end
    a.surfaces={}
    -- A gun, the firing arm, a fist and a deployed hook can coexist.
    -- Preserve the native per-mesh cap independently of the combined cap.
    local budget=16384
    for _,v in ipairs(draws) do
        if v.skinned or (v.filter and v.mesh.isReadable) then
            local size=v.mesh.vertexCount
            local group=a.surfaces[v.rid]
            if not group and size and size>=3 and size<=8192 and size<=budget then
                budget=budget-size
                group={count=v.mesh.subMeshCount,slots={}}
                a.surfaces[v.rid]=group
            end
            if group and not group.slots[v.slot] then
                group.slots[v.slot]=true
                v.surface={group=group,first=group.count}
                group.count=group.count+3
            end
        end
    end
    if not next(a.surfaces) then return end
    if renderHook==nil then
        local ok,h=pcall(il2cpp.hook,C.Camera,"FireOnPreRender",1,nil,beforeRender)
        if not ok or not h then
            -- Same fallback as the loader's shader clock. The handler is an
            -- instance method but the camera is still the third post argument.
            ok,h=pcall(il2cpp.hook,il2cpp.class("PostProcessV2_Handler"),
                       "OnPreRenderCallback",1,nil,beforeRender)
        end
        renderHook=ok and h or false
        if not renderHook then log("HUD surfaces unavailable: "..tostring(h)) end
    end
    if renderHook then
        for _,v in ipairs(draws) do v.depthMaterial=maskMaterial(a,v.sh,v.cull,true) end
        a.detailDraws=draws
    end
end
local function detach()
    local a=ctx
    if not a or not a.cb then return end
    clearDetail(a)
    if a.attached then
        local ok=pcall(function()
            if alive(a.cam) then a.cam:RemoveCommandBuffer(EVENT,a.cb) end
        end)
        if not ok then pcall(function()a.cb:Clear()end) end
        a.attached=false
    end
    a.signature=nil
end
local function release()
    watched={}
    local a=ctx
    if not a then return end
    detach()
    ctx=nil
    if a.cb then pcall(function() a.cb:Dispose() end) end
    for _,m in pairs(a.materials) do destroy(m) end
    destroy(a.rear)
    destroy(a.foldComposite)
    destroy(a.composite)
    for _,t in ipairs(a.targets) do
        pcall(function()t:Release()end)
        destroy(t)
    end
end
local function allocate(a)
    local rti=C["Rendering.RenderTargetIdentifier"]
    local function target(depth)
        local t=il2cpp.new(C.RenderTexture,a.width,a.height,depth or 0)
        a.targets[#a.targets+1]=t
        t.filterMode=0
        assert(t:Create(),"render target allocation failed")
        return t
    end
    local scratch=target(_hud_surface_masks and 24 or 0)
    local mask=target()
    a.colors=il2cpp.array(rti,{rti.op_Implicit(scratch),rti.op_Implicit(mask)})
    a.private={rti.op_Implicit(scratch),rti.op_Implicit(mask)}
    a.output=rti.op_Implicit(a.main)
    a.z=rti.op_Implicit(a.depth)
    a.composite=il2cpp.new(C.Material,a.shader)
    a.composite:SetFloat("_DebugOutlineData",0)
    a.composite:SetFloat("_OutlinesEnabled",1)
    assert(a.composite.passCount>=4 and a.composite:GetFloat("_OutlinesEnabled")==1,"OutlinePx unavailable")
    a.cb=il2cpp.new(C["Rendering.CommandBuffer"])
    a.cb.name="Cat Loader / HUD assist"
end
maskMaterial=function(a,shader,cull,write)
    local key=id(shader).."/"..cull..(write and "/depth" or "")
    local m=a.materials[key]
    if m then return m end
    -- Only this private material selects the native mask-producing variant.
    -- Neither a global keyword nor the skin's lighting changes.
    m=il2cpp.new(C.Material,shader)
    a.materials[key]=m
    m:DisableKeyword("_FOG_OFF")
    m:DisableKeyword("_FOG_TRANSPARENT")
    m:EnableKeyword("_FOG_ON")
    m:EnableKeyword("ENEMY")
    m:SetFloat("_ZWrite",write and 1 or 0)
    if write then
        m:SetFloat("_Stencil",1)
        m:SetFloat("_StencilComp",8)
        m:SetFloat("_StencilOp",2)
    end
    m:SetFloat("_CullMode",cull)
    m:SetFloat("_Outline",1)
    assert(m:IsKeywordEnabled("ENEMY") and m:GetFloat("_Outline")==1 and m:GetFloat("_ZWrite")== (write and 1 or 0),
           "Master cannot emit the requested depth mask")
    return m
end
-- Mirror PostProcessV2_Handler.SetupOutlines. Keep uniforms on private
-- materials, one per recorded distance, so later passes cannot change them.
local steps={8,4,2,1,0.5}
local function configureDistance(a,width)
    if width<=1 or a.noDistance then return 1 end
    if a.distance==width then return width end
    local ok=pcall(function()
        for i,step in ipairs(steps) do
            if not a.materials[i] then
                local m=il2cpp.new(C.Material,a.shader)
                a.materials[i]=m
                m:SetFloat("_TestDistance",step)
                assert(m:GetFloat("_TestDistance")==step)
            end
        end
        -- One distance unit is 1/16, stored as 16/255 in an 8-bit target.
        -- Leave 1.0 reserved for the shader's unreachable-distance sentinel.
        local threshold=math.min(15,width)*256/255
        a.composite:SetFloat("_OutlineDistance",threshold)
        assert(math.abs(a.composite:GetFloat("_OutlineDistance")-threshold)<.001)
    end)
    if not ok then
        a.noDistance=true
        log("HUD assist: distance uniforms unavailable, using native single-pixel pass")
        return 1
    end
    a.distance=width
    return width
end
local function wideOutline(a,cb)
    -- Same two private targets as the mask pass. Never sample the destination.
    cb:Blit(a.targets[2],a.private[1],a.composite,0)
    local src=1
    for i=1,#steps do
        cb:Blit(a.targets[src],a.private[3-src],a.materials[i],1)
        src=3-src
    end
    cb:Blit(a.targets[src],a.output,a.composite,2)
end
-- Unique nonzero bit sets separate touching slots. Order sparse masks
-- first to avoid drawing extra geometry on common two- and four-part guns.
local membership={1}
local function maskCount(n)
    local groups=1
    while (1<<groups)<=n do
        local bit=1<<groups
        if not membership[bit] then
            membership[bit]=bit
            for i=1,bit-1 do membership[bit+i]=bit|membership[i] end
        end
        groups=groups+1
    end
    return groups
end
local function record(a,draws,signature)
    local width=configureDistance(a,math.min(15,math.max(1,tonumber(post.distance) or 1)))
    signature=width..":"..signature
    if a.signature==signature and a.attached then return end
    detach()
    local cb=a.cb
    cb:Clear()
    -- A union erases every boundary between touching renderers. Only split
    -- real renderer/submesh draws. Bound the number of fullscreen passes.
    table.sort(draws,function(x,y)
        if x.rid~=y.rid then return x.rid<y.rid end
        return x.order<y.order
    end)
    local groups=maskCount(#draws)
    local function mask(bit)
        cb:SetRenderTarget(a.colors,a.z)
        cb:ClearRenderTarget(false,true,{r=0,g=0,b=0,a=0})
        for i,v in ipairs(draws) do
            local code=membership[i]
            if bit==0 or (code & bit)~=0 then
                cb:DrawRenderer(v.r,maskMaterial(a,v.sh,v.cull),v.slot,0)
            end
        end
    end
    if width>1 then
        mask(0)
        wideOutline(a,cb)
    end
    if width==1 or groups>1 then
        for group=1,groups do
            mask(1 << (group-1))
            cb:Blit(a.targets[2],a.output,a.composite,3)
        end
    end
    cb:SetRenderTarget(a.output,a.z)
    a.attached=true
    a.cam:AddCommandBuffer(EVENT,cb)
    a.signature=signature
    local ok,err=pcall(prepareDetail,a,draws)
    if not ok then
        clearDetail(a);a.detailFailed=true
        log("HUD surfaces unavailable: "..tostring(err))
    end
    if not announced then
        log("HUD assist attached using native OutlinePx, width="..width..", slots="..#draws)
        announced=true
    end
end
-- 8D uses Mobile/VertexLit for both Whiplash renderers. Only the
-- private mask needs Master. Never assign it to the original material.
local master
local function eligible(sh)
    return alive(sh) and (sh.name=="ULTRAKILL/Master" or sh.name=="Mobile/VertexLit")
end
local function consume(events)
    if not events then return false end
    local dirty=false
    if not outlineId then outlineId=C.Shader.PropertyToID("_Outline") end
    for _,e in ipairs(events) do
        local owner,obj,key,v=e[1],e[2],e[3],e[4]
        if key=="@block" and alive(obj) then
            local rid=id(obj)
            if obj.gameObject.layer==13 then
                local was=blocks[rid]
                scratchBlock=scratchBlock or il2cpp.new(C.MaterialPropertyBlock)
                if v==-1 then obj:GetPropertyBlock(scratchBlock)
                else obj:GetPropertyBlock(scratchBlock,v) end
                local value
                if scratchBlock:HasFloat(outlineId) then value=scratchBlock:GetFloat(outlineId)>.75 end
                if value~=nil or was then
                    if not was then was={obj=obj,slots={}};blocks[rid]=was end
                    local old=was.slots[v]
                    if not old or old.value~=value or old.owner~=owner then dirty=true end
                    if value==nil then was.slots[v]=nil
                    else was.slots[v]={value=value,owner=owner} end
                    if not next(was.slots) then blocks[rid]=nil end
                end
            end
        elseif key==nil and alive(obj) then
            -- Do not retain icons or scan the scene just because an image loaded.
            local k=id(obj)
            cursor=cursor%512+1
            if ring[cursor] and pending[ring[cursor]]==cursor then pending[ring[cursor]]=nil end
            ring[cursor]=k; pending[k]=cursor
        elseif key=="@primary" and alive(obj) and alive(v) and pending[id(v)] then
            local sh=obj.shader
            if eligible(sh) and obj.mainTexture==v then
                local tid=id(v)
                local old=textures[tid]
                if not old or old.owner~=owner or old.obj~=v then dirty=true end
                textures[tid]={owner=owner,obj=v}
            end
        elseif (key=="_Outline" or key==outlineId) and alive(obj) then
            local mid,enabled=id(obj),(tonumber(v) or 0)>.75
            local old=explicit[mid]
            if not old or old.enabled~=enabled or old.obj~=obj or old.owner~=owner then dirty=true end
            explicit[mid]={owner=owner,enabled=enabled,obj=obj}
        end
    end
    return dirty
end
local function prune(pool,owners)
    local function live(owner)
        if owners[owner]==nil then owners[owner]=_render_owner_alive(owner) end
        return owners[owner]
    end
    for k,item in pairs(pool) do
        if item.slots then
            for i,slot in pairs(item.slots) do
                if not live(slot.owner) then item.slots[i]=nil end
            end
        end
        if not alive(item.obj) or (item.slots and not next(item.slots)) or
           (item.owner and not live(item.owner)) then pool[k]=nil end
    end
end
-- Unity uses a per-slot block instead of the renderer block when present.
-- Read the applied copy, never retain a mod's reusable property block.
local function selected(m,r,rid,index)
    if blocks[rid] and (blocks[rid].slots[index] or blocks[rid].slots[-1]) then
        if r.HasPropertyBlock and r:HasPropertyBlock() then
            scratchBlock=scratchBlock or il2cpp.new(C.MaterialPropertyBlock)
            r:GetPropertyBlock(scratchBlock,index)
            local slot=index
            if scratchBlock.isEmpty then r:GetPropertyBlock(scratchBlock);slot=-1 end
            if blocks[rid].slots[slot] and scratchBlock:HasFloat(outlineId) then return scratchBlock:GetFloat(outlineId)>.75 end
        end
    end
    local state=explicit[id(m)]
    if state and state.obj==m then return state.enabled end
    local tex=m.mainTexture
    local item=alive(tex) and textures[id(tex)]
    return item and item.obj==tex
end
-- DrawRenderer does not honor GameObject visibility changes after recording.
-- Check only known skinned HUD objects between the more expensive scene scans.
local function changed()
    for _,v in pairs(watched) do
        if not alive(v.r) or visible(v.r,v.go)~=v.shown then return true end
    end
    return false
end
local function gather(r,draws,parts,seen)
    if not alive(r) then return end
    local go=r.gameObject
    if not go or go.layer~=13 then return end
    local rid=id(r)
    if seen[rid] then return end
    seen[rid]=true
    watched[rid]=nil
    local materials=r.sharedMaterials
    if type(materials)~="table" then return end
    local mesh,skinned,filter
    for i,m in pairs(materials) do
        if alive(m) then
            local sh=m.shader
            if eligible(sh) and sh.isSupported and selected(m,r,rid,i-1) then
                local mobile=sh.name=="Mobile/VertexLit"
                if mobile then
                    if not alive(master) then master=C.Shader.Find("ULTRAKILL/Master") end
                    if not alive(master) or not master.isSupported then return end
                    sh=master
                else master=sh end
                if not mesh then
                    mesh=r.sharedMesh
                    skinned=alive(mesh)
                    if not skinned then
                        filter=go:GetComponent(C.MeshFilter)
                        mesh=filter and filter.sharedMesh
                    end
                end
                if alive(mesh) and mesh.subMeshCount>0 then
                    -- Unity draws excess materials over the final submesh.
                    local slot=math.min(i,mesh.subMeshCount)-1
                    local shown=visible(r,go)
                    watched[rid]={r=r,go=go,shown=shown}
                    if not shown then return end
                    local cull=mobile and 2 or m:GetFloat("_CullMode")
                    draws[#draws+1]={r=r,go=go,rid=rid,sh=sh,slot=slot,order=i,cull=cull,mesh=mesh,skinned=skinned,filter=filter}
                    parts[#parts+1]=table.concat({rid,id(mesh),i,slot,id(sh),cull},"/")
                end
            end
        end
    end
end
local function discover(cam)
    roots={}
    local function add(o)
        if alive(o) then
            local root=o.transform.root.gameObject
            roots[id(root)]={root=root}
        end
    end
    add(cam)
    -- Arms and swapped weapons can be parented outside the camera/player.
    for _,name in ipairs(controllers) do
        local k=il2cpp.class(name)
        if k then add(il2cpp.find_object(k)) end
    end
    untilDiscovery=elapsed+3
end
local function sample(swapped)
    local owners={}
    prune(textures,owners);prune(explicit,owners);prune(blocks,owners)
    if not next(textures) and not next(explicit) and not next(blocks) then
        release();roots=nil;post=nil;return
    end
    local level=il2cpp.class("SceneHelper").CurrentScene
    if scene~=level then
        scene=level;release();roots=nil;post=nil;announced=false
    end
    if not alive(post) or not post.enabled or not post.gameObject.activeInHierarchy then
        release();roots=nil;post=nil
        for _,p in ipairs(il2cpp.find_objects(il2cpp.class("PostProcessV2_Handler"))) do
            if p.enabled and alive(p.hudCam) and p.hudCam.enabled then post=p;break end
        end
        if not post then untilCheck=elapsed+.7;return end
    end
    local cam,main,depth=post.hudCam,post.mainTex,post.depthBuffer
    local shader=post.outlinePx
    if not alive(cam) or not cam.enabled or not cam.gameObject.activeInHierarchy or (cam.cullingMask & 8192)==0 or
       not alive(main) or not alive(depth) or not main:IsCreated() or not depth:IsCreated() or
       not alive(shader) or shader.name~="ULTRAKILL/OutlinePx" or not shader.isSupported or
       C.SystemInfo.supportedRenderTargetCount<2 then
        release();roots=nil;return
    end
    local w,h=main.width,main.height
    if w<1 or h<1 or w~=depth.width or h~=depth.height then release();return end
    if ctx and (ctx.cam~=cam or ctx.main~=main or ctx.depth~=depth or ctx.shader~=shader or
        ctx.width~=w or ctx.height~=h or not ctx.targets[1]:IsCreated() or not ctx.targets[2]:IsCreated()) then
        release();roots=nil
    end
    local includeInactive=not roots or elapsed>=untilDiscovery
    if includeInactive then
        discover(cam)
        watched={}
    else
        for rid,v in pairs(watched) do
            if not alive(v.r) then watched[rid]=nil
            else v.shown=visible(v.r,v.go) end
        end
    end
    local draws,parts,seen={},{},{}
    for k,entry in pairs(roots) do
        local root=entry.root
        if not alive(root) then roots[k]=nil
        else
            local renderers
            if includeInactive then
                renderers=root:GetComponentsInChildren(C.Renderer,true)
            else
                -- Refresh active candidates immediately on a swap. Keep
                -- checking materials and mod ownership on the original tick.
                if swapped or not entry.list or elapsed>=entry.refresh then
                    entry.list=root:GetComponentsInChildren(C.Renderer,false)
                    entry.refresh=elapsed+.40
                end
                renderers=entry.list
            end
            for _,r in pairs(renderers) do
                local ok,err=pcall(gather,r,draws,parts,seen)
                if not ok and lastError~=tostring(err) then
                    lastError=tostring(err);log("HUD renderer skipped: "..lastError)
                end
            end
        end
    end
    if #draws==0 then
        detach()
        if ctx and elapsed-ctx.used>2 then release();roots=nil end
        if not next(watched) then untilCheck=elapsed+.25 end
        return
    end
    if not ctx then
        ctx={cam=cam,main=main,depth=depth,shader=shader,width=w,height=h,materials={},targets={},topology={}}
        allocate(ctx)
    end
    ctx.used=elapsed
    local source=post.outlineMat
    if alive(source) then
        local color=source:GetColor("_OutlineColor")
        if type(color)=="table" and color.a and color.a>0 then
            local old=ctx.color
            if not old or old.r~=color.r or old.g~=color.g or old.b~=color.b or old.a~=color.a then
                ctx.composite:SetColor("_OutlineColor",color)
                if ctx.foldComposite then setFoldTint(ctx.foldComposite,color) end
                ctx.color=color
            end
        end
    end
    table.sort(parts)
    record(ctx,draws,table.concat(parts,","))
end
function on_update(dt)
    elapsed=elapsed+dt
    local events=_take_render_events()
    -- Unity 2021 port uses outlineProcessor, without OutlinePx or CB.Blit.
    if il2cpp.loader_target=="6B" then return end
    if not events and not ctx and not next(textures) and not next(explicit) and not next(blocks) then return end
    local ok,err=pcall(function()
        local dirty=consume(events)
        if dirty then untilDiscovery=0 end
        local swapped=not dirty and changed()
        if (elapsed>=untilCheck or dirty or swapped) and (ctx or next(textures) or next(explicit) or next(blocks)) then
            untilCheck=elapsed+.10;sample(swapped)
        end
        -- Never replay the last pose if the camera callback is skipped.
        if ctx and ctx.detailCB then ctx.detailCB:Clear();ctx.cleared=true end
    end)
    if not ok then
        release();post=nil;roots=nil;untilCheck=elapsed+2
        if lastError~=tostring(err) then lastError=tostring(err);log("HUD assist inactive: "..lastError) end
    end
end
function on_shutdown() release() end
