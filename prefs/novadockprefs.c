#include "nd_aminotis.h"
#include "nd_trace.h"
/* NovaDockPrefs: standalone classic Workbench preferences editor.
 * GadTools/Intuition only, OS 3.0+, baseline 68000. Fits a 640x200 WB.
 * ENV: is the session setting, ENVARC: the permanent setting.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/lists.h>
#include <graphics/text.h>
#include <intuition/intuition.h>
#include <libraries/gadtools.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <dos/var.h>
#include "nd_downloader_native.h"
#include "nd_system_tools.h"
#include "nd_download_drawer.h"
#include "nd_update.h"
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/alib.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/graphics.h>
#define AslBase NDToolsAslBase
#include <libraries/asl.h>
#include <proto/asl.h>
struct Library *AslBase;
#include <libraries/commodities.h>
#include <proto/commodities.h>
#include <stdio.h>
#include <string.h>
#include "nd_version.h"
#include "nd_config.h"
#include "nd_layout.h"
#include "nd_control_client.h"
#include "nd_protocol.h"
#include "nd_prefs_nav.h"
#include "nd_prefs_session.h"
#include "nd_prefs_snapshot.h"
#include "nd_options.h"
#include "nd_numeric_gadget.h"
#include "nd_prefs_layout.h"
#include "nd_plugin_discovery.h"
#include "nd_catalog_job.h"
#include "nd_prefs_help.h"

/* Version string for the AmigaDOS Version command (kept global so the
 * linker never discards it). */
const char nd_version[]=ND_VER_STRING("NovaDockPrefs");

extern struct ExecBase *SysBase;
struct NDConfig *nd_prefs_shared_config=NULL;
int nd_prefs_shared_dirty=0;
struct NDConfig *nd_prefs_shared_original=NULL;
int nd_prefs_preview_active=0;

int nd_launcher_prefs_run(int argc, char **argv);
int nd_plugin_prefs_run(int argc, char **argv);
int nd_pluginmanager_prefs_run(int argc,char **argv,char *plugin,int plugin_size);
int nd_appearance_prefs_run(int argc, char **argv);
int nd_dockitems_prefs_run(int argc,char **argv,char *plugin,int plugin_size,
                           int *defined_index);
int nd_spacer_prefs_run(int argc,char **argv);
int nd_diagnostics_prefs_run(int argc,char **argv);
int nd_about_prefs_run(int argc,char **argv);
int nd_layout_prefs_run(struct NDConfig *cfg,struct Screen *screen);
int nd_additem_prefs_run(int argc,char **argv);

#define G_THEME 11
#define G_WIDTH 12
#define G_HEIGHT 13
#define G_GAP 14
#define G_ITEMS 15
#define G_ENABLE 16
#define G_GRAPH 17
#define G_UP 18
#define G_DOWN 19
#define G_USE 20
#define G_SAVE 21
#define G_LAUNCHERS 24
#define G_LEFTCLICK 25
#define G_TOOLTIPS 26
#define G_APPEARANCE 28
#define G_GENERAL 29
#define G_DIAGNOSTICS 32
#define G_QUIT_DOCK 33
#define G_START_DOCK 34
#define G_RESTART_DOCK 35
#define G_LAYOUTS 36
#define G_REFRESH 37
#define G_MEDIA 38
#define G_DOCK_HOTKEY 41
#define G_SEND_AMINOTIS 61
#define G_AMINOTIS_STATUS 62
#define G_UPDATES 42
#define G_UPDATE_STARTUP 43
#define G_UPDATE_RUNNING 44
#define G_UPDATE_INTERVAL 45
#define G_UPDATE_NOW 46
#define G_UPDATE_STATUS 47
#define G_UPDATE_LAST 48
#define G_DEPENDENCIES 63
#define G_DEP_INSTALL 64
#define G_DEP_STATUS 68
#define G_DEP_SCROLL 83
#define G_DEP_FIRST 120
#define G_DEP_PATH_FIRST 132
#define G_DEP_EDIT_FIRST 144
#define G_DEP_DRAWER 81
#define G_DEP_DRAWER_PICK 82
#define G_ABOUT 39
#define G_PLUGIN_MANAGER 40

struct IntuitionBase *IntuitionBase = NULL;
struct Library *GadToolsBase = NULL;
struct GfxBase *GfxBase = NULL;

struct Prefs {
    struct NDConfig *cfg;
    struct Screen *screen;
    struct Window *win;
    APTR vi;
    struct Gadget *gadgets;
    struct Gadget *last;
    struct Gadget *list_gad;
    struct Gadget *g_width;
    struct Gadget *g_height;
    struct Gadget *g_gap;
    struct Gadget *g_hotkey;
    struct Gadget *g_refresh;
    struct Gadget *g_aminotis_status;
    int aminotis_previous;
    struct Gadget *g_update_interval;
    int update_page;
    int dep_top,dep_rows;
    struct Gadget *g_dep_scroll;
    struct Gadget *g_dep_install,*g_dep_status,*g_dep_names[ND_DEP_LAST],*g_dep_pick[ND_DEP_LAST],*g_dep_tools[ND_DEP_LAST],*g_dep_versions[ND_DEP_LAST],*g_dep_states[ND_DEP_LAST],*g_dep_paths[ND_DEP_LAST],*g_download_drawer;
    char dep_status[96],dep_paths[ND_DEP_LAST][ND_DEP_PATH_SIZE],dep_ssl_version[24],download_drawer[ND_DOWNLOAD_DRAWER_SIZE];
    unsigned int dep_wait,dep_selected;
    int dep_busy,dep_online,dep_probe_wait,dep_percent[ND_DEP_LAST],dep_painted[ND_DEP_LAST];
    struct Gadget *g_update_now,*g_update_status,*g_update_last;
    unsigned int update_ticks,update_requested;
    unsigned long update_previous;
    int update_rendered,update_disabled;
    char update_status[160],update_last[80];
    struct Gadget *g_start_dock;
    struct Gadget *g_restart_dock;
    struct Gadget *g_quit_dock;
    struct NDPrefsLayout layout;
    struct List rows;
    struct Node nodes[ND_MAX_ITEMS];
    char names[ND_MAX_ITEMS][68];
    int selected;
    int done;
    int exit_status;
    int next_page;
    char next_plugin[20];
    int requested_visible;
};
static STRPTR clicks[] = {"Run", "Menu", NULL};
static STRPTR hide_modes[] = {"Off", "On", NULL};
static STRPTR update_intervals[]={"2 hours","4 hours","6 hours",NULL};
static STRPTR refresh_modes[] = {"Low mem", "Smooth", NULL};

