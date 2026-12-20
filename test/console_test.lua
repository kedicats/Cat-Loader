-- Execute the real panel against a strict managed-object fixture. Assertions
-- cover user gestures, lifecycle and failures, not a second panel implementation.
local checks,groups=0,0
local function check(value,why)checks=checks+1;assert(value,why or'check failed')end
local function near(a,b)check(type(a)=='number'and math.abs(a-b)<.00001,tostring(a)..' != '..tostring(b))end
local function fixture(options)
  options=options or{}
  local d={created={},warnings={},finds=0,snapshots=0,input_reads=0,saves={},by_name={},
    canvas_present=not options.no_canvas,font_present=not options.no_font,generation=0,entries={},
    pointer={x=0,y=0,down=false,id=11},touches={},text_writes=0}
  local raws=setmetatable({},{__mode='k'});local classes={}
  local function proxy(fields)
    return setmetatable({}, {__index=function(_,key)
      local value=fields[key];if value~=nil then return value end
      return function()error('missing API '..key)end
    end,__newindex=function(_,key,value)
      if key=='raycastTarget'and options.fail_raycast then error('missing Graphic setter')end
      if key=='richText'and options.fail_rich_text then error('missing plain text setter')end
      if fields.transform_for and key~='parent'and key~='localScale'then
        check(fields.rect,'RectTransform used before UI component created')
      end
      if key=='text'then d.text_writes=d.text_writes+1 end
      fields[key]=value
    end})
  end
  local function class(name)
    if not classes[name]then classes[name]={name=name}end
    return classes[name]
  end
  local function go(name,owned)
    local f={m_CachedPtr=1,name=name,activeSelf=true,activeInHierarchy=true,children={}}
    local object=proxy(f);raws[object]=f;d.by_name[name]=object
    local tf={m_CachedPtr=1,gameObject=object,transform_for=object,rect=not owned}
    local tr=proxy(tf);f.transform=tr;raws[tr]=tf
    tf.SetParent=function(_,parent,world)
      check(world==false,'world geometry changed')
      if options.fail_parent and owned then error('parenting failed')end
      if tf.parent==parent then return end
      tf.parent=parent
      local pgo=raws[parent]and raws[parent].gameObject
      if pgo then raws[pgo].children[#raws[pgo].children+1]=object end
    end
    f.SetActive=function(_,value)f.activeSelf=value;f.activeInHierarchy=value end
    f.AddComponent=function(_,kind)
      check(owned,'added component to existing game UI')
      check(kind.name=='UnityEngine.UI.Image'or kind.name=='TMPro.TextMeshProUGUI','created new Canvas/input or unrelated component')
      if options.fail_add and kind.name==options.fail_add then error('AddComponent failed')end
      if kind.name~='UnityEngine.UI.GraphicRaycaster'then tf.rect=true end
      local fields={m_CachedPtr=1,gameObject=object,raycastTarget=true,richText=true}
      local component=proxy(fields);raws[component]=fields;f[kind.name]=component
      return component
    end
    if owned then d.created[#d.created+1]=object end
    return object,f
  end
  d.options,d.option_fields=go('Options',false)
  d.option_fields.mainMenu=options.menu or false;d.option_fields.paused=options.paused or false
  d.canvas,d.canvas_fields=go('Canvas',false)
  d.canvas_fields.isActiveAndEnabled=true;d.canvas_fields.isRootCanvas=true
  d.canvas_fields.renderMode=0;d.canvas_fields.sortingOrder=3;d.canvas_fields.scaleFactor=1
  d.canvas_fields.gameObject=d.canvas
  d.raycaster=proxy({m_CachedPtr=1,isActiveAndEnabled=true,gameObject=d.canvas})
  d.canvas_fields.GetComponent=function(_,kind)
    check(kind.name=='UnityEngine.UI.GraphicRaycaster')
    return not options.no_raycaster and d.raycaster or nil
  end
  classes.OptionsManager={name='OptionsManager',Instance=d.options}
  classes.SceneHelper={name='SceneHelper',CurrentScene='Level 1-1'}
  classes['UnityEngine.Screen']={name='UnityEngine.Screen',height=720,width=1600}
  local function destroy(object)
    local f=raws[object];check(f~=nil,'destroyed a foreign asset');f.m_CachedPtr=0;f.activeSelf=false
    for _,child in ipairs(f.children or{})do if raws[child].m_CachedPtr~=0 then destroy(child)end end
  end
  classes['UnityEngine.Object']={name='UnityEngine.Object',Destroy=destroy}
  if not options.no_input then
    if options.legacy then
      classes['UnityEngine.Input']=setmetatable({name='UnityEngine.Input',
        GetMouseButton=function(index)check(index==0);d.input_reads=d.input_reads+1;return false end,
        GetTouch=function(index)
          local t=assert(d.touches[index+1]);return setmetatable({}, {__index=function(_,key)
            check(key=='m_Position'or key=='m_Phase'or key=='m_FingerId','boxed Touch instance getter called')
            return ({m_Position={x=t.x,y=t.y},m_Phase=t.phase or 1,m_FingerId=t.id})[key]
          end})
        end},{__index=function(_,key)
          if key=='touchCount'then d.input_reads=d.input_reads+1;return #d.touches end
          if key=='mousePosition'then return{x=0,y=0,z=0}end
        end})
    else
      local position={ReadValue=function()
        d.input_reads=d.input_reads+1
        if options.boxed_position then error('generic ReadValue stripped')end
        return{x=d.pointer.x,y=d.pointer.y}
      end,ReadValueAsObject=function()return{x=d.pointer.x,y=d.pointer.y}end}
      local press=setmetatable({}, {__index=function(_,key)if key=='isPressed'then return d.pointer.down end end})
      local pointer={position=position,press=press,touchId={ReadValue=function()return d.pointer.id end}}
      classes['UnityEngine.InputSystem.Touchscreen']={name='UnityEngine.InputSystem.Touchscreen',current={primaryTouch=pointer}}
    end
  end
  local api={class=class,find_objects=function(kind)
    d.finds=d.finds+1
    if kind.name=='UnityEngine.Canvas'then return d.canvas_present and{d.canvas}or{}end
    if kind.name=='TMPro.TMP_Text'and d.font_present then return{{font={m_CachedPtr=1},fontSharedMaterial={m_CachedPtr=1}}}end
    return{}
  end,find_object=function(kind)if kind.name=='OptionsManager'then return d.options end end,
  new=function(kind,name)
    check(kind.name=='UnityEngine.GameObject'and name:find('ML_LogConsole_',1,true)==1,'created unrelated object')
    return(go(name,true))
  end}
  local config=options.layout or{x=.44,y=.5,width=.53,height=.44,minimized=false}
  local env=setmetatable({il2cpp=api,_console_layout=function()
    local p={};for k,v in pairs(config)do p[k]=v end;return p
  end,_console_save=function(x,y,w,h,minimized)
    d.saves[#d.saves+1]={x=x,y=y,width=w,height=h,minimized=minimized};return not options.fail_save
  end,_console_snapshot=function(generation)
    d.snapshots=d.snapshots+1
    if options.fail_snapshot then error('snapshot failure')end
    if generation==d.generation then return end
    return{generation=d.generation,entries=d.entries}
  end,_console_notice=function(message)d.warnings[#d.warnings+1]=message end},{__index=_G})
  assert(loadfile('loader/builtin/error_console.lua','t',env))();env.on_start()
  d.env,d.raws,d.destroy,d.classes=env,raws,destroy,classes
  function d:step(count,dt)for _=1,count or 1 do self.env.on_update(dt or.1)end end
  function d:live()local n=0;for _,o in ipairs(self.created)do if self.raws[o].m_CachedPtr~=0 then n=n+1 end end;return n end
  function d:go(name)return assert(self.by_name['ML_LogConsole_'..name],name)end
  function d:field(name)return self.raws[self:go(name)]end
  function d:component(name,kind)return self.raws[assert(self:field(name)[kind or'TMPro.TextMeshProUGUI'])]end
  function d:rect(name)return self.raws[self:field(name).transform]end
  function d:geometry()
    local rect=self:rect('Root');return rect.anchorMin[1],rect.anchorMin[2],rect.anchorMax[1]-rect.anchorMin[1],rect.anchorMax[2]-rect.anchorMin[2]
  end
  function d:point(x,y,down,id)
    self.pointer.x=x*1600;self.pointer.y=y*720;self.pointer.down=down;self.pointer.id=id or 11;self:step()
  end
  function d:tap(x,y)self:point(x,y,true);self:point(x,y,false)end
  function d:append(level,message,sequence)
    self.entries[#self.entries+1]={level=level,message=message,source='test_mod',phase='on_update',sequence=sequence or#self.entries+1,timestamp=1793030400}
    self.generation=self.generation+1
  end
  return d
end
local function group(name,fn)fn();groups=groups+1;print('PASS\t'..name)end

group('Compact default is a medium rectangle with readable text and the same controls',function()
  local d=fixture{menu=true,layout={x=.61,y=.54,width=.36,height=.40}}
  d:append('INFO','medium rectangle');d:step()
  local x,y,w,h=d:geometry();near(x,.61);near(y,.54);near(w,.36);near(h,.40)
  check(w*h<.53*.44*.63 and w*1600/(h*720)>1.9 and w*1600/(h*720)<2.1)
  check(d:component('Body').fontSize>=15 and d:component('Body').text:find('medium rectangle',1,true))
  d:tap(.955,.91);check(not d:field('Body').activeSelf)
  d:tap(.955,.91);check(d:field('Body').activeSelf)
  d.env.on_shutdown();check(d:live()==0)
end)

group('Gameplay never allocates UI or reads pointer; pause/menu visibility updates immediately',function()
  local d=fixture();d:step(30);check(#d.created==0 and d.snapshots==0 and d.input_reads==0)
  d.option_fields.paused=true;d:step();check(d:live()>0 and d:field('Root').activeSelf)
  check(d:component('Body').raycastTarget==false and d:component('Body').richText==false)
  check(d:component('Body').overflowMode==3 and d:component('Root','UnityEngine.UI.Image').raycastTarget==true)
  local reads,snapshots=d.input_reads,d.snapshots;d.option_fields.paused=false;d:step()
  check(not d:field('Root').activeSelf and d.input_reads==reads and d.snapshots==snapshots)
  d.option_fields.mainMenu=true;d:step();check(d:field('Root').activeSelf)
  d.option_fields.mainMenu=false;d.classes.SceneHelper.CurrentScene='Main Menu';d:step();check(d:field('Root').activeSelf)
  d.classes.SceneHelper.CurrentScene='Level 1-1';d:step();check(not d:field('Root').activeSelf)
  d.env.on_shutdown();check(d:live()==0)
end)
group('INFO, WARN and ERROR stream in chronological order with timestamps; unchanged text is not rebuilt',function()
  local d=fixture{menu=true,layout={x=.1,y=.05,width=.8,height=.88}}
  d:append('INFO','loaded example');d:append('WARN','a warning');d:append('ERROR','a Lua error');d:step()
  local text=d:component('Body').text
  check(text:find('[INFO]',1,true)and text:find('[WARN]',1,true)and text:find('[ERROR]',1,true))
  check(text:find('loaded example',1,true)<text:find('a warning',1,true)and text:find('a warning',1,true)<text:find('a Lua error',1,true))
  check(text:match('%d%d:%d%d:%d%d')~=nil)
  local writes=d.text_writes;d:step(20);check(d.text_writes==writes,'unchanged snapshot rewrites text')
  d:append('INFO','newest event');d:step(3);check(d:component('Body').text:find('newest event',1,true))
  d.env.on_shutdown();check(d:live()==0)
end)
group('Header drags left/right, stays on screen and saves once when released',function()
  local d=fixture{menu=true};d:step()
  d:point(.60,.91,true);d:point(.40,.81,true);check(#d.saves==0)
  local x,y=d:geometry();near(x,.24);near(y,.40)
  d:point(.40,.81,false);check(#d.saves==1);near(d.saves[1].x,.24)
  d:point(.40,.81,true);d:point(2,2,true);d:point(2,2,false)
  x,y=d:geometry();check(x>=.02 and x<=.451 and y>=.02 and y<=.541)
  check(#d.saves==2 and d.canvas_fields.sortingOrder==3)
  d.env.on_shutdown();check(d:live()==0)
end)
group('Minimize and restore preserve top edge and saved full size',function()
  local d=fixture{paused=true};d:step();d:tap(.955,.91)
  local x,y,w,h=d:geometry();near(y+h,.94);check(h<.08)
  check(not d:field('Body').activeSelf and not d:field('Footer').activeSelf and d:component('MinimizeLabel').text=='+')
  check(#d.saves==1 and d.saves[1].minimized and d.saves[1].height==.44)
  d:tap(.955,.91);local _,bottom,_,height=d:geometry();near(bottom,.5);near(height,.44)
  check(d:field('Body').activeSelf and not d.saves[2].minimized)
  d.env.on_shutdown();check(d:live()==0)
end)
group('Resize handle reduces and enlarges panel without changing its top-left corner',function()
  local d=fixture{menu=true};d:step();d:point(.955,.52,true);d:point(.805,.62,true)
  local x,y,w,h=d:geometry();near(x,.44);near(w,.38);near(h,.34);near(y+h,.94)
  check(#d.saves==0);d:point(.805,.62,false);check(#d.saves==1)
  d:point(x+w-.01,y+.02,true);d:point(x+w+.05,y-.10,true);d:point(x+w+.05,y-.10,false)
  local _,_,large_width,large_height=d:geometry();check(large_width>w and large_height>h)
  d.classes['UnityEngine.Screen'].width=720;d.classes['UnityEngine.Screen'].height=1600;d:step()
  x,y,w,h=d:geometry();check(x>=.02 and y>=.02 and x+w<=.981 and y+h<=.981)
  d.env.on_shutdown();check(d:live()==0)
end)
group('History can scroll by touch or buttons, holds its place as logs arrive, and returns to live tail',function()
  local d=fixture{menu=true};for i=1,30 do d:append('INFO','event_'..i,i)end;d:step()
  check(d:component('Body').text:find('event_30',1,true))
  d:tap(.455,.52);check(d:component('Status').text:find('HISTORY',1,true))
  local before=d:component('Body').text
  d:append('INFO','event_31',31);table.remove(d.entries,1);d:step(3)
  check(d:component('Body').text==before,'new lines displaced reading position')
  d:tap(.915,.52);check(d:component('Status').text:find('LIVE',1,true))
  check(d:component('Body').text:find('event_31',1,true))
  d:point(.65,.68,true);d:point(.65,.82,true);d:point(.65,.82,false)
  check(d:component('Status').text:find('HISTORY',1,true))
  d:tap(.485,.52);d:tap(.915,.52);check(d:component('Body').text:find('event_31',1,true))
  d.env.on_shutdown();check(d:live()==0)
end)
group('Missing Canvas/font retries safely; destroyed Canvas rebuilds only owned UI',function()
  for _,missing in ipairs({'no_canvas','no_font'})do
    local d=fixture{menu=true,[missing]=true};d:step(100)
    check(#d.created==0 and #d.warnings<=2)
    d.canvas_present=true;d.font_present=true;d:step(15);check(d:live()>0)
    local created=#d.created;d.destroy(d:go('Root'));check(d:live()==0)
    d:step(15);check(d:live()>0 and #d.created>created)
    check(d.raws[d.canvas].m_CachedPtr==1);d.env.on_shutdown();check(d:live()==0)
  end
end)
group('Markup, percent signs, multiline and UTF-8 remain plain text; controls are sanitized',function()
  local d=fixture{menu=true,layout={x=.1,y=.05,width=.8,height=.88}}
  d:append('ERROR','<size=999>100%\nTürkçe hata</size>\27')
  d.entries[1].repeats=3;d:step();local text=d:component('Body').text
  check(text:find('<size=999>',1,true)and text:find('100%',1,true)and text:find('Türkçe',1,true))
  check(text:find('x3',1,true)and not text:find('\27',1,true)and d:component('Body').richText==false)
  d.env.on_shutdown();check(d:live()==0)
end)
group('Failed UI API or parenting leaves no active graphics or unparented allocations',function()
  for _,failure in ipairs({'fail_raycast','fail_rich_text','fail_parent','fail_add'})do
    local d=fixture{paused=true,[failure]=failure=='fail_add'and'TMPro.TextMeshProUGUI'or true};d:step(25)
    check(d:live()==0,'failed construction leaked objects');check(#d.warnings<=1)
    check(d.raws[d.canvas].m_CachedPtr==1)
  end
end)
group('New InputSystem fallback and legacy Touch fields both support dragging without boxed getters',function()
  local d=fixture{menu=true,boxed_position=true};d:step();d:point(.60,.91,true);d:point(.40,.81,true);d:point(.40,.81,false)
  check(#d.saves==1);near(d.saves[1].x,.24);d.env.on_shutdown()
  d=fixture{menu=true,legacy=true};d:step()
  d.touches={{x=.60*1600,y=.91*720,id=1}};d:step()
  d.touches={{x=.9*1600,y=.8*720,id=2},{x=.4*1600,y=.81*720,id=1}};d:step()
  local x=d:geometry();near(x,.24)
  d.touches={};d:step();check(#d.saves==1);d.env.on_shutdown();check(d:live()==0)
  d=fixture{menu=true,legacy=true};d:step()
  d.touches={{x=.955*1600,y=.91*720,id=1,phase=0}};d:step()
  d.touches[1].phase=4;d:step();check(#d.saves==0 and d:field('Body').activeSelf,'cancelled touch triggered minimize')
  d.env.on_shutdown();check(d:live()==0)
end)
group('Existing menu gestures, other fingers and gameplay resume cannot hijack or continue dragging',function()
  local d=fixture{menu=true};d.pointer={x=.60*1600,y=.91*720,down=true,id=11};d:step()
  d:point(.4,.81,true);local x=d:geometry();near(x,.44);check(#d.saves==0)
  d:point(.4,.81,false);d:point(.1,.1,true);d:point(.6,.91,true);d:point(.6,.91,false)
  x=d:geometry();near(x,.44)
  d:point(.6,.91,true);d:point(.4,.81,true,99);x=d:geometry();near(x,.44)
  d:point(.4,.81,false);d:point(.6,.91,true);d:point(.5,.81,true)
  d.option_fields.mainMenu=false;d:step();check(not d:field('Root').activeSelf and #d.saves==1)
  local reads=d.input_reads;d:step(10);check(d.input_reads==reads)
  d.env.on_shutdown();check(d:live()==0)
end)
group('No input API leaves a passive viewer; unexpected log failure shuts down only the panel',function()
  local d=fixture{menu=true,no_input=true};d:append('INFO','visible without input');d:step(20)
  check(d:live()>0 and not d:component('Root','UnityEngine.UI.Image').raycastTarget and #d.warnings==1)
  d.env.on_shutdown();check(d:live()==0)
  d=fixture{menu=true,no_raycaster=true};d:step(20)
  check(d:live()>0 and not d:component('Root','UnityEngine.UI.Image').raycastTarget and #d.warnings==1)
  d.env.on_shutdown();check(d:live()==0)
  d=fixture{paused=true,fail_snapshot=true};d:step(40)
  check(d:live()==0 and d.snapshots==1 and #d.warnings==1 and d.option_fields.paused)
  check(d.raws[d.canvas].m_CachedPtr==1)
end)
print('TOTAL\t'..groups..'\t'..checks)
