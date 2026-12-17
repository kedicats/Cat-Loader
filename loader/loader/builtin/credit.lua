-- 8c2 native main-menu social group.
-- No typewriter or global text scan. Owned UI follows the native page lifetime.
local TITLE='Cat Loader - by Mister Cat'
local TEXT_SCALE=1.10 -- modest emphasis beside the native social links
local URL='https://example.invalid/local'
local K,ui={},nil
local clock,next_try,last_warning=0,0,-10
local tip_started,tip_finished=nil,false
local function safe(fn,default)local ok,v=pcall(fn);if ok and v~=nil then return v end;return default end
local function cls(name)
  if not K[name]then K[name]=safe(function()return il2cpp.class(name)end)end
  return K[name]
end
local function alive(o)return o~=nil and safe(function()local p=o.m_CachedPtr;return type(p)=='number'and p~=0 end,false)end
local function active(o)return alive(o)and safe(function()return o.activeInHierarchy end,false)==true end
local function warn(message)
  if clock-last_warning>=5 then last_warning=clock;if type(log)=='function'then log('credit create failed: '..tostring(message))end end
end
local function xy(v)return tonumber(v.x or v[1])or 0,tonumber(v.y or v[2])or 0 end
local function vector(v)local x,y=xy(v);return{x,y}end
local function shown(value)
  if not ui or ui.visible==value then return end
  if alive(ui.panel)then
    local x,y=xy(ui.panel.transform.anchoredPosition)
    ui.panel.transform.anchoredPosition={x,y+(value and-ui.gap or ui.gap)}
  end
  ui.visible=value
  if alive(ui.row)then ui.row:SetActive(value)end
end
local function destroy()
  if not ui then return end
  safe(function()shown(false)end)
  local object=cls('UnityEngine.Object')
  if object then for i=#ui.owned,1,-1 do local o=ui.owned[i];if alive(o)then safe(function()object.Destroy(o)end)end end end
  ui=nil
end
local function main_scene()
  local helper=cls('SceneHelper');local scene=helper and safe(function()return helper.CurrentScene end)
  -- A stripped getter can return a method closure: do not interpret it as a name.
  return type(scene)~='string'or scene:lower():gsub('[ _-]','')=='mainmenu'
end
local function pressed(button)
  return alive(button)and safe(function()return button:IsPressed()end,false)==true
