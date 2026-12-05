/* Native Aminet browser; downloads are explicit and never executed. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/alib.h>
#include <proto/icon.h>
#include <proto/wb.h>
#include <workbench/workbench.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nd_plugin_versions.h"
#include "nd_client.h"
#include "nd_download_drawer.h"
#include "nd_system_tools.h"
#include "nd_open_tools.h"
#include "nd_downloader_native.h"
#include <ctype.h>
#include "nd_interaction.h"
#include "nd_download.h"
#include "nd_aminet.h"
#include "nd_aminet_http.h"
#include "nd_aminet_progress.h"
#include "nd_aminet_ui.h"
#define FETCH_GUARD "NovaDock.Aminet.Fetch"
#define FETCH_PROGRESS_FILE "progress"
#define FETCH_CANCEL_FILE "cancel"
#define AM_ARCHIVE_LIST 6
#define FETCH_STACK_SIZE 32768UL
#define AM_BROWSE_GUARD "NovaDock.Aminet.Browse"
#define AM_MIRROR_URL "http://ftp.fau.de/mirrors/aminet/"
#define FETCH_PREFIX "T:NovaDockAminet-"
#define FETCH_DIR_VALID(path) (!strncmp(path,FETCH_PREFIX,sizeof(FETCH_PREFIX)-1)||nd_download_staging_dir(path))
#include "../weather/nd_fetch_worker.h"
#if defined(ND_PLUGIN_RESOURCES)
#include "nd_plugin_resources.h"
#endif
const char nd_version[]=ND_PLUGIN_VER_STRING(AMINET,"Aminet");long __stack=32768;
struct AMJob {struct MsgPort *port;char name[80],directory[160],command[1800],target[240],package[ND_AMINET_PATH];ULONG started,received,total,progress_checked;int transferred,kind;};
struct Library *IconBase=NULL,*WorkbenchBase=NULL;
static struct AMJob job,browse;static struct NDAminetResults results,categories;
static char download_status[128];
static char status[128]="Click to browse Aminet",self_path[240],category[48],query[81],session_drawer[240],package[ND_AMINET_PATH];
enum AMTransferState { AM_WAITING, AM_ACTIVE, AM_SAVED, AM_FAILED, AM_CANCELLED };
struct AMTransfer {
 struct AMTransfer *next;
 char package[ND_AMINET_PATH],target[240],failure[128];
 int percent;
 enum AMTransferState state;
};
static struct AMTransfer *queue[AM_QUEUE_LIMIT],*history,*history_tail;
static int history_count,history_top;
static struct AMTransfer *selected_transfer;
static int queue_count,sort_column=-1,sort_descending;
static unsigned int batch_saved,batch_failed,last_batch_failed;
static ULONG transfer_serial;
static int view,listing,page=1; /* view: packages, root, categories */
static int am_exists(const char *path){BPTR lock=Lock((STRPTR)path,ACCESS_READ);if(!lock)return 0;UnLock(lock);return 1;}
static void am_job_close(struct AMJob *request)
{
 if(request->port)fetch_close_port(request->port);
 if(!request->transferred&&request->directory[0])fetch_clean(request->directory);
 memset(request,0,sizeof(*request));
}
static int am_worker_busy(const char *guard)
{
 int busy;
 Forbid();busy=FindPort((STRPTR)guard)!=NULL;Permit();
 return busy;
}
static void am_set_status(const char *text){strncpy(status,text,127);status[127]=0;am_status(status);}
static void am_set_job_status(struct AMJob *request,const char *text)
{
 if(request==&job){
  strncpy(download_status,text,sizeof(download_status)-1);
  download_status[sizeof(download_status)-1]=0;
  if(browse.port)return;
 }
 am_set_status(text);
}
static void am_show_active_download(const char *target)
{
 char text[128];
 sprintf(text,"Downloading %.113s",FilePart((STRPTR)target));
 am_status(text);
}
static const char *am_readme_package(void)
{
 return selected_transfer ? selected_transfer->package:package;
}
static int am_start(const char *remote,int kind,const char *target)
{
 BPTR lock,input,output;char parent[240],part[200],quoted_self[500],quoted_remote[840],quoted_part[420],command[680];LONG rc;int serial;
 struct AMJob *request=target ? &job:&browse;
 if(request->port){am_set_job_status(request,"A transfer is already running.");return 0;}
 if(!target && am_worker_busy(AM_BROWSE_GUARD)){am_set_job_status(request,"Previous transfer is finishing; try again shortly.");return 0;}
 memset(request,0,sizeof(*request));request->started=weather_ticks();request->kind=kind;
 if(kind==3)strcpy(request->package,am_readme_package());
 if(kind==AM_ARCHIVE_LIST){strncpy(request->package,FilePart((STRPTR)remote),sizeof(request->package)-1);}
 if(target){strncpy(request->target,target,239);request->target[239]=0;if(am_exists(target)){am_set_job_status(request,"Destination exists; choose another filename.");return 0;}strcpy(parent,target);*FilePart(parent)=0;}
 else strcpy(parent,"T:");
 if(strlen(parent)>=sizeof(request->directory))goto failed;
 for(serial=0;serial<20;++serial){strcpy(request->directory,parent);sprintf(part, target ? "NovaDockDownload-%08lx-%08lx-%d":"NovaDockAminet-%08lx-%08lx-%d",(ULONG)FindTask(NULL),request->started,serial);if(!AddPart(request->directory,part,sizeof(request->directory)))goto failed;lock=CreateDir(request->directory);if(lock){UnLock(lock);break;}}
 if(serial==20){request->directory[0]=0;goto failed;}sprintf(part,"%s/response",request->directory);
 if(!nd_quote_path(quoted_self,sizeof(quoted_self),self_path)||!nd_quote_path(quoted_remote,sizeof(quoted_remote),remote)||!nd_quote_path(quoted_part,sizeof(quoted_part),part))goto failed;
 if(kind==AM_ARCHIVE_LIST)
  sprintf(request->command,"%s LISTARCHIVE %s %s",quoted_self,quoted_remote,quoted_part);
 else sprintf(request->command,"%s FETCH %s %s %d",quoted_self,quoted_remote,quoted_part,target ? 1:0);
 request->port=CreateMsgPort();if(!request->port)goto failed;sprintf(request->name,"NovaDock.Aminet.%c.%08lx.%08lx",target ? 'D':'B',(ULONG)FindTask(NULL),++transfer_serial);request->port->mp_Node.ln_Name=request->name;Forbid();AddPort(request->port);Permit();
 sprintf(command,"%s %s %s",quoted_self,target ? "WORK":"BROWSE",request->name);input=Open("NIL:",MODE_OLDFILE);output=Open("NIL:",MODE_NEWFILE);
 if(!input||!output){if(input)Close(input);if(output)Close(output);goto failed;}
 rc=SystemTags(command,SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,NP_StackSize,32768UL,TAG_DONE);
 if(rc==-1){Close(input);Close(output);goto failed;}if(target){
  if(!browse.port)am_show_active_download(target);
 }else am_set_status(kind==AM_ARCHIVE_LIST ? "Reading archive contents...":"Loading Aminet...");
 return 1;
failed:am_job_close(request);am_set_job_status(request,"Could not start transfer; check destination/free space.");return 0;
}
static void am_parent_drawer(const char *target,char *drawer)
{
 char *end;
 strcpy(drawer,target);end=FilePart(drawer);*end=0;
 if(end>drawer&&end[-1]=='/')end[-1]=0;
}
static const char *am_transfer_status(const struct AMTransfer *entry)
{
 switch(entry->state){
 case AM_ACTIVE:return "Downloading";
 case AM_SAVED:return "Saved";
 case AM_FAILED:return "Failed";
 case AM_CANCELLED:return "Cancelled";
 default:return "Queued";
 }
}
static void am_queue_path(struct RastPort *rp,int x,int y,int width,const char *path)
{
 char shortened[256];int available=width/8,prefix;
 if((int)strlen(path)<=available||available<=6){am_panel_line(rp,x,y,width,path);return;}
 prefix=(available-3)/2;
 sprintf(shortened,"%.*s...%s",prefix,path,path+strlen(path)-(available-3-prefix));
 am_panel_line(rp,x,y,width,shortened);
}
static void am_draw_queue(void)
{
 struct RastPort *rp;struct DrawInfo *di;struct AMTransfer *entry;
 int i,y,top,bottom,progress_x,name_width,fill,bar_width,bar_end,icons_x,scroll_x;
 UWORD bg=0,fg=1,accent=1,highlight=1,highlight_text=0,row_bg,row_fg;
 char label[8];
 if(!ui||!ui->window)return;
 rp=ui->window->RPort;SetFont(rp,ui->font);SetDrMd(rp,JAM1);
 di=GetScreenDrawInfo(ui->screen);
 if(di){
  bg=di->dri_Pens[BACKGROUNDPEN];fg=di->dri_Pens[TEXTPEN];accent=di->dri_Pens[FILLPEN];
  highlight=di->dri_Pens[FILLPEN];highlight_text=di->dri_Pens[FILLTEXTPEN];
  FreeScreenDrawInfo(ui->screen,di);
 }
 y=ui->queue_top;
 icons_x=ui->width-AM_QUEUE_ICON_RIGHT;scroll_x=ui->width-AM_QUEUE_SCROLL_RIGHT;
 bar_end=icons_x-52;
 progress_x=10+5*(bar_end-10)/9;
 bar_width=bar_end-progress_x;name_width=progress_x-22;
 SetAPen(rp,bg);RectFill(rp,9,y+1,icons_x-1,ui->height-20);
 SetAPen(rp,fg);Move(rp,9,y);Draw(rp,ui->width-10,y);
 entry=history;
 for(i=0;i<history_top&&entry;++i)entry=entry->next;
 for(i=0,y+=AM_QUEUE_ROW_TOP+10;i<ui->queue_rows;++i,y+=AM_QUEUE_ROW_HEIGHT){
  top=y-10;bottom=top+AM_QUEUE_ROW_HEIGHT-1;
  row_bg=entry&&entry==selected_transfer ? highlight:bg;
  row_fg=entry&&entry==selected_transfer ? highlight_text:fg;
  SetAPen(rp,row_bg);
  if(entry==selected_transfer&&entry)RectFill(rp,9,top,icons_x-1,bottom);
  if(!ui->actions_attached[i])RectFill(rp,icons_x,top,scroll_x-1,bottom);
  else{
   RectFill(rp,icons_x,top,scroll_x-1,top);
   RectFill(rp,icons_x,top+AM_QUEUE_ICON_HEIGHT+1,scroll_x-1,bottom);
   RectFill(rp,icons_x+AM_QUEUE_ICON_WIDTH,top+1,icons_x+AM_QUEUE_ICON_PITCH-1,bottom-1);
   RectFill(rp,icons_x+AM_QUEUE_ICON_PITCH+AM_QUEUE_ICON_WIDTH,top+1,scroll_x-1,bottom-1);
  }
  if(!entry)continue;
  SetAPen(rp,row_fg);
  am_queue_path(rp,10,y,name_width,FilePart(entry->package));
  if(entry->state==AM_SAVED||entry->state==AM_ACTIVE){
   SetAPen(rp,fg);RectFill(rp,progress_x,y-6,bar_end-1,y+1);
   SetAPen(rp,bg);RectFill(rp,progress_x+1,y-5,bar_end-2,y);
   fill=entry->percent>=0 ? (bar_width-2)*entry->percent/100:0;
   if(fill){SetAPen(rp,accent);RectFill(rp,progress_x+1,y-5,progress_x+fill,y);}
   SetAPen(rp,row_fg);
   if(entry->percent>=0)sprintf(label,"%d%%",entry->percent);else strcpy(label,"...");
   am_panel_line(rp,bar_end+3,y,40,label);
  }else am_panel_line(rp,progress_x,y,90,am_transfer_status(entry));
  entry=entry->next;
 }
 if(!history){
  SetAPen(rp,fg);
  am_panel_line(rp,10,ui->queue_top+AM_QUEUE_ROW_TOP+10,progress_x-15,"No downloads");
 }
}
static void am_update_queue_actions(void)
{
 struct AMTransfer *entry=history;
 int i,j,visible;
 struct Gadget *g;
 if(!ui)return;
 for(i=0;i<history_top&&entry;++i)entry=entry->next;
 for(i=0;i<ui->queue_rows;++i){
  visible=entry&&entry->state==AM_SAVED&&WorkbenchBase;
  if(visible!=ui->actions_attached[i]){
   for(j=0;j<2;++j){
    g=&ui->queue_actions[2*i+j];
    if(visible){
     g->NextGadget=NULL;
     AddGList(ui->window,g,-1,1,NULL);
     RefreshGList(g,ui->window,NULL,1);
    }else RemoveGList(ui->window,g,1);
   }
   ui->actions_attached[i]=visible;
  }
  if(entry)entry=entry->next;
 }
}
static void am_queue_scroll(void)
{
 if(!ui)return;
 GT_SetGadgetAttrs(ui->queue_scroll,ui->window,NULL,
  GTSC_Total,(ULONG)(history_count>ui->queue_rows ? history_count:ui->queue_rows),
  GTSC_Visible,(ULONG)ui->queue_rows,GTSC_Top,(ULONG)history_top,
  GA_Disabled,history_count<=ui->queue_rows,TAG_DONE);
 am_update_queue_actions();am_draw_queue();
}
static void am_sync_panel(void)
{
 int i;
 if(!ui)return;
 ui->filename[0]=ui->summary[0]=ui->source[0]=ui->destination[0]=ui->transfer_state[0]=0;
 if(selected_transfer){
  sprintf(ui->source,AM_MIRROR_URL "%s",selected_transfer->package);
  strcpy(ui->destination,selected_transfer->target);
  strcpy(ui->filename,FilePart(selected_transfer->package));
  if(selected_transfer->percent>=0&&(selected_transfer->state==AM_ACTIVE||selected_transfer->state==AM_SAVED))
   sprintf(ui->transfer_state,"%s (%d%%)",am_transfer_status(selected_transfer),selected_transfer->percent);
  else strcpy(ui->transfer_state,am_transfer_status(selected_transfer));
 }
 if(selected_transfer && selected_transfer->state==AM_FAILED)
  strcpy(ui->summary,selected_transfer->failure);
 GT_SetGadgetAttrs(ui->retry,ui->window,NULL,GA_Disabled,
  !selected_transfer || (selected_transfer->state!=AM_FAILED && selected_transfer->state!=AM_CANCELLED),TAG_DONE);
 GT_SetGadgetAttrs(ui->cancel,ui->window,NULL,GA_Disabled,
  !selected_transfer || (selected_transfer->state!=AM_WAITING && selected_transfer->state!=AM_ACTIVE),TAG_DONE);
 GT_SetGadgetAttrs(ui->readme,ui->window,NULL,GA_Disabled,!am_readme_package()[0],TAG_DONE);
 for(i=0;!selected_transfer&&package[0]&&i<results.count;++i){
  if(strcmp(package,results.rows[i].path))continue;
  strcpy(ui->filename,FilePart(package));
  strcpy(ui->summary,results.rows[i].title);
  break;
 }
 am_panel();am_draw_queue();
}
static void am_packages(void)
{
 int i,name_chars,date_chars;char row[160];const struct NDAminetPackage *entry;
 view=0;selected_transfer=NULL;if(!ui)return;
 am_clear();date_chars=ui->width<430 ? 8:10;name_chars=(ui->list_width-22)/8-7-date_chars;
 for(i=0;i<results.count;++i){
  entry=&results.rows[i];
  sprintf(row,"%-*.*s %5.5s %-*.*s",name_chars,name_chars,FilePart(entry->path),
          entry->size[0] ? entry->size:"-",date_chars,date_chars,
          entry->date[0] ? entry->date+(10-date_chars):"-");
  am_row(row);
  if(!strcmp(package,entry->path))ui->selected=i;
 }
 am_attach();
 if(ui->selected>=0)GT_SetGadgetAttrs(ui->list,ui->window,NULL,GTLV_Selected,ui->selected,GTLV_MakeVisible,(ULONG)ui->selected,TAG_DONE);
 am_sync_panel();
}
static void am_pop_download(int saved)
{
 if(!queue_count)return;
 queue[0]->state=saved ? AM_SAVED:AM_FAILED;
 if(saved){queue[0]->percent=100;++batch_saved;}
 else{strcpy(queue[0]->failure,download_status);++batch_failed;}
 --queue_count;
 memmove(queue,queue+1,queue_count*sizeof(queue[0]));
 am_update_queue_actions();am_sync_panel();
}
static void am_next_download(void)
{
 char remote[ND_AMINET_PATH+1];
 if(job.port||!queue_count)return;
 sprintf(remote,"/%s",queue[0]->package);
 if(am_start(remote,4,queue[0]->target)){queue[0]->state=AM_ACTIVE;am_sync_panel();}
 else am_pop_download(0);
}
static int am_same_target(const char *a,const char *b)
{
 while(tolower((unsigned char)*a)==tolower((unsigned char)*b)){
  if(!*a)return 1;
  ++a;++b;
 }
 return 0;
}
static void am_retry_download(void)
{
 struct AMTransfer *entry=selected_transfer;
 int i;
 if(!entry || (entry->state!=AM_FAILED && entry->state!=AM_CANCELLED))return;
 if(queue_count==AM_QUEUE_LIMIT){am_set_status("Download queue is full.");return;}
 for(i=0;i<queue_count;++i)
  if(am_same_target(entry->target,queue[i]->target)){am_set_status("That destination is already queued.");return;}
 if(am_exists(entry->target)){am_set_status("Destination exists; move it before retrying.");return;}
 if(!queue_count)last_batch_failed=0;
 entry->state=AM_WAITING;entry->percent=-1;entry->failure[0]=0;
 queue[queue_count++]=entry;
 am_set_status("Download queued again.");am_sync_panel();
}

