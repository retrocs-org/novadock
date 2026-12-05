/* Native GadTools browser: listings, categories, details and full readmes. */
#include <libraries/gadtools.h>
#include <libraries/asl.h>
#include <graphics/text.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <proto/asl.h>
struct IntuitionBase *IntuitionBase=NULL;struct GfxBase *GfxBase=NULL;
struct Library *GadToolsBase=NULL,*AslBase=NULL;
#define AM_ROWS 512
#define AM_QUEUE_LIMIT 8
#define AM_VISIBLE_TRANSFERS 4
#define AM_QUEUE_ROW_TOP 4
#define AM_QUEUE_ROW_HEIGHT 16
#define AM_QUEUE_SCROLL_RIGHT 28
#define AM_QUEUE_ICON_RIGHT 96
#define AM_QUEUE_ICON_WIDTH 24
#define AM_QUEUE_ICON_HEIGHT 14
#define AM_QUEUE_ICON_PITCH 26
struct AMWindow {struct Screen *screen;struct Window *window;struct Gadget *gadgets,*list,*query,*queue_scroll,*readme,*retry,*cancel;struct Gadget queue_actions[AM_VISIBLE_TRANSFERS*2];struct Image action_images[2];UWORD *action_pixels;unsigned char actions_attached[AM_VISIBLE_TRANSFERS];struct TextFont *font;APTR visual;struct List labels;struct Node nodes[AM_ROWS];char rows[AM_ROWS][160];int count,selected,width,height,list_width,panel_top,panel_bottom,queue_top,queue_rows,queue_height;char status[128],summary[128],filename[ND_AMINET_PATH],source[160],destination[240],transfer_state[28];};
static struct AMWindow *ui;
static void am_draw_queue(void);
static void am_status(const char *text)
{
 struct RastPort *rp;struct DrawInfo *di;struct TextExtent fit;ULONG n;
 UWORD bg=0,fg=1;
 if(!ui||!ui->window)return;
 if(text!=ui->status)strncpy(ui->status,text,sizeof(ui->status)-1);
 ui->status[sizeof(ui->status)-1]=0;rp=ui->window->RPort;SetFont(rp,ui->font);
 di=GetScreenDrawInfo(ui->screen);
 if(di){bg=di->dri_Pens[BACKGROUNDPEN];fg=di->dri_Pens[TEXTPEN];FreeScreenDrawInfo(ui->screen,di);}
 SetDrMd(rp,JAM1);SetAPen(rp,bg);RectFill(rp,8,ui->height-20,ui->width-9,ui->height-7);
 SetAPen(rp,fg);
 n=TextFit(rp,ui->status,strlen(ui->status),&fit,NULL,1,ui->width-20,12);
 Move(rp,10,ui->height-11);Text(rp,ui->status,n);
}
static void am_detach(void){if(ui)GT_SetGadgetAttrs(ui->list,ui->window,NULL,GTLV_Labels,~0UL,TAG_DONE);}
static void am_clear(void){am_detach();NewList(&ui->labels);ui->count=0;ui->selected=-1;}
static void am_row(const char *text)
{int n=ui->count;if(n>=AM_ROWS)return;strncpy(ui->rows[n],text,159);ui->rows[n][159]=0;ui->nodes[n].ln_Name=ui->rows[n];AddTail(&ui->labels,&ui->nodes[n]);++ui->count;}
static void am_attach(void){GT_SetGadgetAttrs(ui->list,ui->window,NULL,GTLV_Labels,(ULONG)&ui->labels,GTLV_Top,0,GTLV_Selected,~0UL,TAG_DONE);}
static unsigned int am_panel_line(struct RastPort *rp,int x,int y,int width,const char *label)
{
 struct TextExtent fit;unsigned int n;
 n=TextFit(rp,(STRPTR)label,strlen(label),&fit,NULL,1,width,12);
 if(n){Move(rp,x,y);Text(rp,(STRPTR)label,n);}
 return n;
}
static int am_panel_wrap(struct RastPort *rp,int x,int y,int width,int bottom,const char *line)
{
 struct TextExtent fit;
 while(*line&&y<bottom){
  unsigned int n=TextFit(rp,(STRPTR)line,strlen(line),&fit,NULL,1,width,12);
  if(!n)break;
  if(line[n]&&line[n]!=' '){
   unsigned int split=n;
   while(split&&line[split-1]!=' ')--split;
   if(split)n=split;
  }
  Move(rp,x,y);Text(rp,(STRPTR)line,n);
  line+=n;while(*line==' ')++line;y+=10;
 }
 return y;
}
static void am_panel(void)
{
 struct RastPort *rp;struct DrawInfo *di;UWORD bg=0,fg=1;
 int x,y,width,bottom;
 if(!ui||!ui->window)return;
 rp=ui->window->RPort;SetFont(rp,ui->font);SetDrMd(rp,JAM1);
 di=GetScreenDrawInfo(ui->screen);
 if(di){bg=di->dri_Pens[BACKGROUNDPEN];fg=di->dri_Pens[TEXTPEN];FreeScreenDrawInfo(ui->screen,di);}
 x=ui->list_width+20;width=ui->width-x-10;y=ui->panel_top;
 bottom=ui->panel_bottom;
 SetAPen(rp,bg);RectFill(rp,x-4,y,x+width-1,bottom-19);
 RectFill(rp,x+70,bottom-18,x+width-1,bottom);SetAPen(rp,fg);
 Move(rp,x-4,y);Draw(rp,x-4,bottom);
 if(ui->source[0]){
  y=am_panel_wrap(rp,x,y+9,width,bottom-18,ui->filename);
  am_panel_line(rp,x,y+2,width,ui->transfer_state);
  y+=15;
  if(ui->summary[0])y=am_panel_wrap(rp,x,y,width,bottom-18,ui->summary)+10;
  if(y+10<bottom-18)am_panel_line(rp,x,y,width,"Source URL");
  y=am_panel_wrap(rp,x,y+11,width,bottom-18,ui->source);
  if(y+12<bottom-18){
   am_panel_line(rp,x,y+2,width,"Destination");
   am_panel_wrap(rp,x,y+14,width,bottom-18,ui->destination);
  }
 }else{
  am_panel_line(rp,x,y+9,width,"Package details");
  y=am_panel_wrap(rp,x,y+22,width,bottom-24,ui->filename[0] ? ui->filename:"Select a file");
  am_panel_wrap(rp,x,y+3,width,bottom-21,ui->summary);
 }

}
static int am_make_queue_actions(void)
{
 static const char *artwork[2][AM_QUEUE_ICON_HEIGHT]={
  {
   "sssssssssssssssssssssssd","s......................d","s......................d",
   "s...tttttt.............d","s...taaaatttttttttt....d","s...taaaaaaaaaaaaat....d",
   "s...tssssssssssstttt...d","s...taaaaaaaaaaaaaat...d","s...taaaaaaaaaaaaaat...d",
   "s...taaaaaaaaaaaaat....d","s...tttttttttttttt.....d","s......................d",
   "s......................d","sddddddddddddddddddddddd"
  },{
   "sssssssssssssssssssssssd","s......................d","s.......tttttt.........d",
   "s.......tsssstt........d","s.......tsssstst.......d","s.......tsssstttt......d",
   "s.......tsassssst......d","s.......tsaaaaast......d","s.......tssssssst......d",
   "s.......tsaaaaast......d","s.......tssssssst......d","s.......ttttttttt......d",
   "s......................d","sddddddddddddddddddddddd"
  }
 };
 struct DrawInfo *di;
 struct Gadget *g;
 UWORD colors[5]={0,2,1,1,3},color,*plane;
 int i,j,x,y,bit,depth=1;
 di=GetScreenDrawInfo(ui->screen);
 if(di){
  colors[0]=di->dri_Pens[BACKGROUNDPEN];colors[1]=di->dri_Pens[SHINEPEN];
  colors[2]=di->dri_Pens[SHADOWPEN];colors[3]=di->dri_Pens[TEXTPEN];
  colors[4]=di->dri_Pens[FILLPEN];FreeScreenDrawInfo(ui->screen,di);
 }
 for(i=0;i<5;++i){
  if(colors[i]>255)colors[i]&=255;
  while((1U<<depth)<=colors[i])++depth;
 }
 ui->action_pixels=AllocVec(2*depth*AM_QUEUE_ICON_HEIGHT*2*sizeof(UWORD),MEMF_CHIP|MEMF_CLEAR);
 if(!ui->action_pixels)return 0;
 for(j=0;j<2;++j){
  struct Image *image=&ui->action_images[j];
  image->Width=AM_QUEUE_ICON_WIDTH;image->Height=AM_QUEUE_ICON_HEIGHT;
  image->Depth=depth;image->PlanePick=(1U<<depth)-1;
  image->ImageData=ui->action_pixels+j*depth*AM_QUEUE_ICON_HEIGHT*2;
  for(y=0;y<AM_QUEUE_ICON_HEIGHT;++y)for(x=0;x<AM_QUEUE_ICON_WIDTH;++x){
   char ch=artwork[j][y][x];
   color=colors[ch=='s' ? 1:ch=='d' ? 2:ch=='t' ? 3:ch=='a' ? 4:0];
   for(bit=0;bit<depth;++bit)if(color&(1U<<bit)){
    plane=image->ImageData+bit*AM_QUEUE_ICON_HEIGHT*2;
    plane[y*2+x/16]|=0x8000U>>(x%16);
   }
  }
 }
 for(i=0;i<ui->queue_rows;++i)for(j=0;j<2;++j){
  g=&ui->queue_actions[2*i+j];
  g->LeftEdge=ui->width-AM_QUEUE_ICON_RIGHT+j*AM_QUEUE_ICON_PITCH;
  g->TopEdge=ui->queue_top+AM_QUEUE_ROW_TOP+AM_QUEUE_ROW_HEIGHT*i+1;
  g->Width=AM_QUEUE_ICON_WIDTH;g->Height=AM_QUEUE_ICON_HEIGHT;
  g->Flags=GFLG_GADGIMAGE|GFLG_GADGHCOMP;
  g->Activation=GACT_RELVERIFY;g->GadgetType=GTYP_BOOLGADGET;
  g->GadgetRender=&ui->action_images[j];g->GadgetID=(j ? 80:70)+i;
 }
 return 1;
}
static void am_close(void)
{
 int i;
 if(!ui)return;
 if(ui->window){
  for(i=0;i<ui->queue_rows;++i)if(ui->actions_attached[i]){
   RemoveGList(ui->window,&ui->queue_actions[2*i],1);
   RemoveGList(ui->window,&ui->queue_actions[2*i+1],1);
  }
  CloseWindow(ui->window);
 }
 if(ui->gadgets)FreeGadgets(ui->gadgets);
 if(ui->visual)FreeVisualInfo(ui->visual);
 if(ui->action_pixels)FreeVec(ui->action_pixels);
 if(ui->font)CloseFont(ui->font);
 if(ui->screen)UnlockPubScreen(NULL,ui->screen);
 FreeVec(ui);ui=NULL;
}
static int am_open(void)
{
 struct Gadget *last;struct NewGadget ng;struct TextAttr font={(STRPTR)"topaz.font",8,0,0};int top,i,gap=4,name_width,compact,nav_count,drawer_button,action_width;static const int ids[]={34,32,35,36,37,33};static const char *nav[]={"Recent","Categories"},*buttons[]={"Download","Download Directory","Retry","Cancel","Tools Prefs","Close"},*short_buttons[]={"Get","Dir","Retry","Stop","Tools","Close"},*sort[]={"Name","Size","Date"};
 if(ui){WindowToFront(ui->window);ActivateWindow(ui->window);return 1;}
 ui=AllocVec(sizeof(*ui),MEMF_PUBLIC|MEMF_CLEAR);if(!ui)return 0;ui->selected=-1;NewList(&ui->labels);ui->font=OpenFont(&font);if(!ui->font)goto fail;
 ui->screen=LockPubScreen("Workbench");if(!ui->screen)goto fail;ui->width=ui->screen->Width-12;if(ui->width>740)ui->width=740;ui->height=ui->screen->Height-ui->screen->BarHeight-8;if(ui->height>460)ui->height=460;if(ui->width<300||ui->height<208)goto fail;
 ui->visual=GetVisualInfo(ui->screen,TAG_DONE);if(!ui->visual)goto fail;last=CreateContext(&ui->gadgets);if(!last)goto fail;
 top=ui->screen->WBorTop+ui->screen->Font->ta_YSize+7;memset(&ng,0,sizeof(ng));ng.ng_TextAttr=&font;ng.ng_VisualInfo=ui->visual;ng.ng_Height=18;ng.ng_TopEdge=top;ng.ng_LeftEdge=10;ng.ng_Width=ui->width-86;ng.ng_GadgetID=1;
 last=ui->query=CreateGadget(STRING_KIND,last,&ng,GTST_MaxChars,80,GTST_String,(ULONG)"",TAG_DONE);if(!last)goto fail;
 ng.ng_LeftEdge=ui->width-70;ng.ng_Width=60;ng.ng_GadgetID=2;ng.ng_GadgetText="Search";last=CreateGadget(BUTTON_KIND,last,&ng,TAG_DONE);if(!last)goto fail;
 compact=ui->height<250;
 nav_count=compact ? 4:2;
 for(i=0;i<nav_count;++i){ng.ng_LeftEdge=10+i*(ui->width-20)/nav_count;ng.ng_Width=(ui->width-20)/nav_count-gap;ng.ng_TopEdge=top+24;ng.ng_GadgetID=i<2 ? 3+i:18+i;ng.ng_GadgetText=(STRPTR)(i<2 ? (i==1&&ui->width<460&&compact ? "Dirs":nav[i]):i==2 ? "Prev":"Next");last=CreateGadget(BUTTON_KIND,last,&ng,TAG_DONE);if(!last)goto fail;}
 ui->panel_top=top+49;ui->list_width=(ui->width-28)*2/3;
 name_width=ui->list_width-117;
 for(i=0;i<3;++i){
  ng.ng_LeftEdge=10+(i ? name_width+(i-1)*47:0);ng.ng_Width=i==0 ? name_width-2:i==1 ? 45:68;
  ng.ng_TopEdge=ui->panel_top;ng.ng_GadgetID=40+i;ng.ng_GadgetText=(STRPTR)sort[i];
  last=CreateGadget(BUTTON_KIND,last,&ng,TAG_DONE);if(!last)goto fail;
 }
 ui->queue_rows=(ui->height-top-220)/26;
 if(ui->queue_rows<1)ui->queue_rows=1;
 if(ui->queue_rows>AM_VISIBLE_TRANSFERS)ui->queue_rows=AM_VISIBLE_TRANSFERS;
 ui->queue_height=ui->queue_rows*AM_QUEUE_ROW_HEIGHT;
 if(ui->queue_height<42)ui->queue_height=42;
 ui->queue_top=ui->height-27-ui->queue_height;
 ui->panel_bottom=ui->queue_top-(compact ? 27:49);
 ng.ng_LeftEdge=10;ng.ng_TopEdge=top+69;ng.ng_Width=ui->list_width;ng.ng_Height=ui->panel_bottom-ng.ng_TopEdge+1;ng.ng_GadgetID=10;ng.ng_GadgetText=NULL;
 last=ui->list=CreateGadget(LISTVIEW_KIND,last,&ng,GTLV_Labels,(ULONG)&ui->labels,GTLV_ShowSelected,NULL,GTLV_ScrollWidth,18,GTLV_Selected,~0UL,TAG_DONE);if(!last)goto fail;
 for(i=0;!compact&&i<2;++i){ng.ng_LeftEdge=10+i*82;ng.ng_TopEdge=ui->queue_top-46;ng.ng_Width=76;ng.ng_Height=18;ng.ng_GadgetID=20+i;ng.ng_GadgetText=i ? "Next":"Previous";last=CreateGadget(BUTTON_KIND,last,&ng,TAG_DONE);if(!last)goto fail;}
 ng.ng_LeftEdge=ui->list_width+20;ng.ng_Width=68;ng.ng_TopEdge=ui->panel_bottom-18;ng.ng_Height=18;
 ng.ng_GadgetID=31;ng.ng_GadgetText="Readme";
 last=ui->readme=CreateGadget(BUTTON_KIND,last,&ng,GA_Disabled,TRUE,TAG_DONE);if(!last)goto fail;
 drawer_button=ui->width>=565 ? 156:ui->width>=390 ? 86:42;
 action_width=(ui->width-20-drawer_button)/5;
 for(i=0;i<6;++i){
  ng.ng_LeftEdge=10+(i<2 ? i*action_width:(i-1)*action_width+drawer_button);
  ng.ng_TopEdge=ui->queue_top-23;ng.ng_Width=(i==1 ? drawer_button:action_width)-gap;
  ng.ng_GadgetID=ids[i];
  ng.ng_GadgetText=(STRPTR)(ui->width>=645 || (i==1 && ui->width>=565) ||
      (i!=1 && i!=4 && action_width>=76) ? buttons[i]:i==1 && ui->width>=390 ? "Directory":short_buttons[i]);
  last=CreateGadget(BUTTON_KIND,last,&ng,GA_Disabled,i==2||i==3,TAG_DONE);if(!last)goto fail;
  if(i==2)ui->retry=last;
  if(i==3)ui->cancel=last;
 }
 if(!am_make_queue_actions())goto fail;
 ng.ng_LeftEdge=ui->width-AM_QUEUE_SCROLL_RIGHT;ng.ng_TopEdge=ui->queue_top+AM_QUEUE_ROW_TOP;
 ng.ng_Width=18;ng.ng_Height=ui->queue_height;
 ng.ng_GadgetID=50;ng.ng_GadgetText=NULL;
 ui->queue_scroll=CreateGadget(SCROLLER_KIND,last,&ng,GA_RelVerify,TRUE,GA_Immediate,TRUE,
  PGA_Freedom,LORIENT_VERT,GTSC_Arrows,14,GTSC_Top,0L,GTSC_Total,1L,GTSC_Visible,1L,TAG_DONE);
 if(!ui->queue_scroll)goto fail;
 ui->window=OpenWindowTags(NULL,WA_Title,(ULONG)"NovaDock AMINET",WA_PubScreen,(ULONG)ui->screen,WA_Left,(ui->screen->Width-ui->width)/2,WA_Top,ui->screen->BarHeight+2,WA_Width,ui->width,WA_Height,ui->height,WA_Gadgets,(ULONG)ui->gadgets,WA_Flags,WFLG_CLOSEGADGET|WFLG_DRAGBAR|WFLG_DEPTHGADGET|WFLG_ACTIVATE|WFLG_SIMPLE_REFRESH,WA_IDCMP,IDCMP_CLOSEWINDOW|IDCMP_RAWKEY|LISTVIEWIDCMP|STRINGIDCMP|BUTTONIDCMP|SCROLLERIDCMP|IDCMP_MOUSEBUTTONS|IDCMP_REFRESHWINDOW,TAG_DONE);
 if(!ui->window)goto fail;
 GT_RefreshWindow(ui->window,NULL);am_status("Choose Recent, Categories or enter a search.");return 1;
fail:am_close();return 0;
}
static int am_event(void)
{
 struct IntuiMessage *m;ULONG cls;UWORD code,id;int mx,my;if(!ui)return 0;
 while((m=GT_GetIMsg(ui->window->UserPort))!=NULL){cls=m->Class;code=m->Code;mx=m->MouseX;my=m->MouseY;id=(cls==IDCMP_GADGETUP||cls==IDCMP_GADGETDOWN) ? ((struct Gadget *)m->IAddress)->GadgetID:0;GT_ReplyIMsg(m);
  if(cls==IDCMP_CLOSEWINDOW||(cls==IDCMP_RAWKEY&&code==0x45))return 33;
  if(cls==IDCMP_REFRESHWINDOW){GT_BeginRefresh(ui->window);am_status(ui->status);am_panel();am_draw_queue();GT_EndRefresh(ui->window,TRUE);GT_RefreshWindow(ui->window,NULL);}
  if(id==50)return 50;
  if(cls==IDCMP_MOUSEBUTTONS&&code==SELECTUP&&mx>=9&&mx<ui->width-AM_QUEUE_ICON_RIGHT-1&&
     my>=ui->queue_top+AM_QUEUE_ROW_TOP&&my<ui->queue_top+AM_QUEUE_ROW_TOP+AM_QUEUE_ROW_HEIGHT*ui->queue_rows)
   return 60+(my-ui->queue_top-AM_QUEUE_ROW_TOP)/AM_QUEUE_ROW_HEIGHT;
  if(id==10){ui->selected=(int)code;return 10;}if(id){if(id==1)id=2;return id;}
 }return 0;
}
struct AMReadme {
 struct Screen *screen;
 struct Window *window;
 struct Gadget *gadgets;
 APTR visual;
 struct List labels;
 struct Node nodes[AM_ROWS];
 char rows[AM_ROWS][96],title[128];
};
static struct AMReadme *readme;
static void am_close_readme(void)
{
 if(!readme)return;
 if(readme->window)CloseWindow(readme->window);
 if(readme->gadgets)FreeGadgets(readme->gadgets);
 if(readme->visual)FreeVisualInfo(readme->visual);
 if(readme->screen)UnlockPubScreen(NULL,readme->screen);
 FreeVec(readme);readme=NULL;
}
static int am_open_text(FILE *file,const char *type,const char *name)
{
 struct NewGadget ng;
 struct Gadget *last;
 struct TextAttr font={(STRPTR)"topaz.font",8,0,0};
 int width,height,cols,n=0,i,c=EOF;
 am_close_readme();
 readme=AllocVec(sizeof(*readme),MEMF_PUBLIC|MEMF_CLEAR);if(!readme)return 0;
 readme->screen=LockPubScreen("Workbench");if(!readme->screen)goto fail;
 width=readme->screen->Width-20;if(width>640)width=640;
 height=readme->screen->Height-readme->screen->BarHeight-14;if(height>370)height=370;
 if(width<220||height<100)goto fail;
 cols=(width-38)/8;
 NewList(&readme->labels);
 while(n<AM_ROWS){
  i=0;
  while((c=fgetc(file))!=EOF&&c!='\n'){
   if(c=='\r')continue;
   if(i==cols){
    ungetc(c,file);break;
   }
   readme->rows[n][i++]=(c<32||c==127) ? ' ':c;
  }
  if(c==EOF&&!i)break;
  readme->rows[n][i]=0;readme->nodes[n].ln_Name=readme->rows[n];
  AddTail(&readme->labels,&readme->nodes[n++]);
  if(c==EOF)break;
 }
 if(n==AM_ROWS&&c!=EOF)strcpy(readme->rows[n-1],"More text omitted (512 display lines).");
 sprintf(readme->title,"Aminet %s - %.96s",type,name);
 readme->visual=GetVisualInfo(readme->screen,TAG_DONE);if(!readme->visual)goto fail;
 last=CreateContext(&readme->gadgets);if(!last)goto fail;
 memset(&ng,0,sizeof(ng));ng.ng_TextAttr=&font;ng.ng_VisualInfo=readme->visual;
 ng.ng_LeftEdge=8;ng.ng_TopEdge=readme->screen->WBorTop+readme->screen->Font->ta_YSize+5;
 ng.ng_Width=width-16;ng.ng_Height=height-ng.ng_TopEdge-8;
 if(!CreateGadget(LISTVIEW_KIND,last,&ng,GTLV_Labels,(ULONG)&readme->labels,
                  GTLV_ReadOnly,TRUE,GTLV_ScrollWidth,18,TAG_DONE))goto fail;
 readme->window=OpenWindowTags(NULL,WA_Title,(ULONG)readme->title,WA_PubScreen,(ULONG)readme->screen,
  WA_Left,(readme->screen->Width-width)/2,WA_Top,readme->screen->BarHeight+8,WA_Width,width,
  WA_Height,height,WA_Gadgets,(ULONG)readme->gadgets,
  WA_Flags,WFLG_CLOSEGADGET|WFLG_DRAGBAR|WFLG_DEPTHGADGET|WFLG_ACTIVATE|WFLG_SIMPLE_REFRESH,
  WA_IDCMP,IDCMP_CLOSEWINDOW|IDCMP_RAWKEY|LISTVIEWIDCMP|IDCMP_REFRESHWINDOW,TAG_DONE);
 if(!readme->window)goto fail;
 GT_RefreshWindow(readme->window,NULL);return 1;
fail:am_close_readme();return 0;
}
static void am_readme_events(void)
{
 struct IntuiMessage *m;
 ULONG cls;UWORD code;
 if(!readme)return;
 while((m=GT_GetIMsg(readme->window->UserPort))!=NULL){
  cls=m->Class;code=m->Code;GT_ReplyIMsg(m);
  if(cls==IDCMP_CLOSEWINDOW||(cls==IDCMP_RAWKEY&&code==0x45)){am_close_readme();return;}
  if(cls==IDCMP_REFRESHWINDOW){
   GT_BeginRefresh(readme->window);GT_EndRefresh(readme->window,TRUE);
  }
 }
}
static int am_pick_drawer(const char *drawer,char *out,unsigned int cap)
{
 struct FileRequester *q;int ok=0;q=AllocAslRequestTags(ASL_FileRequest,TAG_DONE);if(!q)return 0;
 if(AslRequestTags(q,ASLFR_TitleText,(ULONG)"Download Directory",ASLFR_InitialDrawer,(ULONG)drawer,ASLFR_DrawersOnly,TRUE,TAG_DONE)){
  if(strlen(q->fr_Drawer)<cap){strcpy(out,q->fr_Drawer);ok=1;}}
 FreeAslRequest(q);return ok;
}