static void setup_gadget(struct Prefs *p, struct NewGadget *ng,
                         int x, int y, int w, int h, UWORD id, STRPTR name)
{
    memset(ng, 0, sizeof(*ng));
    ng->ng_LeftEdge = nd_prefs_layout_x(&p->layout,x);
    ng->ng_TopEdge = nd_prefs_layout_y(&p->layout,y);
    ng->ng_Width = nd_prefs_layout_w(&p->layout,w);
    ng->ng_Height = nd_prefs_layout_h(&p->layout,h);
    ng->ng_GadgetText = name;
    ng->ng_TextAttr = p->screen->Font;
    ng->ng_GadgetID = id;
    ng->ng_Flags = PLACETEXT_LEFT;
    ng->ng_VisualInfo = p->vi;
}
static struct Gadget *create_button(struct Prefs *p, int x, int y,
                                    int w, UWORD id, STRPTR title)
{
    struct NewGadget ng;
    setup_gadget(p, &ng, x, y, w, 16, id, title);
    ng.ng_Width=nd_prefs_layout_button_width(&p->layout,w,title);
    ng.ng_Flags = PLACETEXT_IN;
    p->last = CreateGadget(BUTTON_KIND, p->last, &ng,
                           GA_Disabled,(ULONG)(title[0]=='>'),TAG_DONE);
    return p->last;
}
static void make_rows(struct Prefs *p)
{
    int i;
    NewList(&p->rows);
    for (i = 0; i < p->cfg->count; ++i) {
        struct NDItem *item = &p->cfg->items[i];
        if (item->kind == ND_ITEM_PLUGIN)
            sprintf(p->names[i], "%c %s  [%s] [%s]",
                    p->selected == i ? '>' : ' ', item->label,
                    item->enabled ? "ON" : "OFF", item->graph ? "GRAPH" : "METER");
        else if (item->kind==ND_ITEM_SPACER)
            sprintf(p->names[i],"%c --- %s --- [Spacer]",
                    p->selected==i ? '>' : ' ',item->label);
        else sprintf(p->names[i], "%c %s  [%s]",
                     p->selected == i ? '>' : ' ', item->label,
                     item->kind == ND_ITEM_DRAWER ? "Drawer" :
                     item->kind == ND_ITEM_GROUP ? "Group" : "Launcher");
        memset(&p->nodes[i], 0, sizeof(p->nodes[i]));
        p->nodes[i].ln_Name = p->names[i];
        AddTail(&p->rows, &p->nodes[i]);
    }
}
static void refresh_rows(struct Prefs *p)
{
    if (!p->list_gad || !p->win) return;
    GT_SetGadgetAttrs(p->list_gad, p->win, NULL,
                      GTLV_Labels, ~0UL, TAG_DONE);
    make_rows(p);
    GT_SetGadgetAttrs(p->list_gad, p->win, NULL,
                      GTLV_Labels, (ULONG)&p->rows,
                      GTLV_Selected, (ULONG)p->selected, TAG_DONE);
}
static void title_message(struct Prefs *p, const char *status)
{
    if (p->win) SetWindowTitles(p->win, (STRPTR)status, (STRPTR)-1);
}
static void lifecycle_message(struct Prefs *p,const char *status)
{
    char title[128];
    sprintf(title,"%s%s",status,ND_PREFS_IS_DIRTY() ? " *" : "");
    title_message(p,title);
}
static int dock_is_running(void)
{
    int running;
    Forbid();
    running=FindPort(ND_CONTROL_PORT)!=NULL;
    Permit();
    return running;
}
static int dock_state_matches(int running)
{
    int control,plugins;
    Forbid();
    control=FindPort(ND_CONTROL_PORT)!=NULL;
    plugins=FindPort(ND_PORT_NAME)!=NULL;
    Permit();
    return running ? (control && plugins) : (!control && !plugins);
}
static void refresh_dock_controls(struct Prefs *p)
{
    int running;
    if (!p || !p->win) return;
    running=dock_is_running();
    if (p->g_start_dock)
        GT_SetGadgetAttrs(p->g_start_dock,p->win,NULL,
                          GA_Disabled,(ULONG)running,TAG_DONE);
    if (p->g_restart_dock)
        GT_SetGadgetAttrs(p->g_restart_dock,p->win,NULL,
                          GA_Disabled,(ULONG)!running,TAG_DONE);
    if (p->g_quit_dock)
        GT_SetGadgetAttrs(p->g_quit_dock,p->win,NULL,
                          GA_Disabled,(ULONG)!running,TAG_DONE);
}
static int wait_for_dock(int running,int ticks)
{
    while (ticks>0) {
        if (dock_state_matches(running)) return 1;
        Delay(2);ticks-=2;
    }
    return dock_state_matches(running);
}
static void start_dock(struct Prefs *p)
{
    if (dock_is_running()) {
        lifecycle_message(p,"NovaDock Preferences - dock is already running");
    } else if (!nd_control_launch_dock()) {
        lifecycle_message(p,"NovaDock Preferences - cannot find or start NovaDock");
        DisplayBeep(p->screen);
    } else if (!wait_for_dock(1,250)) {
        lifecycle_message(p,"NovaDock Preferences - dock did not register");
        DisplayBeep(p->screen);
    } else lifecycle_message(p,"NovaDock Preferences - dock started");
    refresh_dock_controls(p);
}
static void restart_dock(struct Prefs *p)
{
    LONG rc;
    if (!dock_is_running()) {start_dock(p);return;}
    rc=nd_control_send(ND_CONTROL_QUIT);
    if (rc!=ND_CONTROL_OK || !wait_for_dock(0,250)) {
        lifecycle_message(p,rc==ND_CONTROL_TIMEOUT ?
            "NovaDock Preferences - dock control timed out" :
            "NovaDock Preferences - dock did not stop cleanly");
        DisplayBeep(p->screen);refresh_dock_controls(p);return;
    }
    if (!nd_control_launch_dock()) {
        lifecycle_message(p,"NovaDock Preferences - dock stopped; restart failed");
        DisplayBeep(p->screen);refresh_dock_controls(p);return;
    }
    if (!wait_for_dock(1,250)) {
        lifecycle_message(p,"NovaDock Preferences - replacement did not register");
        DisplayBeep(p->screen);
    } else lifecycle_message(p,"NovaDock Preferences - dock restarted");
    refresh_dock_controls(p);
}
/* Only for checking the Dock hot key text; opened briefly. */
struct Library *CxBase=NULL;

/* The Dock hot key field: "" for none, otherwise a Commodities description
 * such as "ctrl alt d", checked with ParseIX() when commodities.library is
 * available.  0 (with a message) when the text is not a valid hot key. */
static int collect_hotkey(struct Prefs *p)
{
    STRPTR text=NULL;
    IX ix;
    int valid=1;
    if (!p->g_hotkey || !p->win) return 1;
    GT_GetGadgetAttrs(p->g_hotkey,p->win,NULL,GTST_String,(ULONG)&text,TAG_DONE);
    if (!text) return 1;
    if (strlen((char *)text)>=sizeof(p->cfg->dock_hotkey)) valid=0;
    else if (text[0] && (CxBase=OpenLibrary((STRPTR)"commodities.library",37))!=NULL) {
        memset(&ix,0,sizeof(ix));
        ix.ix_Version=IX_VERSION;
        valid=ParseIX(text,&ix)==0;
        CloseLibrary(CxBase);CxBase=NULL;
    }
    if (!valid) {
        title_message(p,"NovaDock Prefs - dock hot key not recognised");
        DisplayBeep(p->screen);
        return 0;
    }
    if (strcmp(p->cfg->dock_hotkey,(char *)text)) {
        strcpy(p->cfg->dock_hotkey,(char *)text);
        ND_PREFS_MARK_DIRTY();
    }
    return 1;
}

