#include "nd_control_client.h"
/* Modal named-layout manager used by the General Preferences page. */
#define IntuitionBase NDLayoutsIntuitionBase
#define GadToolsBase NDLayoutsGadToolsBase
#define AslBase NDLayoutsAslBase
#include <exec/types.h>
#include <exec/lists.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <libraries/asl.h>
#include <proto/asl.h>
#include <proto/exec.h>
#include <proto/alib.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <stdio.h>
#include <string.h>
#include "nd_config.h"
#include "nd_layout_profiles.h"
#include "nd_theme.h"
#include "nd_prefs_session.h"
#include "nd_prefs_layout.h"
#include "nd_prefs_help.h"

#define L_LIST 500
#define L_NAME 501
#define L_LOAD 502
#define L_SAVE 503
#define L_RENAME 504
#define L_DELETE 505
#define L_CLOSE 506
#define L_IMPORT 507
#define L_EXPORT 508
#define L_SAVE_PROFILE 509
#define L_ROOT "ENVARC:NovaDock/Layouts"

struct IntuitionBase *IntuitionBase=NULL;
struct Library *GadToolsBase=NULL;
struct Library *AslBase=NULL;

struct LayoutPage {
    struct NDConfig *cfg;
    struct Screen *screen;
    struct Window *win;
    APTR vi;
    struct Gadget *gadgets,*last,*list_gad,*name_gad;
    struct NDPrefsLayout layout;
    struct List rows;
    struct Node nodes[ND_LAYOUT_MAX_PROFILES];
    char names[ND_LAYOUT_MAX_PROFILES][ND_LAYOUT_NAME_LEN];
    int count,selected,done,loaded;
};

