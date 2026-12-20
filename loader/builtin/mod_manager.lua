-- The settings rail and active canvas belong to the game. Only our controls
-- are constructed here, with fresh Button components and no copied events.
local fs=assert(_mods)
local classes={}
local ui,pressed,keyboard,edit,opened_menu
local clock,next_scan,next_keyboard,next_layout=0,0,0,0
local view,selected,page='mods',nil,1
local records={}
local config_file,config_text,config_lines,files
local status,confirmation,busy='',nil,false
local picking,next_picker=false,0
local reload_available,reload_confirm=false,false
local pending_actions,pending_configs,pending_reloads={},{},{}
local pending_installs=true
local apply_error=false
local rows_per_page=6
local folder_labels={[0]='Enabled',[1]='Disabled',[2]='Removed'}
local white,muted,black={1,1,1,1},{.74,.74,.74,1},{0,0,0,1}

local function get(object,key,default)
  local ok,value=pcall(function()return object[key]end)
  if ok and value~=nil and type(value)~='function' then return value end
  return default
end

local function class(name)
  if classes[name]==nil then classes[name]=il2cpp.class(name) or false end
  return classes[name] or nil
end

local function pointer(object)
  local ptr=get(object,'m_CachedPtr')
  return type(ptr)=='number' and ptr~=0 and ptr or nil
end

local function visible(go)
  return pointer(go) and get(go,'activeInHierarchy',false)
end

local function is_menu(name)
  return type(name)=='string' and name:lower():gsub('[ _-]','')=='mainmenu'
end

local function in_main_menu()
  local scene=class('SceneHelper')
  local current,pending=get(scene,'CurrentScene'),get(scene,'PendingScene','')
  return is_menu(current) and (pending=='' or is_menu(pending))
end

local function set_rect(rt,x0,y0,x1,y1,inset)
  rt.anchorMin={x0,y0}
  rt.anchorMax={x1,y1}
  rt.offsetMin={inset or 0,inset or 0}
  rt.offsetMax={-(inset or 0),-(inset or 0)}
end

