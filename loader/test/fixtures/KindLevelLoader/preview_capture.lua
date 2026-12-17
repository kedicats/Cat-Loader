-- Optional source-faithful map covers. A single *actual gameplay frame* is
-- captured the first time a map is played. Never captures menu/user desktop.
-- No periodic screenshot calls or any requirement for external art assets.
return function(U,B,store)
 local C={done={},due=nil,active=nil}
 local function exists(path)
  local f=io.open(path,'rb');if not f then return false end;f:close();return true
 end
 local function safe(name)
  return type(name)=='string'and #name>0 and #name<100 and name~='.' and name~='..' and not name:find('..',1,true) and name:match('^[%w_.%-]+$')~=nil
 end
 function C:update(A)
  local playing=A and A.phase=='playing' and A.world and A.package and not A.paused and
   not A.pending_restore and not A.task and not(A.world.flow and A.world.flow.intro)
  if not playing then self.due=nil;return end
  local folder=A.package.folder
  if not safe(folder) or self.done[folder] then return end
  local manifest=A.package.manifest or{}
  if manifest.thumbnail or manifest.cover_image or manifest.preview_image or manifest.preview then
   self.done[folder]=true;return
  end
  if self.active~=folder then self.active=folder;self.due=nil end
  local now=A.wall or 0
  if not self.due then self.due=now+2.5;return end
  if now<self.due then return end
  self.due=nil;self.done[folder]=true
  local directory=B.api.dir..'/mods/'..(A.package.mod_folder or 'KindLevelLoader')..'/previews'
  local path=directory..'/'..folder..'.png'
  if exists(path) then return end
  local dir=B:class('System.IO.Directory')
  local screen=B:class('UnityEngine.ScreenCapture')
  if not dir or not screen then
   store:note('map cover capture','Android ScreenCapture/Directory unavailable; text cover retained')
   return
  end
  local ok,why=pcall(function()
   dir.CreateDirectory(directory)
   screen.CaptureScreenshot(path,1)
  end)
  if ok then store:event('map_preview_requested',{id=folder,reason='one genuine in-game screenshot requested; generated asynchronously'})
  else store:note('map cover capture',tostring(why))end
 end
 return C
end