static void navigate_to_page(struct Prefs *p,int page)
{
    /* Preserve general settings while navigating between sections. */
    (void)collect_hotkey(p);
    p->next_page=page;
    p->done=1;
    p->exit_status=0;
}
static void create_settings_dir(const char *path)
{
    BPTR lock = CreateDir((STRPTR)path);
    if (lock) UnLock(lock);  /* existing directories are fine */
}
static int apply_preferences(struct Prefs *p, int permanent)
{
    LONG rc;
    struct NDLayout layout;
    int fits;
    STRPTR drawer=NULL;
    if (!collect_hotkey(p)) return 0;
    fits = nd_layout_fit_enabled(p->cfg, p->screen->Width, p->screen->Height,
                                 p->screen->BarHeight, &layout);
    if (!fits) {
        title_message(p, "NovaDock Prefs - dock does not fit screen");
        DisplayBeep(p->screen);
        return 0;
    }
    create_settings_dir("ENV:NovaDock");
    if (permanent) {
        create_settings_dir("ENVARC:NovaDock");
        if (!nd_control_write_config(p->cfg, "ENVARC:NovaDock/novadock.cfg")) {
            title_message(p, "NovaDock Prefs - cannot write ENVARC:");
            DisplayBeep(p->screen);
            return 0;
        }
    }
    if (!nd_control_write_config(p->cfg, "ENV:NovaDock/novadock.cfg")) {
        title_message(p, "NovaDock Prefs - cannot write ENV:");
        DisplayBeep(p->screen);
        return 0;
    }
    if(p->g_download_drawer){
        GT_GetGadgetAttrs(p->g_download_drawer,p->win,NULL,GTST_String,(ULONG)&drawer,TAG_DONE);
        if(drawer && !SetVar(ND_DOWNLOAD_DRAWER_VAR,drawer,-1,GVF_GLOBAL_ONLY|(permanent ? GVF_SAVE_VAR:0))){
            title_message(p,"NovaDock Prefs - cannot save the download drawer");
            return 0;
        }
    }
    /* No dock running is not an error: next startup loads these settings. */
    rc = nd_control_reload();
    if (rc != ND_CONTROL_OK && rc != ND_CONTROL_NOHOST &&
        rc != ND_CONTROL_PENDING) {
        title_message(p,rc==ND_CONTROL_TIMEOUT ?
            "NovaDock Prefs - saved; dock reload timed out" :
            "NovaDock Prefs - saved; dock rejected live reload");
        DisplayBeep(p->screen);
        return 0;
    }
    ND_PREFS_MARK_CLEAN();
    ND_PREFS_CLEAR_PREVIEW();
    p->done = 1;
    p->exit_status = 0;
    return 1;
}
static void quit_dock(struct Prefs *p)
{
    LONG rc=nd_control_send(ND_CONTROL_QUIT);
    if (rc==ND_CONTROL_OK) {
        if (wait_for_dock(0,250))
            lifecycle_message(p,"NovaDock Preferences - dock stopped");
        else {
            lifecycle_message(p,"NovaDock Preferences - dock cleanup timed out");
            DisplayBeep(p->screen);
        }
    }
    else if (rc==ND_CONTROL_NOHOST)
        lifecycle_message(p,"NovaDock Preferences - dock is not running");
    else if (rc==ND_CONTROL_TIMEOUT) {
        lifecycle_message(p,"NovaDock Preferences - dock control timed out");
        DisplayBeep(p->screen);
    }
    else {
        lifecycle_message(p,"NovaDock Preferences - dock did not accept quit");
        DisplayBeep(p->screen);
    }
    refresh_dock_controls(p);
}
static const char *general_title(struct Prefs *p)
{
    static char title[96];
    if(p->update_page==2)return "NovaDock Preferences - Tools";
    if(p->update_page)return ND_PREFS_IS_DIRTY() ? "NovaDock Preferences - Update *":"NovaDock Preferences - Update";
    if (nd_prefs_discovery.added) {
        sprintf(title,"NovaDock Preferences - %d new plugin%s in Organize%s",
                nd_prefs_discovery.added,nd_prefs_discovery.added==1 ? "" : "s",
                ND_PREFS_IS_DIRTY() ? " *" : "");
        return title;
    }
    return ND_PREFS_IS_DIRTY() ? "NovaDock Preferences - General *" :
                                 "NovaDock Preferences - General";
}
static void refresh_aminotis_status(struct Prefs *p)
{
 int available;
 if(p->update_page||!p->win||!p->g_aminotis_status)return;
 available=nd_aminotis_available();
 if(p->aminotis_previous==available)return;
 p->aminotis_previous=available;
 GT_SetGadgetAttrs(p->g_aminotis_status,p->win,NULL,
     GTTX_Text,(ULONG)(available ? "AmiNotis service detected":"AmiNotis service not running"),TAG_DONE);
}
static void refresh_update_status(struct Prefs *p)
{
 struct NDUpdateStatus status;struct DateTime dt;char date[32],time[32],next[160],last[80];int disabled;
 if(p->update_page!=1 || !p->win)return;
 nd_update_status(&status);
 if(status.busy || status.checked!=p->update_previous)p->update_requested=0;
 if(status.checking || p->update_requested)strcpy(next,"Checking for updates...");
 else if(status.result==1)strcpy(next,"You are up to date.");
 else if(status.result==2)sprintf(next,"NovaDock %.31s is available.",status.version);
 else if(status.result==4)strcpy(next,"Network is not available; check not completed.");
 else if(status.result==3 || status.result==5)strcpy(next,"Check failed; check network, Tools and certificates.");
 else strcpy(next,"No update check has been completed yet.");
 if(!p->update_rendered || status.checked!=p->update_previous){
    if(status.checked){memset(&dt,0,sizeof(dt));dt.dat_Stamp.ds_Days=status.checked/86400UL;dt.dat_Stamp.ds_Minute=(status.checked%86400UL)/60UL;dt.dat_Stamp.ds_Tick=(status.checked%60UL)*50UL;dt.dat_Format=FORMAT_DOS;dt.dat_StrDate=date;dt.dat_StrTime=time;
  if(DateToStr(&dt))sprintf(last,"%s %s",date,time);else strcpy(last,"Time unavailable");
 }else strcpy(last,"Never");
    if(!p->update_rendered || strcmp(last,p->update_last)){strcpy(p->update_last,last);GT_SetGadgetAttrs(p->g_update_last,p->win,NULL,GTTX_Text,(ULONG)p->update_last,TAG_DONE);}
 }
 if(!p->update_rendered || strcmp(next,p->update_status)){strcpy(p->update_status,next);GT_SetGadgetAttrs(p->g_update_status,p->win,NULL,GTTX_Text,(ULONG)p->update_status,TAG_DONE);}
 disabled=status.busy || p->update_requested;
 if(!p->update_rendered || disabled!=p->update_disabled){GT_SetGadgetAttrs(p->g_update_now,p->win,NULL,GA_Disabled,(ULONG)disabled,TAG_DONE);p->update_disabled=disabled;}
 p->update_previous=status.checked;p->update_rendered=1;
}
static int dependency_task(const char *command)
{
    BPTR input=Open("NIL:",MODE_OLDFILE),output=Open("NIL:",MODE_NEWFILE);
    if(input && output && SystemTags((STRPTR)command,SYS_Input,input,SYS_Output,output,
       SYS_Asynch,TRUE,NP_StackSize,32768UL,TAG_DONE)>=0)return 1;
    if(input)Close(input);
    if(output)Close(output);
    return 0;
}
static int dependency_present(const char *path)
{
    BPTR lock=Lock((STRPTR)path,ACCESS_READ);
    if(!lock)return 0;
    UnLock(lock);return 1;
}
static void check_dependency_network(struct Prefs *p)
{
    struct Library *socket=OpenLibrary("bsdsocket.library",4);
    int probing;
    p->dep_online=0;p->dep_probe_wait=0;
    if(!socket)return;
    CloseLibrary(socket);
    Forbid();probing=FindPort(ND_DEPENDENCY_PROBE_PORT)!=NULL;Permit();
    if(probing)p->dep_probe_wait=8;
    else{
        DeleteFile(ND_DEPENDENCY_ONLINE);
        if(dependency_task("NovaDock:Plugins/Weather DEPENDENCIES-CHECK"))p->dep_probe_wait=8;
    }
}
static void install_dependencies(struct Prefs *p,unsigned int tool)
{
    char command[96];
    if(p->dep_busy || !p->dep_online)return;
    DeleteFile(ND_DEPENDENCY_JOB_RESULT);
    DeleteFile(ND_DEPENDENCY_PROGRESS);
    sprintf(command,"NovaDock:Plugins/Weather DEPENDENCIES %u",tool);
    if(!dependency_task(command)){
        title_message(p,"Could not start dependency setup");
        return;
    }
    memset(p->dep_percent,0,sizeof(p->dep_percent));
    p->dep_selected=0;p->dep_wait=8;p->dep_busy=1;
}
enum {
    TOOL_NAME_X=145, TOOL_STATUS_X=232, TOOL_VERSION_X=328,
    TOOL_PROGRESS_W=88, TOOL_PATH_X=412,
    TOOL_ROW_Y=40, TOOL_ROW_HEIGHT=19, TOOL_MIN_ROWS=6, TOOL_MAX_ROWS=9,
    TOOL_ACTION_Y=157, TOOL_STATUS_Y=180, TOOL_WINDOW_HEIGHT=208
};

static int dependency_row_y(int slot)
{
    return TOOL_ROW_Y+slot*TOOL_ROW_HEIGHT;
}

static void paint_dependency_bars(struct Prefs *p,int redraw)
{
    struct RastPort *rp=p->win->RPort;
    int i,x=nd_prefs_layout_x(&p->layout,TOOL_STATUS_X);
    int w=nd_prefs_layout_w(&p->layout,TOOL_PROGRESS_W);
    int h=nd_prefs_layout_y(&p->layout,5);
    UBYTE saved_pen=rp->FgPen;
    for(i=0;i<p->dep_rows;++i){
        int stage=p->dep_percent[p->dep_top+i];
        int active=p->dep_busy && stage>0 && stage<100;
        int fill=active ? 1+(w-3)*stage/100:0;
        int y=nd_prefs_layout_y(&p->layout,dependency_row_y(i)+13);
        if(fill==p->dep_painted[i] && !redraw)continue;
        if(fill){
            struct DrawInfo *info=GetScreenDrawInfo(p->screen);
            if(!info)continue;
            SetAPen(rp,info->dri_Pens[SHADOWPEN]);RectFill(rp,x,y,x+w-1,y+h-1);
            SetAPen(rp,info->dri_Pens[BACKGROUNDPEN]);RectFill(rp,x+1,y+1,x+w-2,y+h-2);
            SetAPen(rp,info->dri_Pens[FILLPEN]);RectFill(rp,x+1,y+1,x+fill,y+h-2);
            FreeScreenDrawInfo(p->screen,info);
        }else if(p->dep_painted[i])EraseRect(rp,x,y,x+w-1,y+h-1);
        p->dep_painted[i]=fill;
    }
    SetAPen(rp,saved_pen);
}

