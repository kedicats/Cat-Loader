-- Coalesce non-critical coroutine yields during .ukmap construction without
-- skipping any explicit Unity-frame barrier. Never skips any actual work.
return function(sink,clock,settings)
 local maximum=math.max(1,math.floor(tonumber(settings and settings.every)or 20))
 local seconds=math.max(.0002,tonumber(settings and settings.seconds)or .0015)
 local last=clock()or 0
 local count=0
 return function(label,barrier)
  if barrier then
   count=0;local result=sink(label,true);last=clock()or last;return result
  end
  count=count+1
  local now=clock()or last
  if count>=maximum or now-last>=seconds then
   count=0;local result=sink(label,false);last=clock()or now;return result
  end
 end
end
