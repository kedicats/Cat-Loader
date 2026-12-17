local elapsed = 0

function on_update(dt)
    elapsed = elapsed + dt
end

function on_stop()
    log(("[%s] Active for %.1f seconds"):format(MOD_NAME, elapsed))
end
