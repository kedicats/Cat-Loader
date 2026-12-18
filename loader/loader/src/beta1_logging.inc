/* Included after g_log/g_lk; no Unity or Lua API work is performed here. */
typedef struct { int id; char name[64]; const char *phase; } MLScope;
static MLScope g_scope = {0, "loader", "boot"};
static int g_console_enabled,g_profile_enabled;
static MLPanel g_panel_settings=ML_PANEL_DEFAULTS;
/* Keep every message. Only defer INFO file flushes on the active tick thread;
 * worker messages and warning/error records remain immediately durable. */
static int g_log_batch_active,g_log_dirty;
static pthread_t g_log_batch_thread;
static void log_batch_begin(void) {
    pthread_mutex_lock(&g_lk);
#ifndef ML_LOG_BATCH_DISABLED
    g_log_batch_thread=pthread_self();g_log_batch_active=1;
#endif
    pthread_mutex_unlock(&g_lk);
}
static void log_batch_end(void) {
    pthread_mutex_lock(&g_lk);
    if(g_log && g_log_dirty)fflush(g_log);
    g_log_dirty=0;g_log_batch_active=0;
    pthread_mutex_unlock(&g_lk);
}

static int legacy_level(const char *text) {
    if (strstr(text,"HATASI") || strstr(text,"HATA:") || strstr(text,"[ERROR]") || strstr(text," ERROR") ||
        strncmp(text,"ERROR",5)==0) return ML_ERROR;
    if (strstr(text,"UYARI") || strstr(text,"[WARN]") ||
        (strncmp(text,"HOOK:",5)==0 && (strstr(text," yok") || strstr(text,"basarisiz") ||
            strstr(text,"missing") || strstr(text,"failed"))))
        return ML_WARNING;
    return ML_INFO;
}
static void log_message(int level,const char *source,const char *phase,const char *message) {
    char origin[64];size_t i=0;
    if (!source) source="loader";
    while(source[i] && i<sizeof origin-1) {
        unsigned char ch=(unsigned char)source[i];origin[i]=ch<32 ? '?' : (char)ch;i++;
    }
    origin[i]=0;
    if (!phase) phase="runtime";
    __android_log_print(level>=ML_ERROR?6:level==ML_WARNING?5:4,"ModLoader",
        "[%s][%s][%s] %s",ml_level_name(level),origin,phase,message);
    /* History is independent of startup console=0/1 and never gates file IO. */
    ml_diag_push(level,origin,phase,message);
    pthread_mutex_lock(&g_lk);
    if (g_log) {
        time_t now=time(NULL);struct tm stamp;localtime_r(&now,&stamp);
        fprintf(g_log,"[%02d:%02d:%02d] [%s][%s][%s] %s\n",stamp.tm_hour,
            stamp.tm_min,stamp.tm_sec,ml_level_name(level),origin,phase,message);
        g_log_dirty=1;
        if(level>=ML_WARNING || !g_log_batch_active ||
            !pthread_equal(pthread_self(),g_log_batch_thread)) {
            fflush(g_log);g_log_dirty=0;
        }
    }
    pthread_mutex_unlock(&g_lk);
}
static void Lx_(int level,const char *source,const char *phase,const char *format,...) {
    char message[4096];va_list arguments;va_start(arguments,format);
    vsnprintf(message,sizeof message,format,arguments);va_end(arguments);
    log_message(level,source,phase,message);
}
static void L_(const char *format,...) {
    char message[4096];va_list arguments;va_start(arguments,format);
    vsnprintf(message,sizeof message,format,arguments);va_end(arguments);
    log_message(legacy_level(message),"loader","runtime",message);
}

static void read_settings(void) {
    MLStartup config=ml_read_startup(g_dir);g_console_enabled=config.console;g_profile_enabled=config.profile;g_panel_settings=config.panel;
    if(config.status&ML_CFG_CREATED)L_(ML_SETTINGS_FILE " created: console=%d",config.console);
    if(config.status&ML_CFG_MIGRATED)L_("Legacy stage.txt console setting migrated; stage selection removed; starting full loader");
    if(config.status&ML_CFG_LAYOUT_UPDATED)L_("Panel layout v2: compact rectangle; subsequent manual resizing is preserved");
    if(config.status&(ML_CFG_READ_ERROR|ML_CFG_WRITE_ERROR))
        Lx_(ML_WARNING,"loader","config",ML_SETTINGS_FILE " could not be read/created; console=%d; continuing full loader",config.console);
    if(config.bad_lines)Lx_(ML_WARNING,"loader","config",
        ML_SETTINGS_FILE ": %u invalid/unknown lines; console=%d (flags=%u)",
        config.bad_lines,config.console,config.status);
}