static void read_effective_tool_path(struct Prefs *p,int row)
{
    char *path=p->dep_paths[row];
    enum NDDependency tool=(enum NDDependency)(row+1);
    const struct NDToolDefinition *definition=&nd_tools[tool];
    const char *bundled;
    if(!definition->key)return;
    if(GetVar((STRPTR)definition->key,path,sizeof(p->dep_paths[row]),GVF_GLOBAL_ONLY)<=0){
        bundled=tool==ND_DEP_DOWNLOADER ? nd_bundled_downloader():definition->managed;
        path[0]=0;
        if(bundled&&dependency_present(bundled))strcpy(path,bundled);
        else{
            const char *system=nd_system_tool(tool);
            if(system)strcpy(path,system);
        }
    }
    path[sizeof(p->dep_paths[row])-1]=0;
}
static void refresh_dependencies(struct Prefs *p)
{
    FILE *file;
    struct Library *library;
    char status[96]="Connect to Aminet to download tools";
    unsigned int percent;
    int busy,probing,i;
    if(p->update_page!=2 || !p->win)return;
    Forbid();busy=FindPort(ND_DEPENDENCY_JOB_PORT)!=NULL;probing=FindPort(ND_DEPENDENCY_PROBE_PORT)!=NULL;Permit();
    if(busy)p->dep_wait=0;else if(p->dep_wait){--p->dep_wait;busy=1;}
    if(probing)p->dep_probe_wait=1;
    else if(p->dep_probe_wait)--p->dep_probe_wait;
    library=OpenLibrary("bsdsocket.library",4);
    p->dep_online=0;
    if(library){
        CloseLibrary(library);
        if(!probing && !p->dep_probe_wait && (file=fopen(ND_DEPENDENCY_ONLINE,"rb"))!=NULL){
            p->dep_online=fgetc(file)=='1';fclose(file);
        }
    }
    /* Read the final progress after the worker drops its port as well.
     * A tool can be ready on the first poll, or before the rest of the batch. */
    if(busy || p->dep_busy){
        file=fopen(ND_DEPENDENCY_PROGRESS,"r");
        if(file){
            for(i=0;i<ND_DEP_LAST&&fscanf(file,"%u",&percent)==1;++i)if(percent<=ND_DEP_INSTALLING){
                p->dep_percent[i]=(int)percent;
                if(nd_tools[i+1].key&&percent==100&&!(p->dep_selected&(1U<<i))){
                    p->dep_selected|=1U<<i;
                    read_effective_tool_path(p,i);
                    if(i>=p->dep_top && i<p->dep_top+p->dep_rows)
                        GT_SetGadgetAttrs(p->g_dep_paths[i-p->dep_top],p->win,NULL,
                            GTST_String,(ULONG)p->dep_paths[i],TAG_DONE);
                }
            }
            fclose(file);
        }
    }
    if(busy)strcpy(status,"Downloading and verifying packages...");
    else if(probing || p->dep_probe_wait)strcpy(status,"Checking Aminet connectivity...");
    else if(p->dep_online){
        status[0]=0;
        if((file=fopen(ND_DEPENDENCY_JOB_RESULT,"rb"))!=NULL){
            if(!fgets(status,sizeof(status),file))strcpy(status,"Dependency setup did not complete");
            fclose(file);
            status[strcspn(status,"\r\n")]=0;
            if(!strcmp(status,"Tools ready"))status[0]=0;
        }
    }
    for(i=0;i<p->dep_rows;++i){
        int row=p->dep_top+i;
        enum NDDependency tool=(enum NDDependency)(row+1);
        const struct NDToolDefinition *definition=&nd_tools[tool];
        const char *path=p->dep_paths[row],*version="",*state="Missing";
        int stage=busy ? p->dep_percent[row]:0;
        if(tool==ND_DEP_AMISSL){
            library=OpenLibrary("amisslmaster.library",5);
            if(library){
                sprintf(p->dep_ssl_version,"%u.%u",(unsigned int)library->lib_Version,(unsigned int)library->lib_Revision);
                CloseLibrary(library);state="Installed";version=p->dep_ssl_version;
            }else if(dependency_present(ND_DEPENDENCY_AMISSL)){state="Archive";version="5.27";}
            else if(!(SysBase->AttnFlags&AFF_68020))state="Needs 68020";
        }else if(path[0]){
            if(!nd_tool_executable(path))state="Path missing";
            else if(tool==ND_DEP_DOWNLOADER&&(!strcmp(path,ND_DEPENDENCY_CURL)||!strcmp(path,ND_DEPENDENCY_BEBBOGET))){
                state="Bundled";version=!strcmp(path,ND_DEPENDENCY_CURL) ? "8.23.0":"1.11";
            }else if(definition->managed&&!strcmp(path,definition->managed)){
                state="Bundled";version=definition->version;
            }else state=(path[0]=='C'||path[0]=='c')&&path[1]==':' ? "Installed":"Custom";
        }
        if(stage==ND_DEP_INSTALLING)state="Installing";
        else if(stage>0&&stage<100)state="Downloading";
        GT_SetGadgetAttrs(p->g_dep_states[i],p->win,NULL,GTTX_Text,(ULONG)state,TAG_DONE);
        GT_SetGadgetAttrs(p->g_dep_versions[i],p->win,NULL,GTTX_Text,(ULONG)version,TAG_DONE);
        GT_SetGadgetAttrs(p->g_dep_tools[i],p->win,NULL,GA_Disabled,
            (ULONG)(busy||!p->dep_online||(tool==ND_DEP_AMISSL&&!(SysBase->AttnFlags&AFF_68020))),TAG_DONE);
    }
    if(strcmp(status,p->dep_status)){
        strcpy(p->dep_status,status);
        GT_SetGadgetAttrs(p->g_dep_status,p->win,NULL,GTTX_Text,(ULONG)p->dep_status,TAG_DONE);
    }
    if(!busy)memset(p->dep_percent,0,sizeof(p->dep_percent));
    p->dep_busy=busy;
    GT_SetGadgetAttrs(p->g_dep_install,p->win,NULL,GA_Disabled,(ULONG)(busy || !p->dep_online),TAG_DONE);
    paint_dependency_bars(p,0);
}
static void read_tool_paths(struct Prefs *p)
{
    int i;
    for(i=0;i<p->dep_rows;++i){
        int row=p->dep_top+i;
        STRPTR value=NULL;
        if(nd_tools[row+1].key &&
           GT_GetGadgetAttrs(p->g_dep_paths[i],p->win,NULL,GTST_String,(ULONG)&value,TAG_DONE) && value){
            strncpy(p->dep_paths[row],value,sizeof(p->dep_paths[row])-1);
            p->dep_paths[row][sizeof(p->dep_paths[row])-1]=0;
        }
    }
}

static void save_dependencies(struct Prefs *p,int permanent)
{
    int i,ok=1;
    ULONG flags=GVF_GLOBAL_ONLY|(permanent ? GVF_SAVE_VAR:0);
    refresh_dependencies(p);
    read_tool_paths(p);
    create_settings_dir("ENV:NovaDock");
    if(permanent)create_settings_dir("ENVARC:NovaDock");
    for(i=0;i<ND_DEP_LAST&&ok;++i)if(nd_tools[i+1].key)
        ok=SetVar((STRPTR)nd_tools[i+1].key,p->dep_paths[i],strlen(p->dep_paths[i]),flags);
    if(!ok){
        title_message(p,"Could not save tool settings");
        return;
    }
    p->exit_status=0;p->done=1;
}
static void choose_tool(struct Prefs *p,int row)
{
    struct FileRequester *request;
    char path[96];
    int drawer=row<0;
    struct Gadget *field=drawer ? p->g_download_drawer:p->g_dep_paths[row-p->dep_top];
    AslBase=OpenLibrary("asl.library",37);
    if(!AslBase){title_message(p,"Could not open asl.library");return;}
    request=(struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText,(ULONG)(drawer ? "Choose download path":"Choose a tool executable"),
        ASLFR_DrawersOnly,(ULONG)drawer,
        ASLFR_Window,(ULONG)p->win,ASLFR_SleepWindow,TRUE,ASLFR_RejectIcons,TRUE,TAG_DONE);
    if(request){
        if(AslRequest(request,NULL) && (drawer || request->fr_File[0]) && strlen(request->fr_Drawer)<sizeof(path)){
            strcpy(path,request->fr_Drawer);
            if(drawer || AddPart(path,request->fr_File,sizeof(path))){
                GT_SetGadgetAttrs(field,p->win,NULL,GTST_String,(ULONG)path,TAG_DONE);
                if(!drawer)read_tool_paths(p);
            }else title_message(p,"Tool path is too long");
        }
        FreeAslRequest(request);
    }
    CloseLibrary(AslBase);AslBase=NULL;
}
static struct Gadget *tool_text(struct Prefs *p,struct NewGadget *ng,
                                int x,int y,int width,STRPTR text)
{
    setup_gadget(p,ng,x,y,width,15,0,NULL);
    p->last=CreateGadget(TEXT_KIND,p->last,ng,GTTX_Text,(ULONG)text,GTTX_Clipped,TRUE,TAG_DONE);
    return p->last;
}
static int dependency_action_y(const struct Prefs *p)
{
    return TOOL_ACTION_Y+(p->dep_rows-TOOL_MIN_ROWS)*TOOL_ROW_HEIGHT;
}

