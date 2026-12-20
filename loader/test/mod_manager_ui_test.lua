-- Reproduce the 8c2 OptionsMenu rail and AOT bridge entry points.
local kinds,items,serial={},{},0
local function kind(name)
  kinds[name]=kinds[name] or {name=name}
  return kinds[name]
end
local add,make
function add(go,klass)
  serial=serial+1
  local c={m_CachedPtr=serial,gameObject=go,transform=go.transform}
  go.components[klass.name]=c
  return c
end
function make(name,parent)
  serial=serial+1
  local go={m_CachedPtr=serial,name=name,activeSelf=true,components={}}
  setmetatable(go,{__index=function(self,key)
    if key=='activeInHierarchy' then
      local parent=self.transform.parent
      return self.m_CachedPtr~=0 and self.activeSelf and (not parent or parent.gameObject.activeInHierarchy)
    end
  end})
  local rect={gameObject=go,children={}}
  go.transform=rect
  go.AddComponent=add
  function go:SetActive(value)self.activeSelf=value end
  function go:GetComponent(c)return self.components[c.name]end
  function go:GetComponentInChildren(c,include)
    assert(include==true)
    if self.components[c.name] then return self.components[c.name] end
    for _,child in ipairs(rect.children)do
      local found=child.gameObject:GetComponentInChildren(c,include)
      if found then return found end
    end
  end
  function rect:SetParent(wanted)
    if self.parent then table.remove(self.parent.children,self:GetSiblingIndex()+1)end
    self.parent=wanted
    if wanted then table.insert(wanted.children,self)end
  end
  function rect:GetSiblingIndex()
    for i,child in ipairs(self.parent.children)do if child==self then return i-1 end end
  end
  function rect:SetSiblingIndex(index)
    local peers=self.parent.children
    table.remove(peers,self:GetSiblingIndex()+1)
    table.insert(peers,index+1,self)
  end
  function rect:SetAsLastSibling()self:SetSiblingIndex(#self.parent.children-1)end
  function rect:Find(target)
    for _,child in ipairs(self.children)do if child.gameObject.name==target then return child end end
  end
  if parent then rect:SetParent(parent.transform)end
  items[name]=go
  return go
end
local font,sprite,selected_sprite={},{},{}
local function options()
  local menu=make('OptionsMenu')
  menu.transform.rect={m_Width=1600,m_Height=720}
  local rail=make('Navigation Rail',menu)
  rail.transform.anchoredPosition={x=90,y=0}
  rail.transform.sizeDelta={x=160,y=575}
  local general=make('General',rail)
  general.transform.sizeDelta={x=160,y=40}
  local graphic=add(general,kind('UnityEngine.UI.Image'))
  graphic.type=1
  graphic.fillCenter=true
  graphic.pixelsPerUnitMultiplier=5.4
  graphic.sprite=selected_sprite
  local highlight=add(rail,kind('ButtonHighlightParent'))
  highlight.buttons={graphic}
  highlight.buttonSprites={sprite}
  highlight.pressedVersion=selected_sprite
  function highlight:ChangeButton(button)graphic.sprite=button==graphic and selected_sprite or sprite end
  local label=add(general,kind('TMPro.TextMeshProUGUI'))
  label.font=font
  label.fontSize=13
  label.fontStyle=1
  label.characterSpacing=2
  add(general,kind('UnityEngine.UI.Button'))
  make('Back',rail)
  make('Pages',menu)
  return menu,rail,general
end
local menu,rail,general=options()
local function destroy(go)
  go.m_CachedPtr=0
  for _,child in ipairs(go.transform and go.transform.children or {})do destroy(child.gameObject)end
end
local click,keyboard,open_options
local scene_reloads=0
local scene=kind('SceneHelper')
scene.CurrentScene='Main Menu'
kind('SceneHelper').RestartScene=function()scene_reloads=scene_reloads+1 end
local scene_searches=0
kind('UnityEngine.GameObject').Find=function(name)
  scene_searches=scene_searches+1
  assert(name=='OptionsMenu')
  if menu.activeInHierarchy then return menu end
end
kind('UnityEngine.Object').Destroy=destroy
kind('UnityEngine.TouchScreenKeyboard').Open=function(initial)
  keyboard={text=initial,status=0,active=true}
  return keyboard
end
local filth_texture={width=256,height=256,m_CachedPtr=9000}
local filth={name='Filth',m_CachedPtr=9001,texture=filth_texture}
local filth_crop
local icon_reads,last_custom=0,nil
kind('UnityEngine.Resources').FindObjectsOfTypeAll=function(klass)
  assert(klass==kind('UnityEngine.Sprite'))
  return {filth}
end
kind('UnityEngine.ImageConversion').LoadImage=function(texture,bytes,discard)
  assert(discard==true)
  if bytes=='damaged' then return false end
  assert(bytes=='custom PNG')
  texture.width,texture.height=48,24
  return true
end
kind('UnityEngine.Sprite').Create=function(texture,rect,pivot)
  assert(pivot[1]==.5 and pivot[2]==.5)
  serial=serial+1
  if texture==filth_texture then
    assert(rect[1]==46 and rect[2]==69 and rect[3]==164 and rect[4]==164)
    filth_crop={m_CachedPtr=serial,texture=texture}
    return filth_crop
  end
  assert(rect[3]==48 and rect[4]==24)
  last_custom={m_CachedPtr=serial,texture=texture}
  return last_custom
end
local notices={}
local state={name='sample',folder=0,loaded=true}
local missing={name='unillustrated',folder=0,loaded=true}
local broken={name='zbroken',folder=0,loaded=true}
local bytes='; test comment\r\n[general]\r\nname = First User ; unchanged\r\nport=7777'
local installs,finished,picker=0,false,nil
local staged,applied,reloaded=false,0,0
local deleted=false
local enabled=false
local env=setmetatable({
  _live_console=function(value)if value~=nil then enabled=value end;return enabled end,
  log=function(msg)notices[#notices+1]=msg end,
  il2cpp={class=kind,new=function(klass,name)
      if klass==kind('UnityEngine.Texture2D') then serial=serial+1;return {m_CachedPtr=serial} end
      return make(name)
    end,dir='/game/ModLoader',
    find_object=function()scene_searches=scene_searches+1 end,
    hook=function(klass,name,argc,pre,post)
      assert(argc==0 and not pre)
      if klass==kind('OptionsManager') then assert(name=='OpenOptions');open_options=post
      else assert(klass==kind('UnityEngine.UI.Button') and name=='Press');click=post end
      return 0
    end},
  _mods={list=function(packs)
      return packs and {{name='Other.zip',folder=3}} or deleted and {missing,broken} or {state,missing,broken}
    end,
    icon=function(name,folder)
      icon_reads=icon_reads+1
      if name=='sample' and folder==state.folder then return 'custom PNG',48,24 end
      if name=='zbroken' then return 'damaged',48,24 end
    end,
    schedule=function(name,from,to)
      assert(name=='sample' and from==state.folder)
      state.pending=to>=0 and to or nil
      return true
    end,
    change=function(name,from,to)
      assert(name=='sample' and from==state.folder)
      state.folder=to
      state.loaded=to==0
      return true,'Changed'
    end,
    delete=function(name)assert(name=='sample' and state.folder==2);deleted=true;return true,'Deleted.'end,
    pick=function()picker='waiting';return true end,
    pick_poll=function()
      local result=picker
      if result=='waiting' then return end
      picker=nil
      if result=='file' then return 'file','/cache/modloader-picker-test.zip','Other.zip' end
      return result
    end,
    configs=function(name,folder)assert(name=='sample' and folder==0);return{'mod.cfg'}end,
    config=function(name,folder,file,prev,next_value)
      assert(name=='sample' and folder==0 and file=='mod.cfg')
      if not prev then return bytes end
      assert(prev==bytes)
      bytes=next_value
      return true
    end,
    install=function(name,path,defer)
      assert(name=='Other.zip' and path=='/cache/modloader-picker-test.zip' and defer)
      installs=installs+1
      return true
    end,
    status=function()
      if not finished then return 1 end
      staged=true
      return 3,'other will install at the main menu.'
    end,
    apply_install=function()
      if not staged then return end
      assert(scene.CurrentScene=='Main Menu' and (not scene.PendingScene or scene.PendingScene==''))
      applied,staged=applied+1,false
      return true,'Installed other.'
    end,
    reload_mod=function(name)
      assert(name=='sample' and state.folder==0)
      reloaded=reloaded+1
      return true
    end},
},{__index=_G})
assert(loadfile('loader/builtin/mod_manager.lua','t',env))()
env.on_start()
menu:SetActive(false)
env.on_update(.01)
menu:SetActive(true)
open_options({optionsMenu={gameObject=menu}})
env.on_update(.01)
local function node(name)return assert(items['ML_Mods_'..name],name)end
local function caption(name)return node(name..'_Text'):GetComponent(kind('TMPro.TextMeshProUGUI')).text end
local function tap(name)
  local button=node(name)
  assert(button.activeInHierarchy,name..' unavailable')
  click(button:GetComponent(kind('UnityEngine.UI.Button')))
  env.on_update(.1)
end
assert(rail.transform.children[2]==node('Category').transform and rail.transform.children[3]==node('Tab').transform and rail.transform.children[4]==node('Settings').transform and rail.transform.children[5].gameObject.name=='Back')
local tab_text=node('Tab_Text'):GetComponent(kind('TMPro.TextMeshProUGUI'))
assert(tab_text.font==font and tab_text.fontSize==13 and tab_text.characterSpacing==2,
  'MODS rail label must match the original tab typography')
assert(node('Tab'):GetComponent(kind('UnityEngine.UI.Image')).pixelsPerUnitMultiplier==5.4,
  'MODS uses the oversized default sliced-sprite corners')
assert(node('Tab'):GetComponent(kind('UnityEngine.UI.Image')).sprite==sprite)
tap('Tab')
assert(node('Page').activeInHierarchy and caption('Row1')=='sample')
local function row_icon(i)return node('RowIcon'..i):GetComponent(kind('UnityEngine.UI.Image')) end
for i=1,3 do env.on_update(.1) end
assert(row_icon(1).sprite==last_custom and row_icon(1).preserveAspect and not row_icon(1).raycastTarget)
assert(row_icon(2).sprite==filth_crop and row_icon(3).sprite==filth_crop,'missing or damaged PNG must show native Filth')
assert(icon_reads==3,'icon loads must be cached between frames')
assert(not items.Pages.activeSelf,'old Options page is still visible')
assert(node('Page').transform.sizeDelta[1]==620 and node('Page').transform.sizeDelta[2]==650,
  'MODS does not occupy the native centered settings column')
local row_image=node('Row1'):GetComponent(kind('UnityEngine.UI.Image'))
assert(row_image.pixelsPerUnitMultiplier==5.4 and row_image.fillCenter==true,
  'settings rows do not use the native border geometry')
menu.transform.rect={m_Width=820,m_Height=520}
env.on_update(.3)
assert(node('Page').transform.sizeDelta[1]<620 and node('Page').transform.sizeDelta[2]<520)
assert(node('Page').transform.anchoredPosition[1]>0,'narrow screen panel overlaps the navigation rail')
menu.transform.rect={m_Width=1600,m_Height=720}
env.on_update(.3)
assert(node('Page').transform.anchoredPosition[1]==0,'desktop reference remains offset after resize')
assert(node('Tab'):GetComponent(kind('UnityEngine.UI.Image')).sprite==selected_sprite)
assert(general:GetComponent(kind('UnityEngine.UI.Image')).sprite==sprite,'native tab still looks selected')
tap('Row1');assert(caption('Action1')=='DISABLE')
assert(icon_reads==3,'row selection reloaded the PNG')
tap('Credits')
assert(node('CreditsPage').activeInHierarchy and not node('ListPage').activeInHierarchy)
local function label(name)return node(name):GetComponent(kind('TMPro.TextMeshProUGUI'))end
assert(label('CreditName').text=='ModLoader creator: Mister Cat' and label('CreditName').color[2]>.8)
assert(label('CreditThanks').text=='Special thanks: hilenaz')
assert(label('CreditTesters').text=='Testers: Hilenaz, Unbless, Onur, random pale fool'
  and label('CreditTesters').color[1]>label('CreditThanks').color[1])
assert(label('CreditAI').text=='AI was used in this project.' and label('CreditAI').color[1]>label('CreditAI').color[2])
assert(node('Credits').transform.anchorMin[1]==.80 and node('Credits').transform.anchorMin[2]<.02)
assert(node('Row1').transform.anchorMax[2]-node('Row1').transform.anchorMin[2]>.078)
assert(not node('Reload').activeInHierarchy,'restart offered before any mod change')
tap('CreditsBack')
assert(not node('CreditsPage').activeInHierarchy and node('ListPage').activeInHierarchy)
assert(caption('Action1')=='DISABLE','return from Credits lost the selected mod')
local previous_icon=last_custom
tap('Action1');assert(state.folder==1 and not state.loaded and caption('Action1')=='ENABLE')
assert(previous_icon==row_icon(1).sprite and previous_icon.m_CachedPtr~=0,'toggle replaced the same PNG')
tap('Action1');assert(state.folder==0 and state.loaded)
local action=node('Action1')
local original=action.SetActive
action.SetActive=function(self)self.SetActive=original;error('transient redraw failure')end
tap('Action1')
assert(state.folder==1 and #notices==1 and notices[1]:find('transient redraw failure'))
table.remove(notices)
env.on_update(.1)
assert(state.folder==1 and caption('Action1')=='ENABLE')
tap('Tab');assert(not node('Page').activeSelf)
tap('Tab');tap('Row1');tap('Action1')
assert(state.folder==0 and caption('Action1')=='DISABLE')
tap('Action3');assert(caption('Action1')=='CONFIRM REMOVE' and not state.pending)
tap('Action2');assert(caption('Action1')=='DISABLE' and not state.pending)
tap('Action2')
assert(not row_icon(1).enabled,'file list reused the mod icon')
tap('Row1')
assert(keyboard.text=='First User')
keyboard.text='Two Words';keyboard.status=1;env.on_update(.1)
assert(bytes=='; test comment\r\n[general]\r\nname = Two Words ; unchanged\r\nport=7777')
tap('Row2');keyboard.text='5555';keyboard.status=2;env.on_update(.1)
assert(bytes:sub(-4)=='7777')
tap('Action1')
assert(keyboard.text==bytes,'EDIT FILE did not open the entire config')
keyboard.text=bytes..'\r\nnew_key=1';keyboard.status=1;env.on_update(.1)
assert(bytes:sub(-9)=='new_key=1')
tap('Import');assert(picker=='waiting' and installs==0)
picker='cancelled';env.on_update(.2)
assert(installs==0)
tap('Import');picker='file';env.on_update(.2)
assert(installs==1)
finished=true;env.on_update(.2)
assert(node('Status'):GetComponent(kind('TMPro.TextMeshProUGUI')).text=='Installed other.')
tap('Reload');assert(scene_reloads==0 and caption('Action1')=='RELOAD')
tap('Action2');assert(scene_reloads==0 and node('Reload').activeInHierarchy)
tap('Reload');tap('Action1');assert(scene_reloads==1 and not node('Page').activeSelf)
tap('Tab')
click(general:GetComponent(kind('UnityEngine.UI.Button')))
assert(not node('Page').activeSelf and items.Pages.activeSelf,'native rail navigation failed to restore the game page')
tap('Tab');tap('Row1');tap('Action3');tap('Action1');assert(state.folder==2 and not deleted)
tap('Removed');tap('Row1');tap('Action2');assert(caption('Action1')=='DELETE FILES' and not deleted)
tap('Action1');assert(deleted)
tap('Credits')
menu:SetActive(false)
env.on_update(.1)
assert(not node('Page').activeSelf,'closing settings left the mods panel open')
menu:SetActive(true);tap('Tab')
assert(not node('CreditsPage').activeInHierarchy and node('ListPage').activeInHierarchy,'reopening Mods left credits selected')
local departing_crop=filth_crop
destroy(menu)
menu,rail,general=options()
for i=1,4 do env.on_update(.3)end
assert(node('Tab').activeInHierarchy,'scene replacement lost the MODS entry')
assert(departing_crop.m_CachedPtr==0 and filth.m_CachedPtr~=0 and filth_texture.m_CachedPtr~=0,
  'menu must retire only its crop, leaving game assets intact')
local menu_tab=node('Tab')
local pause,pause_rail=options()
deleted,state.folder,state.loaded=false,0,true
scene.CurrentScene='Level 0-1'
open_options({optionsMenu={gameObject=pause}})
env.on_update(.01)
assert(menu_tab.m_CachedPtr==0 and node('Tab').transform.parent==pause_rail.transform,
  'Opening pause Options must bind its own rail even if the previous Options object is still active')
menu:SetActive(false)
tap('Tab');tap('Row1');tap('Action1')
assert(state.folder==0 and state.loaded and caption('Action1')=='UNDO')
assert(not node('Reload').activeInHierarchy)
tap('Action1');assert(caption('Action1')=='DISABLE')
local base=bytes
tap('Action2');tap('Row1');keyboard.text='Queued User';keyboard.status=1;env.on_update(.1)
assert(bytes==base and caption('Row1'):find('Queued User',1,true))
tap('Installed');tap('Row1');tap('Action2');tap('Row1')
assert(keyboard.text=='Queued User','reopening config discarded the in-level draft')
keyboard.status=2;env.on_update(.1)
tap('Installed');tap('Row1');tap('Action1')
tap('Import');picker='file';env.on_update(.2);env.on_update(.2)
assert(staged and applied==1 and bytes==base and state.folder==0 and reloaded==0)
scene.PendingScene='Main Menu'
env.on_update(.2)
assert(staged and bytes==base and state.folder==0)
pause:SetActive(false)
scene.CurrentScene='Main Menu';scene.PendingScene=''
for _=1,4 do env.on_update(.2) end
assert(bytes:find('Queued User',1,true) and state.folder==1 and not state.loaded and applied==2 and reloaded==0)
menu:SetActive(true)
open_options({optionsMenu={gameObject=menu}});env.on_update(.01)
tap('Tab');tap('Row1');tap('Action1');assert(state.folder==0 and state.loaded)
menu:SetActive(false);pause:SetActive(true)
scene.CurrentScene='Level 0-2'
local manager={m_CachedPtr=1,mainMenu=false,paused=true,optionsMenu={gameObject=pause}}
kind('OptionsManager').Instance=manager
env.on_update(.3)
assert(node('Tab').transform.parent==pause_rail.transform,'active manager lookup must work without an OpenOptions hook event')
tap('Tab');tap('Row1');tap('Action2');tap('Row1')
keyboard.text='Reloaded User';keyboard.status=1;env.on_update(.1)
assert(reloaded==0 and not bytes:find('Reloaded User',1,true))
pause:SetActive(false)
scene.CurrentScene='Main Menu'
for _=1,4 do env.on_update(.2) end
assert(reloaded==1 and bytes:find('Reloaded User',1,true))
-- A live unpaused level must not walk the scene to look for closed Settings.
scene.CurrentScene='Level 0-3'
manager.paused=false
scene_searches=0
for _=1,600 do env.on_update(1/60) end
assert(scene_searches==0,'closed Settings searched the level: '..scene_searches)
manager.paused=true
menu:SetActive(true)
env.on_update(.3)
assert(scene_searches>0 and node('Tab').activeInHierarchy,'paused Settings lost the scene-search fallback')
tap('Settings');assert(node('SettingsPage').activeInHierarchy and not node('ListPage').activeInHierarchy)
tap('LogPanel');assert(enabled and caption('LogPanel'):find('ON'))
tap('Tab');assert(node('ListPage').activeInHierarchy and not node('SettingsPage').activeInHierarchy)
tap('Settings');tap('LogPanel');assert(not enabled)
tap('SettingsBack');assert(not node('Page').activeInHierarchy)
menu:SetActive(false)
local legacy,side,gameplay=options()
side.name='Panel';gameplay.name='Gameplay'
local pane=legacy.transform:Find('Pages').gameObject
pane.name='Gameplay Options'
local spacer=make('Text (9)',side)
open_options({optionsMenu={gameObject=legacy}})
env.on_update(.1)
local function contrast(active)
  local bg=node('Tab_Inset'):GetComponent(kind('UnityEngine.UI.Image'))
  local fg=node('Tab_Text'):GetComponent(kind('TMPro.TextMeshProUGUI'))
  assert(not bg.raycastTarget and bg.color[1]~=fg.color[1] and (bg.color[1]==1)==active)
end
contrast(false)
tap('Tab');contrast(true);assert(not pane.activeSelf and not spacer.activeSelf)
tap('Settings');assert(not pane.activeSelf)
tap('SettingsBack');assert(pane.activeSelf)
env.on_shutdown()
assert(spacer.activeSelf)
assert(node('Tab').m_CachedPtr==0 and menu.m_CachedPtr~=0 and #notices==0)
print('PASS native settings layout, English Credits, icons, picker, live mod management, paused Options, deferred config, toggles, installs and scene cleanup')
