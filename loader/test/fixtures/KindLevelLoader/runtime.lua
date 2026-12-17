return function(U,B,S,J,Store,Package,Registry,World,Logic,UI,Input,cfg,bridge,Audio,Isolation,Diagnostics,Materials,Terminal,Presentation,NativeFlow,Effects,ActorCustom,Legacy)
 local A={phase='idle',maps={},message='UKMAP '..U.VERSION..' / CUSTOM LEVELS',last_frame=-1,wall=0}
 local root=B.api.dir;local registry=Registry(U,B,Store)
 local packages=Package(J,Store,bridge,root);local view=UI(U,B,Input,cfg,Store)
 local LoadBudget=assert(loadfile(MOD_DIR..'/load_budget.lua','t',_ENV))()
 local InitialResetPolicy=assert(loadfile(MOD_DIR..'/pride_initial_reset_policy.lua','t',_ENV))()
 local Previews=assert(loadfile(MOD_DIR..'/preview_capture.lua','t',_ENV))()(U,B,Store)
 A.diag=Diagnostics and Diagnostics(U,B,S,J,Store,bridge)
 A.presentation=Presentation and Presentation(U,B,Store,bridge,registry)
 function A:present(method,...)
  if not self.presentation then return end
  local args=table.pack(...);local ok,result=pcall(function()return self.presentation[method](self.presentation,table.unpack(args,1,args.n))end)
  if not ok then Store:note('presentation '..method,U.clean(result));return end
  return result
 end
 function A:diagnostic(method,...)
  if not self.diag then return end
  local args=table.pack(...);local ok,value=pcall(function()return self.diag[method](self.diag,table.unpack(args,1,args.n))end)
  if not ok then
   self.diag.failures=self.diag.failures or{};local first=not self.diag.failures[method];self.diag.failures[method]=U.clean(value)
   Store:note('diagnostic '..method,U.clean(value));if first and method~='flush'then pcall(self.diag.flush,self.diag,'diagnostic_api_failure')end;return
  end;return value
 end
 function A:report()
  local info={phase=self.phase,message=self.message,map=self.package and self.package.manifest.id or nil,bridge=bridge and bridge.info()or nil,capabilities=B.caps,registry=registry.profile,spawn=self.world and self.world.spawn_report or self.last_spawn_report,scene=self.world and self.world.isolation and self.world.isolation.report or self.last_scene_report,native_flow=self.world and self.world.flow and self.world.flow.report,diagnostics=self.diag and{id=self.diag.id,issues=#self.diag.issues,audited_nodes=#self.diag.nodes,file='ukmaps_diagnostics.json'}or nil}
  if self.logic then info.run={seconds=self.logic.time,kills=self.logic.kills,events=self.logic.events_executed,checkpoint=self.logic.checkpoint and self.logic.checkpoint.node or nil}end
  info.native_prefab=self.world and self.world.native_report
  info.effects=self.world and self.world.effects and self.world.effects.report
  info.authored_actors=self.world and self.world.custom and self.world.custom.report
  info.legacy_native=self.world and self.world.legacy and self.world.legacy.report
  info.startup=self.world and self.world.startup_report
  info.entry_contacts=self.world and self.world.entry_contact_report
  info.entry_visuals=self.world and self.world.entry_visual_report
  info.initial_reset=self.initial_reset_report
  info.render_audit=self.world and self.world.render_audit_history
  Store:flush(info)
 end
 function A:scan()
  self.maps=packages:scan();self.map_revision=(self.map_revision or 0)+1
  self.message=tostring(#self.maps)..' custom levels found. Android validation pending.'
  local titles={}
  for _,map in ipairs(self.maps)do titles[#titles+1]=tostring(map.catalog_label or map.manifest.title)..' ['..map.folder..']'end
  Store:event('native_custom_catalog',{reason='selected='..#self.maps..' / '..table.concat(titles,' | ')})
 end
 function A:retire_world()
  local world=self.world;if not world then return end
  -- Clear hook ownership first; OnDisable must not drive a world being retired.
  self.world=nil
  local release=world:destroy(true)
  if type(release)=='function'then
   self.retirements=self.retirements or{}
   self.retirements[#self.retirements+1]={release=release,frame=(B:frame()or self.last_frame)+2}
  end
 end
 function A:request_transition(scene)
  if self.retirements and#self.retirements>0 then self.pending_transition=scene
  else local c=assert(B:class('SceneHelper'));c.LoadScene(scene,false)end
 end
 function A:drain_retirements()
  for i=#(self.retirements or{}),1,-1 do local entry=self.retirements[i]
   if self.last_frame>=entry.frame then
    local ok,done=pcall(entry.release)
    if not ok then Store:note('retired scene resources',U.clean(done));table.remove(self.retirements,i)
    elseif done~=false then table.remove(self.retirements,i)end
   end
  end
  if self.pending_transition and#(self.retirements or{})==0 then
   local target=self.pending_transition;self.pending_transition=nil;self:request_transition(target)
  end
 end
 function A:probe()
  local classes={'NewMovement','GroundCheck','WallCheck','CameraController','InputManager','PlayerTracker','Door','DoorController','OptionsManager','SceneHelper','SandboxNavmesh','SandboxHud','SpawnMenu','UnityEngine.SceneManagement.SceneManager','UnityEngine.SceneManagement.Scene','UnityEngine.SceneManagement.CreateSceneParameters','UnityEngine.Application','UnityEngine.AI.NavMeshSurface','Unity.AI.Navigation.NavMeshSurface','UnityEngine.AI.NavMeshAgent','UnityEngine.AI.NavMesh','UnityEngine.CapsuleCollider','UnityEngine.Rigidbody','UnityEngine.PhysicMaterial','UnityEngine.Mesh','UnityEngine.Material','UnityEngine.Texture2D','UnityEngine.Shader','UnityEngine.AssetBundle','EnemyType','UnityEngine.Physics','UnityEngine.RaycastHit','UnityEngine.LayerMask','UnityEngine.AudioClip','UnityEngine.AudioSource','UnityEngine.Audio.AudioMixerGroup','MusicManager','SpawnableObject','SpawnableObjectsDatabase','ItemIdentifier','ItemPlaceZone','Water','JumpPad','HurtZone','DeathZone','Breakable','CustomGroundProperties','FloatingPointErrorPreventer','GameProgressSaver','LeaderboardController'}
  Store:write(MOD_DIR..'/ukmaps_native_api.txt','UKMAP '..U.VERSION..' / current runtime declarations; not device test certification\n')
  for _,class in ipairs(classes)do B:class(class);if type(B.api.dump_to)=='function'then pcall(B.api.dump_to,MOD_DIR..'/ukmaps_native_api.txt',class,false)end end
  if not self.world then registry:scan()else self:diagnostic('sample',self,'manual');self:diagnostic('flush','manual')end;self.message='Diagnostics: UKMap/reports/latest + modloader.log';self:report()
 end
 function A:fail(why)
  local recover=(self.phase=='loading'or self.phase=='playing'or self.phase=='finished'or self.phase=='outro')and(self.host_requested or self.world~=nil or B:static('SceneHelper','CurrentScene','')=='uk_construct')
  if self.phase=='loading'and Store.checkpoint then
   local prior=Store.last_checkpoint and Store.last_checkpoint.phase or'unknown'
   pcall(Store.checkpoint,Store,'load_failed','after='..prior..' / folder='..tostring(self.pending_folder)..' / '..U.clean(why))
  end
  self.message='Loading failed: '..U.clean(why);Store:event('ERROR',{reason=tostring(why)});self.task=nil;self.pending_restore=nil;self.phase='error'
  self.initial_reset=nil
  self.in_respawn=false
  self.wait_frame=nil;self.pending_respawn=nil;self.pending_mission=nil
  self:diagnostic('stop',self,'runtime_error')
  self:present('close');self.results=nil
  if self.world then self.last_spawn_report=self.world.spawn_report;self.last_scene_report=self.world.isolation and self.world.isolation.report;pcall(self.retire_world,self)end
  self.logic=nil
  if recover and not self.error_returning then
   self.error_returning=true
   local ok,error=pcall(self.request_transition,self,'Main Menu')
   if ok then Store:event('load_abort_return_menu',{})else self.error_returning=nil;Store:event('recovery_failed',{reason=tostring(error)})end
  end
  self:report()
 end
 function A:depart()
  self:diagnostic('stop',self,'scene_departed')
  self:present('close');self.results=nil
  self.task=nil;self.wait_frame=nil;self.pending_restore=nil;self.pending_respawn=nil;self.pending_mission=nil
  self.initial_reset=nil
  self.last_scene_report=self.world and self.world.isolation and self.world.isolation.report or self.last_scene_report
  self:retire_world()
  self.logic=nil;self.package=nil;self.phase='idle';bridge.guard_end();registry:reset()
  Store:event('scene_departed',{});self:scan();self:report()
 end
 function A:load(folder,internal_restart)
  assert(not self.error_returning,'Waiting to return to the main menu')
  assert(self.restart_guard_ready~=false,'Native respawn guard unavailable; map cannot start safely')
  assert(#(self.retirements or{})==0,'Waiting for previous scene resources to release')
  assert(not self.world and(self.phase=='idle'or self.phase=='error'),'Return to the main menu before loading another map')
  assert(bridge and bridge.version,'UKMap native bridge missing: install the supplied libmodloader.so')
  assert(type(bridge.scene_api)=='function'and type(Isolation)=='function','Alpha 3 NativeBridge/libmodloader.so and isolation.lua required')
  local scene_api=assert(bridge.scene_api());for _,key in ipairs({'active','create','activate','move','of','roots','unload','loaded'})do assert(scene_api[key],'Native scene API unavailable: '..key)end
  self.phase='loading';self.pending_folder=folder;self.host_requested=false;self.package=nil;self.logic=nil;self.last_spawn_report=nil;self.load_started=self.wall;self.load_last_progress=self.wall;self.load_last_progress_label=nil
  self.initial_reset=nil;self.initial_reset_report=nil
  self.in_respawn=false
  local selected_title;for _,entry in ipairs(self.maps)do if entry.folder==folder then selected_title=tostring(entry.manifest.title or'LOADING...'):gsub('%s*%[MOBILE.-%]','');break end end
  self:present('loading',selected_title,self.wall);self.results=nil
  self:diagnostic('begin_load',folder)
  self.task=coroutine.create(function()
   self.package=packages:load(folder,function(s)coroutine.yield(s)end)
   local ok,why=bridge.guard_begin();assert(ok,'Native save/score guard: '..tostring(why))
   if tostring(B:static('SceneHelper','CurrentScene',''))~='uk_construct'then
    local c=assert(B:class('SceneHelper'));c.LoadScene('uk_construct',false);self.host_requested=true
    repeat coroutine.yield('Preparing native player and assets...')until tostring(B:static('SceneHelper','CurrentScene',''))=='uk_construct'and B:find('NewMovement')
   end
   local player;local activation_wait
   repeat
    player=B:find('NewMovement');local rb=B:get(player,'rb')
    if B:get(player,'enabled')==true and B:alive(rb)and B:get(rb,'isKinematic')==false and B:get(player,'dead')~=true then
     if B:get(player,'activated')~=false then break end
     activation_wait=activation_wait or(B:frame()or self.last_frame)
     if(B:frame()or self.last_frame)-activation_wait>=60 then
      local done,why=B:call(player,'ActivatePlayer');assert(done and B:get(player,'activated')==true,'Native player activation unavailable: '..tostring(why))
      Store:event('bootstrap_player_activated',{reason='native ActivatePlayer after intro readiness wait'});break
     end
    end
    coroutine.yield({text='Preparing native player...',next_frame=(B:frame()or self.last_frame)+1})
   until false
   registry:scan()
   if registry.require_prefabs then registry:require_prefabs(self.package.scene.nodes)
   else for _,n in ipairs(self.package.scene.nodes)do if n.prefab then assert(registry:get(n.prefab.semantic),'Port prefab missing: '..n.prefab.semantic)end end end
   if Materials then for _=1,4 do coroutine.yield({text='Finalizing player entry...',next_frame=(B:frame()or self.last_frame)+1})end end
   self:present('hold',player)
   self.world=World(U,B,S,registry,bridge,cfg,Store,Audio,Isolation,Materials,Terminal,NativeFlow,Effects,ActorCustom,Legacy)
   if self.world.preflight then self.world:preflight(self.package)end
   local baseline=self:diagnostic('player',{player=player})
   self.world:begin(self.package,player)
   local staged_yield=LoadBudget(function(s,barrier)coroutine.yield(barrier and{text=s,next_frame=(B:frame()or self.last_frame)+1}or s)end,os.clock,{every=20,seconds=.0015})
   self.world:build(staged_yield)
   self.logic=Logic(U,S,J,self.package.scene,self.world,Store)
   if self.world.finalize then self.world:finalize(self.logic,staged_yield)end
   self.world:place_player(self.package.scene.spawn.node,self.package.scene.spawn.offset,self.package.scene.spawn.yaw)
   if self.world.prepare_first_render then
    self.in_respawn=true
    self.world:prepare_first_render(staged_yield)
    self.in_respawn=false
    self.world:place_player(self.package.scene.spawn.node,self.package.scene.spawn.offset,self.package.scene.spawn.yaw)
   end
   self.world:commit();self.fall_floor=self.world:fall_floor();self.logic:start();self.restarts=0;self.last_game=B:clock();self.phase='playing'
   if InitialResetPolicy(self.world,internal_restart,cfg.pride_fast_start) then
    -- Preserve the original per-map initial restart for all other backends.
    self.initial_reset={world=self.world,delay=0}
    self.initial_reset_report={state='await_reveal',count=0,delay_seconds=0,reason='one mission reset after map reveal and two live frames'}
    Store:event('initial_reset_queued',{id=self.package.manifest.id})
   elseif not internal_restart then
    -- The PRIDE graph was already committed and is playable without a full
    -- second 30k-object reconstruction. Explicit resets still use the native
    -- restore_checkpoint path; this is only the automatic one-time restart.
    self.initial_reset_report={state='skipped_pride_fast_start',count=0,reason='PRIDE auto-reset skipped to avoid rebuilding a newly committed world'}
    Store:event('pride_fast_start',{reason='skipped redundant first-load mission reset'})
   end
   self.message='Level loaded. CUSTOM LEVELS: Main Menu > Difficulty > Chapter Select';self:present('ready',self.package,self.world,self.wall)
   if self.world.flow and self.world.flow.data then self.world.flow:start_intro()end
   Store:event('map_loaded',{id=self.package.manifest.id});self:diagnostic('start',self.world,self.logic,baseline,registry.profile);self:report()
  end)
 end
 function A:update_initial_reset()
  local request=self.initial_reset
  if not request or request.queued or request.world~=self.world or self.phase~='playing'then return end
  local revealed=self.presentation and type(self.presentation.is_revealed)=='function'and self:present('is_revealed')==true
  if self.task or self.wait_frame or self.pending_restore or self.pending_mission or self.pending_respawn or self.paused or not revealed then
   request.visible_since=nil;request.visible_frame=nil
   self.initial_reset_report.state=self.paused and'await_resume'or'await_reveal';return
  end
  if not request.visible_since then
   request.visible_since=self.wall;request.visible_frame=self.last_frame
   self.initial_reset_report.state='visible_delay';self.initial_reset_report.visible_at=self.wall
   Store:event('initial_reset_visible',{reason='loading curtain closed; waiting two live frames before one mission reset'});return
  end
  if self.wall-request.visible_since>=request.delay and self.last_frame-request.visible_frame>=2 then
   request.queued=true;self.initial_reset_report.state='requested';self.pending_mission=true
   Store:event('initial_reset_requested',{reason='visible map delay complete; staged mission restart on next main-thread update'})
  end
 end
 function A:exit()
  if self.error_returning then return end
  self:diagnostic('stop',self,'exit')
  self:present('close');self.results=nil
  self.task=nil;self.pending_restore=nil
  self.initial_reset=nil
  self.wait_frame=nil;self.pending_respawn=nil;self.pending_mission=nil
  self.phase='leaving'
  if self.world then self.last_scene_report=self.world.isolation and self.world.isolation.report end
  self:retire_world()
  self.logic=nil;self.phase='leaving';self.message='Returning to main menu...'
  self:request_transition('Main Menu');self:report()
 end
 function A:restore_checkpoint(mission)
  if not self.logic or not self.world then return end
  if self.pending_restore then return end
  local initial=self.initial_reset and self.initial_reset.world==self.world
  if initial then
   self.initial_reset=nil;mission=true
   self.initial_reset_report.state='resetting';self.initial_reset_report.count=1
   Store:event('initial_reset_begin',{reason='existing staged mission restart after map reveal'})
  end
  if self.world.native_prefab_backend and not mission and self.logic.checkpoint then
   self.in_respawn=true
   local ok,restored=pcall(self.world.restore_native_checkpoint,self.world)
   self.in_respawn=false
   if not ok then error(restored)end
   if restored then self.restarts=(self.restarts or 0)+1;self.last_game=B:clock();self.restore_completed_frame=B:frame()or self.last_frame;return end
  end
  if self.world.recreate_on_mission_reset and(mission or not self.logic.checkpoint or self.world.native_prefab_backend)then
   -- Mission reset or death before the first checkpoint gets a fresh player.
   -- Do not repeatedly reconstruct active native graphs around the same player.
   self.restart_folder=self.pending_folder
   Store:event('mission_reload',{reason='fresh native scene; retired resources drain before loading'})
   self:exit();return
  end
  local reason=mission and'mission_restart'or(self.respawn_kind or'unknown')
  self:present('release')
  if self.world.terminal then self.world.terminal:reset()end
  if self.world.flow then self.world.flow:reset()end
  self.restarts=mission and 0 or(self.restarts or 0)+1
  Store:event('respawn_request',{reason=reason});self:diagnostic('event','respawn_request',{reason=reason,player=self:diagnostic('player',self.world)})
  if Store.checkpoint then Store:checkpoint('respawn_prepare',reason)end
  if self.world.prepare_loadout then self.world:prepare_loadout(B:get(self.world.player,'gunc')or B:singleton('GunControl'),'before_respawn')end
  if self.respawn_kind~='native'or mission then
   self.in_respawn=true;local ok,why=B:call(self.world.player,'Respawn');self.in_respawn=false;assert(ok,'native respawn failed: '..tostring(why))
  end;self.respawn_kind=nil
  if Store.checkpoint then Store:checkpoint('respawn_native_ready',reason)end
  self.world.root:SetActive(false);self.world.rb.isKinematic=true;self.world.player.enabled=false
  local data=not mission and self.logic.checkpoint or nil;local snapshot=data and data.snapshot or self.logic.initial
  -- Reset the clock BEFORE restoring relative queued delays. Doing it after
  -- restore scheduled the next run's events at the previous run's timestamp.
  if mission then self.logic.time=0;self.logic.checkpoint=nil end
  if self.world.finish_native_reset then
   self.pending_restore={stage='quiesce',frame=(B:frame()or 0)+2,data=data,snapshot=snapshot,mission=mission,restart_entry=data==nil,initial_load=initial==true}
   self.view.open=false
   if Store.checkpoint then Store:checkpoint('respawn_quiesce',data and data.node or'start')end
   return
  end
  self.world:reset_native();self.logic:restore(snapshot)
  if self.world.restore_visuals then self.world:restore_visuals()end
  if self.world.flow and self.world.flow.run_state then self.world.flow:run_state(self.logic,mission,data,self.restarts)end
  self.pending_restore={frame=(B:frame()or 0)+2,data=data,restart_entry=data==nil,initial_load=initial==true}
  if Store.checkpoint then Store:checkpoint('respawn_scene_restore',data and data.node or'start')end
  self.view.open=false
 end
 function A:install()
  view:install()
  local function callback(fn)return function(...)local ok,why=pcall(fn,...);if not ok then self:fail(why)end end end
  for _,method in ipairs({'ShowControls','UnPause','DisableSpawnerArm'})do B:hook('TouchManager',method,0,nil,callback(function()
   local isolation=A.world and A.world.isolation;if isolation then isolation:normal_controls(false)end
  end))end
  B:hook('TouchManager','EnableSpawnerArm',0,function()if A.world and A.world.isolation then return'skip'end end,nil)
  B:hook('LevelNameFinder','OnEnable',0,nil,callback(function(c)
   local isolation=A.world and A.world.isolation;if isolation then isolation:level_label(c)end
  end))
  local starting_stats={}
  B:hook('LevelStats','Start',0,function(c)
   if A.world and A.world.isolation then starting_stats[B:key(c)]=B:get(B:go(c),'activeSelf')==true end
  end,callback(function(c)
   local isolation=A.world and A.world.isolation;if isolation then isolation:level_stats(c,starting_stats[B:key(c)]);isolation:bind_labels()end
   starting_stats[B:key(c)]=nil
  end))
  B:hook('GunControl','YesWeapon',0,function(gun)
   if A.world and A.world.prepare_loadout and A.world:prepare_loadout(gun,'native_YesWeapon')==false then return'skip'end
  end,nil)
  B:hook('GunSetter','ResetWeapons',1,nil,callback(function()
   local terminal=A.world and A.world.terminal;if terminal and terminal.loadout_changed then terminal:loadout_changed()end
  end))
  for method,event in pairs({Crack='crack',Step='step',Done='done'})do
   B:hook('StatueFake',method,0,function(component)
    local effects=A.world and A.world.effects
    if effects and effects:statue_event(event,component)then return'skip'end
   end,nil)
  end
  B:hook('NewMovement','Respawn',0,function()
   if A.phase=='playing'then A:diagnostic('event','native_respawn_before',{owned=A.in_respawn==true,player=A:diagnostic('player',A.world)})end
   -- Death input may run in a native Update before our restore transaction.
   -- Defer that call; invoke Respawn exactly once under our ownership below.
   if A.world and A.phase=='playing'and not A.in_respawn then
    if not A.pending_restore and A.restore_completed_frame~=(B:frame()or A.last_frame)then A.pending_respawn=true;A.respawn_kind='native_deferred'end
    return'skip'
   end
  end,callback(function()
   if A.world and A.world.isolation and A.world.isolation.camera then A.world.isolation:property(A.world.isolation.camera,'useOcclusionCulling',false)end
   if A.phase=='playing'and not A.in_respawn and not A.pending_restore and not A.pending_respawn and A.restore_completed_frame~=(B:frame()or A.last_frame)then A.pending_respawn=true;A.respawn_kind='native'end
  end))
  local function restart_guard(reason)
   if not A.world then return end
   if A.phase=='playing'then
    if not A.pending_restore and not A.in_respawn and not A.pending_respawn then
     A.pending_respawn=true;A.respawn_kind=reason
     Store:event('native_restart_intercept',{reason=reason..'; custom checkpoint owned; no Addressables scene-name reload'})
     if Store.checkpoint then Store:checkpoint('respawn_intercept',reason)end
    end
    return'skip'
   elseif A.phase=='finished'or A.phase=='outro'then A.phase='playing';A.pending_mission=true;return'skip'end
  end
  -- Death's Fire1 path goes straight through StatsManager.Restart, bypassing
  -- both OptionsManager and NewMovement.Respawn. The native fallback tries
  -- loading the runtime-created scene name through Addressables.
  local stats_restart=B:hook('StatsManager','Restart',0,function()if A.world and A.world.native_prefab_backend and A.in_respawn then return end;return restart_guard('StatsManager.Restart')end,nil)
  local scene_restart=B:hook('SceneHelper','RestartScene',0,function()return restart_guard('SceneHelper.RestartScene')end,nil)
  A.restart_guard_ready=stats_restart==true or scene_restart==true
  B:hook('OptionsManager','RestartCheckpoint',0,function()if A.phase=='playing'then
   if not A.pending_restore and not A.pending_respawn and not A.in_respawn then A.pending_respawn=true;A.respawn_kind='manual'end
   return'skip'
  end end,nil)
  B:hook('OptionsManager','RestartMission',0,function()if A.world and(A.phase=='playing'or A.phase=='finished'or A.phase=='outro')then
   if not A.pending_restore and not A.pending_mission and not A.in_respawn then A.phase='playing';A.pending_mission=true end
   return'skip'
  end end,nil)
  B:hook('OptionsManager','QuitMission',0,function()if A.phase=='playing'or A.phase=='finished'or A.phase=='outro'then A.pending_exit=true;return'skip'end end,nil)
  B:hook('FinalPit','OnTriggerEnter',1,function(component)
   local flow=A.world and A.world.flow
   if flow and not flow.entering_pit then for _,entry in pairs(flow.finishes)do if B:equal(entry.component,component)then return'skip'end end end
  end,nil)
  B:hook('DeathZone','OnTriggerEnter',1,function(component,collider)
   if A.world then A.world:hazard_touch(component,collider,false)end
  end,callback(function(component)
   if A.world then A.world:hazard_touch(component,nil,true)end
  end))
  for _,binding in ipairs({{'ScreenZone','OnTriggerEnter',1,'enter'},{'ScreenZone','OnTriggerExit',1,'exit'},{'ScreenZone','OnDisable',0,'disable'},{'ShopZone','TurnOn',0,'on'},{'ShopZone','TurnOff',0,'off'}})do
   local kind,argc=binding[4],binding[3]
   B:hook(binding[1],binding[2],argc,nil,callback(function(zone,_,collider)
    if argc==1 and B:get(B:go(collider),'tag')~='Player'then return end
    local terminal=A.world and A.world.terminal;if terminal then terminal:event(kind,zone)end
   end))
  end
  B:hook('Breakable','Break',0,function(component)
   if A.logic and A.world then for _,b in pairs(A.logic.behaviours)do local entry=A.world.native[b.id];if b.type=='switch'and entry and B:equal(entry.component,component)then A.logic:activate(b);return'skip'end end end
  end,callback(function(component)
   if A.logic and A.world then for _,b in pairs(A.logic.behaviours)do local entry=A.world.native[b.id];if entry and B:equal(entry.component,component)then A.logic:broken(b.node)end end end
  end))
  B:hook('Breakable','HitWith',1,nil,callback(function(component)
   if A.logic and A.world then for _,b in pairs(A.logic.behaviours)do local entry=A.world.native[b.id];if b.type=='switch'and entry and B:equal(entry.component,component)then A.logic:activate(b)end end end
  end))
  Store:event('startup',{id=U.VERSION,bridge=bridge and bridge.version or'missing'});self:scan();self:report();self.pending_probe=false
 end
 function A:update(dt)
  self.wall=self.wall+math.min(tonumber(dt)or 0,.5)
  local frame=B:frame();if frame and frame==self.last_frame then return end;self.last_frame=frame or self.last_frame+1
  self:drain_retirements()
  -- KindMap scripts can initialize after the loader's on_start callback.
  -- Rescan once after initial mod initialization, never every menu frame.
  if not self.post_mod_start_scan and self.wall>=1.0 and self.phase=='idle' then
   self.post_mod_start_scan=true
   self:scan()
  end
  local cpu_started=os.clock()
  local player=self.world and self.world.player
  if not B:alive(player)then player=B:find('NewMovement')end
  local scene=tostring(B:static('SceneHelper','CurrentScene',''));local at_menu=scene:lower():find('menu',1,true)~=nil;local menu=not player or at_menu
  local options=B:singleton('OptionsManager');local paused=B:get(options,'paused',false)==true
  self.paused=paused
  if self.pending_probe and self.wall>=1 and menu and not self.task then self.pending_probe=nil;self:probe()end
  if self.pending_exit then self.pending_exit=nil;self:exit()end
  if self.phase=='leaving'and at_menu and not self.pending_transition and#(self.retirements or{})==0 then
   self.phase='idle';self.package=nil;registry:reset()
   local restart=self.restart_folder;self.restart_folder=nil
   if restart then self:load(restart,true)else if bridge then bridge.guard_end()end;self:scan();self:report()end
  end
  if self.phase=='error'and at_menu and not self.world and bridge then
   bridge.guard_end();if self.error_returning then self.error_returning=nil;registry:reset();self:report()end
  end
  -- Map imports are now installed as kindmap_* mods, never expanded to maps/.
  if self.task and(not self.wait_frame or self.last_frame>=self.wait_frame)then
   self.wait_frame=nil
   -- PRIDE uses a large native graph. Other maps have short standard budgets.
   local map_scene=self.package and self.package.scene
   local pride=map_scene and map_scene.native_graph and
      self.package.manifest.native_backend=='pride_graph_v1'
   local duration=pride and 2400 or 90
   local elapsed=self.wall-self.load_started
   local inactive=self.wall-(self.load_last_progress or self.load_started)
   -- A generous 4-minute idle watchdog detects a truly stalled PRIDE
   -- coroutine, while actual staged progress can continue for up to 40 min.
   if elapsed>duration or (pride and inactive>240)then
    self:fail(string.format('loading timeout; current scene %s / elapsed=%.0fs / idle=%.0fs / limit=%.0fs / step=%s',
      scene,elapsed,inactive,duration,tostring(self.load_last_progress_label or 'unknown')))
   else
    local start=os.clock();for _=1,48 do
     local ok,text=coroutine.resume(self.task)
     if not ok then self:fail(text);break end
     if coroutine.status(self.task)=='dead'then self.task=nil;break end
     -- Compare the actual coroutine progress message, not mere frames:
     -- unchanged async-wait messages do not keep a stalled load alive.
     local progress=type(text)=='table'and text.text or text
     if self.package and self.package.scene.native_graph and
        type(progress)=='string' and progress~=self.load_last_progress_label then
      self.load_last_progress_label=progress
      self.load_last_progress=self.wall
     end
     if type(text)=='table'then self.message=text.text;self.wait_frame=text.next_frame;break end
     self.message=text or'Loading...';if os.clock()-start>.003 then break end
    end
   end
  end
  if self.pending_mission then self.pending_mission=nil;self.pending_respawn=nil;self:restore_checkpoint(true)
  elseif self.pending_respawn then self.pending_respawn=nil;self:restore_checkpoint(false)end
  if self.pending_restore and self.pending_restore.stage and(B:frame()or 0)>=self.pending_restore.frame then
   local pending=self.pending_restore;local now=B:frame()or self.last_frame
   if pending.stage=='quiesce'then
    if self.world.nav_operation and B:get(self.world.nav_operation,'isDone')==false then pending.frame=now+1
    else
     self.world:reset_native(true);pending.stage='retired';pending.frame=now+2
     if Store.checkpoint then Store:checkpoint('respawn_retired','old native objects disabled; awaiting Unity destruction')end
    end
   elseif pending.stage=='retired'then
    self.world:finish_native_reset();self.logic:restore(pending.snapshot)
    if self.world.restore_visuals then self.world:restore_visuals()end
    if self.world.flow and self.world.flow.run_state then self.world.flow:run_state(self.logic,pending.mission,pending.data,self.restarts)end
    pending.stage='bound';pending.frame=now+2
    if Store.checkpoint then Store:checkpoint('respawn_bound','fresh native components under held root')end
   elseif pending.stage=='bound'then
    self.world.root:SetActive(true);pending.stage='started';pending.frame=now+2
   elseif pending.stage=='started'then pending.stage=nil end
  end
  if self.pending_restore and not self.pending_restore.stage and(B:frame()or 0)>=self.pending_restore.frame then
   local data=self.pending_restore.data;local restart_entry=self.pending_restore.restart_entry;local initial_load=self.pending_restore.initial_load;self.pending_restore=nil;self.world.root:SetActive(true)
   if self.world.rebuild_navigation then self.world:rebuild_navigation('checkpoint')else assert(B:call(self.world.nav,'BuildNavMesh'),'checkpoint navigation rebuild failed')end
   self.world:place_player(data and data.node or self.package.scene.spawn.node,data and{0,2,0}or self.package.scene.spawn.offset,data and data.yaw or self.package.scene.spawn.yaw)
   B:call(B:singleton('OptionsManager'),'UnPause')
   if restart_entry then
    self:present('ready',self.package,self.world,self.wall)
    if self.world.flow and self.world.flow.data then self.world.flow:start_intro()end
   elseif self.world.restore_controls then self.world:restore_controls('checkpoint_restore')end
   if self.world.refresh_altars then self.world:refresh_altars()end
   self.restore_completed_frame=B:frame()or self.last_frame
   if initial_load then
    self.initial_reset_report.state='completed';self.initial_reset_report.frame=self.restore_completed_frame
    self.message='Level loaded. CUSTOM LEVELS: Main Menu > Difficulty > Chapter Select'
    Store:event('initial_reset_complete',{reason='native intro and presentation released after one staged reset'});self:report()
   end
   if Store.checkpoint then Store:checkpoint('respawn_complete',data and data.node or'start')end
  end
  if(self.phase=='playing'or self.phase=='finished'or self.phase=='outro')and self.world and self.logic then
   local valid
   if self.world.isolation then valid=self.world.isolation:active()else valid=scene=='uk_construct'end
   if not valid or not B:alive(self.world.root)then
    local isolated=self.world.isolation;local current=isolated and bridge.scene_active()
    if current and current~=isolated.created and current~=isolated.bootstrap and bridge.scene_loaded(current)then self:depart()
    else self:fail('custom map lost its dedicated scene')end
   elseif self.phase=='finished'then self.last_game=B:clock()
   elseif self.phase=='outro'then
    self.last_game=B:clock()
    if not paused and self.world.flow:update(self)=='finished'then
     self.phase='finished';self.message='Level completed / native FinalRank';Store:record(self.package.manifest,{seconds=self.logic.time,kills=self.logic.kills});self:report()
    end
   elseif self.pending_restore then self.last_game=B:clock()
   elseif not paused then
    local now=B:clock();local delta=now and self.last_game and now-self.last_game or 0;self.last_game=now
    if self.world.flow then self.world.flow:update(self)end
    local position=B:pos(player)
    if position and position.y<(self.fall_floor or cfg.origin_y-160)then self.pending_respawn=true;self.respawn_kind='fall_floor';self:diagnostic('event','below_map',{position=position,floor=self.fall_floor})
    elseif not(self.world.flow and self.world.flow.intro)then self.logic:update(math.max(0,math.min(delta,.25)),position)end
    if self.logic.finished then
     view.open=false
     if self.world.flow and self.world.flow.data then
      local ok,why=pcall(self.world.flow.finish,self.world.flow,self.logic,self.world.finish_source,self.restarts)
      self.phase=ok and'outro'or'finished';self.message=ok and'Level ending...'or'Native results unavailable; see diagnostics'
      if not ok then Store:note('native results',U.clean(why));self.world.flow.report.results='native_error'end
     else self.phase='finished';self.message='Level completed / native results adapter unavailable'end
     self:report()
    end
   else self.last_game=B:clock()end
  end
  if self.world and self.logic then
   if self.phase=='playing'and not self.pending_restore and self.world.sync_actors then self.world:sync_actors()end
   self:diagnostic('update',self,dt)
  end
  self:present('update',self,self.wall)
  local action=view:update(self,self.wall,menu,paused)
  if action=='probe'then self:probe()
  elseif action=='exit'then self:exit()
  elseif action=='replay'and self.phase=='finished'then
   self:present('release');self.results=nil;self.phase='playing';view.open=false;self.pending_mission=true
  elseif action=='import' then
   self.message='Install a KindMap ZIP under ModLoader/mods; no maps/ extraction is used.'
  elseif action and action:match('^load:')then self:load(action:sub(6))end
  self:update_initial_reset()
  local cover_ok,cover_err=pcall(Previews.update,Previews,self)
  if not cover_ok then Store:note('map cover capture',tostring(cover_err))end
  if self.world and self.phase=='playing'and not self.paused and not self.pending_restore and not(self.world.flow and self.world.flow.intro)then
   local p=self.performance or{frames=0,cpu=0,wall=0,max_cpu=0};self.performance=p
   -- Loader ticks may occur several times per Unity frame. FPS uses Unity's
   -- unscaled frame duration, not the duration of the first native hook tick.
   local frame_dt=B:static('UnityEngine.Time','unscaledDeltaTime',tonumber(dt)or 0)
   local cpu=math.max(0,os.clock()-cpu_started);p.frames=p.frames+1;p.cpu=p.cpu+cpu;p.wall=p.wall+math.max(0,frame_dt);p.max_cpu=math.max(p.max_cpu,cpu)
   if p.wall>=10 then
    p.last={frames=p.frames,mean_runtime_cpu_ms=p.cpu/p.frames*1000,max_runtime_cpu_ms=p.max_cpu*1000,observed_fps=p.frames/p.wall}
    Store:event('runtime_perf',{reason=string.format('active FPS=%.1f runtime CPU mean=%.3fms max=%.3fms frames=%d; Lua+bridge only',p.last.observed_fps,p.last.mean_runtime_cpu_ms,p.last.max_runtime_cpu_ms,p.frames)})
    p.frames=0;p.cpu=0;p.wall=0;p.max_cpu=0
   end
  end
 end
 A.view=view;A.registry=registry;A.packages=packages;return A
end