static int dependency_rows(struct Prefs *p,struct NewGadget *ng)
{
    int i;
    int right=p->layout.base_width-38;
    int download=right-83,browse=download-44;
    /* Keep one set of gadgets attached throughout the window's lifetime. */
    for(i=0;i<p->dep_rows;++i){
        int y=dependency_row_y(i);
        p->g_dep_names[i]=tool_text(p,ng,TOOL_NAME_X,y,TOOL_STATUS_X-TOOL_NAME_X,"");
        if(!p->g_dep_names[i])return 0;
        /* Leave the lower part of the status cell available for progress. */
        setup_gadget(p,ng,TOOL_STATUS_X,y+2,TOOL_VERSION_X-TOOL_STATUS_X,10,0,NULL);
        p->g_dep_states[i]=p->last=CreateGadget(TEXT_KIND,p->last,ng,
            GTTX_Text,(ULONG)"",GTTX_Clipped,TRUE,TAG_DONE);
        if(!p->last)return 0;
        p->g_dep_versions[i]=tool_text(p,ng,TOOL_VERSION_X,y,TOOL_PATH_X-TOOL_VERSION_X,"");
        if(!p->g_dep_versions[i])return 0;
        setup_gadget(p,ng,TOOL_PATH_X,y,browse-6-TOOL_PATH_X,16,G_DEP_EDIT_FIRST+i,NULL);
        p->g_dep_paths[i]=p->last=CreateGadget(STRING_KIND,p->last,ng,
            GTST_String,(ULONG)"",GTST_MaxChars,95,GA_TabCycle,TRUE,TAG_DONE);
        if(!p->last)return 0;
        p->g_dep_pick[i]=create_button(p,browse,y,36,G_DEP_PATH_FIRST+i,"...");
        if(!p->g_dep_pick[i])return 0;
        p->g_dep_tools[i]=create_button(p,download,y,83,G_DEP_FIRST+i,"Download");
        if(!p->g_dep_tools[i])return 0;
    }
    return 1;
}

static void show_dependency_rows(struct Prefs *p)
{
    int slot;
    for(slot=0;slot<p->dep_rows;++slot){
        int row=p->dep_top+slot;
        const struct NDToolDefinition *tool=&nd_tools[row+1];
        GT_SetGadgetAttrs(p->g_dep_names[slot],p->win,NULL,GTTX_Text,(ULONG)tool->label,TAG_DONE);
        GT_SetGadgetAttrs(p->g_dep_paths[slot],p->win,NULL,
            GTST_String,(ULONG)p->dep_paths[row],GA_Disabled,(ULONG)!tool->key,TAG_DONE);
        GT_SetGadgetAttrs(p->g_dep_pick[slot],p->win,NULL,GA_Disabled,(ULONG)!tool->key,TAG_DONE);
    }
}

static int dependency_controls(struct Prefs *p,struct NewGadget *ng)
{
    int right=p->layout.base_width-15;
    int extra=(p->dep_rows-TOOL_MIN_ROWS)*TOOL_ROW_HEIGHT;

    if(!tool_text(p,ng,TOOL_NAME_X,20,80,"Tool") ||
       !tool_text(p,ng,TOOL_STATUS_X,20,88,"Status") ||
       !tool_text(p,ng,TOOL_VERSION_X,20,72,"Version") ||
       !tool_text(p,ng,TOOL_PATH_X,20,77,"Tool Path"))return 0;
    setup_gadget(p,ng,right-15,TOOL_ROW_Y,15,p->dep_rows*TOOL_ROW_HEIGHT-3,G_DEP_SCROLL,NULL);
    p->g_dep_scroll=p->last=CreateGadget(SCROLLER_KIND,p->last,ng,
        GTSC_Top,0,GTSC_Total,ND_DEP_LAST,GTSC_Visible,p->dep_rows,
        GTSC_Arrows,nd_prefs_layout_h(&p->layout,10),
        GA_RelVerify,TRUE,PGA_Freedom,LORIENT_VERT,TAG_DONE);
    if(!p->last)return 0;
    p->g_dep_install=create_button(p,TOOL_NAME_X,dependency_action_y(p),143,G_DEP_INSTALL,"Download and install everything");
    if(!p->g_dep_install)return 0;
    p->g_dep_status=tool_text(p,ng,TOOL_NAME_X,TOOL_STATUS_Y+extra,right-TOOL_NAME_X,"");
    return p->g_dep_status && dependency_rows(p,ng);
}

static void scroll_dependencies(struct Prefs *p)
{
    LONG top=p->dep_top;
    if(!GT_GetGadgetAttrs(p->g_dep_scroll,p->win,NULL,GTSC_Top,(ULONG)&top,TAG_DONE) ||
       top==p->dep_top || top<0 || top>ND_DEP_LAST-p->dep_rows)return;
    read_tool_paths(p);
    p->dep_top=(int)top;
    show_dependency_rows(p);
    refresh_dependencies(p);
}

