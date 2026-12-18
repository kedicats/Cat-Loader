#define _POSIX_C_SOURCE 200809L
#include "diagnostics.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <math.h>

static char *trim(char *p) {
    while (*p && isspace((unsigned char)*p)) ++p;
    char *end = p + strlen(p);
    while (end > p && isspace((unsigned char)end[-1])) --end;
    *end = 0;
    return p;
}

/* Locale independent: Lua mods can call os.setlocale(), but that must not
 * turn saved decimal points into commas or permit NaN/Infinity geometry. */
static int decimal(const char *p,double *out) {
    int sign=1,digits=0;double value=0;
    if(*p=='-' || *p=='+'){if(*p=='-')sign=-1;p++;}
    while(isdigit((unsigned char)*p)){value=value*10+(*p++-'0');digits++;if(value>1e8)return 0;}
    if(*p=='.'){
        p++;uint64_t fraction=0,divisor=1;
        while(isdigit((unsigned char)*p)){
            if(divisor<1000000000000ULL){fraction=fraction*10+(*p-'0');divisor*=10;}
            p++;digits++;
        }
        value+=(double)fraction/(double)divisor;
    }
    if(*p || !digits)return 0;
    *out=value*sign;return 1;
}
static double bound(double value,double minimum,double maximum) {
    if(!isfinite(value))return minimum;
    return value<minimum?minimum:value>maximum?maximum:value;
}
MLPanel ml_panel_defaults(void){MLPanel p=ML_PANEL_DEFAULTS;return p;}
void ml_panel_clamp(MLPanel *p) {
    p->width=bound(p->width,.30,.96);p->height=bound(p->height,.24,.92);
    p->x=bound(p->x,.02,.98-p->width);p->y=bound(p->y,.02,.98-p->height);
    p->minimized=p->minimized?1:0;
}
static int panel_key(const char *key) {
    return !strcmp(key,"panel_x") || !strcmp(key,"panel_y") ||
        !strcmp(key,"panel_width") || !strcmp(key,"panel_height") || !strcmp(key,"panel_minimized") ||
        !strcmp(key,"panel_layout_version");
}
static void parse_setting(MLStartup *r,char *line,int legacy) {
    char *comment=strpbrk(line,"#;");if(comment)*comment=0;
    char *p=trim(line);if(!*p)return;
    char *equals=strchr(p,'=');
    if(!equals){if(!legacy){r->status|=ML_CFG_UNKNOWN;r->bad_lines++;}return;}
    *equals++=0;char *key=trim(p),*value=trim(equals);
    if(!strcmp(key,"console")){
        if(!strcmp(value,"1"))r->console=1;
        else if(!strcmp(value,"0"))r->console=0;
        else {r->console=0;r->status|=ML_CFG_BAD_CONSOLE;r->bad_lines++;}
    }else if(!legacy && !strcmp(key,"profile")){
        r->profile=!strcmp(value,"1");
    }else if(!legacy && panel_key(key)){
        double n;
        if(!decimal(value,&n) || (!strcmp(key,"panel_minimized") && n!=0 && n!=1) ||
           (!strcmp(key,"panel_layout_version") && n!=0 && n!=1 && n!=ML_PANEL_LAYOUT_VERSION)){
            r->status|=ML_CFG_BAD_PANEL;r->bad_lines++;return;
        }
        if(!strcmp(key,"panel_x"))r->panel.x=n;
        else if(!strcmp(key,"panel_y"))r->panel.y=n;
        else if(!strcmp(key,"panel_width"))r->panel.width=n;
        else if(!strcmp(key,"panel_height"))r->panel.height=n;
        else if(!strcmp(key,"panel_minimized"))r->panel.minimized=(int)n;
        else r->layout_version=(int)n;
    }else if(!legacy){r->status|=ML_CFG_UNKNOWN;r->bad_lines++;}
}
static void parse_file(FILE *file,MLStartup *r,int legacy) {
    char line[256];size_t used=0;int first=1,overflow=0,binary=0;
    unsigned lines=0,bytes=0;
    for(;;){
        if(++bytes>65536){r->status|=ML_CFG_LONG_LINE;r->bad_lines++;r->console=0;break;}
        int ch=fgetc(file);
        if(ch!='\n' && ch!=EOF){
            if(!ch)binary=1;
            if(used<sizeof line-1)line[used++]=(char)ch;else overflow=1;
            continue;
        }
        if(ch==EOF && !used && !overflow && !binary)break;
        line[used]=0;char *p=line;
        if(first && used>=3 && (unsigned char)p[0]==0xef && (unsigned char)p[1]==0xbb && (unsigned char)p[2]==0xbf)p+=3;
        first=0;
        if(overflow || binary){r->status|=ML_CFG_LONG_LINE;r->bad_lines++;r->console=0;}
        else parse_setting(r,p,legacy);
        used=0;overflow=binary=0;
        if(++lines>=512){r->status|=ML_CFG_LONG_LINE;r->bad_lines++;r->console=0;break;}
        if(ch==EOF)break;
    }
    if(ferror(file)){r->status|=ML_CFG_READ_ERROR;r->console=0;}
}
static int print_decimal(FILE *f,const char *key,double value) {
    unsigned n=(unsigned)(value*1000000+.5);
    return fprintf(f,"%s=%u.%06u\n",key,n/1000000,n%1000000)>=0;
}
static int write_panel(FILE *f,const MLPanel *p) {
    return print_decimal(f,"panel_x",p->x) && print_decimal(f,"panel_y",p->y) &&
        print_decimal(f,"panel_width",p->width) && print_decimal(f,"panel_height",p->height) &&
        fprintf(f,"panel_minimized=%d\npanel_layout_version=%d\n",p->minimized,ML_PANEL_LAYOUT_VERSION)>=0;
}

