#!/usr/bin/env python3
"""Exercise actual footer drawing and worker reporting without native libraries."""
from pathlib import Path
import subprocess,tempfile,os
r=Path(__file__).resolve().parents[1]
s=(r/'plugin_src/aminet/nd_aminet_ui.h').read_text();footer=s[s.index('static void am_status'):s.index('static void am_detach')]
s=(r/'plugin_src/aminet/aminet.c').read_text();report=s[s.index('static char progress_path'):s.index('/* External tools send')]
poll=s[s.index('static long am_archive_size(const char *log);'):s.index('static char progress_path')]
headers=s[s.index('static long am_archive_size(const char *log)\n'):s.index('static int am_fetch_selected')]
code=r'''#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "nd_aminet_progress.h"
typedef unsigned long ULONG;typedef unsigned short UWORD;typedef long LONG;typedef long BPTR;
#define BACKGROUNDPEN 0
#define TEXTPEN 1
#define FILLPEN 2
#define JAM1 0
#define MODE_NEWFILE 1
struct RastPort {int dummy;};struct TextExtent {int dummy;};
struct DrawInfo {UWORD dri_Pens[3];};struct Window {struct RastPort *RPort;};
struct UI {struct Window *window;void *font,*screen;int width,height;char status[128];};
static struct UI state,*ui=&state;static struct DrawInfo di={{0,1,2}};static int rectangles;
static void SetFont(struct RastPort *r,void *f){(void)r;(void)f;}
static struct DrawInfo *GetScreenDrawInfo(void *s){(void)s;return &di;}
static void FreeScreenDrawInfo(void *s,struct DrawInfo *d){(void)s;(void)d;}
static void SetDrMd(struct RastPort *r,int m){(void)r;(void)m;}
static void SetAPen(struct RastPort *r,int p){(void)r;(void)p;}
static void RectFill(struct RastPort *r,int x,int y,int right,int bottom){(void)r;assert(x>=8&&right<ui->width-8&&right>=x&&y>=ui->height-20&&bottom<ui->height-6&&bottom>=y);++rectangles;}
static ULONG TextFit(struct RastPort *r,const char *s,ULONG n,struct TextExtent *e,void *a,int b,int width,int height){(void)r;(void)s;(void)e;(void)a;(void)b;(void)height;return n<(ULONG)(width/8)?n:(ULONG)(width/8);}
static void Move(struct RastPort *r,int x,int y){(void)r;assert(x==10&&y==ui->height-11);}
static void Text(struct RastPort *r,const char *s,ULONG n){(void)r;(void)s;assert(n<=(ULONG)((ui->width-20)/8));}
'''+footer+r'''
static int cancelled;
static int am_exists(const char *p){assert(!strcmp(p,"RAM:test/cancel"));return cancelled;}
static ULONG now;static int writes;static char written[64];
static ULONG weather_ticks(void){return now;}
static BPTR Open(const char *p,int mode){assert(!strcmp(p,"RAM:test/progress")&&mode==MODE_NEWFILE);return 1;}
static LONG Write(BPTR f,const char *s,LONG n){assert(f==1&&n<(LONG)sizeof(written));memcpy(written,s,(size_t)n);written[n]=0;++writes;return n;}
static void Close(BPTR f){assert(f==1);}
'''+report+r'''
#define ACCESS_READ 0
#define DOS_FIB 0
struct FileInfoBlock {long fib_Size;char fib_FileName[16];};
static struct FileInfoBlock fib;
static struct {BPTR port;int kind,transferred;ULONG received,total,progress_checked;char directory[160];} job;
static BPTR Lock(const char *path,int mode){(void)mode;assert(!strcmp(path,"."));return 1;}
static int Examine(BPTR lock,struct FileInfoBlock *info){assert(lock && info==&fib);return 1;}
static int ExNext(BPTR lock,struct FileInfoBlock *info){assert(lock && info==&fib);strcpy(info->fib_FileName,"response");return 1;}
static void *AllocDosObject(int type,void *opts){(void)type;(void)opts;return &fib;}
static void FreeDosObject(int type,void *obj){(void)type;assert(obj==&fib);}
static void UnLock(BPTR lock){assert(lock);}


'''+poll+headers+r'''
int main(void){struct RastPort rp;struct Window win;int widths[]={300,308,640,740},heights[]={208,232,460};unsigned int i,j;
 win.RPort=&rp;state.window=&win;
 for(i=0;i<4;++i)for(j=0;j<3;++j){state.width=widths[i];state.height=heights[j];
  rectangles=0;am_status("Loading Aminet...");assert(rectangles==1&&!strcmp(state.status,"Loading Aminet..."));
  rectangles=0;am_status(state.status);assert(rectangles==1&&!strcmp(state.status,"Loading Aminet..."));
 }
 {
  FILE *headers=fopen("./response.headers","w");assert(headers);
  fputs("< HTTP/1.1 200 OK\n< Content-Length: 8192\n",headers);assert(!fclose(headers));
  job.port=1;job.kind=4;job.transferred=1;strcpy(job.directory,".");
  now=25;am_progress();assert(job.total==8192 && job.received==0);
  fib.fib_Size=4096;now+=25;am_progress();assert(job.received==4096);
  assert(nd_aminet_percent(job.received,job.total)==50 && !strcmp(state.status,"Loading Aminet..."));
  fib.fib_Size=1024;now+=25;am_progress();assert(job.received==4096);
  remove("./response.headers");
 }
 now=0;
 ui=NULL;am_status("Closed");
 strcpy(progress_path,"RAM:test/progress");assert(am_report_progress(0,0));assert(writes==1);
 am_report_progress(0,100);assert(writes==2&&!strcmp(written,"0 100\n"));
 now=10;am_report_progress(20,100);assert(writes==2);
 now=25;am_report_progress(40,100);assert(writes==3&&!strcmp(written,"40 100\n"));
 now=26;am_report_progress(80,100);assert(writes==3);
 am_report_progress(100,100);assert(writes==4&&!strcmp(written,"100 100\n"));
 am_report_progress(100,100);assert(writes==4);
 strcpy(cancel_path,"RAM:test/cancel");cancelled=1;now+=5;
 assert(!am_report_progress(100,100)&&writes==4);

 puts("AMINET footer: narrow/wide clipping, refresh, download progress sampling without overwriting browser status, and throttled worker snapshots passed.");return 0;}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.c').write_text(code)
 subprocess.run([os.environ.get('CC','cc'),'-std=c89','-Wall','-Wextra','-Wno-deprecated-declarations','-I'+str(r/'plugin_src/aminet'),str(p/'test.c'),str(r/'plugin_src/aminet/nd_aminet.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],cwd=p,check=True)

source = (r/'plugin_src/aminet/aminet.c').read_text()
lifecycle = source[source.index('static void am_pop_download'):source.index('static int am_same_target')]
lifecycle += source[source.index('static void am_retry_download'):source.index('static void am_download_location')]
queue_test = r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define AM_QUEUE_LIMIT 3
#define ND_AMINET_PATH 97
#define MODE_NEWFILE 1
#define FETCH_CANCEL_FILE "cancel"
typedef int BPTR;
enum AMTransferState { AM_WAITING, AM_ACTIVE, AM_SAVED, AM_FAILED, AM_CANCELLED };
struct AMTransfer {char package[97],target[240],failure[128];int percent;enum AMTransferState state;};
struct AMJob {int port;char directory[160];};
static struct AMTransfer a,b,*queue[AM_QUEUE_LIMIT],*selected_transfer;
static int queue_count,marker,closed,starts,existing;
static unsigned int batch_saved,batch_failed,last_batch_failed;
static struct AMJob job;
static char download_status[128],status[128];
static BPTR Open(const char *path,int mode){assert(!strcmp(path,"RAM:staging/cancel") && mode==MODE_NEWFILE);++marker;return 1;}
static void Close(BPTR fd){assert(fd==1);}
static void am_job_close(struct AMJob *request){assert(request==&job);++closed;job.port=0;}
static int am_exists(const char *path){assert(!strncmp(path,"RAM:",4));return existing;}
static int am_same_target(const char *a,const char *b){return !strcmp(a,b);}
static void am_update_queue_actions(void){}
static void am_sync_panel(void){}
static void am_set_status(const char *text){strcpy(status,text);}
static int am_start(const char *remote,int kind,const char *target){
 ++starts;assert(kind==4);assert(!strcmp(remote+1,queue[0]->package));assert(!strcmp(target,queue[0]->target));
 job.port=1;strcpy(job.directory,"RAM:staging");return 1;
}
''' + lifecycle + r'''
int main(void)
{
 strcpy(a.package,"util/first.lha");strcpy(a.target,"RAM:first.lha");
 strcpy(b.package,"util/second.lha");strcpy(b.target,"RAM:second.lha");
 queue[0]=&a;queue[1]=&b;queue_count=2;
 am_next_download();assert(a.state==AM_ACTIVE&&starts==1);
 selected_transfer=&a;am_cancel_download();
 assert(a.state==AM_CANCELLED&&marker==1&&closed==1&&queue_count==1&&!batch_failed&&!job.port);
 am_next_download();assert(b.state==AM_ACTIVE&&starts==2);
 am_retry_download();assert(queue_count==2&&queue[1]==&a&&a.state==AM_WAITING);
 am_cancel_download();assert(queue_count==1&&a.state==AM_CANCELLED&&job.port&&marker==1);
 existing=1;am_retry_download();assert(queue_count==1&&strstr(status,"Destination exists"));existing=0;
 strcpy(download_status,"Configured curl cannot run");job.port=0;am_pop_download(0);
 assert(b.state==AM_FAILED&&!strcmp(b.failure,download_status)&&batch_failed==1&&!queue_count);
 selected_transfer=&b;am_retry_download();assert(queue[0]==&b&&!b.failure[0]&&b.percent==-1);
 am_next_download();am_pop_download(1);assert(b.state==AM_SAVED&&b.percent==100);
 return 0;
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'queue.c').write_text(queue_test)
 subprocess.run([os.environ.get('CC','cc'),'-std=c89','-Wall','-Wextra',str(p/'queue.c'),'-o',str(p/'queue')],check=True)
 subprocess.run([str(p/'queue')],check=True)
print('AmiNet queue: cancelling active or waiting jobs, starting the next transfer, preserving failure details and retrying the original destination passed.')