static int open_editor(struct Prefs *p)
{
    struct NewGadget ng;
    int left,top,width,height,font_x=8,font_y=8;
    p->update_rendered=0;
    if (p->screen->RastPort.Font) {
        font_x=p->screen->RastPort.Font->tf_XSize;
        font_y=p->screen->RastPort.Font->tf_YSize;
    }
    nd_prefs_main_layout_init(&p->layout,font_x,font_y,
        p->screen->Width,p->screen->Height,p->screen->BarHeight,
        p->update_page ? 208:224);
    if(p->update_page==2){
        int rows;
        for(rows=TOOL_MAX_ROWS;rows>=TOOL_MIN_ROWS;--rows){
            nd_prefs_main_layout_init(&p->layout,font_x,font_y,
                p->screen->Width,p->screen->Height,p->screen->BarHeight,
                TOOL_WINDOW_HEIGHT+(rows-TOOL_MIN_ROWS)*TOOL_ROW_HEIGHT);
            if(nd_prefs_layout_fits(&p->layout,10,12))break;
        }
        p->dep_rows=rows;
    }
    if (!nd_prefs_layout_fits(&p->layout,10,12)) return 0;
    width=p->layout.window_width;height=p->layout.window_height;
    left=nd_prefs_layout_left(&p->layout);
    top=nd_prefs_layout_top(&p->layout);
    p->vi = GetVisualInfo(p->screen, TAG_DONE);
    if (!p->vi || !CreateContext(&p->gadgets)) return 0;
    p->last = p->gadgets;
    if (!create_button(p,10,21,118,G_GENERAL,p->update_page ? "General":"> General") ||
        !create_button(p,10,45,118,G_APPEARANCE,"Appearance") ||
        !create_button(p,10,69,118,G_LAUNCHERS,"Organize") ||
        !create_button(p,10,93,118,G_PLUGIN_MANAGER,"Plugins") ||
        !create_button(p,10,117,118,G_DIAGNOSTICS,"Support") ||
        !create_button(p,10,141,118,G_DEPENDENCIES,p->update_page==2 ? "> Tools":"Tools") ||
        !create_button(p,10,165,118,G_UPDATES,p->update_page==1 ? "> Update":"Update") ||
        !create_button(p,10,188,118,G_ABOUT,"About")) return 0;
    if(p->update_page==2){
        if(!dependency_controls(p,&ng))return 0;
    }else if(p->update_page){
        setup_gadget(p,&ng,154,29,24,16,G_UPDATE_STARTUP,"Check for updates on startup");
        ng.ng_Flags=PLACETEXT_RIGHT;
        p->last=CreateGadget(CHECKBOX_KIND,p->last,&ng,GTCB_Checked,(ULONG)p->cfg->check_updates,TAG_DONE);
        if(!p->last)return 0;
        setup_gadget(p,&ng,154,65,24,16,G_UPDATE_RUNNING,"Check for updates while running");
        ng.ng_Flags=PLACETEXT_RIGHT;
        p->last=CreateGadget(CHECKBOX_KIND,p->last,&ng,GTCB_Checked,(ULONG)p->cfg->check_updates_running,TAG_DONE);
        if(!p->last)return 0;
        setup_gadget(p,&ng,290,101,125,16,G_UPDATE_INTERVAL,"Check every:");
        p->g_update_interval=p->last=CreateGadget(CYCLE_KIND,p->last,&ng,
            GTCY_Labels,(ULONG)update_intervals,GTCY_Active,(ULONG)(p->cfg->update_interval_hours/2-1),
            GA_Disabled,(ULONG)!p->cfg->check_updates_running,TAG_DONE);
        if(!p->last)return 0;
        p->g_update_now=create_button(p,450,101,145,G_UPDATE_NOW,"Check now");
        if(!p->g_update_now)return 0;
        setup_gadget(p,&ng,240,130,355,14,G_UPDATE_LAST,"Last check:");
        p->g_update_last=p->last=CreateGadget(TEXT_KIND,p->last,&ng,GTTX_Text,(ULONG)"Never",GTTX_Clipped,TRUE,TAG_DONE);
        if(!p->last)return 0;
        setup_gadget(p,&ng,150,151,445,14,G_UPDATE_STATUS,NULL);
        p->g_update_status=p->last=CreateGadget(TEXT_KIND,p->last,&ng,GTTX_Text,(ULONG)"",GTTX_Clipped,TRUE,TAG_DONE);
        if(!p->last)return 0;
    }else{
    /* Visual placement, font and labels live with their theme in Appearance. */
    /* Keep a fixed gutter between the sidebar and control captions. */
    setup_gadget(p, &ng, 270, 21, 130, 16, G_LEFTCLICK, "Click action:");
    p->last = CreateGadget(CYCLE_KIND, p->last, &ng,
                           GTCY_Labels, (ULONG)clicks,
                           GTCY_Active, p->cfg->left_click, TAG_DONE);
    if (!p->last) return 0;
    setup_gadget(p,&ng,500,21,105,16,G_REFRESH,"Refresh:");
    p->g_refresh=p->last=CreateGadget(CYCLE_KIND,p->last,&ng,
        GTCY_Labels,(ULONG)refresh_modes,
        GTCY_Active,p->cfg->refresh_mode,TAG_DONE);
    if (!p->last) return 0;
    /* Lifecycle actions have their own row; commit actions remain separate. */
    p->g_start_dock=create_button(p,150,121,90,G_START_DOCK,"Start");
    p->g_restart_dock=create_button(p,250,121,90,G_RESTART_DOCK,"Restart");
    p->g_quit_dock=create_button(p,350,121,90,G_QUIT_DOCK,"Quit");
    if (!p->g_start_dock || !p->g_restart_dock || !p->g_quit_dock ||
        !create_button(p,500,121,105,G_LAYOUTS,"Layouts...")) return 0;
    /* Keyboard control: a Commodities hot key such as "ctrl alt d". */
    setup_gadget(p,&ng,270,57,188,16,G_DOCK_HOTKEY,"Dock hot key:");
    p->g_hotkey=p->last=CreateGadget(STRING_KIND,p->last,&ng,
        GTST_String,(ULONG)p->cfg->dock_hotkey,
        GTST_MaxChars,(ULONG)(sizeof(p->cfg->dock_hotkey)-1),
        GA_TabCycle,TRUE,TAG_DONE);
    if (!p->last) return 0;
    /* Removable-media tiles share the commit row's free left-hand space. */
    setup_gadget(p,&ng,270,89,130,16,G_MEDIA,"Media:");
    p->last=CreateGadget(CYCLE_KIND,p->last,&ng,
        GTCY_Labels,(ULONG)hide_modes,
        GTCY_Active,p->cfg->removable_media ? 1 : 0,TAG_DONE);
    if(!p->last)return 0;
    setup_gadget(p,&ng,154,143,24,16,G_SEND_AMINOTIS,"Send alerts to AmiNotis");
    ng.ng_Flags=PLACETEXT_RIGHT;
    p->last=CreateGadget(CHECKBOX_KIND,p->last,&ng,GTCB_Checked,(ULONG)p->cfg->send_alerts_aminotis,TAG_DONE);
    if(!p->last)return 0;
    setup_gadget(p,&ng,150,162,455,10,G_AMINOTIS_STATUS,NULL);
    p->g_aminotis_status=p->last=CreateGadget(TEXT_KIND,p->last,&ng,GTTX_Text,(ULONG)"",GTTX_Clipped,TRUE,TAG_DONE);
    p->aminotis_previous=-1;if(!p->last)return 0;
    nd_download_drawer(p->download_drawer);
    setup_gadget(p,&ng,270,179,234,16,G_DEP_DRAWER,"Download Path:");
    p->g_download_drawer=p->last=CreateGadget(STRING_KIND,p->last,&ng,
        GTST_String,(ULONG)p->download_drawer,GTST_MaxChars,ND_DOWNLOAD_DRAWER_SIZE-1,GA_TabCycle,TRUE,TAG_DONE);
    if(!p->last || !create_button(p,512,179,36,G_DEP_DRAWER_PICK,"..."))return 0;
    }
    if (!create_button(p,p->layout.base_width-193,p->update_page==2 ? dependency_action_y(p):p->update_page ? 176:202,86,G_USE,"Use") ||
        !create_button(p,p->layout.base_width-101,p->update_page==2 ? dependency_action_y(p):p->update_page ? 176:202,86,G_SAVE,"Save")) return 0;
    p->win = OpenWindowTags(NULL,
                  WA_PubScreen, (ULONG)p->screen,
                  WA_Left, left, WA_Top, top,
                  WA_Width, width, WA_Height, height,
                  WA_Title, (ULONG)general_title(p),
                  WA_Gadgets, (ULONG)p->gadgets,
                  WA_DragBar, TRUE, WA_CloseGadget, TRUE,
                  WA_Activate, TRUE, WA_DepthGadget, TRUE,
                  WA_IDCMP, IDCMP_GADGETUP | IDCMP_CLOSEWINDOW |
                            IDCMP_REFRESHWINDOW | IDCMP_ACTIVEWINDOW | IDCMP_RAWKEY | IDCMP_INTUITICKS |
                            (p->g_dep_scroll ? ARROWIDCMP|SCROLLERIDCMP:0),
                  WA_Flags, WFLG_SMART_REFRESH | WFLG_ACTIVATE,
                  TAG_DONE);
    if (!p->win) return 0;
    GT_RefreshWindow(p->win, NULL);
    refresh_dock_controls(p);
    refresh_update_status(p);
    refresh_aminotis_status(p);
    if(p->update_page==2){show_dependency_rows(p);check_dependency_network(p);}
    refresh_dependencies(p);
    return 1;
}
static void on_gadget(struct Prefs *p, UWORD id, UWORD code)
{
    struct NDItem tmp;
    if(id>=G_DEP_FIRST&&id<G_DEP_FIRST+p->dep_rows){
        install_dependencies(p,p->dep_top+id-G_DEP_FIRST+1);refresh_dependencies(p);return;
    }
    if(id>=G_DEP_PATH_FIRST&&id<G_DEP_PATH_FIRST+p->dep_rows){
        int row=p->dep_top+id-G_DEP_PATH_FIRST;
        if(nd_tools[row+1].key){choose_tool(p,row);refresh_dependencies(p);}
        return;
    }
    if(id>=G_DEP_EDIT_FIRST&&id<G_DEP_EDIT_FIRST+p->dep_rows){
        read_tool_paths(p);refresh_dependencies(p);return;
    }
    switch (id) {
    case G_GENERAL: if(p->update_page)navigate_to_page(p,-1);break;
    case G_LEFTCLICK: if (code <= ND_CLICK_MENU) {p->cfg->left_click = code;ND_PREFS_MARK_DIRTY();} break;
    case G_UPDATES: if(p->update_page!=1)navigate_to_page(p,10);break;
    case G_DEPENDENCIES: if(p->update_page!=2)navigate_to_page(p,11);break;
    case G_DEP_INSTALL:
        install_dependencies(p,ND_DEP_ALL);
        refresh_dependencies(p);break;
    case G_DEP_DRAWER_PICK: choose_tool(p,-1);break;
    case G_UPDATE_NOW:
        {struct NDUpdateStatus status;nd_update_status(&status);p->update_previous=status.checked;
         if(nd_control_check_updates()){p->update_requested=5;refresh_update_status(p);refresh_aminotis_status(p);refresh_dependencies(p);}
         else{title_message(p,"Could not start the update checker");DisplayBeep(p->screen);}}break;
    case G_UPDATE_STARTUP:
        if(code<=1){p->cfg->check_updates=(int)code;ND_PREFS_MARK_DIRTY();}break;
    case G_UPDATE_RUNNING:
        if(code<=1){p->cfg->check_updates_running=(int)code;
            GT_SetGadgetAttrs(p->g_update_interval,p->win,NULL,GA_Disabled,(ULONG)!code,TAG_DONE);
            ND_PREFS_MARK_DIRTY();}break;
    case G_UPDATE_INTERVAL:
        if(code<3){p->cfg->update_interval_hours=2*((int)code+1);ND_PREFS_MARK_DIRTY();}break;
    case G_SEND_AMINOTIS:
        if(code<=1){p->cfg->send_alerts_aminotis=(int)code;ND_PREFS_MARK_DIRTY();}break;
    case G_MEDIA:
        if (code<=1) {p->cfg->removable_media=(int)code;ND_PREFS_MARK_DIRTY();}
        break;
    case G_REFRESH:
        if (code<ND_REFRESH_COUNT) {
            p->cfg->refresh_mode=code;ND_PREFS_MARK_DIRTY();
        }
        break;
    case G_DOCK_HOTKEY:
        (void)collect_hotkey(p);
        break;
    case G_LAYOUTS:
        if (nd_layout_prefs_run(p->cfg,p->screen))
            lifecycle_message(p,"NovaDock Preferences - layout loaded; choose Use or Save");
        break;
    case G_START_DOCK: start_dock(p);break;
    case G_RESTART_DOCK: restart_dock(p);break;
    case G_QUIT_DOCK: quit_dock(p); break;
    case G_ITEMS:
        if (code < p->cfg->count) { p->selected = code; refresh_rows(p); }
        break;
    case G_ENABLE:
        if (p->cfg->items[p->selected].kind == ND_ITEM_PLUGIN) {
            p->cfg->items[p->selected].enabled = !p->cfg->items[p->selected].enabled;
            refresh_rows(p);
        }
        break;
    case G_GRAPH:
        if (p->cfg->items[p->selected].kind == ND_ITEM_PLUGIN) {
            p->cfg->items[p->selected].graph = !p->cfg->items[p->selected].graph;
            refresh_rows(p);
        }
        break;
    case G_UP:
        if (p->selected > 0) {
            tmp = p->cfg->items[p->selected - 1];
            p->cfg->items[p->selected - 1] = p->cfg->items[p->selected];
            p->cfg->items[p->selected] = tmp;
            --p->selected;
            refresh_rows(p);
        }
        break;
    case G_DOWN:
        if (p->selected + 1 < p->cfg->count) {
            tmp = p->cfg->items[p->selected + 1];
            p->cfg->items[p->selected + 1] = p->cfg->items[p->selected];
            p->cfg->items[p->selected] = tmp;
            ++p->selected;
            refresh_rows(p);
        }
        break;
    case G_LAUNCHERS:
        /* Switch pages inside the unified NovaDockPrefs executable. */
        navigate_to_page(p,1);
        break;
    case G_APPEARANCE:
        navigate_to_page(p,3);
        break;
    case G_PLUGIN_MANAGER:
        navigate_to_page(p,9);
        break;
    case G_DIAGNOSTICS:
        navigate_to_page(p,6);break;
    case G_ABOUT:
        navigate_to_page(p,8);break;
    case G_USE: if(p->update_page==2)save_dependencies(p,0);else apply_preferences(p,0);break;
    case G_SAVE: if(p->update_page==2)save_dependencies(p,1);else apply_preferences(p,1);break;
    default: break;
    }
}
static void editor_loop(struct Prefs *p)
{
    struct IntuiMessage *msg;
    ULONG cls;
    UWORD code, id;
    while (!p->done) {
        int scroll=0;
        Wait(1UL << p->win->UserPort->mp_SigBit);
        while ((msg = GT_GetIMsg(p->win->UserPort)) != NULL) {
            cls = msg->Class;
            code = msg->Code;
            id = cls==IDCMP_GADGETUP && msg->IAddress ? ((struct Gadget *)msg->IAddress)->GadgetID : 0;
            GT_ReplyIMsg(msg);
            if (cls==IDCMP_CLOSEWINDOW || (cls==IDCMP_RAWKEY && code==0x45)) {
                p->done=1;p->exit_status=0;
            }
            else if (cls==IDCMP_RAWKEY && code==ND_HELP_KEY) nd_prefs_help(p->screen);
            else if (cls == IDCMP_REFRESHWINDOW) GT_BeginRefresh(p->win);
            else if (cls == IDCMP_ACTIVEWINDOW) {
                if(p->update_page==2 && !p->dep_online && !p->dep_busy && !p->dep_probe_wait)
                    check_dependency_network(p);
                refresh_dock_controls(p);refresh_update_status(p);refresh_aminotis_status(p);refresh_dependencies(p);
            }
            else if(cls==IDCMP_INTUITICKS && ++p->update_ticks>=10){p->update_ticks=0;if(p->update_requested)--p->update_requested;refresh_update_status(p);refresh_aminotis_status(p);refresh_dependencies(p);}
            /* An EMPTY refresh is correct: all UI belongs to GadTools. */
            else if (cls == IDCMP_GADGETUP){
                if(id==G_DEP_SCROLL)scroll=1;
                else on_gadget(p,id,code);
            }
            if (cls == IDCMP_REFRESHWINDOW){if(p->update_page==2)paint_dependency_bars(p,1);GT_EndRefresh(p->win,TRUE);}
        }
        if(scroll&&!p->done)scroll_dependencies(p);
    }
}
static int command_page(int argc, char **argv, char *plugin, int plugin_size)
{
    int i, page=0;
    if (plugin_size>0) plugin[0]=0;
    for (i=1;i<argc;++i) {
        if (!strcmp(argv[i],"PAGE=ITEMS")) page=1;
        else if (!strcmp(argv[i],"PAGE=LAUNCHERS") ||
                 !strcmp(argv[i],"PAGE=DEFINED")) page=2;
        else if (!strcmp(argv[i],"PAGE=PLUGIN")) page=4;
        else if (!strcmp(argv[i],"PAGE=SPACER")) page=5;
        else if (!strcmp(argv[i],"PAGE=APPEARANCE")) page=3;
        else if (!strcmp(argv[i],"PAGE=DIAGNOSTICS") || !strcmp(argv[i],"PAGE=SUPPORT")) page=6;
        else if (!strcmp(argv[i],"PAGE=ADD")) page=7;
        else if (!strcmp(argv[i],"PAGE=ABOUT")) page=8;
        else if ((!strcmp(argv[i],"PAGE=TOOLS") || !strcmp(argv[i],"PAGE=DEPENDENCIES"))) page=11;
        else if (!strcmp(argv[i],"PAGE=UPDATE") || !strcmp(argv[i],"PAGE=UPDATES")) page=10;
        else if (!strcmp(argv[i],"PAGE=PLUGINMANAGER") ||
                 !strcmp(argv[i],"PAGE=PLUGINS")) page=9;
        else if (!strncmp(argv[i],"PLUGIN=",7) && plugin_size>0) {
            strncpy(plugin,argv[i]+7,plugin_size-1);
            plugin[plugin_size-1]=0;
        }
    }
    return page;
}

