#define _POSIX_C_SOURCE 200809L
#include "diagnostics.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char directory[256], filename[300];
static int checks;
#define CHECK(condition) do { checks++; assert(condition); } while (0)
static void put(const void *data, size_t size) {
    FILE *f=fopen(filename,"wb"); CHECK(f!=NULL);
    CHECK(fwrite(data,1,size,f)==size); CHECK(fclose(f)==0);
}
static MLStartup parse(const char *text) {
    put(text,strlen(text));
    FILE *f=fopen(filename,"ab");CHECK(f!=NULL);
    CHECK(fputs("\npanel_layout_version=2\n",f)>=0);CHECK(fclose(f)==0);
    return ml_read_startup(directory);
}
static void *producer(void *opaque) {
    char message[64]; long id=(long)opaque;
    for (int i=0;i<2000;i++) {
        snprintf(message,sizeof message,"thread %ld event %d %% <b>",id,i);
        ml_diag_push(ML_WARNING,"worker","thread",message);
    }
    return NULL;
}
int main(void) {
    snprintf(directory,sizeof directory,"/tmp/ml-diagnostics-XXXXXX");
    CHECK(mkdtemp(directory)!=NULL);
    snprintf(filename,sizeof filename,"%s/" ML_SETTINGS_FILE,directory);
    MLStartup c=ml_read_startup(directory);
    CHECK(c.console==0 && (c.status&ML_CFG_CREATED) && c.layout_version==2);
    CHECK(c.panel.width==.36 && c.panel.height==.40 && c.panel.x==.61 && c.panel.y==.54);
    FILE *f=fopen(filename,"rb");CHECK(f!=NULL);char data[2048]={0};
    CHECK(fread(data,1,sizeof data-1,f)>0);CHECK(strncmp(data,"console=0\n",10)==0);fclose(f);
    CHECK(strstr(data,"panel_width=") && !strstr(data,"stage"));
    char legacy[300];snprintf(legacy,sizeof legacy,"%s/stage.txt",directory);
    for(int stage=0;stage<=4;stage++) {
        CHECK(unlink(filename)==0);f=fopen(legacy,"w");CHECK(f!=NULL);
        fprintf(f,"%d\nconsole=1\n",stage);CHECK(fclose(f)==0);
        c=ml_read_startup(directory);CHECK(c.console==1 && (c.status&ML_CFG_MIGRATED));
        f=fopen(legacy,"r");CHECK(f!=NULL);CHECK(fgetc(f)=='0'+stage);fclose(f);
        c=parse("console=0\n");CHECK(c.console==0 && !(c.status&ML_CFG_MIGRATED));
    }
    CHECK(unlink(filename)==0);f=fopen(legacy,"w");CHECK(f!=NULL);fputs("0",f);fclose(f);
    c=ml_read_startup(directory);CHECK(c.console==0 && (c.status&ML_CFG_MIGRATED));
    c=parse("\xef\xbb\xbf # comment\r\n console = 1 ; comment\r\n");
    CHECK(c.console==1 && c.status==0);
    c=parse("");CHECK(c.console==0 && !c.profile);
    c=parse("profile=1\n");CHECK(c.profile==1 && !c.status);
    c=parse("garbage\nconsole=0\n");CHECK(c.console==0 && (c.status&ML_CFG_UNKNOWN));
    c=parse("0\nconsole=1\n");CHECK(c.console==1 && (c.status&ML_CFG_UNKNOWN));
    const char *bad[]={"2","true","yes","1junk","","-1","1=0"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++) {
        char text[80];snprintf(text,sizeof text,"console=%s\n",bad[i]);
        c=parse(text);CHECK(c.console==0 && (c.status&ML_CFG_BAD_CONSOLE));
    }
    c=parse("console=1\nconsole=0\nfuture=hello\n");CHECK(c.console==0 && (c.status&ML_CFG_UNKNOWN));
    c=parse("console=1\npanel_x=999\npanel_y=-10\npanel_width=.8\npanel_height=0.6\npanel_minimized=1\n");
    CHECK(c.console==1 && c.panel.width==.8 && c.panel.height==.6 && c.panel.minimized==1);
    CHECK(c.panel.x<=.181 && c.panel.y==.02);
    c=parse("panel_width=nan\npanel_x=inf\npanel_height=1e99\npanel_minimized=2\n");
    CHECK((c.status&ML_CFG_BAD_PANEL) && c.panel.width==.36 && c.panel.minimized==0);
    char large[5000];memset(large,'x',sizeof large);memcpy(large,"console=1\n",10);
    put(large,sizeof large);c=ml_read_startup(directory);CHECK(c.console==0 && (c.status&ML_CFG_LONG_LINE));
    const char binary[]="console=1\0hidden\n";
    put(binary,sizeof binary-1);c=ml_read_startup(directory);CHECK(c.console==0 && (c.status&ML_CFG_LONG_LINE));
    c=ml_read_startup(NULL);CHECK(c.console==0 && (c.status&ML_CFG_READ_ERROR));
    printf("PASS always-full startup settings, legacy console migration, defaults and invalid inputs\n");

    c=parse("# keep me\nconsole=1\nfuture=kept\npanel_width=.4\npanel_width=.5\npanel_y=.5");
    MLPanel panel={.1,.2,.6,.7,1};CHECK(ml_save_panel(directory,&panel));
    f=fopen(filename,"rb");CHECK(f!=NULL);memset(data,0,sizeof data);CHECK(fread(data,1,sizeof data-1,f)>0);fclose(f);
    CHECK(strstr(data,"# keep me\nconsole=1\nfuture=kept\n")!=NULL);
    CHECK(strstr(data,"panel_width=0.600000") && !strstr(data,"panel_width=.4"));
    c=ml_read_startup(directory);CHECK(c.console==1 && c.panel.minimized==1 && c.panel.width==.6);
    CHECK(c.panel.x==.1 && c.panel.y==.2 && c.panel.height==.7);
    c=parse("console=0\npanel_x=.2");CHECK(ml_save_panel(directory,&panel));
    c=ml_read_startup(directory);CHECK(c.console==0); /* do not re-enable console during a UI save */
    put(binary,sizeof binary-1);CHECK(!ml_save_panel(directory,&panel));
    f=fopen(filename,"rb");CHECK(f!=NULL);memset(data,0,sizeof data);CHECK(fread(data,1,sizeof data,f)==sizeof binary-1);fclose(f);
    CHECK(memcmp(data,binary,sizeof binary-1)==0); /* failed save never truncates original */
    CHECK(!ml_save_panel("/nonexistent/ml-test",&panel));
    printf("PASS atomic layout persistence preserves console, comments, unknown settings and failed writes\n");

    const char old_layout[]="console=1\npanel_x=.44\npanel_y=.50\npanel_width=.53\npanel_height=.44\npanel_minimized=1\n# keep\nfuture=kept\n";
    put(old_layout,sizeof old_layout-1);c=ml_read_startup(directory);
    CHECK(c.console==1 && c.panel.minimized && c.layout_version==2 && (c.status&ML_CFG_LAYOUT_UPDATED));
    CHECK(c.panel.width==.36 && c.panel.height==.40);
    CHECK(c.panel.x>.60999 && c.panel.x<.61001 && c.panel.y>.53999 && c.panel.y<.54001);
    c=ml_read_startup(directory);CHECK(!(c.status&ML_CFG_LAYOUT_UPDATED) && c.console==1 && c.panel.minimized);
    panel=(MLPanel){.1,.2,.6,.7,0};CHECK(ml_save_panel(directory,&panel));c=ml_read_startup(directory);
    CHECK(!(c.status&ML_CFG_LAYOUT_UPDATED) && c.panel.width==.6 && c.panel.height==.7 && c.console==1);
    const char smaller[]="console=0\npanel_width=.32\npanel_height=.28\npanel_x=.2\npanel_y=.3\n";
    put(smaller,sizeof smaller-1);c=ml_read_startup(directory);
    CHECK(c.panel.width==.32 && c.panel.height==.28 && c.panel.x==.2 && c.panel.y==.3 && c.console==0);
    const char corrupt[]="console=1\npanel_width=.53\npanel_layout_version=bad\n";
    put(corrupt,sizeof corrupt-1);c=ml_read_startup(directory);
    CHECK((c.status&ML_CFG_BAD_PANEL) && !(c.status&ML_CFG_LAYOUT_UPDATED));
    f=fopen(filename,"rb");CHECK(f!=NULL);memset(data,0,sizeof data);CHECK(fread(data,1,sizeof data-1,f)==sizeof corrupt-1);fclose(f);
    CHECK(!memcmp(data,corrupt,sizeof corrupt-1));
    printf("PASS one-time compact migration preserves console/minimize and later manual resizing; malformed files stay untouched\n");

    ml_diag_reset();uint64_t generation=99;MLDiagnostic out[ML_DIAG_CAPACITY];
    CHECK(ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation)==0 && generation==0);
    ml_diag_push(ML_INFO,"mod","update","ordinary log");
    CHECK(ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation)==1 && generation==1 && out[0].level==ML_INFO);
    ml_diag_push(ML_ERROR,"bad_mod","on_start","100% <b>failure</b>");
    ml_diag_push(ML_ERROR,"bad_mod","on_start","100% <b>failure</b>");
    CHECK(ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation)==2 && generation==3);
    CHECK(out[1].repeats==2 && out[1].level==ML_ERROR && strcmp(out[1].source,"bad_mod")==0);
    CHECK(strcmp(out[1].message,"100% <b>failure</b>")==0);
    for(int i=0;i<ML_DIAG_CAPACITY+10;i++) {
        char text[32];snprintf(text,sizeof text,"event%d",i);
        ml_diag_push(ML_WARNING,"loader","boot",text);
    }
    CHECK(ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation)==ML_DIAG_CAPACITY);
    CHECK(strcmp(out[0].message,"event10")==0);
    CHECK(ml_diag_snapshot(out,2,&generation)==2);
    char expected[32];snprintf(expected,sizeof expected,"event%d",ML_DIAG_CAPACITY+8);CHECK(!strcmp(out[0].message,expected));
    snprintf(expected,sizeof expected,"event%d",ML_DIAG_CAPACITY+9);CHECK(!strcmp(out[1].message,expected));
    CHECK(ml_diag_snapshot(NULL,99,&generation)==0 && generation==ML_DIAG_CAPACITY+13);
    memset(large,'a',sizeof large);large[1022]=(char)0xc4;large[1023]=(char)0xb1;large[4999]=0;
    ml_diag_push(ML_ERROR,"unicode","load",large);
    CHECK(ml_diag_snapshot(out,1,&generation)==1);
    CHECK(strlen(out[0].message)==1022); /* omit a cut UTF-8 character */
    printf("PASS bounded log history, duplicate coalescing and UTF-8 truncation\n");

    ml_diag_reset();pthread_t threads[4];
    for(long i=0;i<4;i++)CHECK(pthread_create(&threads[i],NULL,producer,(void *)i)==0);
    for(int i=0;i<50;i++) {
        size_t n=ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation);CHECK(n<=ML_DIAG_CAPACITY);
        for(size_t j=1;j<n;j++)CHECK(out[j-1].sequence<out[j].sequence);
    }
    for(int i=0;i<4;i++)CHECK(pthread_join(threads[i],NULL)==0);
    CHECK(ml_diag_snapshot(out,ML_DIAG_CAPACITY,&generation)==ML_DIAG_CAPACITY && generation==8000);
    for(size_t j=1;j<ML_DIAG_CAPACITY;j++)CHECK(out[j-1].sequence<out[j].sequence);
    CHECK(strcmp(ml_level_name(ML_WARNING),"WARN")==0 && strcmp(ml_level_name(ML_ERROR),"ERROR")==0);
    printf("PASS concurrent producers and UI snapshots\n");
    unlink(filename);unlink(legacy);rmdir(directory);
    printf("TOTAL checks=%d\n",checks);
    return 0;
}