end
local function build()
  local GO,TMP,Button=cls('UnityEngine.GameObject'),cls('TMPro.TextMeshProUGUI'),cls('UnityEngine.UI.Button')
  if not GO or not TMP or not Button then return end
  local root=safe(function()return GO.Find('Canvas/Main Menu (1)')end)
  if not active(root)then return end
  local left=safe(function()return root.transform:Find('LeftSide').gameObject end)
  local panel=left and safe(function()return left.transform:Find('Panel').gameObject end)
  local source=panel and safe(function()return panel.transform:Find('Text (2)').gameObject:GetComponent(TMP)end)
  if not active(left)or not alive(panel)or not source then return end
  local font=safe(function()return source.font end);if not font then return end
  ui={root=root,left=left,panel=panel,owned={},gap=math.ceil(28*TEXT_SCALE),visible=false,link_down=false,next_paint=0}
  local function go(name)
    local item=il2cpp.new(GO,'ML_Credit_'..name);ui.owned[#ui.owned+1]=item;return item
  end
  local function place(item,parent,x,y,w,h,amin,amax)
    local rt=item.transform;rt:SetParent(parent.transform,false)
    rt.anchorMin=amin or{0,1};rt.anchorMax=amax or{0,1};rt.pivot={0,1}
    rt.localScale={1,1,1};rt.anchoredPosition={x,y};rt.sizeDelta={w,h};return rt
  end
  local function text(name,value,x,width,color)
    local item=go(name);local label=item:AddComponent(TMP)
    place(item,ui.row,x,0,width,ui.gap)
    label.font=font;label.fontSize=ui.font_size;label.alignment=257 -- top left
    label.enableWordWrapping=false;label.richText=true;label.raycastTarget=false
    label.color=color;label.text=value
    local material=safe(function()return source.fontSharedMaterial end)
    if material then label.fontSharedMaterial=material end -- never mutate shared font
    return item,label
  end
  local row=go('Row');ui.row=row;row:SetActive(false)
  row:AddComponent(cls('UnityEngine.RectTransform'))
  local pr=panel.transform;local x,y=xy(pr.anchoredPosition);local width=select(1,xy(pr.sizeDelta))
  place(row,left,x,y,math.max(420,width),ui.gap,vector(pr.anchorMin),vector(pr.anchorMax))
  ui.font_size=math.min(20,math.max(16,tonumber(safe(function()return source.fontSize end,20))or 20))*TEXT_SCALE
  local _,label=text('Label',TITLE,0,math.max(360,width),{.23,1,.35,1});ui.label=label
  local measured=safe(function()return label.preferredWidth end)
  if type(measured)~='number'or measured<=0 then measured=#TITLE*ui.font_size*.56 end
  -- Two normal character spaces between credit and community link.
  local link_x=measured+ui.font_size*1.12
  local link,link_text=text('Discord','<u>Discord</u>',link_x,ui.font_size*5,{.23,1,.35,1})
  ui.link_label=link_text
  link_text.raycastTarget=true
  ui.link=link:AddComponent(Button);ui.link.targetGraphic=link_text
  ui.link.transition=0 -- fresh Button; no copied native onClick callbacks
  -- Private glow material when the menu SDF shader supports it. Breathing text
  -- stays readable when a shader variant strips glow support.
  local shared=safe(function()return source.fontSharedMaterial end)
  local material=shared and safe(function()return il2cpp.new(cls('UnityEngine.Material'),shared)end)
  if material then
    ui.owned[#ui.owned+1]=material
    -- Keep the credit's material independent of changes by other text mods.
    label.fontSharedMaterial=material
    link_text.fontSharedMaterial=material
    if safe(function()return material:HasProperty('_GlowColor')end,false)==true then
      safe(function()
        material:EnableKeyword('GLOW_ON');material:SetColor('_GlowColor',{.23,1,.35,.55})
        material:SetFloat('_GlowPower',.16);material:SetFloat('_GlowOuter',.12)
      end)
    end
  end
  if not tip_finished then
    local tip=go('ModsHint')
    local label=tip:AddComponent(TMP)
    place(tip,root,-420,-34,390,64,{1,1},{1,1})
    label.font=font
    if shared then label.fontSharedMaterial=shared end
    label.fontSize=ui.font_size
    label.raycastTarget=false
    label.richText=false
    label.alignment=516
    label.text='Manage mods in OPTIONS > MODS'
    tip:SetActive(false)
    ui.tip,ui.tip_label=tip,label
  end
  shown(active(panel))
end
local function update(dt)
  clock=clock+math.max(0,tonumber(dt)or 0)
  if not main_scene()then destroy();next_try=0;return end
  if ui and(not alive(ui.root)or not alive(ui.row)or not alive(ui.panel))then destroy()end
  if not ui then
    if clock<next_try then return end;next_try=clock+.10;build();if not ui then return end
  end
  local visible=active(ui.root)and active(ui.left)and active(ui.panel)
  shown(visible)
  if ui.tip and not tip_finished then
    if visible and not tip_started then tip_started=clock end
    local elapsed=tip_started and clock-tip_started or 0
    tip_finished=elapsed>=4.8
    ui.tip:SetActive(visible and not tip_finished)
    if visible and not tip_finished then
      local slide=math.max(0,1-elapsed/.32)
      ui.tip.transform.anchoredPosition={-420+160*slide*slide,-34}
      ui.tip_label.color={.8,.93,.81,math.min(1,elapsed/.16,(4.8-elapsed)/.45)}
    end
  end
  if not visible then ui.link_down=false;return end
  local down=pressed(ui.link)
  if down and not ui.link_down then
    local app=cls('UnityEngine.Application');if app then app.OpenURL(URL)end
  end
  ui.link_down=down
  if clock>=ui.next_paint then
    ui.next_paint=clock+1/30
    local pulse=(math.sin(clock*math.pi*.65)+1)*.5
    -- Animate the RGB tint as well as opacity, like the original blue pulse.
    local color={.23+.32*pulse,.82+.18*pulse,.35+.30*pulse,.76+.24*pulse}
    ui.label.color=color;ui.link_label.color=color
  end
end
function on_start()
  if main_scene() then on_update(0) end
end
function on_update(dt)
  local ok,why=pcall(update,dt)
  if not ok then destroy();next_try=clock+1;warn(why)end
end
function on_shutdown()destroy()end