static void ng_init(struct LayoutPage *p,struct NewGadget *ng,int x,int y,
                    int w,int h,int id,STRPTR text)
{
    memset(ng,0,sizeof(*ng));
    ng->ng_LeftEdge=nd_prefs_layout_x(&p->layout,x);
    ng->ng_TopEdge=nd_prefs_layout_y(&p->layout,y);
    ng->ng_Width=nd_prefs_layout_w(&p->layout,w);
    ng->ng_Height=nd_prefs_layout_h(&p->layout,h);
    ng->ng_GadgetID=id;ng->ng_GadgetText=text;ng->ng_VisualInfo=p->vi;
    ng->ng_TextAttr=p->screen->Font;ng->ng_Flags=PLACETEXT_LEFT;
}
static struct Gadget *button(struct LayoutPage *p,int x,int y,int w,int id,
                             STRPTR text)
{
    struct NewGadget ng;
    ng_init(p,&ng,x,y,w,16,id,text);ng.ng_Flags=PLACETEXT_IN;
    ng.ng_Width=nd_prefs_layout_button_width(&p->layout,w,text);
    p->last=CreateGadget(BUTTON_KIND,p->last,&ng,TAG_DONE);
    return p->last;
}
static void status(struct LayoutPage *p,const char *text)
{
    SetWindowTitles(p->win,(STRPTR)text,(STRPTR)-1);
}
static int confirm(struct LayoutPage *p,const char *text)
{
    struct EasyStruct request;
    memset(&request,0,sizeof(request));request.es_StructSize=sizeof(request);
    request.es_Title=(STRPTR)"NovaDock Layouts";
    request.es_TextFormat=(STRPTR)text;
    request.es_GadgetFormat=(STRPTR)"Continue|Cancel";
    return EasyRequestArgs(p->win,&request,NULL,NULL)==1;
}
static int file_exists(const char *path)
{
    struct Process *self=(struct Process *)FindTask(NULL);
    APTR requesters=self->pr_WindowPtr;
    BPTR lock;
    self->pr_WindowPtr=(APTR)-1L;
    lock=Lock((STRPTR)path,ACCESS_READ);
    self->pr_WindowPtr=requesters;
    if (!lock) return 0;UnLock(lock);return 1;
}
static void make_dirs(void)
{
    BPTR lock=CreateDir("ENVARC:NovaDock");if (lock) UnLock(lock);
    lock=CreateDir(L_ROOT);if (lock) UnLock(lock);
}
static int has_cfg_suffix(const char *name)
{
    unsigned int n=(unsigned int)strlen(name);
    if (n<5) return 0;
    return name[n-4]=='.' &&
        (name[n-3]=='c' || name[n-3]=='C') &&
        (name[n-2]=='f' || name[n-2]=='F') &&
        (name[n-1]=='g' || name[n-1]=='G');
}
static void sort_names(struct LayoutPage *p)
{
    int i,j;
    char swap[ND_LAYOUT_NAME_LEN];
    for (i=0;i<p->count;++i) for (j=i+1;j<p->count;++j) {
        if (strcmp(p->names[i],p->names[j])>0) {
            strcpy(swap,p->names[i]);strcpy(p->names[i],p->names[j]);
            strcpy(p->names[j],swap);
        }
    }
}
static void scan_layouts(struct LayoutPage *p)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    p->count=0;make_dirs();lock=Lock(L_ROOT,ACCESS_READ);
    if (!lock) return;
    fib=(struct FileInfoBlock *)AllocDosObject(DOS_FIB,NULL);
    if (fib && Examine(lock,fib)) while (ExNext(lock,fib)) {
        unsigned int n;
        if (fib->fib_DirEntryType>=0 || !has_cfg_suffix(fib->fib_FileName) ||
            p->count>=ND_LAYOUT_MAX_PROFILES) continue;
        n=(unsigned int)strlen(fib->fib_FileName)-4;
        if (n>=ND_LAYOUT_NAME_LEN) n=ND_LAYOUT_NAME_LEN-1;
        memcpy(p->names[p->count],fib->fib_FileName,n);
        p->names[p->count][n]=0;
        if (nd_layout_name_valid(p->names[p->count])) ++p->count;
    }
    if (fib) FreeDosObject(DOS_FIB,fib);UnLock(lock);sort_names(p);
}
static void build_rows(struct LayoutPage *p)
{
    int i;
    NewList(&p->rows);
    for (i=0;i<p->count;++i) {
        memset(&p->nodes[i],0,sizeof(struct Node));
        p->nodes[i].ln_Name=p->names[i];AddTail(&p->rows,&p->nodes[i]);
    }
    if (p->selected>=p->count) p->selected=p->count-1;
}
static void refresh_rows(struct LayoutPage *p,const char *select_name)
{
    int i;
    GT_SetGadgetAttrs(p->list_gad,p->win,NULL,GTLV_Labels,~0UL,TAG_DONE);
    scan_layouts(p);
    if (select_name) for (i=0;i<p->count;++i)
        if (!strcmp(p->names[i],select_name)) {p->selected=i;break;}
    build_rows(p);
    GT_SetGadgetAttrs(p->list_gad,p->win,NULL,
        GTLV_Labels,(ULONG)&p->rows,
        GTLV_Selected,(ULONG)(p->selected<0 ? ~0UL:p->selected),TAG_DONE);
}
static const char *entered_name(struct LayoutPage *p)
{
    STRPTR value=NULL;
    GT_GetGadgetAttrs(p->name_gad,p->win,NULL,GTST_String,(ULONG)&value,TAG_DONE);
    return value ? (const char *)value : "";
}
static void choose_row(struct LayoutPage *p,int row)
{
    if (row<0 || row>=p->count) return;
    p->selected=row;
    GT_SetGadgetAttrs(p->name_gad,p->win,NULL,
                      GTST_String,(ULONG)p->names[row],TAG_DONE);
}
static int selected_path(struct LayoutPage *p,char *path,unsigned int size)
{
    if (p->selected<0 || p->selected>=p->count) return 0;
    return nd_layout_profile_path(path,size,L_ROOT,p->names[p->selected]);
}
static void save_layout(struct LayoutPage *p)
{
    const char *value=entered_name(p);
    char name[ND_LAYOUT_NAME_LEN],path[300];
    strncpy(name,value,sizeof(name)-1);name[sizeof(name)-1]=0;
    if (!nd_layout_name_valid(name) ||
        !nd_layout_profile_path(path,sizeof(path),L_ROOT,name)) {
        status(p,"Named Layouts - use letters, numbers, spaces, - or _");
        DisplayBeep(p->screen);return;
    }
    make_dirs();
    if (file_exists(path) && !confirm(p,"Replace the existing named layout?"))
        return;
    if (!nd_control_write_config(p->cfg,path)) {
        status(p,"Named Layouts - could not save layout");
        DisplayBeep(p->screen);return;
    }
    refresh_rows(p,name);status(p,"Named Layouts - layout saved");
}
static void load_layout(struct LayoutPage *p)
{
    struct NDConfig *saved;
    char path[300];int parsed;
    if (!selected_path(p,path,sizeof(path))) {
        status(p,"Named Layouts - select a layout first");return;
    }
    if (ND_PREFS_IS_DIRTY() &&
        !confirm(p,"Replace the pending dock arrangement with this layout?"))
        return;
    saved=(struct NDConfig *)AllocVec(sizeof(*saved),MEMF_PUBLIC|MEMF_CLEAR|MEMF_REVERSE);
    if (!saved) {status(p,"Named Layouts - not enough memory");return;}
    parsed=nd_load_config(saved,path);
    if (parsed!=0 || !nd_layout_apply(p->cfg,saved)) {
        status(p,"Named Layouts - layout file is invalid");
        DisplayBeep(p->screen);FreeVec(saved);return;
    }
    FreeVec(saved);ND_PREFS_MARK_DIRTY();p->loaded=1;p->done=1;
}
static void rename_layout(struct LayoutPage *p)
{
    const char *value=entered_name(p);
    char name[ND_LAYOUT_NAME_LEN],old_path[300],new_path[300];
    strncpy(name,value,sizeof(name)-1);name[sizeof(name)-1]=0;
    if (!selected_path(p,old_path,sizeof(old_path))) {
        status(p,"Named Layouts - select a layout first");return;
    }
    if (!nd_layout_name_valid(name) ||
        !nd_layout_profile_path(new_path,sizeof(new_path),L_ROOT,name)) {
        status(p,"Named Layouts - invalid new name");DisplayBeep(p->screen);return;
    }
    if (!strcmp(old_path,new_path)) return;
    if (file_exists(new_path)) {
        status(p,"Named Layouts - that name already exists");
        DisplayBeep(p->screen);return;
    }
    if (!Rename(old_path,new_path)) {
        status(p,"Named Layouts - could not rename layout");
        DisplayBeep(p->screen);return;
    }
    refresh_rows(p,name);status(p,"Named Layouts - layout renamed");
}
static void delete_layout(struct LayoutPage *p)
{
    char path[300];
    if (!selected_path(p,path,sizeof(path))) {
        status(p,"Named Layouts - select a layout first");return;
    }
    if (!confirm(p,"Delete the selected named layout?")) return;
    if (!DeleteFile(path)) {
        status(p,"Named Layouts - could not delete layout");
        DisplayBeep(p->screen);return;
    }
    p->selected=-1;refresh_rows(p,NULL);
    GT_SetGadgetAttrs(p->name_gad,p->win,NULL,GTST_String,(ULONG)"",TAG_DONE);
    status(p,"Named Layouts - layout deleted");
}
static int choose_transfer_file(struct LayoutPage *p,int save,char *path)
{
    struct FileRequester *request;
    int chosen=0;
    if (!AslBase) {
        status(p,"Named Layouts - file requester unavailable");
        return 0;
    }
    request=(struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_Window,(ULONG)p->win,ASLFR_SleepWindow,TRUE,
        ASLFR_TitleText,(ULONG)(save ? "Export dock profile" : "Import dock profile"),
        ASLFR_InitialFile,(ULONG)(save ? "NovaDock-profile.cfg" : ""),
        ASLFR_DoSaveMode,save,TAG_DONE);
    if (!request) return 0;
    if (AslRequest(request,NULL) && request->fr_File[0] &&
        strlen(request->fr_Drawer)<300) {
        strcpy(path,request->fr_Drawer);
        chosen=AddPart(path,request->fr_File,300)!=0;
    }
    FreeAslRequest(request);
    return chosen;
}