static void am_cancel_download(void)
{
 struct AMTransfer *entry=selected_transfer;
 int index;
 if(!entry)return;
 for(index=0;index<queue_count && queue[index]!=entry;++index){}
 if(index==queue_count)return;
 if(index==0 && job.port){
  char marker[200];BPTR file;
  sprintf(marker,"%s/" FETCH_CANCEL_FILE,job.directory);
  file=Open(marker,MODE_NEWFILE);if(file)Close(file);
  am_job_close(&job);
 }
 --queue_count;
 memmove(queue+index,queue+index+1,(queue_count-index)*sizeof(queue[0]));
 entry->state=AM_CANCELLED;entry->percent=-1;
 am_set_status("Download cancelled.");am_update_queue_actions();am_sync_panel();
}

static void am_download_location(char *drawer)
{
 if(session_drawer[0])strcpy(drawer,session_drawer);
 else nd_download_drawer(drawer);
}
static void am_choose_location(void)
{
 char drawer[240];
 am_download_location(drawer);
 if(am_pick_drawer(drawer,session_drawer,sizeof(session_drawer))){
  char text[128];
  sprintf(text,"Download directory: %.104s",session_drawer);
  am_set_status(text);
 }
}
static void am_enqueue(void)
{
 char target[240],drawer[240];struct AMTransfer *entry;int i;
 if(!package[0]){am_set_status("Select a package first.");return;}
 if(queue_count==AM_QUEUE_LIMIT){am_set_status("Download queue is full.");return;}
 am_download_location(drawer);
 strcpy(target,drawer);
 if(!AddPart(target,FilePart(package),sizeof(target))){am_set_status("Download path is too long.");return;}
 for(i=0;i<queue_count;++i)
  if(am_same_target(target,queue[i]->target)){am_set_status("That destination is already queued.");return;}
 if(am_exists(target)){am_set_status("Destination exists; choose a different download directory.");return;}
 entry=AllocVec(sizeof(*entry),MEMF_PUBLIC|MEMF_CLEAR);
 if(!entry){am_set_status("Not enough memory to queue this download.");return;}
 strcpy(entry->package,package);strcpy(entry->target,target);
 if(!queue_count)last_batch_failed=0;
 entry->percent=-1;queue[queue_count++]=entry;
 if(history_tail)history_tail->next=entry;else history=entry;
 history_tail=entry;++history_count;
 if(history_count>ui->queue_rows)history_top=history_count-ui->queue_rows;
 am_queue_scroll();
}
static void am_roots(void)
{
 static const char *titles[]={"Business","Communication","Demos","Development","Disk tools","Documentation","Drivers","Games","Graphics","Information","Magazines","Miscellaneous","Modules","Music","Pictures","Text","Utilities"};
 static const char *roots[]={"biz","comm","demo","dev","disk","docs","driver","game","gfx","info","mags","misc","mods","mus","pix","text","util"};int i;
 if(!ui)return;package[0]=0;selected_transfer=NULL;am_clear();memset(&categories,0,sizeof(categories));for(i=0;i<17;++i){strcpy(categories.rows[i].path,roots[i]);am_row(titles[i]);}categories.count=17;am_attach();view=1;am_sync_panel();am_set_status("Select a category.");
}
static int am_listing(void)
{
 char remote[400],encoded[241];if(listing==0)strcpy(remote,"/recent");else if(listing==1)sprintf(remote,"/%s?page=%d",category,page);
 else{if(!nd_aminet_encode_query(query,encoded,sizeof(encoded))){am_set_status("Enter 2-80 search characters.");return 0;}sprintf(remote,"/search?query=%s&page=%d",encoded,page);}
 return am_start(remote,1,NULL);
}
static void am_readme(void)
{
 const char *selected=am_readme_package();
 char remote[120];
 if(!selected[0]){am_set_status("Select a package first.");return;}
 if(nd_aminet_readme_path(selected,remote,sizeof(remote)))am_start(remote,3,NULL);
}
static void am_response(const char *path,const struct AMJob *request)
{
 FILE *f;int ok=0,i,kind=request->kind;char row[200];struct NDAminetResults *next=NULL;
 f=fopen(path,"rb");if(!f){am_set_status("Cannot read downloaded metadata.");return;}
 if(kind==1 || kind==5){next=AllocVec(sizeof(*next),MEMF_PUBLIC|MEMF_CLEAR);if(!next){fclose(f);am_set_status("Not enough memory to load this page.");return;}}
 if(kind==1){ok=nd_aminet_search(f,listing==0 ? (page-1)*50:0,next);if(ok){results=*next;package[0]=0;if(sort_column>=0)nd_aminet_sort(&results,sort_column,sort_descending);am_packages();sprintf(row,"Page %d: %d packages. Select a package to see its summary.",page,results.count);am_set_status(row);}}
 else if(kind==5){ok=nd_aminet_categories(f,category,next);if(ok)categories=*next;if(ok&&ui){am_clear();for(i=0;i<categories.count;++i)am_row(categories.rows[i].path);am_attach();view=2;package[0]=0;am_sync_panel();am_set_status("Select a subcategory.");}}

 else if(kind==3){
  ok=1;
  if(ui)am_set_status(am_open_text(f,"Readme",FilePart(request->package)) ? "Readme opened.":"Could not open the Readme window.");
 }
 else if(kind==AM_ARCHIVE_LIST){
  ok=1;
  if(ui)am_set_status(am_open_text(f,"Archive",request->package) ? "Archive contents opened.":"Could not open the archive contents window.");
 }

 if(next)FreeVec(next);fclose(f);if(!ok)am_set_status("Cannot read Aminet response; try another category or search.");
}
static void am_save_workbench_icon(const char *path)
{
 struct DiskObject *icon;
 char icon_path[246];
 if(!IconBase)return;
 sprintf(icon_path,"%s.info",path);
 if(am_exists(icon_path))return;
 icon=GetDiskObjectNew((STRPTR)path);
 if(icon){PutDiskObject((STRPTR)path,icon);FreeDiskObject(icon);}
}
static void am_job_events(struct AMJob *request)
{
 struct FetchMessage *m;char path[200],error[128];FILE *f;int kind;unsigned long bytes=0;
 if(!request->port)return;
 while((m=(struct FetchMessage *)GetMsg(request->port))!=NULL){
  if(m->magic!=FETCH_MAGIC||m->msg.mn_Length!=sizeof(*m)){if(m->msg.mn_ReplyPort)ReplyMsg((struct Message *)m);continue;}
  if(m->kind==1){if(request->transferred)m->kind=-1;else{strcpy(m->command,request->command);strcpy(m->directory,request->directory);request->transferred=1;}ReplyMsg((struct Message *)m);}
  else if(m->kind==2){kind=request->kind;sprintf(path,"%s/response",m->directory);
   f=fopen(path,"rb");if(f){if(!fseek(f,0,SEEK_END)){long length=ftell(f);if(length>0)bytes=(unsigned long)length;}fclose(f);}
   if(m->result){sprintf(path,"%s/fetch.log",m->directory);f=fopen(path,"rb");error[0]=0;if(f){if(!fgets(error,sizeof(error),f))error[0]=0;fclose(f);}error[strcspn(error,"\r\n")]=0;am_set_job_status(request,error[0] ? error:"Aminet transfer failed; check the network.");}
   else if(kind==4){if(am_exists(request->target))am_set_job_status(request,"Not saved: destination already exists.");else if(Rename(path,request->target)){am_save_workbench_icon(request->target);sprintf(error,"Saved: %.110s",request->target);am_set_job_status(request,error);}else am_set_job_status(request,"Cannot save completed download; check free space.");}
   else am_response(path,request);
   nd_client_activity(NULL,ND_PLUGIN_OP_NETWORK,(m->result || (kind==4 && strncmp(download_status,"Saved:",6))) ? 3:2,kind,(LONG)bytes);
   fetch_clean(m->directory);FreeVec(m);am_job_close(request);break;
  }
 }
 if(request->port&&(ULONG)(weather_ticks()-request->started)>(request->kind==4 ? 330UL:45UL)*50UL){am_set_job_status(request,"Transfer timed out; retry after the background transfer ends.");am_job_close(request);}
}
static long am_archive_size(const char *log);