local function make(name,parent,component)
  local go=il2cpp.new(class('UnityEngine.GameObject'),'ML_Mods_'..name)
  ui.owned[#ui.owned+1]=go
  local control=assert(go:AddComponent(class(component)))
  go.transform:SetParent(parent.transform,false)
  go.transform.localScale={1,1,1}
  local layer=get(parent,'layer')
  if layer then go.layer=layer end
  return go,control
end

local function text(parent,name,rect,size,align)
  local go,label=make(name,parent,'TMPro.TextMeshProUGUI')
  set_rect(go.transform,table.unpack(rect))
  local skin=ui.skin
  label.font=skin.font
  if skin.material then label.fontSharedMaterial=skin.material end
  label.fontStyle=skin.font_style
  label.characterSpacing=skin.character_spacing
  label.fontSize=size
  label.fontSizeMin=size*.72
  label.fontSizeMax=size
  label.enableAutoSizing=true
  label.alignment=align or 513
  label.richText=false
  label.enableWordWrapping=false
  label.overflowMode=3
  label.color=white
  label.raycastTarget=false
  return label
end

local function button(parent,name,rect,size)
  local go,image=make(name,parent,'UnityEngine.UI.Image')
  local skin=ui.skin
  image.color=white
  image.type=skin.image_type
  image.pixelsPerUnitMultiplier=skin.corner_scale
  image.raycastTarget=true
  if rect then set_rect(go.transform,table.unpack(rect)) end
  local control=assert(go:AddComponent(class('UnityEngine.UI.Button')))
  control.targetGraphic=image
  control.transition=0
  local inset
  if not ui.pages then
    -- Legacy rail exposes the selected solid sprite, not an outline.
    image.type=0
    local inner
    inner,inset=make(name..'_Inset',go,'UnityEngine.UI.Image')
    set_rect(inner.transform,0,0,1,1,2)
    inset.raycastTarget=false
  end
  local label=text(go,name..'_Text',{0,0,1,1,5},size,514)
  local handle={go=go,label=label,image=image,control=control,inset=inset}
  ui.targets[assert(pointer(control))]=handle
  return handle
end

local function paint(handle,active)
  local skin=ui.skin
  local solid=active and skin.pressed_sprite and skin.pressed_sprite~=skin.outline_sprite
  local sprite=solid and skin.pressed_sprite or skin.outline_sprite
  if handle.inset then
    solid=active==true
    handle.inset.color=solid and white or black
  elseif sprite then handle.image.sprite=sprite end
  handle.image.fillCenter=skin.fill_center or solid==true
  handle.label.color=solid and black or white
  if handle.state then handle.state.color=solid and black or muted end
end

local function set_button(handle,label,fn,active)
  handle.go:SetActive(fn~=nil)
  handle.label.text=label
  handle.action=fn
  paint(handle,active)
end

local function destroy_asset(asset)
  if pointer(asset) then pcall(function()class('UnityEngine.Object').Destroy(asset)end)end
end

local function clear_icon(row)
  local image=row.icon
  if pointer(image) then image.enabled=false;image.sprite=nil end
  destroy_asset(row.custom_sprite)
  destroy_asset(row.texture)
  row.icon_entry,row.icon_folder,row.custom_sprite,row.texture,row.icon_pending=nil,nil,nil,nil,nil
end

local function filth_sprite()
  if pointer(ui.filth) then return ui.filth end
  if ui.filth_checked then return end
  ui.filth_checked=true
  -- The vanilla sandbox spawn database preloads this sprite in both menus.
  local ok,list=pcall(function()
    return class('UnityEngine.Resources').FindObjectsOfTypeAll(class('UnityEngine.Sprite'))
  end)
  if ok and type(list)=='table' then
    for _,candidate in ipairs(list) do
      if pointer(candidate) and get(candidate,'name')=='Filth' then
        ui.filth=candidate
        local texture=get(candidate,'texture')
        if get(texture,'width')==256 and get(texture,'height')==256 then
          -- Frame the head on the original portrait texture without copying
          -- the pixels. The game still owns the source sprite and texture.
          local cropped,crop=pcall(function()
            return class('UnityEngine.Sprite').Create(texture,{46,69,164,164},{.5,.5})
          end)
          if cropped and pointer(crop) then ui.filth,ui.filth_crop=crop,crop end
        end
        return ui.filth
      end
    end
  end
end

local function show_row_icon(row,entry)
  if entry and row.icon_entry==entry and row.texture and pointer(row.texture) then
    row.icon_folder=entry.folder
  end
  if row.icon_entry~=entry or (entry and row.icon_folder~=entry.folder) then
    clear_icon(row)
    if entry then
      row.icon_entry,row.icon_folder,row.icon_pending=entry,entry.folder,true
      local fallback=filth_sprite()
      if fallback then row.icon.sprite=fallback;row.icon.enabled=true end
    end
  end
  row.label.transform.offsetMin={entry and ui.icon_size+20 or 12,4}
end

local function load_one_icon()
  for _,row in ipairs(ui.rows) do
    if row.icon_pending then
      row.icon_pending=false
      local texture,sprite
      local ok=pcall(function()
        local entry=row.icon_entry
        local bytes,w,h=fs.icon(entry.name,entry.folder)
        if not bytes then return end
        texture=il2cpp.new(class('UnityEngine.Texture2D'),2,2,4,false)
        if class('UnityEngine.ImageConversion').LoadImage(texture,bytes,true) then
          sprite=class('UnityEngine.Sprite').Create(texture,{0,0,w,h},{.5,.5})
        end
        if pointer(sprite) then
          row.icon.sprite=sprite
          row.icon.enabled=true
          row.custom_sprite,row.texture=sprite,texture
        end
      end)
      if not ok or not row.texture then
        destroy_asset(sprite)
        destroy_asset(texture)
      end
      return
    end
  end
end

local function sort_names(list)
  table.sort(list,function(a,b)
    local x,y=type(a)=='table' and a.name or a,type(b)=='table' and b.name or b
    local xl,yl=x:lower(),y:lower()
    if xl==yl then return x<y end
    return xl<yl
  end)
  return list
end

local function stop_keyboard()
  if keyboard then pcall(function()keyboard.active=false end) end
  keyboard,edit=nil,nil
end

local function close(native_navigation)
  stop_keyboard()
  if ui and ui.open then
    ui.open,ui.credits_open,ui.filth_checked=false,false,false
    for _,row in ipairs(ui.rows) do clear_icon(row) end
    if pointer(ui.panel) then ui.panel:SetActive(false) end
    if pointer(ui.pages) then ui.pages:SetActive(ui.pages_was_active) end
    if not native_navigation and ui.legacy_visible then
      for _,page_go in ipairs(ui.legacy_visible)do
        if pointer(page_go) then page_go:SetActive(true) end
      end
    end
    ui.legacy_visible=nil
    if ui.highlight and ui.previous_tab and not native_navigation then
      pcall(function()ui.highlight:ChangeButton(ui.previous_tab)end)
    end
    if pointer(ui.tab.go) then paint(ui.tab,false) end
    if pointer(ui.settings.go) then paint(ui.settings,false) end
    ui.settings_open=false
    ui.previous_tab=nil
  end
  pressed=nil
  confirmation=nil
  reload_confirm=false
end

local function destroy()
  close()
  if ui then
    if pointer(ui.spacer) then ui.spacer:SetActive(true) end
    if ui.rail_size and pointer(ui.rail) then ui.rail.sizeDelta=ui.rail_size end
    destroy_asset(ui.filth_crop)
    local object=class('UnityEngine.Object')
    for i=#ui.owned,1,-1 do
      local go=ui.owned[i]
      if pointer(go) then pcall(function()object.Destroy(go)end) end
    end
  end
  ui=nil
end

local function reload(keep)
  local list=fs.list(view=='import')
  records={}
  for _,entry in ipairs(list) do
    if (view=='mods' and entry.folder~=2) or (view=='removed' and entry.folder==2) or view=='import' then
      records[#records+1]=entry
    end
  end
  sort_names(records)
  selected=nil
  for _,entry in ipairs(records) do
    if keep and entry.name==keep.name and entry.folder==keep.folder then selected=entry;break end
  end
  confirmation=nil
end

local function change_view(next_view,keep)
  stop_keyboard()
  view,page=next_view,1
  reload(keep)
end

local function entry_key(entry)
  return entry.folder..':'..entry.name
end

local function defer_action(entry,to,deleting)
  pending_actions[entry_key(entry)]={entry=entry,to=to,deleting=deleting}
  status='Change queued for the main menu.'
  confirmation=nil
end

local function change_mod(to)
  local entry=selected
  if not in_main_menu() then defer_action(entry,to);return end
  local ok,message=fs.change(entry.name,entry.folder,to)
  status=message
  if ok and (entry.folder==0 or to==0 or to==2) then reload_available=true end
  if ok and entry.folder<2 and to<2 then
    -- Both states share the Installed list. Keep the existing row and icon
    -- and reflect the committed change without a second filesystem scan.
    entry.folder,entry.loaded,entry.pending=to,to==0,nil
    confirmation=nil
  else
    reload({name=entry.name,folder=ok and to or entry.folder})
  end
end

local function delete_mod()
  if not in_main_menu() then defer_action(selected,nil,true);return end
  local ok,message=fs.delete(selected.name)
  if ok then reload_available=true end
  status=message
  reload()
end

local function config_key(file)
  return entry_key(selected)..'/'..file
end

local function read_config(name)
  local bytes,message=fs.config(selected.name,selected.folder,name)
  if not bytes then status=message;return end
  local draft=pending_configs[config_key(name)]
  if draft then bytes=draft.bytes end
  config_file,config_text,config_lines=name,bytes,{}
  local start=1
  while start<=#bytes do
    local stop=bytes:find('[\r\n]',start) or (#bytes+1)
    local ending=bytes:sub(stop,stop)
    if ending=='\r' and bytes:sub(stop+1,stop+1)=='\n' then ending='\r\n' end
    local line=bytes:sub(start,stop-1)
    local key,value=line:match('^%s*([%w_.%-]+)%s*=%s*(.-)%s*$')
    config_lines[#config_lines+1]={line=line,ending=ending,key=key,value=value}
    start=stop+#ending
  end
  view,page='values',1
end

local function save_config(bytes)
  if #bytes>65536 or bytes:find('%z') then return nil,'Config must be text under 64 KB.' end
  local key=config_key(config_file)
  local draft=pending_configs[key]
  if draft or not in_main_menu() then
    pending_configs[key]={entry=selected,file=config_file,base=draft and draft.base or config_text,bytes=bytes}
    return true,'Config queued for the main menu.'
  end
  local ok,message=fs.config(selected.name,selected.folder,config_file,config_text,bytes)
  return ok,ok and 'Config saved. Reload the mod if it reads settings at startup.' or message
end

local function open_config()
  local found,message=fs.configs(selected.name,selected.folder)
  if not found then status=message;return end
  files=sort_names(found)
  if #files==1 then read_config(files[1])
  elseif #files>1 then view,page='files',1
  else status='Place mod.cfg beside main.lua to add settings.' end
end

local function write_value(row,value)
  if type(value)~='string' or #value>1024 or value:find('[%z\r\n]') or not utf8.len(value) then
    status='Enter a single line of text.'
    return
  end
  local prefix,previous,suffix=row.line:match('^(%s*[%w_.%-]+%s*=%s*)(.-)(%s*)$')
  local original,comment=previous:match('^(.-)(%s+[;#].*)$')
  if comment then suffix=comment..suffix end
  if value==(original or previous) then return end
  local proposed=prefix..value..suffix
  local lines={}
  for i,entry in ipairs(config_lines) do lines[i]=(entry==row and proposed or entry.line)..entry.ending end
  local bytes=table.concat(lines)
  local ok,message=save_config(bytes)
  if ok then
    row.line,row.value=proposed,value
    config_text=bytes
  end
  status=message
end

local function edit_value(row)
  stop_keyboard()
  local klass=class('UnityEngine.TouchScreenKeyboard')
  if not klass then status='Android keyboard unavailable.';return end
  local initial=row and (row.value:match('^(.-)%s+[;#]') or row.value) or config_text
  local ok,k=pcall(function()
    return klass.Open(initial,0,false,row==nil,false,false,row and row.key or config_file,row and 1024 or 65536)
  end)
  if row and (not ok or not k) then
    ok,k=pcall(function()return klass.Open(initial)end)
  end
  if not ok or not k then status='Android keyboard unavailable.';return end
  keyboard,edit=k,{row=row,value=initial}
  status='Use Done on the keyboard to save.'
end

local function poll_keyboard()
  if not keyboard or clock<next_keyboard then return false end
  next_keyboard=clock+.08
  local state=get(keyboard,'status')
  local value=get(keyboard,'text')
  if type(value)=='string' and (state==0 or value~='') then edit.value=value end
  if state==0 or (state==nil and get(keyboard,'active',false)) then return false end
  if state==1 and edit.row then
    write_value(edit.row,edit.value)
  elseif state==1 then
    if utf8.len(edit.value) then
      local ok,message=save_config(edit.value)
      if ok then read_config(config_file) end
      status=message
    else status='Config must be UTF-8 text.' end
  else status='Edit cancelled.' end
  stop_keyboard()
  return true
end

local function install(name,path)
  -- Stage the ZIP even in the menu: the scene can change during extraction.
  local ok,message=fs.install(name,path,true)
  if not ok and path then os.remove(path) end
  busy=ok==true
  status=ok and 'Installing mod...' or message
end

local function choose_file()
  local ok,why=fs.pick()
  if ok then
    picking=true
    status='Choose a ZIP in Android Files.'
  else
    change_view('import')
    status=why
  end
end

local function poll_import()
  if clock<next_picker then return false end
  if not picking and not busy then return false end
  next_picker=clock+.12
  if picking then
    local result,path,name=fs.pick_poll()
    if not result then return false end
    picking=false
    if result=='file' then install(name,path)
    elseif result=='cancelled' then status='File selection cancelled.'
    else status=path or 'Could not read the selected file.' end
    return true
  end
  local result,message=fs.status()
  if result==1 then return false end
  busy=false
  if result==2 then reload_available=true end
  if result==3 then pending_installs=true end
  status=message or ''
  if view=='mods' or view=='removed' or view=='import' then reload(selected) end
  return true
end

local function apply_pending()
  if not (pending_installs or next(pending_actions) or next(pending_configs) or next(pending_reloads)) then return false end
  if not in_main_menu() then return false end
  local key,draft=next(pending_configs)
  local ok,message,name
  -- Preserve the original folder until its config writes are done. Reload
  -- enabled mods only after toggles, so a queued disable cannot restart a mod.
  if draft then
    pending_configs[key]=nil
    local entry=draft.entry
    name=entry.name
    ok,message=fs.config(name,entry.folder,draft.file,draft.base,draft.bytes)
    if ok then
      if entry.folder==0 then pending_reloads[name]=true end
      message='Config saved for '..name..'.'
    end
  else
    local action
    key,action=next(pending_actions)
    if action then
      pending_actions[key]=nil
      local entry=action.entry
      name=entry.name
      if action.deleting then ok,message=fs.delete(name)
      else
        local from,to=entry.folder,action.to
        ok,message=fs.change(name,from,to)
        if ok and (from==0 or to==0) then pending_reloads[name]=nil end
      end
    else
      name=next(pending_reloads)
      if name then
        pending_reloads[name]=nil
        ok,message=fs.reload_mod(name)
        if ok then message='Mod reloaded with the new config.' end
      elseif pending_installs and not busy then
        ok,message=fs.apply_install()
        if not ok then pending_installs=false end
      end
    end
  end
  if message then
    if ok then reload_available=true
    else
      local detail=name and name..': '..message or message
      log('[WARN] Mod manager: '..detail)
    end
    if not apply_error or not ok then status=message end
    apply_error=not ok or apply_error
    if view=='mods' or view=='removed' or view=='import' then reload(selected) end
  end
  return message~=nil
end

local function page_items()
  if view=='files' then return files end
  if view=='values' then
    local values={}
    for _,row in ipairs(config_lines) do
      if row.key then values[#values+1]=row end
    end
    return values
  end
  return records
end

local function restart_scene()
  local scene=class('SceneHelper')
  local current=get(scene,'CurrentScene')
  local pending=get(scene,'PendingScene','')
  reload_confirm=false
  if not in_main_menu() or type(current)~='string' or current=='' or (pending~='' and pending~=current) then
    status='Wait for the current scene to finish loading.'
    return
  end
  close()
  local ok,why=pcall(function()scene.RestartScene()end)
  if ok then reload_available=false
  else status='Could not reload scene.';log('[WARN] Mod manager: '..tostring(why)) end
end

local function render()
  ui.settings_page:SetActive(ui.settings_open==true)
  ui.list_page:SetActive(not ui.credits_open and not ui.settings_open)
  if ui.settings_open then
    ui.credits_page:SetActive(false)
    local enabled=_live_console()
    set_button(ui.console,'LOG PANEL    [ '..(enabled and 'ON' or 'OFF')..' ]',function()
      local ok,result=pcall(_live_console,not enabled)
      if ok then ui.settings_error=nil else ui.settings_error='Could not apply setting. Check modloader.log.';log('[WARN] '..tostring(result)) end
    end,enabled)
    ui.hint.text=ui.settings_error or 'Visible in the main menu and while paused.'
    return
  end
  ui.credits_page:SetActive(ui.credits_open)
  if ui.credits_open then return end
  local list=page_items()
  local mod_rows=view=='mods' or view=='removed'
  local last=math.max(1,math.ceil(#list/rows_per_page))
  page=math.min(page,last)
  local title=view=='values' and config_file or view=='files' and 'CONFIG' or 'MODS'
  ui.title.text='-- '..title..' --'
  local function clear_status()
    if not busy and not picking then status,apply_error='',false end
  end
  set_button(ui.tabs.mods,'INSTALLED',function()clear_status();change_view('mods')end,
    view=='mods' or view=='files' or view=='values')
  set_button(ui.tabs.removed,'REMOVED',function()clear_status();change_view('removed')end,view=='removed')
  set_button(ui.tabs.import,picking and 'CHOOSE A ZIP' or busy and 'INSTALLING' or 'ADD MOD',function()
    if not picking and not busy then choose_file() end
  end)
  for i,handle in ipairs(ui.rows) do
    local entry=list[(page-1)*rows_per_page+i]
    local label,action='',nil
    if entry then
      if view=='files' then
        label=entry
        action=function()read_config(entry)end
      elseif view=='values' then
        label=entry.key..' = '..entry.value
        action=function()edit_value(entry)end
      else
        label=entry.name
        action=function()selected=entry;confirmation=nil end
      end
    end
    set_button(handle,label,action,entry~=nil and entry==selected)
    handle.state.text=mod_rows and entry and folder_labels[entry.folder] or ''
    show_row_icon(handle,mod_rows and entry or nil)
  end
  set_button(ui.prev,'< PREV',page>1 and function()page=page-1 end or nil)
  set_button(ui.next,'NEXT >',page<last and function()page=page+1 end or nil)
  ui.counter.text=last>1 and tostring(page)..' / '..last or ''
  local title,detail='',''
  local actions={}
  local function action(label,fn)actions[#actions+1]={label,fn}end
  if view=='files' or view=='values' then
    title=selected.name
    detail=view=='values' and 'Choose a value to edit.' or 'Choose a .cfg or .ini file.'
    if #list==0 then detail=view=='values' and 'Use EDIT FILE to edit the text.' or 'No config files available.' end
    if view=='values' then action('EDIT FILE',function()edit_value(nil)end) end
    action('BACK',function()
      stop_keyboard()
      if view=='values' then view,page='files',1 else change_view('mods',selected) end
    end)
  elseif view=='import' then
    title=selected and selected.name or 'IMPORT FROM INBOX'
    detail=selected and 'Install this local ZIP.' or 'Alternative: place a ZIP in ModLoader/inbox.'
    if selected and not busy then action('INSTALL',function()install(selected.name)end) end
    action('REFRESH',function()reload(selected)end)
    action('COPY INBOX PATH',function()
      local ok=pcall(function()class('UnityEngine.GUIUtility').systemCopyBuffer=il2cpp.dir..'/inbox' end)
      status=ok and 'Inbox path copied.' or 'Inbox: '..il2cpp.dir..'/inbox'
    end)
  elseif selected then
    title=selected.name
    detail=folder_labels[selected.folder]
    local queued=pending_actions[entry_key(selected)]
    if queued then
      local destination=queued.deleting and 'Delete files' or folder_labels[queued.to]
      detail=detail..'  >  '..destination..' at the main menu'
      action('UNDO',function()
        pending_actions[entry_key(selected)]=nil
        status='Queued change undone.'
      end)
      if selected.folder~=2 then action('CONFIG',open_config) end
    elseif selected.pending then
      detail=detail..'  >  '..folder_labels[selected.pending]..' on restart'
      action('APPLY NOW',function()change_mod(selected.pending)end)
      action('UNDO',function()
        local _,message=fs.schedule(selected.name,selected.folder,-1)
        status=message or 'Pending change undone.'
        reload(selected)
      end)
    elseif confirmation then
      local deleting=confirmation=='delete'
      detail=deleting and 'Permanently delete this mod and its settings?' or 'Move this mod to Removed?'
      action(deleting and 'DELETE FILES' or 'CONFIRM REMOVE',deleting and delete_mod or function()change_mod(2)end)
      action('CANCEL',function()confirmation=nil end)
    elseif selected.folder==2 then
      action('RESTORE',function()change_mod(1)end)
      action('DELETE',function()confirmation='delete'end)
    else
      if selected.folder==0 then detail=selected.loaded and 'Loaded' or 'Could not start. See modloader.log.' end
      action(selected.folder==0 and 'DISABLE' or 'ENABLE',function()change_mod(selected.folder==0 and 1 or 0)end)
      action('CONFIG',open_config)
      action('REMOVE',function()confirmation='remove'end)
    end
  else
    detail=#list==0 and (view=='removed' and 'No removed mods.' or 'No installed mods.') or 'Select a mod to manage it.'
  end
  ui.detail_title.text=title
  ui.detail.text=detail
  if reload_confirm then
    detail='Reload the current scene? Unsaved progress may be lost.'
    ui.detail.text=detail
    actions={{'RELOAD',restart_scene},{'CANCEL',function()reload_confirm=false end}}
  end
  local main_menu=in_main_menu()
  ui.status.text=status~='' and status or (not main_menu and 'Changes apply when you return to the main menu.' or '')
  set_button(ui.reload,'RELOAD SCENE',main_menu and reload_available and not reload_confirm and function()reload_confirm=true end or nil)
  for i,handle in ipairs(ui.actions) do
    local item=actions[i]
    set_button(handle,item and item[1] or '',item and item[2])
  end
end

local function number(object,key,default)
  local value=get(object,key)
  return type(value)=='number' and value or default
end

local function layout_page()
  -- The base settings pages use a 620 by 650 control column centered on
  -- OptionsMenu. Shift only when the available space ends at the nav rail.
  local bounds=get(ui.menu.transform,'rect')
  local w=number(bounds,'width',number(bounds,'m_Width',1600))
  local h=number(bounds,'height',number(bounds,'m_Height',720))
  local width=math.min(ui.column_width,math.max(1,w-ui.left_inset-24))
  local height=math.min(ui.column_height,math.max(1,h-32))
  if ui.width==width and ui.height==height and ui.menu_width==w then return end
  ui.width,ui.height,ui.menu_width=width,height,w
  local rt=ui.panel.transform
  rt.sizeDelta={width,height}
  rt.anchoredPosition={math.max(0,ui.left_inset+width/2-w/2),0}
  ui.icon_size=math.min(35,height*.055,width*.10)
  for _,row in ipairs(ui.rows) do
    row.icon.transform.sizeDelta={ui.icon_size,ui.icon_size}
    row.icon.transform.anchoredPosition={10+ui.icon_size/2,0}
    row.label.transform.offsetMin={row.icon_entry and ui.icon_size+20 or 12,4}
  end
end

local function build(menu,rail,source,back)
  local tmp,image=class('TMPro.TextMeshProUGUI'),class('UnityEngine.UI.Image')
  local sample=assert(source.gameObject:GetComponentInChildren(tmp,true))
  local sample_image=assert(source.gameObject:GetComponent(image))
  local highlight=rail.gameObject:GetComponent(class('ButtonHighlightParent'))
  local sprites=get(highlight,'buttonSprites')
  local outline=type(sprites)=='table' and sprites[1] or get(sample_image,'sprite')
  local pages=menu.transform:Find('Pages')
  local general=pages and pages:Find('General') or menu.transform:Find('Gameplay Options')
  assert(pages or general,'Options pages missing')
  local scroll=general and general:Find('Scroll Rect')
  local column=get(scroll,'sizeDelta')
  local tab_size=get(source,'sizeDelta')
  local rail_pos=get(rail,'anchoredPosition')
  local rail_size=get(rail,'sizeDelta')
  local tab_font=number(sample,'fontSize',14)
  local body_font=math.max(16,tab_font)
  ui={menu=menu,rail=rail,pages=pages and pages.gameObject,highlight=highlight,owned={},targets={},rows={},actions={},tabs={},
    column_width=number(column,'x',620),column_height=number(column,'y',650),
    left_inset=number(rail_pos,'x',90)+number(rail_size,'x',160)+24,
    skin={font=assert(sample.font),material=get(sample,'fontSharedMaterial'),
      font_style=number(sample,'fontStyle',0),character_spacing=number(sample,'characterSpacing',0),
      image_type=number(sample_image,'type',1),fill_center=get(sample_image,'fillCenter',true),
      corner_scale=number(sample_image,'pixelsPerUnitMultiplier',5.4),
      outline_sprite=outline,pressed_sprite=get(highlight,'pressedVersion')}}
  local tab_width,tab_height=number(tab_size,'x',160),number(tab_size,'y',40)
  -- Both serialized menus have a blank 50-unit separator before Back.
  -- Replace it with 20 + 40 + 40 and two 5-unit layout gaps.
  local spacer=rail:Find('Text (9)')
  if spacer and spacer.gameObject.activeSelf then
    ui.spacer=spacer.gameObject
    ui.spacer:SetActive(false)
    if rail_size then
      ui.rail_size={rail_size.x,rail_size.y}
      rail.sizeDelta={rail_size.x,rail_size.y+60}
    end
  end
  local function place(go,h)
    go.transform.sizeDelta={tab_width,h}
    go.transform:SetSiblingIndex(back:GetSiblingIndex())
    pcall(function()
      local layout=go:AddComponent(class('UnityEngine.UI.LayoutElement'))
      layout.preferredHeight=h
      layout.preferredWidth=tab_width
      layout.flexibleHeight=0
    end)
  end
  local heading=text(rail.gameObject,'Category',{0,0,1,1},tab_font,514)
  heading.text='-- CAT LOADER --'
  place(heading.gameObject,tab_height*.5)
  local tab=button(rail.gameObject,'Tab',nil,tab_font)
  local settings=button(rail.gameObject,'Settings',nil,tab_font)
  ui.tab,ui.settings=tab,settings
  for _,item in ipairs({tab,settings})do
    set_rect(item.label.transform,0,0,1,1,0)
    place(item.go,tab_height)
  end
  local function open_page(is_settings)
    if ui.open then
      if ui.settings_open==is_settings then close();return end
      close()
    end
    ui.settings_open=is_settings
    ui.settings_error=nil
    if not is_settings then
      if not picking and not busy and not apply_error then status='' end
      change_view('mods')
    end
    local native_buttons=get(ui.highlight,'buttons',{})
    if ui.skin.pressed_sprite and type(native_buttons)=='table' then
      for _,native in ipairs(native_buttons) do
        if get(native,'sprite')==ui.skin.pressed_sprite then ui.previous_tab=native;break end
      end
    end
    if ui.highlight then pcall(function()ui.highlight:ChangeButton(nil)end) end
    if ui.pages then
      ui.pages_was_active=get(ui.pages,'activeSelf',true)
      ui.pages:SetActive(false)
    else
      -- 6B has independent siblings. A native rail click has already
      -- switched pages by the time the Press postfix is called.
      ui.legacy_visible={}
      for _,name in ipairs({'Gameplay Options','Controls Options','Video Options','Audio Options','HUD Options','Assist Options','ColorBlindness Options','Save Slots','Palette Selector','Rumble Settings','Advanced Options'}) do
        local native=menu.transform:Find(name)
        if native and native.gameObject.activeSelf then
          table.insert(ui.legacy_visible,native.gameObject)
          native.gameObject:SetActive(false)
        end
      end
    end
    ui.open=true
    paint(is_settings and settings or tab,true)
    layout_page()
    ui.panel:SetActive(true)
    ui.panel.transform:SetAsLastSibling()
    render()
  end
  set_button(tab,'MODS',function()open_page(false)end)
  set_button(settings,'LOADER SETTINGS',function()open_page(true)end)

  local panel=make('Page',menu,'UnityEngine.RectTransform')
  ui.panel=panel
  panel:SetActive(false)
  local rt=panel.transform
  set_rect(rt,.5,.5,.5,.5)
  rt.pivot={.5,.5}
  local prefs=make('SettingsPage',panel,'UnityEngine.RectTransform')
  ui.settings_page=prefs
  set_rect(prefs.transform,0,0,1,1)
  text(prefs,'SettingsTitle',{0,.918,1,.98},body_font+6,514).text='-- LOADER SETTINGS --'
  ui.console=button(prefs,'LogPanel',{.1,.74,.9,.82},body_font+2)
  ui.hint=text(prefs,'PanelInfo',{0,.65,1,.72},body_font,514)
  ui.hint.color=muted
  set_button(button(prefs,'SettingsBack',{.8,.007,1,.068},tab_font),'BACK',close)
  local list_page=make('ListPage',panel,'UnityEngine.RectTransform')
  ui.list_page=list_page
  set_rect(list_page.transform,0,0,1,1)
  local credits=make('CreditsPage',panel,'UnityEngine.RectTransform')
  ui.credits_page=credits
  set_rect(credits.transform,0,0,1,1)
  credits:SetActive(false)
  local credits_title=text(credits,'CreditsTitle',{0,.918,1,.98},body_font+6,514)
  credits_title.text='-- CREDITS --'
  local credit_name=text(credits,'CreditName',{0,.55,1,.66},body_font+8,514)
  credit_name.text='ModLoader creator: Mister Cat'
  credit_name.color={.38,.90,.46,1}
  local thanks=text(credits,'CreditThanks',{0,.48,1,.55},body_font+3,514)
  thanks.text='Special thanks: hilenaz'
  thanks.color={.47,.47,.47,1}
  local testers=text(credits,'CreditTesters',{.02,.37,.98,.46},body_font+3,514)
  testers.text='Testers: Hilenaz, Unbless, Onur, random pale fool'
  testers.color={.80,.80,.80,1}
  testers.enableWordWrapping=true
  local ai=text(credits,'CreditAI',{.23,.008,.77,.068},tab_font,514)
  ai.text='AI was used in this project.'
  ai.color={.75,.28,.30,1}
  set_button(button(credits,'CreditsBack',{.80,.007,1,.068},tab_font),'BACK',function()ui.credits_open=false end)
  ui.reload=button(list_page,'Reload',{0,.007,.24,.068},tab_font)
  set_button(button(list_page,'Credits',{.80,.007,1,.068},tab_font),'CREDITS',function()
    stop_keyboard()
    ui.credits_open=true
  end)
  ui.title=text(list_page,'Title',{0,.918,1,.98},body_font+6,514)

  ui.tabs.mods=button(list_page,'Installed',{0,.836,.30,.904},body_font)
  ui.tabs.removed=button(list_page,'Removed',{.325,.836,.625,.904},body_font)
  ui.tabs.import=button(list_page,'Import',{.65,.836,1,.904},body_font)
  for i=1,rows_per_page do
    local y=.741-(i-1)*.084
    local row=button(list_page,'Row'..i,{0,y,1,y+.079},math.floor(body_font*1.18+.5))
    row.label.alignment=513
    set_rect(row.label.transform,0,0,.74,1,12)
    row.label.transform.offsetMax={-12,-4}
    row.state=text(row.go,'RowState'..i,{.75,0,.972,1},tab_font,516)
    local icon_go,icon=make('RowIcon'..i,row.go,'UnityEngine.UI.Image')
    set_rect(icon_go.transform,0,.5,0,.5)
    icon_go.transform.pivot={.5,.5}
    icon.preserveAspect=true
    icon.raycastTarget=false
    icon.enabled=false
    row.icon=icon
    ui.rows[i]=row
  end
  ui.prev=button(list_page,'Previous',{0,.262,.21,.316},tab_font)
  ui.next=button(list_page,'Next',{.79,.262,1,.316},tab_font)
  ui.counter=text(list_page,'Counter',{.23,.262,.77,.316},tab_font,514)
  ui.detail_title=text(list_page,'Selected',{0,.211,1,.259},body_font+2,514)
  ui.detail=text(list_page,'Detail',{0,.154,1,.209},body_font,514)
  ui.detail.color=muted
  ui.detail.enableWordWrapping=true
  for i=1,3 do
    local x=(i-1)*.345
    ui.actions[i]=button(list_page,'Action'..i,{x,.082,x+.31,.15},body_font)
  end
  ui.status=text(list_page,'Status',{.26,.007,.78,.07},tab_font,514)
  ui.status.color=muted
  ui.status.enableWordWrapping=true
end

local function settings_menu()
  local options=class('OptionsManager')
  local manager=get(options,'Instance')
  local menu=get(get(manager,'optionsMenu'),'gameObject')
  if visible(menu) then return menu end
  -- Scene-wide searches for a closed Settings menu can stall gameplay.
  -- Keep discovery for the title screen, pause, and builds without these fields.
  if pointer(manager) and get(manager,'paused')==false and get(manager,'mainMenu')==false then return end
  if options and il2cpp.find_object then
    local ok,active_manager=pcall(il2cpp.find_object,options)
    if ok and active_manager~=manager then
      menu=get(get(active_manager,'optionsMenu'),'gameObject')
      if visible(menu) then return menu end
    end
  end
  local kind=class('UnityEngine.GameObject')
  if not kind then return end
  local path=in_main_menu() and '/Canvas/OptionsMenu' or 'Player/Canvas/OptionsMenu'
  local ok,found=pcall(function()return kind.Find(path)end)
  if ok and visible(found) then return found end
  local settings=class('SettingsMenu.Components.SettingsMenu')
  if settings and il2cpp.find_object then
    local ok,component=pcall(il2cpp.find_object,settings)
    local candidate=ok and get(component,'gameObject')
    if visible(candidate) then return candidate end
  end
  local ok,fallback=pcall(function()return kind.Find('OptionsMenu')end)
  if ok then return fallback end
end

function on_start()
  local kind=class('UnityEngine.UI.Button')
  if not kind then return end
  local ok,id=pcall(il2cpp.hook,kind,'Press',0,nil,function(button)
    if not ui or not visible(ui.menu) then return end
    local handle=ui.targets[pointer(button)]
    if handle and visible(handle.go) then
      pressed=handle
    elseif visible(ui.panel) then
      local parent=get(get(button,'transform'),'parent')
      if parent==ui.rail then close(true) end
    end
  end)
  if not ok or id==nil or id==false then error('Settings button hook unavailable: '..tostring(id)) end
  local options=class('OptionsManager')
  if options then
    pcall(il2cpp.hook,options,'OpenOptions',0,nil,function(manager)
      opened_menu=get(get(manager,'optionsMenu'),'gameObject')
    end)
  end
end

local function update_menu(dt)
  clock=clock+math.min(dt,.3)
  local imported=poll_import()
  local applied=apply_pending()
  if ui and not pointer(ui.menu) then destroy() end
  if opened_menu or (clock>=next_scan and (not ui or not visible(ui.menu))) then
    next_scan=clock+.25
    local menu=visible(opened_menu) and opened_menu or settings_menu()
    opened_menu=nil
    if visible(menu) and (not ui or menu~=ui.menu) then
      if ui then destroy() end
      local rail=menu.transform:Find('Navigation Rail') or menu.transform:Find('Panel')
      local source=rail and (rail:Find('General') or rail:Find('Gameplay'))
      local back=rail and rail:Find('Back')
      if source and back then
        local ok,why=pcall(build,menu,rail,source,back)
        if not ok then destroy();next_scan=clock+3;log('[WARN] Mod manager: '..tostring(why)) end
      end
    end
  end
  if not ui then return end
  if not visible(ui.menu) then close();return end
  local handle=pressed
  pressed=nil
  if handle and handle.action and visible(handle.go) then
    local ok,why=pcall(handle.action)
    if not ok then status='Action failed. See modloader.log.';log('[WARN] Mod manager: '..tostring(why)) end
    if visible(ui.panel) then render() end
  end
  if visible(ui.panel) then
    if clock>=next_layout then
      next_layout=clock+.25
      layout_page()
    end
    if poll_keyboard() or imported or applied then render() end
    if not ui.credits_open and not ui.settings_open then load_one_icon() end
  end
end

-- A stale Unity element must not disable the manager's Press hook.
-- Retry only the repaint. Never replay a completed filesystem action.
local repaint,reported
local function update_page(dt)
  if repaint and ui and visible(ui.panel) then render() end
  repaint=false
  update_menu(dt)
end
function on_update(dt)
  local ok,why=pcall(update_page,dt)
  if ok then reported=false;return end
  pressed=nil
  if not reported then
    log('[WARN] Mod manager refresh: '..tostring(why))
    reported=true
    repaint=true
  else
    repaint=false
    pcall(destroy)
    ui=nil
    next_scan=clock+1
  end
end

function on_shutdown()
  destroy()
end