static int installed_component(const char *relative)
{
    static const char *const roots[]={"PROGDIR:","NovaDock:","SYS:NovaDock",
        "SYS:Utilities/NovaDock","Bin:NovaDock",NULL};
    char path[300];
    int i;
    if (strchr(relative,':')) return file_exists(relative);
    for (i=0;roots[i];++i) {
        strcpy(path,roots[i]);
        if (AddPart(path,(STRPTR)relative,sizeof(path)) && file_exists(path))
            return 1;
    }
    return 0;
}

struct ProfileReview {
    struct LayoutPage page;
    struct Node rows[ND_MAX_ITEMS*2+2];
    char lines[ND_MAX_ITEMS*2+2][ND_COMMAND_LEN+48];
    struct Gadget *from_gad,*to_gad;
    unsigned int count;
};

static void review_line(struct ProfileReview *review,const char *text)
{
    unsigned int i=review->count++;
    struct Node *node=&review->rows[i];
    strcpy(review->lines[i],text);
    node->ln_Name=review->lines[i];
    AddTail(&review->page.rows,node);
}

static void refresh_review(struct ProfileReview *review,const struct NDConfig *source,
                           const struct NDConfig *working)
{
    struct LayoutPage *p=&review->page;
    char line[ND_COMMAND_LEN+48],theme_file[80],edge[ND_CONFIG_VALUE_LEN];
    const char *theme=nd_config_theme_id(working);
    int i,missing;
    GT_SetGadgetAttrs(p->list_gad,p->win,NULL,GTLV_Labels,~0UL,TAG_DONE);
    NewList(&p->rows);
    review->count=0;
    nd_config_get(working,"SIDE",edge,sizeof(edge));
    sprintf(theme_file,"Themes/%s/theme.cfg",theme);
    missing=nd_theme_index_from_id(theme)<0 && !installed_component(theme_file);
    sprintf(line,"Edge: %.16s   Rows: %d   Theme: %.39s%s",
        edge,working->rows,theme,missing ? " (missing)" : "");
    review_line(review,line);
    for (i=0;i<working->count;++i) {
        const struct NDItem *item=&working->items[i];
        if (item->transient) continue;
        if (item->kind==ND_ITEM_PLUGIN) {
            if (!item->enabled) continue;
            missing=!installed_component(item->command);
            sprintf(line,"%.31s%s",item->label,missing ? " (missing plugin)" : "");
        } else {
            sprintf(line,"%.31s%s%s",item->label,item->command[0] ? ": " : "",
                    item->command);
        }
        if (strcmp(source->items[i].command,item->command)) {
            sprintf(line,"%.31s was: %s",item->label,source->items[i].command);
            review_line(review,line);
            sprintf(line,"             New: %s",item->command);
        }
        review_line(review,line);
    }
    GT_SetGadgetAttrs(p->list_gad,p->win,NULL,GTLV_Labels,(ULONG)&p->rows,TAG_DONE);
}

