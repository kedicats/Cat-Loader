-- Built-in log viewer. Unity main thread only. Input is read only in the menu
-- or pause screen; no game action, input setting or time scale is changed.
local snapshot=assert(_console_snapshot,'internal log source missing')
local initial=assert(_console_layout,'internal panel settings missing')
local save=assert(_console_save,'internal panel persistence missing')
local notice=_console_notice
local classes={}
local ui,options,disabled=nil,nil,false
local clock,next_lookup,next_build,next_notice,next_snapshot=0,0,0,0,0
local last_generation=-1
local layout=initial()
local entries,rows={},{}
local offset,columns,visible_rows=0,72,8
local dirty,layout_dirty,save_dirty=true,true,false
local gesture,armed,visible=nil,false,false
local screen_w,screen_h,unit=1280,720,48
local text_size,scale=18,1
local pointer_supported=false

local function safe(fn,default)
  local ok,value=pcall(fn)
  if ok and value~=nil and type(value)~='function'then return value end
  return default
end
local function object(value)return type(value)=='table'or type(value)=='userdata'end
local function alive(value)
  if not object(value)then return false end
  local pointer=safe(function()return value.m_CachedPtr end)
  return type(pointer)=='number'and pointer~=0
end
local function cls(name)
  if classes[name]~=nil then return classes[name]or nil end
  local value=safe(function()return il2cpp.class(name)end)
  classes[name]=object(value)and value or false
  return classes[name]or nil
end
local function objects(name)
  local class=cls(name);if not class then return{}end
  local list=safe(function()return il2cpp.find_objects(class)end)
  return type(list)=='table'and list or{}
end
local function warn(message)
  if clock<next_notice then return end;next_notice=clock+10
  if type(notice)=='function'then pcall(notice,tostring(message))end
end
local function clamp(n,lo,hi)return math.max(lo,math.min(hi,n))end
local function bound_layout()
  layout.width=clamp(tonumber(layout.width)or.36,.30,.96)
  layout.height=clamp(tonumber(layout.height)or.40,.24,.92)
  layout.x=clamp(tonumber(layout.x)or.61,.02,.98-layout.width)
  layout.y=clamp(tonumber(layout.y)or.54,.02,.98-layout.height)
  layout.minimized=layout.minimized==true
end
bound_layout()
local function persist()
  if not save_dirty then return end;save_dirty=false
  local ok,why=pcall(save,layout.x,layout.y,layout.width,layout.height,layout.minimized)
  if not ok then warn('Could not save panel position: '..tostring(why))end
end
local function cancel_gesture()
  gesture=nil;armed=false;persist()
end
local function hide()
  if ui and alive(ui.root)then pcall(function()ui.root:SetActive(false)end)end
  if visible then cancel_gesture()end;visible=false
end
local function destroy()
  hide()
  if ui then
    local object_class=cls('UnityEngine.Object')
    if object_class then
      -- Track before AddComponent/SetParent: either can throw, even before a
      -- GameObject has a parent. Destroy only allocations owned by this panel.
      for i=#ui.owned,1,-1 do
        local item=ui.owned[i]
        if alive(item)then pcall(function()object_class.Destroy(item)end)end
      end
    end
  end
  ui=nil;last_generation=-1;layout_dirty=true;dirty=true;pointer_supported=false
end
local function allowed()
  if not alive(options)and clock>=next_lookup then
    next_lookup=clock+1
    local class=cls('OptionsManager')
    options=class and safe(function()return il2cpp.find_object(class)end)
  end
  if alive(options)then
    if safe(function()return options.mainMenu end,false)==true or
       safe(function()return options.paused end,false)==true then return true end
  end
  local helper=cls('SceneHelper')
  local scene=helper and safe(function()return helper.CurrentScene end)
  return type(scene)=='string'and scene:lower():gsub('[ _-]','')=='mainmenu'
end
local function canvas()
  local selected,order=nil,-math.huge
  for _,candidate in ipairs(objects('UnityEngine.Canvas'))do
    local mode=safe(function()return candidate.renderMode end,-1)
    if alive(candidate)and(mode==0 or mode==1)and
       safe(function()return candidate.isActiveAndEnabled end,false)==true and
       safe(function()return candidate.isRootCanvas end,false)==true and
       safe(function()return candidate.gameObject.activeInHierarchy end,false)==true then
      local sorting=tonumber(safe(function()return candidate.sortingOrder end,0))or 0
      if sorting>=order then selected,order=candidate,sorting end
    end
  end
  return selected
