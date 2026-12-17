#define _GNU_SOURCE
#include <stdio.h>
static unsigned flush_calls;
static int measured_flush(FILE *f){flush_calls++;return fflush(f);}
#define fflush measured_flush
#define ML_LOOKUP_TEST_EMBED 1
#include "lookup_cache_test.c"
#undef fflush
static int durable(lua_State *L){
    (void)L;char text[8192];ssize_t n=pread(fileno(g_log),text,sizeof text-1,0);assert(n>=0);text[n]=0;
    assert(strstr(text,"immediate-error"));return 0;
}
int main(void){
    bind_fixture();lua_pushcfunction(g_L,durable);lua_setglobal(g_L,"DURABLE");
    const char *body="function on_update(dt)log('batch-one');log('batch-two');log('batch-three')end";
    for(int i=0;i<16;i++){char name[30];snprintf(name,sizeof name,"logging%d",i);load_mod_ex(g_L,name,(const unsigned char*)body,strlen(body));}
    fflush(g_log);ftruncate(fileno(g_log),0);rewind(g_log);flush_calls=0;
    g_last_tick=0;tick();
    char text[16384];ssize_t n=pread(fileno(g_log),text,sizeof text-1,0);assert(n>=0);text[n]=0;
    int lines=0;for(char *p=text;(p=strstr(p,"batch-"));p+=6)lines++;
    assert(lines==48);assert(flush_calls<=2&&"INFO logs must flush once per callback batch, not per message");
    const char *errors="function on_update(dt)log('[ERROR] immediate-error');DURABLE();log('after-error')end";
    load_mod_ex(g_L,"errorlog",(const unsigned char*)errors,strlen(errors));g_last_tick=0;tick();
    assert(g_mods[16].upd!=LUA_NOREF);lua_close(g_L);fclose(g_log);
    puts("PASS all INFO lines persisted at frame end, bounded flushes, ERROR durable inside callback and other mods still active");return 0;
}