static struct Gadget *review_field(struct LayoutPage *p,int x,STRPTR label)
{
    struct NewGadget ng;
    ng_init(p,&ng,x,117,146,16,0,label);
    p->last=CreateGadget(STRING_KIND,p->last,&ng,
        GTST_MaxChars,ND_COMMAND_LEN-1,GA_TabCycle,TRUE,TAG_DONE);
    return p->last;
}

static int review_profile(struct LayoutPage *parent,const struct NDConfig *source,
                          struct NDConfig *working)
{
    struct ProfileReview *review;
    struct LayoutPage *p;
    struct NewGadget ng;
    struct IntuiMessage *message;
    char previous_from[ND_COMMAND_LEN]="",previous_to[ND_COMMAND_LEN]="";
    int done=0,save=0,fx=8,fy=8;
    review=(struct ProfileReview *)AllocVec(sizeof(*review),MEMF_PUBLIC|MEMF_CLEAR);
    if (!review) return 0;
    p=&review->page;
    p->screen=parent->screen;
    if (p->screen->RastPort.Font) {
        fx=p->screen->RastPort.Font->tf_XSize;
        fy=p->screen->RastPort.Font->tf_YSize;
    }
    nd_prefs_layout_init(&p->layout,fx,fy,p->screen->Width,p->screen->Height,
                         p->screen->BarHeight,500,174);
    if (!nd_prefs_layout_fits(&p->layout,10,12)) goto cleanup;
    p->vi=GetVisualInfo(p->screen,TAG_DONE);
    if (!p->vi || !CreateContext(&p->gadgets)) goto cleanup;
    p->last=p->gadgets;
    NewList(&p->rows);
    ng_init(p,&ng,14,30,470,75,0,"Dock profile preview");
    ng.ng_Flags=PLACETEXT_ABOVE;
    p->list_gad=p->last=CreateGadget(LISTVIEW_KIND,p->last,&ng,
        GTLV_Labels,(ULONG)&p->rows,GTLV_ReadOnly,TRUE,TAG_DONE);
    if (!p->last || !(review->from_gad=review_field(p,64,"From:")) ||
        !(review->to_gad=review_field(p,270,"To:")) ||
        !button(p,14,143,170,1,"Preview path changes") ||
        !button(p,274,143,110,2,"Save profile") ||
        !button(p,394,143,90,3,"Cancel")) goto cleanup;
    p->win=OpenWindowTags(NULL,WA_PubScreen,(ULONG)p->screen,
        WA_Left,nd_prefs_layout_left(&p->layout),WA_Top,nd_prefs_layout_top(&p->layout),
        WA_Width,p->layout.window_width,WA_Height,p->layout.window_height,
        WA_Title,(ULONG)"Review profile - optional From: and To: paths",
        WA_Gadgets,(ULONG)p->gadgets,WA_DragBar,TRUE,WA_Activate,TRUE,
        WA_DepthGadget,TRUE,WA_CloseGadget,TRUE,
        WA_IDCMP,LISTVIEWIDCMP|IDCMP_CLOSEWINDOW|IDCMP_REFRESHWINDOW|IDCMP_RAWKEY,
        WA_Flags,WFLG_SMART_REFRESH|WFLG_ACTIVATE,TAG_DONE);
    if (!p->win) goto cleanup;
    refresh_review(review,source,working);
    GT_RefreshWindow(p->win,NULL);
    while (!done) {
        Wait(1UL<<p->win->UserPort->mp_SigBit);
        while ((message=GT_GetIMsg(p->win->UserPort))!=NULL) {
            ULONG cls=message->Class;
            UWORD code=message->Code;
            UWORD id=cls==IDCMP_GADGETUP && message->IAddress ?
                ((struct Gadget *)message->IAddress)->GadgetID : 0;
            GT_ReplyIMsg(message);
            if (cls==IDCMP_CLOSEWINDOW || (cls==IDCMP_RAWKEY && code==0x45) || id==3) {
                done=1;break;
            }
            if (cls==IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(p->win);GT_EndRefresh(p->win,TRUE);
            }
            if (id==1 || id==2) {
                STRPTR from=NULL,to=NULL;
                int changed;
                GT_GetGadgetAttrs(review->from_gad,p->win,NULL,GTST_String,(ULONG)&from,TAG_DONE);
                GT_GetGadgetAttrs(review->to_gad,p->win,NULL,GTST_String,(ULONG)&to,TAG_DONE);
                if (!from || !to) continue;
                if (id==2) {
                    if (!strcmp(from,previous_from) && !strcmp(to,previous_to)) {
                        done=save=1;break;
                    }
                    status(p,"Review profile - preview the edited paths before saving");
                    continue;
                }
                memcpy(working,source,sizeof(*working));
                changed=*from || *to ? nd_layout_remap(working,from,to) : 0;
                if (changed<0) {
                    if (previous_from[0])
                        (void)nd_layout_remap(working,previous_from,previous_to);
                    status(p,"Review profile - use volume or drawer paths that fit");
                    continue;
                }
                strcpy(previous_from,from);strcpy(previous_to,to);
                refresh_review(review,source,working);
                status(p,changed ? "Review profile - scroll to see changed paths" :
                    "Review profile - no paths changed");
            }
        }
    }
cleanup:
    if (p->win) CloseWindow(p->win);
    if (p->gadgets) FreeGadgets(p->gadgets);
    if (p->vi) FreeVisualInfo(p->vi);
    FreeVec(review);
    return save;
}

