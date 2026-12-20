-- Geometry and hierarchy are from the supplied 8c2 Main Menu (level51).
-- This executes the shipped Lua; it does not simulate Unity rendering.
local checks,groups=0,0
local function check(v,why)checks=checks+1;assert(v,why or 'check failed')end
local function fixture(opt)
  opt=opt or{};local d={created={},finds=0,urls={},objects={},scene='Main Menu',pressed={},writes=0}
  local classes={};local function cls(n)if not classes[n]then classes[n]={name=n}end;return classes[n]end
  local function active(go)return go.activeSelf and(not go.transform.parent or active(go.transform.parent.gameObject))end
  local function go(name,parent,owned)
    local f={m_CachedPtr=1,name=name,activeSelf=true,children={},components={}}
    local obj=setmetatable({}, {__index=function(_,k)if k=='activeInHierarchy'then return active(obj)end;return f[k]end,
      __newindex=function(_,k,v)f[k]=v end})
    -- Avoid a local-in-initializer capture of the global `obj`.
    getmetatable(obj).__index=function(_,k)if k=='activeInHierarchy'then return active(obj)end;return f[k]end
    local t={m_CachedPtr=1,gameObject=obj,anchorMin={x=.5,y=.5},anchorMax={x=.5,y=.5},pivot={x=0,y=1},
      anchoredPosition={x=-50,y=-480},sizeDelta={x=968,y=60},localScale={1,1,1}}
    f.transform=t;d.objects[name]=obj
    function t:SetParent(p,world)
      check(world==false,'world geometry changed');if opt.fail_parent and owned then error('parent failure')end
      self.parent=p;if p then p.gameObject.children[#p.gameObject.children+1]=obj end
    end
    function t:Find(n)for _,child in ipairs(f.children)do if child.name==n and child.m_CachedPtr~=0 then return child.transform end end end
    function t:SetAsLastSibling()end
    function obj:SetActive(v)f.activeSelf=v end
    function obj:GetComponent(k)return f.components[k.name]end
    function obj:GetComponentsInChildren(k)
      local found={};local function walk(o)if o.components[k.name]then found[#found+1]=o.components[k.name]end;for _,c in ipairs(o.children)do walk(c)end end
      walk(obj);return found
    end
    function obj:AddComponent(k)
      check(owned,'modified native game components');if opt.fail_add then error('add failure')end
      local c={m_CachedPtr=1,gameObject=obj,transform=t,font={},fontSharedMaterial={},fontSize=20,preferredWidth=374}
      function c:IsPressed()return d.pressed[name]or false end
      function c:IsInteractable()return true end
      f.components[k.name]=c;return c
    end
    if parent then t:SetParent(parent.transform,false)end
    if owned then d.created[#d.created+1]=obj end
    return obj
  end
  d.root=go('Main Menu (1)');d.left=go('LeftSide',d.root);d.panel=go('Panel',d.left)
  d.heading=go('Text (2)',d.panel)
  d.heading.components['TMPro.TextMeshProUGUI']={font={},fontSharedMaterial={},fontSize=20,text=opt.intro and''or'INIT SOCIALS...OK'}
  for _,n in ipairs({'Play','Options','Museum','Quit','Discord','Youtube','Patreon'})do
    local o=go(n,(n=='Discord'or n=='Youtube'or n=='Patreon')and d.panel or d.left)
    o.components['UnityEngine.UI.Button']={m_CachedPtr=1,gameObject=o,IsPressed=function()return d.pressed[n]or false end}
  end
  local function destroy(o)if o.m_CachedPtr==0 then return end;o.m_CachedPtr=0;o.activeSelf=false;for _,c in ipairs(o.children or{})do destroy(c)end end
  classes['UnityEngine.Object']={Destroy=destroy}
  classes['UnityEngine.Application']={OpenURL=function(url)d.urls[#d.urls+1]=url end}
  classes.SceneHelper=setmetatable({}, {__index=function(_,k)if k=='CurrentScene'then return d.scene end end})
  classes['UnityEngine.GameObject']={name='UnityEngine.GameObject',Find=function(path)
    d.finds=d.finds+1;check(not path:find('ML_'),'global discovery of owned UI')
    if d.scene=='Main Menu'and d.root.m_CachedPtr~=0 and d.root.activeInHierarchy then return d.root end
  end}
  local env=setmetatable({il2cpp={class=cls,new=function(k,name)
    if k.name=='UnityEngine.Material'then error('no glow shader in fixture')end
    check(k.name=='UnityEngine.GameObject');return go(name,nil,true)
  end,find_objects=function()error('global text/canvas scan is forbidden')end},log=function()end},{__index=_G})
  assert(loadfile('loader/builtin/credit.lua','t',env))();if env.on_start then env.on_start()end
  function d:tick(dt)env.on_update(dt or .016)end
  function d:stop()env.on_shutdown()end
  d.env=env;return d
end
local function group(name,fn)fn();groups=groups+1;print('PASS '..name)end
group('8c2 intro: Mister Cat credit and matching green link balanced with native social text',function()
  local d=fixture{intro=true};d:tick()
  local credit=assert(d.objects.ML_Credit_Label,'credit missing during intro')
  local tip=assert(d.objects.ML_Credit_ModsHint)
  check(tip.activeInHierarchy and tip.components['TMPro.TextMeshProUGUI'].text=='Manage mods in OPTIONS > MODS')
  local label=credit.components['TMPro.TextMeshProUGUI'];check(label.text=='Cat Loader - by Mister Cat')
  check(label.color[2]>label.color[1]and label.color[2]>label.color[3],'credit is not green')
  local link=d.objects.ML_Credit_Discord.components['TMPro.TextMeshProUGUI'];check(link.text=='<u>Discord</u>')
  check(label.fontSize>=20 and label.fontSize<=20*1.15 and link.fontSize==label.fontSize,
    'credit/link must stay near native social text size')
  for i=1,4 do check(link.color[i]==label.color[i],'link tint/pulse differs from credit')end
  local row=d.objects.ML_Credit_Row;check(row.transform.parent==d.left.transform,'credit parent must follow native page')
  local function xy(v)return v.x or v[1],v.y or v[2]end
  local x,y=xy(row.transform.anchoredPosition);local px,py=xy(d.panel.transform.anchoredPosition)
  check(x==px and y>py,'credit must be above native INIT SOCIALS, aligned left')
  check(y-py>=label.fontSize+8,'social heading overlaps credit')
  check(label.raycastTarget==false,'credit blocks native UI')
  d:stop();local _,restored=xy(d.panel.transform.anchoredPosition);check(restored==-480)
end)
group('hold and cancel preserve the credit; native page hide and re-entry; no steady scans',function()
  local d=fixture{intro=true};d:tick();local row=d.objects.ML_Credit_Row;local finds=d.finds
  for i=1,200 do d:tick()end;check(d.finds==finds,'steady menu rediscovered globally')
  for i=1,170 do d:tick(.033)end
  check(not d.objects.ML_Credit_ModsHint.activeSelf,'startup hint did not expire')
  for _,button in ipairs({'Play','Options','Museum','Quit'})do
    d.pressed[button]=true
    for i=1,20 do d:tick(.033);check(row.activeInHierarchy,'credit vanished while holding '..button)end
    d.pressed[button]=false;d:tick();check(row.activeInHierarchy)
  end
  d.objects.OtherModText={name='OtherModText',font={}}
  d:tick();check(row.activeInHierarchy,'another text object made credit vanish')
  d.root:SetActive(false);d:tick();check(not row.activeInHierarchy)
  d.root:SetActive(true);d:tick();check(row.activeInHierarchy,'credit did not return')
  d:stop()
end)
group('Discord opens exact community URL once per press and never copies native callbacks',function()
  local d=fixture();d:tick();d.pressed.ML_Credit_Discord=true
  for i=1,20 do d:tick()end;check(#d.urls==1 and d.urls[1]=='https://example.invalid/local')
  d.pressed.ML_Credit_Discord=false;d:tick();d.pressed.ML_Credit_Discord=true;d:tick();check(#d.urls==2)
  d.root:SetActive(false);d:tick();check(#d.urls==2);d:stop()
end)
group('bounded pulse; scene change destroys owned UI; layout restored and partial construction cleans up',function()
  local d=fixture();d:tick();local label=d.objects.ML_Credit_Label.components['TMPro.TextMeshProUGUI'];local lo,hi=1,0
  local dark,light={1,1,1},{0,0,0}
  local link=d.objects.ML_Credit_Discord.components['TMPro.TextMeshProUGUI']
  for i=1,180 do
    d:tick(.033);local a=label.color[4];lo=math.min(lo,a);hi=math.max(hi,a)
    for c=1,3 do dark[c]=math.min(dark[c],label.color[c]);light[c]=math.max(light[c],label.color[c])end
    check(label.color[2]>label.color[1]and label.color[2]>label.color[3],'transition left the green palette')
    for c=1,4 do check(label.color[c]==link.color[c],'link must share green pulse throughout animation')end
  end
  check(lo>=.7 and hi<=1 and hi-lo>.1,'pulse absent or flashes too deeply')
  check(light[1]-dark[1]>.25 and light[2]-dark[2]>.12 and light[3]-dark[3]>.25,
    'RGB must visibly transition between dark and light green; alpha-only fading is insufficient')
  d.scene='Level 1-1';d:tick();for _,o in ipairs(d.created)do check(o.m_CachedPtr==0,'scene leaked UI')end
  local before=d.finds;for i=1,100 do d:tick()end;check(d.finds==before,'gameplay menu scans')
  for _,key in ipairs({'fail_add','fail_parent'})do
    local f=fixture{[key]=true};f:tick();f:stop();for _,o in ipairs(f.created)do check(o.m_CachedPtr==0,'partial construction leaked object')end
    check((f.panel.transform.anchoredPosition.y or f.panel.transform.anchoredPosition[2])==-480,'partial failure moved socials')
  end
end)
print('TOTAL',groups,checks)