/* Native transfers publish byte counts. External tools expose the expected
 * size in their response headers and the received bytes in the staged file. */
static int am_external_progress(unsigned long *received,unsigned long *total)
{
 char path[200];long length;
 BPTR lock;
 struct FileInfoBlock *info;
 *received=0;
 *total=job.total;
 if(!*total){
  sprintf(path,"%s/response.headers",job.directory);
  length=am_archive_size(path);
  if(length>0)*total=(unsigned long)length;
 }
 /* MODE_NEWFILE can lock the response against readers. The staging
  * drawer has only a few entries and can still expose its current size. */
 lock=Lock(job.directory,ACCESS_READ);if(!lock)return *total!=0;
 info=AllocDosObject(DOS_FIB,NULL);
 if(info){
  if(Examine(lock,info))while(ExNext(lock,info)){
   if(strcmp(info->fib_FileName,"response"))continue;
   if(info->fib_Size>0 && (unsigned long)info->fib_Size<=ND_AMINET_DOWNLOAD_LIMIT)
    *received=(unsigned long)info->fib_Size;
   break;
  }
  FreeDosObject(DOS_FIB,info);
 }
 UnLock(lock);
 if(*total && *received>*total)*received=*total;
 return *received!=0 || *total!=0;
}

static void am_progress(void)
{
 FILE *file;unsigned long received=0,total=0;char path[200];
 ULONG now;int sampled=0;
 if(!job.port||job.kind!=4||!job.transferred)return;
 now=weather_ticks();
 if((ULONG)(now-job.progress_checked)<12UL)return;
 job.progress_checked=now;
 sprintf(path,"%s/progress",job.directory);file=fopen(path,"r");
 if(file){sampled=nd_aminet_progress_read(file,&received,&total);fclose(file);}
 if(!sampled)sampled=am_external_progress(&received,&total);
 /* Some filesystems expose the live file size only at close. Retain the
  * last valid count and keep animating until a measurable transfer arrives. */
 if(!sampled || received<job.received)received=job.received;
 if(!total)total=job.total;
 if(received==job.received && total==job.total && total && received)return;
 job.received=received;job.total=total;

}
static char progress_path[200],cancel_path[200];
static int am_report_progress(unsigned long received,unsigned long total)
{
 static ULONG previous_tick,previous_done,previous_total,cancel_check;static int reported,cancel_checked;
 ULONG now=weather_ticks();BPTR file;char text[64];LONG count;
 if(cancel_path[0] && (!cancel_checked || (ULONG)(now-cancel_check)>=5UL)){
  if(am_exists(cancel_path))return 0;
  cancel_check=now;cancel_checked=1;
 }
 if(!progress_path[0])return 1;
 if(reported&&received==previous_done&&total==previous_total)return 1;
 if(reported&&total==previous_total&&received!=total&&(ULONG)(now-previous_tick)<25UL)return 1;
 count=sprintf(text,"%lu %lu\n",received,total);file=Open(progress_path,MODE_NEWFILE);
 if(file){if(Write(file,text,count)==count){previous_tick=now;previous_done=received;previous_total=total;reported=1;}Close(file);}
 return 1;
}
/* External tools send the final response headers to a private log. Apply
 * the same size and archive checks before the parent commits the staged file. */
