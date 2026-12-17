/* Keep native code patches and original thunks intact. Isolation only retires
 * the failing Lua registry reference, never another mod's listener. */
static int listener_count(const int refs[4],int count) {
    int active=0;for(int i=0;i<count;i++)if(refs[i]!=LUA_NOREF)active++;return active;
}
static int hk_owned_reentry(const Hook *hook,int owner) {
    if(owner<=0)return 0;
    for(int i=0;i<hook->npre;i++)if(hook->pre[i]!=LUA_NOREF&&hook->pre_owner[i]==owner&&hook->pre_reentry[i])return 1;
    for(int i=0;i<hook->npost;i++)if(hook->post[i]!=LUA_NOREF&&hook->post_owner[i]==owner&&hook->post_reentry[i])return 1;
    return 0;
}
static void disable_owner_hooks(lua_State *L,int owner) {
    online_clear_owner(owner);
    for(int i=0;i<g_nhk;i++) {
        Hook *hook=&g_hk[i];
        for(int j=0;j<hook->npre;j++)if(hook->pre_owner[j]==owner && hook->pre[j]!=LUA_NOREF) {
            luaL_unref(L,LUA_REGISTRYINDEX,hook->pre[j]);hook->pre[j]=LUA_NOREF;
            hook->pre_reentry[j]=0;
        }
        for(int j=0;j<hook->npost;j++)if(hook->post_owner[j]==owner && hook->post[j]!=LUA_NOREF) {
            luaL_unref(L,LUA_REGISTRYINDEX,hook->post[j]);hook->post[j]=LUA_NOREF;
            hook->post_reentry[j]=0;
        }
    }
}
static int hk_one_pre(lua_State *L) {
    Hook *hook=(Hook *)lua_touserdata(L,1);HkRegs *registers=(HkRegs *)lua_touserdata(L,2);
    int reference=(int)lua_tointeger(L,3),top=lua_gettop(L),skip=0;
    lua_rawgeti(L,LUA_REGISTRYINDEX,reference);hk_push_self(L,hook,registers);
    for(int i=0;i<hook->nparam;i++)hk_push_val(L,&hook->arg[i],registers->x,registers->d);
    lua_call(L,1+hook->nparam,LUA_MULTRET);
    int results=lua_gettop(L)-top;
    if(results>0 && lua_type(L,top+1)==LUA_TSTRING) {
        const char *command=lua_tostring(L,top+1);
        if(strcmp(command,"skip")==0) {
            skip=1;
            if(results>=2 && hook->ret.kind!=HKA_VOID && hook->ret.kind!=HKA_SKIP)
                hk_set_val(L,top+2,&hook->ret,registers->rx,registers->rd);
        } else if(strcmp(command,"args")==0 && results>=2 && lua_istable(L,top+2)) {
            for(int i=0;i<hook->nparam;i++) {
                lua_geti(L,top+2,i+1);
                if(!lua_isnil(L,-1))hk_set_val(L,lua_gettop(L),&hook->arg[i],registers->x,registers->d);
                lua_pop(L,1);
            }
        }
    }
    lua_pushboolean(L,skip);return 1;
}
static int hk_one_post(lua_State *L) {
    Hook *hook=(Hook *)lua_touserdata(L,1);HkRegs *registers=(HkRegs *)lua_touserdata(L,2);
    int reference=(int)lua_tointeger(L,3);
    lua_rawgeti(L,LUA_REGISTRYINDEX,reference);hk_push_self(L,hook,registers);
    hk_push_val(L,&hook->ret,registers->rx,registers->rd);
    for(int i=0;i<hook->nparam;i++)hk_push_val(L,&hook->arg[i],registers->x,registers->d);
    lua_call(L,2+hook->nparam,1);
    if(!lua_isnil(L,-1) && hook->ret.kind!=HKA_VOID && hook->ret.kind!=HKA_SKIP)
        hk_set_val(L,lua_gettop(L),&hook->ret,registers->rx,registers->rd);
    return 0;
}
static int hk_pre_lua(lua_State *L) {
    Hook *hook=(Hook *)lua_touserdata(L,1);HkRegs *registers=(HkRegs *)lua_touserdata(L,2);
    int skip=0,only_owner=(int)lua_tointeger(L,3);
    for(int i=0;i<hook->npre && !skip;i++) {
        int reference=hook->pre[i];if(reference==LUA_NOREF)continue;
        if(only_owner&&(hook->pre_owner[i]!=only_owner||!hook->pre_reentry[i]))continue;
        int top=lua_gettop(L),owner=hook->pre_owner[i];char source[64];
        snprintf(source,sizeof source,"%s",hook->pre_source[i]);
        HkRegs before=*registers;
        lua_pushcfunction(L,hk_one_pre);lua_pushlightuserdata(L,hook);
        lua_pushlightuserdata(L,registers);lua_pushinteger(L,reference);
        if(docall_owned(L,3,1,owner,source,"hook.pre")!=LUA_OK) {
            *registers=before;hook->errs++;
            Lx_(ML_ERROR,source,"hook.pre","HOOK %s: pre ERROR (only this listener disabled):\n%s",hook->name,lua_tostring(L,-1));
            if(hook->pre[i]==reference){luaL_unref(L,LUA_REGISTRYINDEX,reference);hook->pre[i]=LUA_NOREF;hook->pre_reentry[i]=0;}
        } else skip=lua_toboolean(L,-1);
        lua_settop(L,top);
    }
    lua_pushboolean(L,skip);return 1;
}
static int hk_post_lua(lua_State *L) {
    Hook *hook=(Hook *)lua_touserdata(L,1);HkRegs *registers=(HkRegs *)lua_touserdata(L,2);
    int only_owner=(int)lua_tointeger(L,3);
    for(int i=0;i<hook->npost;i++) {
        int reference=hook->post[i];if(reference==LUA_NOREF)continue;
        if(only_owner&&(hook->post_owner[i]!=only_owner||!hook->post_reentry[i]))continue;
        int top=lua_gettop(L),owner=hook->post_owner[i];char source[64];
        snprintf(source,sizeof source,"%s",hook->post_source[i]);HkRegs before=*registers;
        lua_pushcfunction(L,hk_one_post);lua_pushlightuserdata(L,hook);
        lua_pushlightuserdata(L,registers);lua_pushinteger(L,reference);
        if(docall_owned(L,3,0,owner,source,"hook.post")!=LUA_OK) {
            *registers=before;hook->errs++;
            Lx_(ML_ERROR,source,"hook.post","HOOK %s: post ERROR (only this listener disabled):\n%s",hook->name,lua_tostring(L,-1));
            if(hook->post[i]==reference){luaL_unref(L,LUA_REGISTRYINDEX,reference);hook->post[i]=LUA_NOREF;hook->post_reentry[i]=0;}
        }
        lua_settop(L,top);
    }
    return 0;
}