/* General, Appearance, Updates and bundled plugin settings do not need a
 * disk-wide plugin scan. Organize discovers additions once, when requested;
 * a focused third-party editor refreshes only its own installed schema. */
static int session_discovered;
static void prepare_plugin_page(int page,struct NDConfig *session,const char *plugin)
{
    if(page==1 && !session_discovered){
        (void)nd_discover_plugins(session,&nd_prefs_discovery);
        session_discovered=1;
    }else if(page==4 && plugin && *plugin &&
             !nd_manifest_bundled_id(nd_option_schema_id(session,plugin)) &&
             strcmp(nd_option_schema_id(session,plugin),ND_SCRIPT_SCHEMA)){
        struct NDPluginCatalogEntry *entry;
        entry=(struct NDPluginCatalogEntry *)AllocVec(sizeof(*entry),MEMF_PUBLIC);
        if(entry){
            if(nd_plugin_catalog_lookup(nd_option_schema_id(session,plugin),entry))
                (void)nd_manifest_merge(session,&entry->manifest,entry->command);
            FreeVec(entry);
        }
    }
}

static int run_child_pages(int page,int argc,char **argv,char *plugin)
{
    int result,defined_index=-1,return_from_add=0,ran_page;
    int add_return_page=1;
    char select_arg[32],plugin_arg[32];
    char *plugin_argv[3],*launcher_argv[3],*spacer_argv[3],*add_argv[3];
    while (page) {
        ran_page=page;
        {ND_TRACE_PHASE_BEGIN(t,"prefs.prepare_page");
         prepare_plugin_page(page,nd_prefs_shared_config,plugin);
         ND_TRACE_PHASE_END(t,"prefs.prepare_page");}
        if (page==1) {
            result=nd_dockitems_prefs_run(argc,argv,plugin,20,&defined_index);
        } else if (page==2) {
            launcher_argv[0]=argv[0];
            if (defined_index>=0) {
                sprintf(select_arg,"SELECTFULL=%d",defined_index);
                launcher_argv[1]=select_arg;
                launcher_argv[2]=(char *)"FOCUSED=1";
                result=nd_launcher_prefs_run(3,launcher_argv);
            } else result=nd_launcher_prefs_run(argc,argv);
            defined_index=-1;
        } else if (page==4) {
            if (!plugin[0]) strcpy(plugin,"CLOCK");
            plugin_argv[0]=argv[0];plugin_argv[1]=plugin;
            plugin_argv[2]=(char *)"FOCUSED=1";
            result=nd_plugin_prefs_run(3,plugin_argv);
        } else if (page==5) {
            spacer_argv[0]=argv[0];
            if (defined_index>=0) {
                sprintf(select_arg,"SELECTFULL=%d",defined_index);
                spacer_argv[1]=select_arg;
                spacer_argv[2]=(char *)"FOCUSED=1";
                result=nd_spacer_prefs_run(3,spacer_argv);
            } else result=nd_spacer_prefs_run(argc,argv);
            defined_index=-1;
        } else if (page==3) result=nd_appearance_prefs_run(argc,argv);
        else if (page==6) result=nd_diagnostics_prefs_run(argc,argv);
        else if (page==7) {
            if (add_return_page==9 && plugin[0]) {
                /* From the Plugin Manager: open Add Item on that plugin. */
                sprintf(plugin_arg,"PLUGIN=%.19s",plugin);
                add_argv[0]=argv[0];add_argv[1]=plugin_arg;
                add_argv[2]=(char *)"FOCUSED=1";
                result=nd_additem_prefs_run(3,add_argv);
            } else result=nd_additem_prefs_run(argc,argv);
        }
        else if (page==8) result=nd_about_prefs_run(argc,argv);
        else if (page==9)
            result=nd_pluginmanager_prefs_run(argc,argv,plugin,20);
        else return 20;
        if (ran_page==7 && return_from_add && result==0) {
            return_from_add=0;
            page=add_return_page;
            add_return_page=1;
            continue;
        }
        if (result==ND_PREF_NAV_GENERAL || result==ND_PREF_NAV_UPDATES || result==ND_PREF_NAV_DEPENDENCIES) return result;
        if (result==ND_PREF_NAV_APPEARANCE) page=3;
        else if (result==ND_PREF_NAV_ORGANIZE) page=1;
        else if (result==ND_PREF_NAV_LAUNCHER) page=2;
        else if (result==ND_PREF_NAV_DIAGNOSTICS) page=6;
        else if (result==ND_PREF_NAV_ABOUT) page=8;
        else if (result==ND_PREF_NAV_PLUGIN_MANAGER) page=9;
        else if (result==ND_PREF_NAV_PLUGINS) {
            page=4;
        } else if (result==ND_PREF_NAV_SPACER) {
            page=5;
        } else if (result==ND_PREF_NAV_ADD_ITEM) {
            return_from_add=1;
            add_return_page=ran_page==9 ? 9 : 1;
            page=7;
        } else return result;
    }
    return 20;
}