static long am_archive_size(const char *log)
{
 FILE *f=fopen(log,"r");char line[256];long length=-1;int status=0;
 if(!f)return -1;
 while(fgets(line,sizeof(line),f)){
  char *p=line;unsigned int i;
  while(*p==' ' || *p=='\t' || *p=='<')++p;
  for(i=0;p[i];++i)p[i]=(char)tolower((unsigned char)p[i]);
  if(!strncmp(p,"http/",5)){status=0;sscanf(p,"http/%*s %d",&status);length=-1;}
  else if(!strncmp(p,"content-length:",15)){
   unsigned long n;char *end;
   p+=15;n=strtoul(p,&end,10);
   while(*end==' ' || *end=='\t' || *end=='\r' || *end=='\n')++end;
   length=end!=p && !*end && n && n<=ND_AMINET_DOWNLOAD_LIMIT ? (long)n:-1;
  }
 }
 fclose(f);return status==200 ? length:-1;
}
static int am_fetch_selected(const char *remote,const char *target,char *error)
{
 char program[180],tool[370],url[432],qurl[880],qtarget[420],command[1800],log[240];
 unsigned char prefix[32];
 BPTR in,out;
 FILE *f;
 int engine,valid=0;
 LONG result=-1;
 long expected;
 if(!nd_downloader_resolve(program,sizeof(program),&engine)){
  LONG length=GetVar(ND_DEPENDENCY_PROGRAM_VAR,program,sizeof(program),GVF_GLOBAL_ONLY);
  if(length<=0)return -1;
  sprintf(error,"Cannot open downloader %.75s. Choose Tools to change it.",program);return 0;
 }
 strcpy(error,"Invalid package path or download destination.");
 if(remote[0]!='/' || !nd_aminet_path_valid(remote+1) || strlen(remote)>384 ||
    strlen(target)+12>=sizeof(log))return 0;
 sprintf(url,AM_MIRROR_URL "%s",remote+1);
 sprintf(log,"%s.headers",target);
 if(!nd_quote_path(tool,sizeof(tool),program) || !nd_quote_path(qurl,sizeof(qurl),url) ||
    !nd_quote_path(qtarget,sizeof(qtarget),target))return 0;
 if(engine==ND_DOWN_WGET)
  sprintf(command,"%s --server-response --timeout=30 --tries=1 --max-redirect=0 --output-document %s -- %s",tool,qtarget,qurl);
 else if(engine==ND_DOWN_BEBBOGET)
  sprintf(command,"%s -S -q -T 120 --redir 1 -o %s %s",tool,qtarget,qurl);
 else
  sprintf(command,"%s --disable --fail --silent --show-error --proto =http --connect-timeout 30 --max-time 300 --max-filesize %lu --dump-header - --output %s -- %s",tool,ND_AMINET_DOWNLOAD_LIMIT,qtarget,qurl);
 /* The private log is newly created here. A shared write lock allows
  * the browser to read Content-Length before the external process exits. */
 in=Open("NIL:",MODE_OLDFILE);out=Open(log,MODE_READWRITE);
 if(in && out)result=SystemTags(command,SYS_Input,in,SYS_Output,out,NP_Error,out,NP_CloseError,FALSE,NP_StackSize,32768UL,TAG_DONE);
 if(in)Close(in);if(out)Close(out);
 expected=am_archive_size(log);DeleteFile(log);
 if(!result && expected>0 && (f=fopen(target,"rb"))!=NULL){
  if(!fseek(f,0,SEEK_END) && ftell(f)==expected && !fseek(f,0,SEEK_SET)){
   unsigned int n=(unsigned int)fread(prefix,1,sizeof(prefix),f);
   valid=nd_aminet_archive_header(remote,prefix,n);
  }
  fclose(f);
 }
 if(!valid){
  DeleteFile((STRPTR)target);
  if(result)sprintf(error,"Downloader %.75s failed. Check Tools and your connection.",FilePart(program));
  else strcpy(error,"Aminet returned an incomplete or invalid archive.");
 }
 return valid;
}
static struct AMTransfer *am_queue_entry(int visible_row)
{
 struct AMTransfer *entry=history;
 int row=history_top+visible_row;
 while(entry&&row--)entry=entry->next;
 return entry;
}
/* Keep formats outside the bundled archive tools with Workbench. */
static int am_archive_type(const char *path)
{
 const char *ext=strrchr(FilePart((STRPTR)path),'.');
 if(!ext)return 0;
 if(am_same_target(ext,".zip"))return 1;
 return am_same_target(ext,".lha")||am_same_target(ext,".lzh") ? 2:0;
}
/* Invoked in the worker. Only list archive members; keep stdin closed
 * to prompts and report failures through the existing worker log. */