MLStartup ml_read_startup(const char *directory) {
    MLStartup result = {.console=0,.panel=ML_PANEL_DEFAULTS};
    char path[1024];
    int length = snprintf(path, sizeof path, "%s/" ML_SETTINGS_FILE, directory ? directory : "");
    if (!directory || length < 0 || (size_t)length >= sizeof path) {
        result.status |= ML_CFG_READ_ERROR;
        return result;
    }
    FILE *file = fopen(path, "rb");
    if (!file) {
        if (errno != ENOENT) { result.status |= ML_CFG_READ_ERROR; return result; }
        char legacy_path[1024];snprintf(legacy_path,sizeof legacy_path,"%s/stage.txt",directory);
        FILE *legacy=fopen(legacy_path,"rb");
        if(legacy){parse_file(legacy,&result,1);fclose(legacy);result.status|=ML_CFG_MIGRATED;}
        /* O_EXCL preserves a configuration created concurrently by another
         * process. A read failure must never truncate a user's existing file. */
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (fd >= 0) {
            FILE *created=fdopen(fd,"w");
            if(!created){close(fd);result.status|=ML_CFG_WRITE_ERROR;return result;}
            int ok=fprintf(created,"console=%d\n",result.console)>=0 && write_panel(created,&result.panel);
            if(fclose(created)!=0)ok=0;
            result.status|=ok?ML_CFG_CREATED:ML_CFG_WRITE_ERROR;
            result.layout_version=ML_PANEL_LAYOUT_VERSION;
            return result;
        }
        if (errno != EEXIST || !(file = fopen(path, "rb"))) {
            result.status |= ML_CFG_WRITE_ERROR;
            return result;
        }
        /* Another process won creation: its new settings take precedence over
         * the legacy file we had tentatively read. Missing console stays off. */
        result=(MLStartup){.console=0,.panel=ML_PANEL_DEFAULTS};
    }
    parse_file(file,&result,0);ml_panel_clamp(&result.panel);
    fclose(file);
    if(result.layout_version<ML_PANEL_LAYOUT_VERSION &&
       !(result.status&(ML_CFG_READ_ERROR|ML_CFG_LONG_LINE|ML_CFG_BAD_PANEL|ML_CFG_BAD_CONSOLE))){
        /* Apply the requested compact size once to old large layouts. Keep
         * their top-right corner and minimized/console state, and preserve any
         * already smaller layout. Subsequent user resizing remains unrestricted. */
        MLPanel compact=ml_panel_defaults();
        if(result.panel.width>compact.width){result.panel.x+=result.panel.width-compact.width;result.panel.width=compact.width;}
        if(result.panel.height>compact.height){result.panel.y+=result.panel.height-compact.height;result.panel.height=compact.height;}
        ml_panel_clamp(&result.panel);
        result.layout_version=ML_PANEL_LAYOUT_VERSION;
        result.status|=ML_CFG_LAYOUT_UPDATED;
        if(!ml_save_panel(directory,&result.panel))result.status|=ML_CFG_WRITE_ERROR;
    }
    return result;
}

int ml_save_panel(const char *directory,const MLPanel *input) {
    return ml_save_console(directory,input,-1);
}

