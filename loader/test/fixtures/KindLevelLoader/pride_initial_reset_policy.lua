-- Only PRIDE skips the redundant *automatic* mission reset after a successful
-- first scene commit. User-requested restart, death and checkpoints remain in
-- Runtime:restore_checkpoint and are deliberately untouched here.
-- Set pride_fast_start=0 in ukmaps.cfg to restore RC17's original behavior.
return function(world,internal_restart,pride_fast_start)
 if internal_restart then return false end
 return not (pride_fast_start~=false and world and world.native_report and
  world.native_report.backend=='pride_graph_v1')
end