static int am_list_archive(const char *path,const char *destination)
{
 int type=am_archive_type(path);
 char custom[96],qtool[196],qpath[484],command[690];
 const char *tool;
 BPTR input,output;
 LONG rc;
 if(!type)return 20;
 tool=nd_archive_tool_path(type==1 ? ND_DEP_UNZIP:ND_DEP_LHA,custom);
 if(!tool){
  puts(type==1 ? "Set UnZip in Preferences > Tools to open ZIP files.":"Set LhA in Preferences > Tools to open LhA files.");
  return 20;
 }
 if(!nd_quote_path(qtool,sizeof(qtool),tool)||!nd_quote_path(qpath,sizeof(qpath),path)){
  puts("The archive path could not be opened.");return 20;
 }
 sprintf(command,type==1 ? "%s -l %s":"%s l %s",qtool,qpath);
 input=Open("NIL:",MODE_OLDFILE);output=Open((STRPTR)destination,MODE_NEWFILE);
 rc=input&&output ? SystemTags(command,SYS_Input,input,SYS_Output,output,
                               NP_Error,output,NP_CloseError,FALSE,NP_StackSize,32768UL,TAG_DONE):-1;
 if(input)Close(input);
 if(output)Close(output);
 if(rc!=0&&!(type==1&&rc==1)){printf("%.75s could not list this archive. Check Tools.\n",FilePart((STRPTR)tool));return 20;}
 return 0;
}
static int am_has_file_viewer(const char *path)
{
 struct DiskObject *icon;
 int has_viewer;
 if(!IconBase)return 0;
 icon=GetDiskObjectNew((STRPTR)path);
 if(!icon)return 0;
 has_viewer=icon->do_DefaultTool&&icon->do_DefaultTool[0];
 FreeDiskObject(icon);
 return has_viewer;
}
static void am_open_saved(const struct AMTransfer *entry,int drawer)
{
 char path[240],text[128];
 if(!entry||entry->state!=AM_SAVED)return;
 if(drawer)am_parent_drawer(entry->target,path);
 else strcpy(path,entry->target);
 if(!am_exists(path)){am_set_status("The saved file or drawer is no longer available.");return;}
 if(!drawer&&am_archive_type(path)){
  if(WorkbenchBase&&am_has_file_viewer(path)&&OpenWorkbenchObjectA(path,NULL)){
   sprintf(text,"Opened file: %.114s",path);am_set_status(text);
  }else am_start(path,AM_ARCHIVE_LIST,NULL);
  return;
 }
 if(WorkbenchBase&&OpenWorkbenchObjectA(path,NULL)){
  sprintf(text,drawer ? "Opened drawer: %.112s":"Opened file: %.114s",path);
  am_set_status(text);
 }else am_set_status(drawer ? "Could not open the download drawer.":"Could not open the file in Workbench.");
}
static void am_action(int action)
{
 int selected;char remote[400];
 if(action==33){am_close();return;}if(!ui)return;
 if(action==32){am_choose_location();return;}
 if(action==34){am_enqueue();return;}
 if(action==35){am_retry_download();return;}
 if(action==36){am_cancel_download();return;}
 if(action==37){if(!nd_open_tools_preferences())am_set_status("Could not open NovaDock Tools Preferences.");return;}
 if(action==50){
  ULONG top=0;
  if(GT_GetGadgetAttrs(ui->queue_scroll,ui->window,NULL,GTSC_Top,(ULONG)&top,TAG_DONE)){
   history_top=(int)top;am_update_queue_actions();am_draw_queue();
  }
  return;
 }
 if(action>=70&&action<70+ui->queue_rows){am_open_saved(am_queue_entry(action-70),1);return;}
 if(action>=80&&action<80+ui->queue_rows){am_open_saved(am_queue_entry(action-80),0);return;}
 if(action>=60&&action<60+ui->queue_rows){
  struct AMTransfer *entry=am_queue_entry(action-60);
  if(entry){
   selected_transfer=entry;am_sync_panel();
  }
  return;
 }
 if(action==10){
  selected=ui->selected;selected_transfer=NULL;
  if(view==0&&selected>=0&&selected<results.count){
   strcpy(package,results.rows[selected].path);am_sync_panel();
  }else if((view==1||view==2)&&selected>=0&&selected<categories.count&&!browse.port&&!am_worker_busy(AM_BROWSE_GUARD)){
   strcpy(category,categories.rows[selected].path);page=1;
   if(strchr(category,'/')){listing=1;am_listing();}
   else{sprintf(remote,"/tree?path=%s",category);am_start(remote,5,NULL);}
  }
  return;
 }
 if(action>=40&&action<=42){
  if(view!=0)return;
  sort_descending=sort_column==action-40 ? !sort_descending:action!=40;
  sort_column=action-40;
  nd_aminet_sort(&results,sort_column,sort_descending);am_packages();return;
 }
 if(!action)return;
 if(browse.port||am_worker_busy(AM_BROWSE_GUARD)){
  am_set_status("Aminet is still loading this page.");return;
 }
 if(action==4){am_roots();return;}
 if(action==3){listing=0;page=1;am_listing();}
 else if(action==2){strncpy(query,((struct StringInfo *)ui->query->SpecialInfo)->Buffer,80);query[80]=0;listing=2;page=1;am_listing();}
 else if(action==20||action==21){if(view!=0){am_set_status("Choose Recent or search for packages.");return;}if(action==20){if(page==1)return;--page;}else{if(results.count<50||page>=1000)return;++page;}am_listing();}
 else if(action==31)am_readme();

}
int main(int argc,char **argv)
{
 struct NDClient client;unsigned int event,elapsed=0;char value[32],badge[8],error[128];BPTR lock;int result=20;
 if(argc==5&&!strcmp(argv[1],"FETCH")){int download=!strcmp(argv[4],"1"),external=-1;
  if(download&&strlen(argv[3])+10<sizeof(progress_path)){
   strcpy(progress_path,argv[3]);*FilePart(progress_path)=0;strcpy(cancel_path,progress_path);
   AddPart(progress_path,FETCH_PROGRESS_FILE,sizeof(progress_path));
   AddPart(cancel_path,FETCH_CANCEL_FILE,sizeof(cancel_path));
  }
  if(cancel_path[0] && am_exists(cancel_path))return 20;
  if(download)external=am_fetch_selected(argv[2],argv[3],error);
  if(external>=0){if(!external)printf("%s\n",error);return external ? 0:20;}
  if(nd_aminet_fetch(argv[2],argv[3],download ? ND_AMINET_DOWNLOAD_LIMIT:262144UL,download ? 300UL:30UL,download,download ? am_report_progress:NULL,error,sizeof(error)))return 0;
  printf("%s\n",error);return 20;}
 if(argc==4&&!strcmp(argv[1],"LISTARCHIVE"))return am_list_archive(argv[2],argv[3]);
 if(argc==3&&!strcmp(argv[1],"WORK")){
  char guard[96];
  if(strlen(argv[2])+8>=sizeof(guard))return 20;
  sprintf(guard,"%s.Worker",argv[2]);
  return fetch_worker_guarded(argv[2],guard);
 }
 if(argc==3&&!strcmp(argv[1],"BROWSE"))return fetch_worker_guarded(argv[2],AM_BROWSE_GUARD);
 if(argc<2)return 20;((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 lock=GetProgramDir();if(!lock||!NameFromLock(lock,self_path,sizeof(self_path))||!AddPart(self_path,"Aminet",sizeof(self_path)))return 20;
 IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",39);GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",39);GadToolsBase=OpenLibrary("gadtools.library",39);AslBase=OpenLibrary("asl.library",39);
 IconBase=OpenLibrary("icon.library",39);WorkbenchBase=OpenLibrary("workbench.library",44);
 if(!IntuitionBase||!GfxBase||!GadToolsBase||!AslBase||!nd_client_init(&client,argv[1]))goto done;
 for(;;){
  int downloading=job.port&&job.kind==4,percent=-1,waiting;
  unsigned int meter=ND_NO_METER;
  event=0;am_job_events(&job);am_job_events(&browse);
  if(downloading&&!job.port){
   am_pop_download(!strncmp(download_status,"Saved:",6));
  }
  am_next_download();am_progress();
  if(!queue_count && (batch_saved || batch_failed)){
   char summary[64];
   last_batch_failed=batch_failed;
   if(batch_failed)sprintf(summary,"%u saved, %u failed",batch_saved,batch_failed);
   else sprintf(summary,"%u download%s complete",batch_saved,batch_saved==1 ? "":"s");
   event|=nd_client_notify(&client,"Aminet download queue",summary,batch_failed ? 2:0);
   batch_saved=batch_failed=0;
  }
  badge[0]=0;
  if(job.port&&job.kind==4){
   percent=nd_aminet_percent(job.received,job.total);
   if(queue[0]->percent!=percent){
    queue[0]->percent=percent;
    if(selected_transfer==queue[0])am_sync_panel();else am_draw_queue();
   }
   meter=percent>=0 ? (unsigned int)percent:0U;
  }
  waiting=queue_count-(job.port&&job.kind==4);
  if(waiting>0)sprintf(badge,"%d",waiting);
  else if(last_batch_failed)strcpy(badge,"!");
  event|=nd_client_set_badge(&client,badge);
  sprintf(value,"%.31s",meter==0&&percent<0 ? "Downloading...":status);
  if(job.port)nd_client_activity(&client,ND_PLUGIN_OP_NETWORK,1,job.kind,(LONG)job.received);
  else if(browse.port)nd_client_activity(&client,ND_PLUGIN_OP_NETWORK,1,browse.kind,0);
  event|=nd_client_update_quiet(&client,"AMINET",value,meter,elapsed,500U);if(event&ND_EVENT_QUIT)break;
  if(event&ND_EVENT_CLICK){int new_window=!ui;if(am_open()){if(new_window){GT_SetGadgetAttrs(ui->query,ui->window,NULL,GTST_String,(ULONG)query,TAG_DONE);am_queue_scroll();if(results.count)am_packages();else if(!browse.port){listing=0;page=1;am_listing();}}if(job.port&&!browse.port)am_show_active_download(job.target);else am_status(status);am_sync_panel();}}
  am_action(am_event());am_readme_events();elapsed=nd_client_wait_signals(&client,job.port||browse.port||queue_count ? 25U:500U,(ui ? 1UL<<ui->window->UserPort->mp_SigBit:0)|(job.port ? 1UL<<job.port->mp_SigBit:0)|(browse.port ? 1UL<<browse.port->mp_SigBit:0)|(readme ? 1UL<<readme->window->UserPort->mp_SigBit:0));
 }am_job_close(&job);am_job_close(&browse);nd_client_close(&client);result=0;
 while(history){struct AMTransfer *entry=history;history=entry->next;FreeVec(entry);}
done:am_close_readme();am_close();if(WorkbenchBase)CloseLibrary(WorkbenchBase);if(IconBase)CloseLibrary(IconBase);if(AslBase)CloseLibrary(AslBase);if(GadToolsBase)CloseLibrary(GadToolsBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);return result;
}