int ml_save_console(const char *directory,const MLPanel *input,int enabled) {
    if(!directory || !input)return 0;
    char path[1024],temporary[1040],old[65537];
    int n=snprintf(path,sizeof path,"%s/" ML_SETTINGS_FILE,directory);
    if(n<0 || (size_t)n>=sizeof path)return 0;
    FILE *read=fopen(path,"rb");size_t length=0;
    if(read){
        length=fread(old,1,sizeof old,read);int bad=ferror(read);fclose(read);
        if(bad || length>=sizeof old || memchr(old,0,length))return 0;
    }else if(errno!=ENOENT)return 0;
    old[length]=0;
    snprintf(temporary,sizeof temporary,"%s.tmpXXXXXX",path);
    int fd=mkstemp(temporary);if(fd<0)return 0;
    FILE *out=fdopen(fd,"w");if(!out){close(fd);unlink(temporary);return 0;}
    int ok=1;
    if(enabled>=0)ok=fprintf(out,"console=%d\n",enabled!=0)>=0;
    else if(!length)ok=fprintf(out,"console=0\n")>=0;
    for(char *p=old;*p;){
        char *end=strchr(p,'\n');size_t size=end?(size_t)(end-p)+1:strlen(p);
        char key[256];size_t copy=size<sizeof key-1?size:sizeof key-1;memcpy(key,p,copy);key[copy]=0;
        char *eq=strchr(key,'=');if(eq)*eq=0;
        char *name=trim(key);
        if((unsigned char)name[0]==0xef && strlen(name)>=3 && (unsigned char)name[1]==0xbb && (unsigned char)name[2]==0xbf)name=trim(name+3);
        if(!eq || (!panel_key(name) && (enabled<0 || strcmp(name,"console"))))if(fwrite(p,1,size,out)!=size)ok=0;
        p+=size;
    }
    if(length && old[length-1]!='\n' && fputc('\n',out)==EOF)ok=0;
    MLPanel panel=*input;ml_panel_clamp(&panel);
    if(!write_panel(out,&panel) || fflush(out)!=0 || fsync(fd)!=0)ok=0;
    if(fclose(out)!=0)ok=0;
    if(ok && rename(temporary,path)==0)return 1;
    unlink(temporary);return 0;
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static MLDiagnostic history[ML_DIAG_CAPACITY];
static size_t head, count;
static uint64_t generation;

/* Keep a UTF-8 prefix, never a dangling partial code point. No formatting is
 * interpreted here; error text can safely contain '%' and markup. */
static void copy_text(char *destination, size_t capacity, const char *source) {
    if (!source) source = "";
    size_t length = strlen(source);
    if (length >= capacity) {
        length = capacity - 1;
        while (length && ((unsigned char)source[length] & 0xc0) == 0x80) --length;
    }
    memcpy(destination, source, length);
    destination[length] = 0;
}

void ml_diag_push(int level, const char *source, const char *phase, const char *message) {
    MLDiagnostic event;
    memset(&event, 0, sizeof event);
    event.level = level >= ML_ERROR ? ML_ERROR : level>=ML_WARNING?ML_WARNING:ML_INFO;
    event.timestamp = time(NULL);
    event.repeats = 1;
    copy_text(event.source, sizeof event.source, source ? source : "loader");
    copy_text(event.phase, sizeof event.phase, phase ? phase : "runtime");
    copy_text(event.message, sizeof event.message, message);
    pthread_mutex_lock(&lock);
    event.sequence = ++generation;
    if (count) {
        size_t previous = (head + ML_DIAG_CAPACITY - 1) % ML_DIAG_CAPACITY;
        MLDiagnostic *last = &history[previous];
        if (last->level == event.level && strcmp(last->source,event.source) == 0 &&
            strcmp(last->phase,event.phase) == 0 && strcmp(last->message,event.message) == 0) {
            if (last->repeats < UINT_MAX) last->repeats++;
            last->timestamp = event.timestamp; last->sequence = event.sequence;
            pthread_mutex_unlock(&lock);
            return;
        }
    }
    history[head] = event;
    head = (head + 1) % ML_DIAG_CAPACITY;
    if (count < ML_DIAG_CAPACITY) count++;
    pthread_mutex_unlock(&lock);
}

size_t ml_diag_snapshot(MLDiagnostic *out, size_t capacity, uint64_t *version) {
    pthread_mutex_lock(&lock);
    if (version) *version = generation;
    size_t size = out ? (count < capacity ? count : capacity) : 0;
    size_t start = (head + ML_DIAG_CAPACITY - size) % ML_DIAG_CAPACITY;
    for (size_t i = 0; i < size; ++i) out[i] = history[(start+i) % ML_DIAG_CAPACITY];
    pthread_mutex_unlock(&lock);
    return size;
}

void ml_diag_reset(void) {
    pthread_mutex_lock(&lock);
    memset(history, 0, sizeof history);
    head = count = 0;
    generation = 0;
    pthread_mutex_unlock(&lock);
}

const char *ml_level_name(int level) {
    return level >= ML_ERROR ? "ERROR" : level == ML_WARNING ? "WARN" : "INFO";
}