static int write_profile_file(const struct NDConfig *config,const char *path)
{
    struct Process *self=(struct Process *)FindTask(NULL);
    APTR requesters=self->pr_WindowPtr;
    int written;
    self->pr_WindowPtr=(APTR)-1L;
    written=nd_write_config(config,path);
    self->pr_WindowPtr=requesters;
    return written;
}

static void save_current_profile(struct LayoutPage *p)
{
    const char *name=entered_name(p);
    struct NDConfig *snapshot;
    char path[300];
    BPTR lock;
    if (!nd_profile_path(name,path,sizeof(path))) {
        status(p,"Dock Profiles - enter a profile name (up to 24 characters)");
        return;
    }
    make_dirs();
    lock=CreateDir(ND_PROFILE_DIR);
    if (lock) UnLock(lock);
    if (file_exists(path)) {
        status(p,"Dock Profiles - name already exists; choose another");
        return;
    }
    snapshot=(struct NDConfig *)AllocVec(sizeof(*snapshot),MEMF_PUBLIC|MEMF_REVERSE);
    if (!snapshot) { status(p,"Dock Profiles - not enough memory");return; }
    memcpy(snapshot,p->cfg,sizeof(*snapshot));
    strcpy(snapshot->profile,name);
    status(p,write_profile_file(snapshot,path) ? "Dock Profiles - current dock saved" :
                                             "Dock Profiles - could not save profile");
    FreeVec(snapshot);
}

