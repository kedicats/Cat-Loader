static int available_listener(const int refs[4],int count) {
    for(int i=0;i<count;i++)if(refs[i]==LUA_NOREF)return i;
    return count<4?count:-1;
}
static int hk_alloc_listeners(lua_State *L,Hook *hook,int pre_index,int post_index) {
    int pre=lua_isfunction(L,pre_index),post=lua_isfunction(L,post_index);
    int a=pre?available_listener(hook->pre,hook->npre):-1;
    int b=post?available_listener(hook->post,hook->npost):-1;
    /* Validate both sides before taking a single reference: no half-installed
     * pre callback when the requested post listener cannot be registered. */
    if((pre && a<0)||(post && b<0))return -1;
    if(pre) {
        lua_pushvalue(L,pre_index);hook->pre[a]=luaL_ref(L,LUA_REGISTRYINDEX);
        hook->pre_owner[a]=g_scope.id;snprintf(hook->pre_source[a],64,"%s",g_scope.name);
        hook->pre_reentry[a]=0;
        if(a==hook->npre)hook->npre++;
    }
    if(post) {
        lua_pushvalue(L,post_index);hook->post[b]=luaL_ref(L,LUA_REGISTRYINDEX);
        hook->post_owner[b]=g_scope.id;snprintf(hook->post_source[b],64,"%s",g_scope.name);
        hook->post_reentry[b]=0;
        if(b==hook->npost)hook->npost++;
    }
    return 0;
}
