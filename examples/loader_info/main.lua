function on_start()
    log(("[%s] %s | target %s | API %s"):format(
        MOD_NAME, il2cpp.loader_version, il2cpp.loader_target, il2cpp.version))
end
