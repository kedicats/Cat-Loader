#define main fixture_main
#include "bridge_compat_test.c"
#undef main
static int anchored(lua_State *L,int owner) {
    int top=lua_gettop(L);
    int found=lua_rawgetp(L,LUA_REGISTRYINDEX,&ml_buffers)==LUA_TTABLE &&
              lua_rawgeti(L,-1,owner)==LUA_TTABLE;
    lua_settop(L,top);
    return found;
}
static int expire(lua_State *L){(void)L;ml_deadline=now_s()-1;return 0;}
int main(void){
    size_t prev=0;double since=0;
    assert(!ml_ready(0,&prev,&since,1));
    assert(!ml_ready(40,&prev,&since,3));
    assert(!ml_ready(41,&prev,&since,4));
    assert(ml_ready(41,&prev,&since,6.1));
    lua_State *L=luaL_newstate();assert(L);luaL_openlibs(L);
    lua_pushcfunction(L,l_read_ptr);lua_setglobal(L,"read_ptr");
    lua_pushcfunction(L,expire);lua_setglobal(L,"expire");
    const unsigned char code[]="p,n=read_ptr('test/stability_test.c'); assert(n>0 and math.type(p)=='integer'); function on_stop() assert(p>0) end";
    const unsigned char fail[]="read_ptr('test/stability_test.c');error('abort')";
    for(int i=0;i<50;i++){
        assert(load_mod_ex(L,"owned",code,sizeof code-1));
        int owner=g_mods[0].owner;
        lua_gc(L,LUA_GCCOLLECT);
        assert(anchored(L,owner));
        lua_rawgeti(L,LUA_REGISTRYINDEX,g_mods[0].env);lua_getfield(L,-1,"p");
        assert(!memcmp((void*)(uintptr_t)lua_tointeger(L,-1),"#define",7));lua_pop(L,2);
        assert(!load_mod_ex(L,"bad",fail,sizeof fail-1));
        assert(!anchored(L,g_next_owner)&&anchored(L,owner));
        assert(unload_mod(L,"owned"));assert(!anchored(L,owner));
    }
    assert(luaL_loadstring(L,"expire();while true do end")==LUA_OK);
    assert(docall_owned(L,0,0,10,"watch","on_update")!=LUA_OK);
    assert(strstr(lua_tostring(L,-1),"time budget"));lua_pop(L,1);
    assert(luaL_loadstring(L,"local c=coroutine.create(function() coroutine.yield();expire();while true do end end);assert(coroutine.resume(c));local ok,e=coroutine.resume(c);assert(not ok and e:find('time budget'))")==LUA_OK);
    assert(docall_owned(L,0,0,10,"watch","on_update")==LUA_OK);
    assert(!ml_deadline&&!g_profile_enabled&&lua_gettop(L)==0);
    lua_close(L);
    puts("PASS readiness, owned buffers, failed loads, reload, Lua and coroutine budgets");
    return 0;
}
