/* A separate executable keeps C runtime/static parser state and filesystem
 * waits out of the dock process. The dock lends its snapshot for the write. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
#include "nd_config.h"
#include "../src/aminotis_sdk/aminotis.h"
#include "nd_save.h"
#include "nd_version.h"
#include "nd_system_tools.h"
#include <stdio.h>
const char nd_version[]=ND_VER_STRING("SaveConfig");
long __stack=32768;
static ULONG ticks(void)
{
    struct DateStamp d;DateStamp(&d);
    return ((ULONG)d.ds_Days*1440UL+(ULONG)d.ds_Minute)*3000UL+(ULONG)d.ds_Tick;
}
static int send_to(const char *name,struct NDSaveMessage *m)
{
    struct MsgPort *p;
    Forbid();p=FindPort((STRPTR)name);
    if(p)PutMsg(p,(struct Message *)m);
    Permit();return p!=NULL;
}
/* Installer calls this only after copying the first persistent config.
 * The active config is copied separately once the defaults are finalized. */
static int seed_install_defaults(void)
{
    static const char *path="ENVARC:NovaDock/novadock.cfg";
    struct NDConfig *cfg;
    int present,ok;
    Forbid();present=FindPort(AN_PORT)!=NULL;Permit();
    if(!present)return 0;
    cfg=AllocVec(sizeof(*cfg),MEMF_PUBLIC);
    if(!cfg)return 20;
    ok=nd_load_config(cfg,path)==0;
    if(ok && !cfg->send_alerts_aminotis){
        cfg->send_alerts_aminotis=1;
        ok=nd_write_config(cfg,path);
    }
    FreeVec(cfg);
    return ok ? 0:20;
}
static int missing_managed_tool(const char *value)
{
    if(!strncmp(value,ND_DEPENDENCY_DRAWER "/",sizeof(ND_DEPENDENCY_DRAWER)))
        return !nd_tool_executable(value);
    return 0;
}

static int seed_tool(enum NDDependency tool,const char *key)
{
    char active[96],saved[96],filename[80];
    const char *system;
    BPTR file;
    LONG active_length,saved_length=-1;
    active_length=GetVar((STRPTR)key,active,sizeof(active),GVF_GLOBAL_ONLY);
    active[sizeof(active)-1]=0;
    if(active_length>=0&&!missing_managed_tool(active))return 1;

    sprintf(filename,"ENVARC:%s",key);
    file=Open(filename,MODE_OLDFILE);
    if(file){
        saved_length=Read(file,saved,sizeof(saved));
        Close(file);
        /* Keep an existing preference we cannot safely read or transfer. */
        if(saved_length<0||saved_length>=sizeof(saved))return 1;
        saved[saved_length]=0;
        if(!missing_managed_tool(saved))
            return SetVar((STRPTR)key,saved,saved_length,GVF_GLOBAL_ONLY)!=0;
    }

    system=nd_system_tool(tool);
    if(!system&&active_length<0&&saved_length<0)return 1;
    /* A missing managed binary should not prevent the regular fallback. */
    return SetVar((STRPTR)key,(STRPTR)(system ? system:""),system ? -1:0,
                  GVF_GLOBAL_ONLY|GVF_SAVE_VAR)!=0;
}

static int seed_install_tools(void)
{
    enum NDDependency tool;
    int ok=1;
    for(tool=ND_DEP_DOWNLOADER;tool<=ND_DEP_LAST;++tool){
        if(nd_tools[tool].key&&!seed_tool(tool,nd_tools[tool].key))ok=0;
    }
    return ok ? 0:20;
}

int main(int argc,char **argv)
{
    struct NDSaveMessage *m;struct MsgPort *reply;ULONG start,phase;BPTR dir;
    if(argc!=2 || strlen(argv[1])>63)return 20;
    SetTaskPri(FindTask(NULL),-1);
    ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    if(!strcmp(argv[1],"INSTALL-DEFAULTS"))return seed_install_defaults();
    if(!strcmp(argv[1],"INSTALL-TOOLS"))return seed_install_tools();
    m=AllocVec(sizeof(*m),MEMF_PUBLIC|MEMF_CLEAR);reply=CreateMsgPort();
    if(!m || !reply){if(m)FreeVec(m);if(reply)DeleteMsgPort(reply);return 20;}
    m->msg.mn_Length=sizeof(*m);m->msg.mn_ReplyPort=reply;
    m->magic=ND_SAVE_MAGIC;m->kind=ND_SAVE_BORROW;m->config_size=sizeof(struct NDConfig);
    if(!send_to(argv[1],m)){DeleteMsgPort(reply);FreeVec(m);return 10;}
    WaitPort(reply);GetMsg(reply);DeleteMsgPort(reply);m->msg.mn_ReplyPort=NULL;
    if(!m->config){FreeVec(m);return 10;}
    start=ticks();
    dir=CreateDir("ENV:NovaDock");if(dir)UnLock(dir);
    dir=CreateDir("ENVARC:NovaDock");if(dir)UnLock(dir);
    phase=ticks();m->env_ok=nd_write_config(m->config,"ENV:NovaDock/novadock.cfg");
    m->env_ticks=ticks()-phase;
    phase=ticks();m->envarc_ok=nd_write_config(m->config,"ENVARC:NovaDock/novadock.cfg");
    m->envarc_ticks=ticks()-phase;m->elapsed=ticks()-start;
    /* The configuration is the dock's: lent for this write, not given. */
    m->config=NULL;m->kind=ND_SAVE_COMPLETE;
    if(!send_to(argv[1],m))FreeVec(m);
    return 0;
}