static int run_general_page(int argc,char **argv,struct NDConfig *session,
                            int *next_page,char *next_plugin,int plugin_size,int update_page)
{
    struct Prefs *p;
    int result=20,open_layouts=0,i;
    p = (struct Prefs *)AllocVec(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return 20;
    p->requested_visible=-1;p->update_page=update_page;
    { int a;
      for (a=1;a<argc;++a) if (!strcmp(argv[a],"LAYOUTS=1")) open_layouts=1;
      else if (!strncmp(argv[a],"SELECT=",7)) {
          char tail=0;int n=-1;
          if (sscanf(argv[a]+7,"%d%c",&n,&tail)==1 && n>=0 && n<ND_MAX_ITEMS)
              p->requested_visible=n;
      }
    }
    p->cfg=session;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    if (!IntuitionBase) goto finish;
    GadToolsBase = OpenLibrary("gadtools.library", 39);
    if (!GadToolsBase) goto finish;
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39);
    if (!GfxBase) goto finish;
    if (p->requested_visible>=0) {
        int full=nd_visible_to_full(p->cfg,p->requested_visible);
        if (full>=0) p->selected=full;
    }
    p->screen = LockPubScreen("Workbench");
    if (!p->screen) goto finish;
    if(update_page==2)for(i=0;i<ND_DEP_LAST;++i)read_effective_tool_path(p,i);
    {
        int opened;
        ND_TRACE_PHASE_BEGIN(t,"prefs.general_window");
        opened=open_editor(p);
        ND_TRACE_PHASE_END(t,"prefs.general_window");
        if(!opened){
            Printf("NovaDockPrefs requires a Workbench screen >=630x195.\n");
            goto finish;
        }
    }
    if(open_layouts&&!update_page)on_gadget(p,G_LAYOUTS,0);
    editor_loop(p);
    result = p->exit_status;
finish:
    if (next_page) *next_page=p->next_page;
    if (next_plugin && plugin_size>0) {
        strncpy(next_plugin,p->next_plugin,plugin_size-1);
        next_plugin[plugin_size-1]=0;
    }
    if (p->win) CloseWindow(p->win);
    if (p->gadgets) FreeGadgets(p->gadgets);
    if (p->vi) FreeVisualInfo(p->vi);
    if (p->screen) UnlockPubScreen(NULL, p->screen);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    FreeVec(p);
    GfxBase=NULL;GadToolsBase=NULL;IntuitionBase=NULL;
    return result;
}

/* vbcc's startup code grows the stack to this size when launched with less.
 * GadTools, ASL and the plugin catalogue scan all run on the main task. */
long __stack=32768;

/* Test/Cancel restores an exact, checksummed private snapshot. Avoid the
 * permanent-save machinery (and its repeated parsing) for this temporary
 * copy. Fall back to memory if T: cannot be written. */
static char nd_revert_path[80];
#define ND_REVERT_PATH nd_revert_path
static void revert_files(int remove_them,int *written,const struct NDConfig *cfg)
{
    static const char *suffixes[]={"",".bak",".old",".new",NULL};
    struct Process *self=(struct Process *)FindTask(NULL);
    APTR requesters=self->pr_WindowPtr;
    char path[96];
    int i;
    self->pr_WindowPtr=(APTR)-1L; /* T: may not be assigned */
    if (remove_them) {
        for (i=0;suffixes[i];++i) {
            sprintf(path,"%s%s",ND_REVERT_PATH,suffixes[i]);
            (void)DeleteFile((STRPTR)path);
        }
    } else *written=nd_prefs_snapshot_save(cfg,ND_REVERT_PATH);
    self->pr_WindowPtr=requesters;
}

int main(int argc, char **argv)
{
    struct NDConfig *session,*original=NULL;
    int result=20,parsing,page,snapshot=0;
    char plugin[20];
    if(argc==3&&!strcmp(argv[1],"TASK"))return nd_catalog_worker(argv[2]);
    ND_TRACE_INIT("prefs");
    session=(struct NDConfig *)AllocVec(sizeof(*session),MEMF_PUBLIC|MEMF_CLEAR);
    if (!session) return 20;
    {ND_TRACE_PHASE_BEGIN(t,"prefs.sync_settings");
     (void)nd_control_sync_settings();ND_TRACE_PHASE_END(t,"prefs.sync_settings");}
    {ND_TRACE_PHASE_BEGIN(t,"prefs.load_config");
     parsing=nd_load_effective(session);ND_TRACE_PHASE_END(t,"prefs.load_config");}
    if (parsing>0) {
        Printf("NovaDockPrefs: configuration has %ld invalid line(s).\n",(LONG)parsing);
        FreeVec(session);return 20;
    }
    sprintf(nd_revert_path,"T:NovaDockPrefs-%08lx.snapshot",(unsigned long)FindTask(NULL));
    session_discovered=0;
    memset(&nd_prefs_discovery,0,sizeof(nd_prefs_discovery));
    {ND_TRACE_PHASE_BEGIN(t,"prefs.preview_snapshot");
     revert_files(0,&snapshot,session);ND_TRACE_PHASE_END(t,"prefs.preview_snapshot");}
    if (!snapshot) {
        original=(struct NDConfig *)AllocVec(sizeof(*original),MEMF_PUBLIC);
        if (!original) {FreeVec(session);return 20;}
        *original=*session;
    }
    nd_prefs_shared_config=session;
    nd_prefs_shared_original=original;
    nd_prefs_shared_dirty=0;
    nd_prefs_preview_active=0;
    page=command_page(argc,argv,plugin,sizeof(plugin));
    for (;;) {
        ND_TRACE_PAGE(page,page==4 ? nd_option_schema_id(session,plugin):NULL);
        if (page && page!=10 && page!=11) {
            result=run_child_pages(page,argc,argv,plugin);
            if (result==ND_PREF_NAV_GENERAL) {page=0;continue;}
            if (result==ND_PREF_NAV_UPDATES) {page=10;continue;}
            if (result==ND_PREF_NAV_DEPENDENCIES) {page=11;continue;}
            break;
        }
        {int update_page=page==11 ? 2:page==10;page=0;
        result=run_general_page(argc,argv,session,&page,plugin,sizeof(plugin),update_page);}
        if(page==-1){page=0;continue;}
        if (page) continue;
        break;
    }
    if (nd_prefs_preview_active) {
        /* The session is finished with, so its buffer can hold the
         * restored settings. */
        const struct NDConfig *restore=original;
        if (!restore && nd_prefs_snapshot_load(session,ND_REVERT_PATH))
            restore=session;
        create_settings_dir("ENV:NovaDock");
        if (restore && nd_control_write_config(restore,"ENV:NovaDock/novadock.cfg"))
            nd_control_reload();
    }
    if (snapshot) revert_files(1,&snapshot,NULL);
    nd_prefs_shared_config=NULL;nd_prefs_shared_original=NULL;
    nd_prefs_preview_active=0;
    if (original) FreeVec(original);
    FreeVec(session);
    return result;
}
