/* Capture successful Lua calls only. No Unity hooks and no persistent raw pointers. */
static int render_owner;
static char render_queue_key;
static void render_event(lua_State *L,int target,int property,int value) {
    if(!luaL_testudata(L,target,MT_OBJ))return;
    if(lua_rawgetp(L,LUA_REGISTRYINDEX,&render_queue_key)!=LUA_TTABLE){
        lua_pop(L,1);lua_newtable(L);lua_pushvalue(L,-1);
        lua_rawsetp(L,LUA_REGISTRYINDEX,&render_queue_key);
    }
    size_t n=lua_rawlen(L,-1);
    /* Allow batch skin imports; cap temporary managed references per tick. */
    if(n<4096) {
        lua_createtable(L,4,0);
        lua_pushinteger(L,g_scope.id);lua_rawseti(L,-2,1);
        lua_pushvalue(L,target);lua_rawseti(L,-2,2);
        if(property){lua_pushvalue(L,property);lua_rawseti(L,-2,3);
                     lua_pushvalue(L,value);lua_rawseti(L,-2,4);}
        lua_rawseti(L,-2,(lua_Integer)n+1);
    }
    lua_pop(L,1);
}
static void render_binding(lua_State *L,int mat,int tex) {
    if(!luaL_testudata(L,tex,MT_OBJ))return;
    lua_pushliteral(L,"@primary");
    render_event(L,mat,lua_gettop(L),tex);
    lua_pop(L,1);
}
static int render_take(lua_State *L){
    lua_rawgetp(L,LUA_REGISTRYINDEX,&render_queue_key);
    if(!lua_isnil(L,-1)){lua_pushnil(L);lua_rawsetp(L,LUA_REGISTRYINDEX,&render_queue_key);}
    return 1;
}
static void *find_class(const char *);
static void render_property_id(lua_State *L,int index){
    void *s=find_class("UnityEngine.Shader");
    void *m=s?find_method(L,s,"PropertyToID",1,index,1,NULL):NULL;
    if(!m||invoke_method(L,m,NULL,index,1)!=1||!lua_isinteger(L,-1))
        luaL_error(L,"Shader.PropertyToID unavailable");
    lua_replace(L,index);
}

#ifndef ML_GAME_6B
#include "hud_surfaces.inc"
#else
#include "hud6.inc"
#endif