static void transfer_profile(struct LayoutPage *p,int save)
{
    struct NDConfig *source,*portable;
    const char *entered=entered_name(p);
    char name[ND_PROFILE_LEN],profile[300],file[300];
    if (!nd_profile_name_valid(entered) ||
        !nd_profile_path(entered,profile,sizeof(profile))) {
        status(p,"Dock Profiles - enter a profile name (up to 24 characters)");
        return;
    }
    strcpy(name,entered);
    if (save && !file_exists(profile)) {
        status(p,"Dock Profiles - no saved profile with that name");
        return;
    }
    if (!save && file_exists(profile)) {
        status(p,"Dock Profiles - name already exists; choose a different name");
        return;
    }
    if (!choose_transfer_file(p,save,file)) return;
    if (save && file_exists(file)) {
        status(p,"Dock Profiles - choose a new export filename");
        return;
    }
    source=(struct NDConfig *)AllocVec(sizeof(*source),MEMF_PUBLIC|MEMF_REVERSE);
    portable=(struct NDConfig *)AllocVec(sizeof(*portable),MEMF_PUBLIC|MEMF_REVERSE);
    if (!source || !portable) {
        status(p,"Dock Profiles - not enough memory");
        goto done;
    }
    if (nd_load_config(source,save ? profile : file)!=0 ||
        !nd_layout_portable(portable,source)) {
        status(p,"Dock Profiles - invalid profile file");
        goto done;
    }
    if (save) {
        status(p,!file_exists(file) && write_profile_file(portable,file) ?
            "Dock Profiles - profile exported" :
            "Dock Profiles - export failed; check write protection and free space");
        goto done;
    }
    memcpy(source,portable,sizeof(*source));
    if (!review_profile(p,source,portable)) goto done;
    make_dirs();
    {
        BPTR lock=CreateDir(ND_PROFILE_DIR);
        if (lock) UnLock(lock);
    }
    /* Seed machine-local settings from this Amiga, never from the import. */
    memcpy(source,p->cfg,sizeof(*source));
    if (!nd_layout_apply(source,portable)) goto done;
    source->colourful_icons=portable->colourful_icons;
    source->background_transparency=portable->background_transparency;
    source->theme_artwork=portable->theme_artwork;
    source->drag_bar=portable->drag_bar;
    source->hover_animation=portable->hover_animation;
    source->wallpaper_match=portable->wallpaper_match;
    strcpy(source->profile,name);
    status(p,!file_exists(profile) && write_profile_file(source,profile) ?
        "Dock Profiles - imported; switch from the dock menu" :
        "Dock Profiles - import failed or name already exists");
done:
    if (portable) FreeVec(portable);
    if (source) FreeVec(source);
}