end
local function graphic_target(graphic,target)
  graphic.raycastTarget=target
  assert(graphic.raycastTarget==target,'Graphic raycastTarget API unavailable')
end
local function place(go,parent,amin,amax,omin,omax)
  local rect=go.transform;rect:SetParent(parent.transform,false)
  rect.anchorMin=amin;rect.anchorMax=amax
  rect.offsetMin=omin or{0,0};rect.offsetMax=omax or{0,0};rect.localScale={1,1,1}
  return rect
end
local function build(parent)
  local GO,TMP,Image=cls('UnityEngine.GameObject'),cls('TMPro.TextMeshProUGUI'),cls('UnityEngine.UI.Image')
  if not GO or not TMP or not Image then return false,'UI types missing'end
  local font,material
  for _,source in ipairs(objects('TMPro.TMP_Text'))do
    font=safe(function()return source.font end)
    if object(font)then material=safe(function()return source.fontSharedMaterial end);break end
  end
  if not object(font)then return false,'waiting for loaded UI font'end
  local ok,why=pcall(function()
    ui={canvas=parent,owned={}}
    local function go(name)
      local item=il2cpp.new(GO,'ML_LogConsole_'..name)
      ui.owned[#ui.owned+1]=item;item:SetActive(false);return item
    end
    local root=go('Root');ui.root=root
    -- Keep the device-tested existing-Canvas approach. Some port builds strip
    -- Canvas creation/settings APIs; no new Canvas or input module is needed.
    local background=root:AddComponent(Image);graphic_target(background,false)
    background.color={.018,.024,.038,.95};ui.background=background
    place(root,parent,{0,0},{1,1})
    local function image(name,parent_go,color)
      local item=go(name)
      local image=item:AddComponent(Image);graphic_target(image,false);image.color=color
      place(item,parent_go,{0,0},{1,1});item:SetActive(true);return item
    end
    local function text(name,parent_go,align)
      local item=go(name)
      local component=item:AddComponent(TMP);graphic_target(component,false)
      place(item,parent_go,{0,0},{1,1},{8,2},{-8,-2})
      component.font=font;if object(material)then component.fontSharedMaterial=material end
      component.richText=false;assert(component.richText==false,'plain text API unavailable')
      component.enableWordWrapping=false;component.alignment=align or 257
      component.overflowMode=3 -- TMP Truncate; enum 0 would overflow the panel.
      component.color={.9,.94,1,1};component.text=''
      item:SetActive(true);return item,component
    end
    ui.header=image('Header',root,{.045,.09,.15,1})
    ui.title_go,ui.title=text('Title',ui.header)
    ui.minimize=image('Minimize',ui.header,{.11,.19,.28,1})
    ui.min_label_go,ui.min_label=text('MinimizeLabel',ui.minimize,514)
    ui.body_go,ui.body=text('Body',root)
    ui.footer=image('Footer',root,{.035,.055,.085,1})
    ui.status_go,ui.status=text('Status',ui.footer,514)
    ui.buttons={}
    for _,spec in ipairs({{'older','UP'},{'newer','DN'},{'latest','SON'},{'resize','///'}})do
      local button=image(spec[1],ui.footer,{.07,.12,.18,1})
      local label_go,label=text(spec[1]..'Label',button,514);label.text=spec[2]
      ui.buttons[spec[1]]={go=button,label=label,label_go=label_go}
    end
    ui.title.text=(il2cpp.loader_version or 'Ultrakill Cat Loader 1.7 Beta')..' | LOG';last_generation=-1;layout_dirty=true
  end)
  if not ok then destroy();return false,tostring(why)end
  return true
end
local function raycaster_ready()
  if alive(ui.raycaster)and safe(function()return ui.raycaster.isActiveAndEnabled end,false)==true then return true end
  if clock<(ui.next_raycaster or 0)then return false end
  ui.next_raycaster=clock+1
  local kind=cls('UnityEngine.UI.GraphicRaycaster')
  ui.raycaster=kind and safe(function()return ui.canvas:GetComponent(kind)end)
  if not alive(ui.raycaster)then
    for _,candidate in ipairs(objects('UnityEngine.UI.GraphicRaycaster'))do
      if safe(function()return candidate.gameObject==ui.canvas.gameObject end,false)then ui.raycaster=candidate;break end
    end
  end
  return alive(ui.raycaster)and safe(function()return ui.raycaster.isActiveAndEnabled end,false)==true
end
local function dimensions()
  local screen=cls('UnityEngine.Screen')
  local w=screen and tonumber(safe(function()return screen.width end))or 1280
  local h=screen and tonumber(safe(function()return screen.height end))or 720
  w=math.max(1,w);h=math.max(1,h)
  local factor=tonumber(safe(function()return ui.canvas.scaleFactor end,1))or 1
  factor=math.max(.01,factor)
  if w~=screen_w or h~=screen_h or factor~=scale then
    cancel_gesture();screen_w,screen_h,scale=w,h,factor;layout_dirty=true
  end
  unit=math.max(44,math.min(96,screen_h*.065))
  text_size=clamp(screen_h/scale*.023,15,24)
end
local function apply_layout()
  if not layout_dirty then return end;layout_dirty=false;dirty=true;bound_layout()
  local height=layout.minimized and unit/screen_h or layout.height
  local bottom=layout.y+layout.height-height
  place(ui.root,ui.canvas,{layout.x,bottom},{layout.x+layout.width,bottom+height})
  local u=unit/scale
  place(ui.header,ui.root,{0,1},{1,1},{0,-u},{0,0})
  place(ui.title_go,ui.header,{0,0},{1,1},{12,3},{-u-8,-3})
  place(ui.minimize,ui.header,{1,0},{1,1},{-u,0},{0,0})
  ui.min_label.text=layout.minimized and'+'or'-'
  ui.min_label.fontSize=text_size*1.2;ui.title.fontSize=text_size
  ui.body_go:SetActive(not layout.minimized);ui.footer:SetActive(not layout.minimized)
  place(ui.body_go,ui.root,{0,0},{1,1},{12,u+4},{-12,-u-4})
  place(ui.footer,ui.root,{0,0},{1,0},{0,0},{0,u})
  place(ui.buttons.older.go,ui.footer,{0,0},{0,1},{0,0},{u,0})
  place(ui.buttons.newer.go,ui.footer,{0,0},{0,1},{u,0},{u*2,0})
  place(ui.buttons.latest.go,ui.footer,{1,0},{1,1},{-u*2.4,0},{-u,0})
  place(ui.buttons.resize.go,ui.footer,{1,0},{1,1},{-u,0},{0,0})
  place(ui.status_go,ui.footer,{0,0},{1,1},{u*2+3,0},{-u*2.4-3,0})
  ui.body.fontSize=text_size;ui.status.fontSize=text_size*.85
  for _,button in pairs(ui.buttons)do button.label.fontSize=text_size end
  columns=math.max(18,math.floor((layout.width*screen_w/scale-28)/(text_size*.62)))
  visible_rows=math.max(1,math.floor((layout.height*screen_h/scale-2*u-10)/(text_size*1.28)))
end
local function xy(value)
  if not object(value)then return end
  local x=tonumber(safe(function()return value.x end))or tonumber(safe(function()return value[1]end))
  local y=tonumber(safe(function()return value.y end))or tonumber(safe(function()return value[2]end))
  if x and y and x==x and y==y and math.abs(x)<1e8 and math.abs(y)<1e8 then return x,y end
end
local function control_value(control)
  if not object(control)then return nil end
  return safe(function()return control:ReadValue()end)or safe(function()return control:ReadValueAsObject()end)
end
local function modern_pointer(class_name,touch)
  local kind=cls(class_name);local device=kind and safe(function()return kind.current end)
  if not object(device)then return end
  local pointer=touch and safe(function()return device.primaryTouch end)or device
  if not object(pointer)then return end
  local button=safe(function()return touch and pointer.press or pointer.leftButton end)
  local down=button and safe(function()return button.isPressed end)
  local x,y=xy(control_value(safe(function()return pointer.position end)))
  if type(down)~='boolean'or not x then return end
  local id=touch and tonumber(control_value(safe(function()return pointer.touchId end)))or'mouse'
  local phase=touch and tonumber(control_value(safe(function()return pointer.phase end)))
  return{x=x,y=y,down=down,cancelled=phase==4,id=touch and('touch:'..tostring(id or 0))or'mouse'}
end
local function read_pointer(wanted)
  local touch=modern_pointer('UnityEngine.InputSystem.Touchscreen',true)
  if touch and touch.down then return touch end
  local mouse=modern_pointer('UnityEngine.InputSystem.Mouse',false)
  if mouse and mouse.down then return mouse end
  local legacy=cls('UnityEngine.Input')
  if legacy then
    local count=tonumber(safe(function()return legacy.touchCount end))
    if count and count>0 then
      for i=0,math.min(count,8)-1 do
        local t=safe(function()return legacy.GetTouch(i)end)
        -- Touch is a boxed value type in the old bridge. Read its fields;
        -- never call an instance property getter on a boxed struct.
        local id=safe(function()return t.m_FingerId end)
        local phase=safe(function()return t.m_Phase end)
        local x,y=xy(safe(function()return t.m_Position end))
        local key='legacy:'..tostring(id)
        if x and(not wanted or key==wanted)then
          return{x=x,y=y,down=phase~=3 and phase~=4,cancelled=phase==4,id=key}
        end
      end
      return{down=false,id=wanted,cancelled=true}
    end
    local down=safe(function()return legacy.GetMouseButton(0)end)
    local x,y=xy(safe(function()return legacy.mousePosition end))
    if type(down)=='boolean'and x then return{x=x,y=y,down=down,id='legacy_mouse'}end
  end
  return touch or mouse
end
local function scroll(change)
  offset=clamp(offset+change,0,math.max(0,#rows-visible_rows));dirty=true
end
local function input()
  if not raycaster_ready()then
    if pointer_supported then graphic_target(ui.background,false);pointer_supported=false end
    cancel_gesture();warn('Log panel: waiting for the existing Canvas raycaster; input remains inactive');return
  end
  local pointer=read_pointer(gesture and gesture.id)
  local supported=pointer~=nil
  if supported~=pointer_supported then
    pointer_supported=supported;graphic_target(ui.background,supported)
  end
  if not pointer then
    cancel_gesture();warn('Log panel: waiting for the touch API; input remains inactive');return
  end
  if pointer.cancelled then cancel_gesture();return end
  if not pointer.down then
    if gesture then
      local action=gesture.action
      if pointer.x and pointer.y and math.abs(pointer.x-gesture.x*screen_w)+math.abs(pointer.y-gesture.y*screen_h)>9 then gesture.moved=true end
      if not gesture.moved then
        if action=='minimize'then layout.minimized=not layout.minimized;layout_dirty=true;save_dirty=true
        elseif action=='older'then scroll(math.max(1,visible_rows-1))
        elseif action=='newer'then scroll(-math.max(1,visible_rows-1))
        elseif action=='latest'then offset=0;dirty=true end
      end
      gesture=nil;persist()
    end
    armed=true;return
  end
  if gesture and gesture.id~=pointer.id then cancel_gesture();return end
  if not armed then return end
  local x,y=pointer.x/screen_w,pointer.y/screen_h
  if not gesture then
    local top=layout.y+layout.height
    local bottom=layout.minimized and top-unit/screen_h or layout.y
    if x<layout.x or x>layout.x+layout.width or y<bottom or y>top then armed=false;return end
    local action='scroll'
    if y>=top-unit/screen_h then
      action=x>=layout.x+layout.width-unit/screen_w and'minimize'or'drag'
    elseif not layout.minimized and y<=layout.y+unit/screen_h then
      local rx=(x-layout.x)*screen_w
      local right=(layout.x+layout.width-x)*screen_w
      if right<unit then action='resize'
      elseif right<unit*2.4 then action='latest'
      elseif rx<unit then action='older'
      elseif rx<unit*2 then action='newer'end
    end
    gesture={action=action,id=pointer.id,x=x,y=y,left=layout.x,bottom=layout.y,
      width=layout.width,height=layout.height,offset=offset,moved=false}
    return
  end
  local dx,dy=x-gesture.x,y-gesture.y
  if math.abs(dx*screen_w)+math.abs(dy*screen_h)>9 then gesture.moved=true end
  if gesture.action=='drag'then
    layout.x=gesture.left+dx;layout.y=gesture.bottom+dy;bound_layout();layout_dirty=true;save_dirty=true
  elseif gesture.action=='resize'then
    layout.width=clamp(gesture.width+dx,.30,.98-gesture.left)
    layout.height=clamp(gesture.height-dy,.24,gesture.bottom+gesture.height-.02)
    layout.y=gesture.bottom+gesture.height-layout.height;layout_dirty=true;save_dirty=true
  elseif gesture.action=='scroll'then
    offset=clamp(gesture.offset+math.floor(dy*screen_h/(text_size*scale*1.28)),0,math.max(0,#rows-visible_rows));dirty=true
  end
end
local function wrap(text,width)
  text=tostring(text or''):gsub('\r\n','\n'):gsub('\r','\n'):gsub('\t','  '):gsub('[%z\1-\8\11\12\14-\31\127]','?')
  local list,line,n={},'',0;local i=1
  while i<=#text do
    local b=text:byte(i);local len=b<128 and 1 or b>=194 and b<224 and 2 or b>=224 and b<240 and 3 or b>=240 and b<245 and 4 or 1
    local glyph=text:sub(i,i+len-1)
    if glyph=='\n'or n>=width then list[#list+1]=line;line='';n=0 end
    if glyph~='\n' then line=line..glyph;n=n+1 end
    i=i+len
  end
  if line~=''or #list==0 then list[#list+1]=line end
  return list
end
local function rebuild_rows(data)
  local anchor=offset>0 and rows[math.max(1,#rows-offset-visible_rows+1)]
  if data then entries=type(data.entries)=='table'and data.entries or{};last_generation=data.generation end
  local rebuilt={}
  for index,event in ipairs(entries)do
    local stamp=''
    if tonumber(event.timestamp)then stamp=os.date('%H:%M:%S',event.timestamp)..' 'end
    local header=stamp..'['..tostring(event.level or'INFO')..'] '..tostring(event.source or'loader')..' / '..tostring(event.phase or'runtime')
    if(tonumber(event.repeats)or 1)>1 then header=header..' x'..event.repeats end
    local lines=wrap(header..'\n'..tostring(event.message or''),columns)
    for i,line in ipairs(lines)do rebuilt[#rebuilt+1]={text=line,key=tostring(event.sequence or index)..':'..i}end
  end
  rows=rebuilt
  if anchor then
    local found
    for i,row in ipairs(rows)do if row.key==anchor.key then found=i;break end end
    offset=found and math.max(0,#rows-found-visible_rows+1)or math.max(0,#rows-visible_rows)
  end
  dirty=true
end
local function render()
  if not dirty then return end;dirty=false
  offset=clamp(offset,0,math.max(0,#rows-visible_rows))
  local lines={}
  for i=math.max(1,#rows-offset-visible_rows+1),#rows-offset do lines[#lines+1]=rows[i].text end
  if #lines==0 then lines[1]='Log messages will appear here.'end
  ui.body.text=table.concat(lines,'\n')
  ui.status.text=(offset==0 and'LIVE 'or'HISTORY ')..#entries
end
local function update(dt)
  clock=clock+math.max(0,tonumber(dt)or 0)
  if not allowed()then hide();return end
  if ui and(not alive(ui.root)or not alive(ui.canvas)or
      safe(function()return ui.canvas.isActiveAndEnabled end,false)~=true)then destroy()end
  if not ui then
    if clock<next_build then return end;next_build=clock+1
    local parent=canvas()
    if not parent then warn('Log panel: waiting for an active screen Canvas');return end
    local ok,why=build(parent)
    if not ok then warn('Could not create log panel: '..tostring(why));return end
  end
  dimensions()
  if not visible then
    armed=false;visible=true
    safe(function()ui.root.transform:SetAsLastSibling()end)
  end
  local changed_layout=layout_dirty
  apply_layout();input()
  changed_layout=changed_layout or layout_dirty
  apply_layout()
  local data
  if clock>=next_snapshot then next_snapshot=clock+.2;data=snapshot(last_generation)end
  if data or changed_layout then rebuild_rows(data)end
  render();ui.root:SetActive(true)
end
function on_start()end
function on_update(dt)
  if disabled then hide();return end
  local ok,why=pcall(update,dt)
  if not ok then destroy();disabled=true;warn('Log panel disabled: '..tostring(why))end
end
function on_shutdown()disabled=true;destroy();persist()end