static int open_page(struct LayoutPage *p)
{
    struct NewGadget ng;
    int x,y,width,height,font_x=8,font_y=8;
    if (p->screen->RastPort.Font) {
        font_x=p->screen->RastPort.Font->tf_XSize;
        font_y=p->screen->RastPort.Font->tf_YSize;
    }
    nd_prefs_layout_init(&p->layout,font_x,font_y,
        p->screen->Width,p->screen->Height,p->screen->BarHeight,500,175);
    if (!nd_prefs_layout_fits(&p->layout,10,12)) return 0;
    width=p->layout.window_width;height=p->layout.window_height;
    x=nd_prefs_layout_left(&p->layout);y=nd_prefs_layout_top(&p->layout);
    p->vi=GetVisualInfo(p->screen,TAG_DONE);
    if (!p->vi || !CreateContext(&p->gadgets)) return 0;
    p->last=p->gadgets;p->selected=-1;scan_layouts(p);build_rows(p);
    ng_init(p,&ng,15,29,195,105,L_LIST,"Saved layouts");
    ng.ng_Flags=PLACETEXT_ABOVE;
    p->list_gad=p->last=CreateGadget(LISTVIEW_KIND,p->last,&ng,
        GTLV_Labels,(ULONG)&p->rows,GTLV_Selected,~0UL,TAG_DONE);
    if (!p->last) return 0;
    ng_init(p,&ng,300,29,175,16,L_NAME,"Name:");
    p->name_gad=p->last=CreateGadget(STRING_KIND,p->last,&ng,
        GTST_String,(ULONG)"",GTST_MaxChars,ND_LAYOUT_NAME_LEN-1,
        GA_TabCycle,TRUE,TAG_DONE);
    if (!p->last || !button(p,230,56,115,L_LOAD,"Load") ||
        !button(p,355,56,120,L_SAVE,"Save current") ||
        !button(p,230,82,115,L_RENAME,"Rename") ||
        !button(p,355,82,120,L_DELETE,"Delete") ||
        !button(p,230,104,120,L_IMPORT,"Import profile") ||
        !button(p,355,104,120,L_EXPORT,"Export profile") ||
        !button(p,230,130,120,L_SAVE_PROFILE,"Save profile") ||
        !button(p,355,130,120,L_CLOSE,"Close")) return 0;
    p->win=OpenWindowTags(NULL,WA_PubScreen,(ULONG)p->screen,
        WA_Left,x,WA_Top,y,WA_Width,width,WA_Height,height,
        WA_Title,(ULONG)"NovaDock Preferences - Named Layouts",
        WA_Gadgets,(ULONG)p->gadgets,WA_DragBar,TRUE,WA_Activate,TRUE,
        WA_DepthGadget,TRUE,WA_CloseGadget,TRUE,
        WA_IDCMP,LISTVIEWIDCMP|IDCMP_CLOSEWINDOW|IDCMP_REFRESHWINDOW|IDCMP_RAWKEY,
        WA_Flags,WFLG_SMART_REFRESH|WFLG_ACTIVATE,TAG_DONE);
    if (!p->win) return 0;GT_RefreshWindow(p->win,NULL);return 1;
}

int nd_layout_prefs_run(struct NDConfig *cfg,struct Screen *screen)
{
    struct LayoutPage *p;struct IntuiMessage *msg;
    ULONG cls;UWORD id,code;int loaded=0;
    p=(struct LayoutPage *)AllocVec(sizeof(*p),MEMF_PUBLIC|MEMF_CLEAR);
    if (!p) return 0;p->cfg=cfg;p->screen=screen;
    IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",39);
    GadToolsBase=OpenLibrary("gadtools.library",39);
    AslBase=OpenLibrary("asl.library",37);
    if (!IntuitionBase || !GadToolsBase || !open_page(p)) goto done;
    while (!p->done) {
        Wait(1UL<<p->win->UserPort->mp_SigBit);
        while ((msg=GT_GetIMsg(p->win->UserPort))!=NULL) {
            cls=msg->Class;code=msg->Code;
            id=msg->IAddress ? ((struct Gadget *)msg->IAddress)->GadgetID:0;
            GT_ReplyIMsg(msg);
            if (cls==IDCMP_CLOSEWINDOW || (cls==IDCMP_RAWKEY && code==0x45)) p->done=1;
            else if (cls==IDCMP_RAWKEY && code==ND_HELP_KEY) nd_prefs_help(p->screen);
            else if (cls==IDCMP_REFRESHWINDOW) {
                GT_BeginRefresh(p->win);GT_EndRefresh(p->win,TRUE);
            } else if (cls==IDCMP_GADGETUP) {
                if (id==L_LIST) choose_row(p,code);
                else if (id==L_LOAD) load_layout(p);
                else if (id==L_SAVE) save_layout(p);
                else if (id==L_RENAME) rename_layout(p);
                else if (id==L_DELETE) delete_layout(p);
                else if (id==L_IMPORT || id==L_EXPORT) transfer_profile(p,id==L_EXPORT);
                else if (id==L_SAVE_PROFILE) save_current_profile(p);
                else if (id==L_CLOSE) p->done=1;
            }
        }
    }
    loaded=p->loaded;
done:
    if (p->win) CloseWindow(p->win);
    if (p->gadgets) FreeGadgets(p->gadgets);
    if (p->vi) FreeVisualInfo(p->vi);
    if (AslBase) CloseLibrary(AslBase);
    AslBase=NULL;
    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    FreeVec(p);GadToolsBase=NULL;IntuitionBase=NULL;return loaded;
}
