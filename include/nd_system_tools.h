#ifndef ND_SYSTEM_TOOLS_H
#define ND_SYSTEM_TOOLS_H

#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>
#include "nd_dependency_paths.h"

static int nd_tool_cpu_supported(const char *path)
{
    size_t n=strlen(path);
    if(n>=4 && !strcmp(path+n-4,".020"))
        return (SysBase->AttnFlags&AFF_68020)!=0;
    if(n>=4 && !strcmp(path+n-4,".060"))
        return (SysBase->AttnFlags&(AFF_68060|AFF_FPU40))==(AFF_68060|AFF_FPU40);
    if(n>=5 && !strcmp(path+n-5,"68020"))
        return (SysBase->AttnFlags&AFF_68020)!=0;
    if(n>=5 && !strcmp(path+n-5,"68040"))
        return (SysBase->AttnFlags&AFF_68040)!=0;
    return 1;
}

static int nd_tool_executable(const char *path)
{
    struct FileInfoBlock *info;
    BPTR lock;
    int usable=0;
    if(!nd_tool_cpu_supported(path))return 0;
    lock=Lock((STRPTR)path,ACCESS_READ);
    if(!lock)return 0;
    info=AllocDosObject(DOS_FIB,NULL);
    if(info){
        usable=Examine(lock,info)&&info->fib_DirEntryType<0&&info->fib_Size>0&&
               !(info->fib_Protection&FIBF_EXECUTE);
        FreeDosObject(DOS_FIB,info);
    }
    UnLock(lock);
    return usable;
}

/* C: can be a multi-assign. Keep the assign in the saved path so it still
 * follows the command drawers configured on the user's system. */
static const char *nd_system_tool(enum NDDependency tool)
{
    const char *const *paths;
    if(tool<ND_DEP_DOWNLOADER||tool>ND_DEP_LAST)return NULL;
    if(tool==ND_DEP_DOWNLOADER&&!(SysBase->AttnFlags&AFF_68020)&&nd_tool_executable("C:bebboget00"))
        return "C:bebboget00";
    for(paths=nd_tools[tool].commands;*paths;++paths)if(nd_tool_executable(*paths))return *paths;
    return NULL;
}

/* Return the configured executable, then the managed or system default.
 * A nonempty user-supplied path must resolve for the tool to be used. */
static const char *nd_archive_tool_path(enum NDDependency tool,char path[ND_DEP_PATH_SIZE])
{
    const struct NDToolDefinition *definition=&nd_tools[tool];
    if(!definition->key)return NULL;
    if(GetVar((STRPTR)definition->key,path,ND_DEP_PATH_SIZE,GVF_GLOBAL_ONLY)>0){
        path[ND_DEP_PATH_SIZE-1]=0;
        return nd_tool_executable(path) ? path:NULL;
    }
    if(definition->managed&&nd_tool_executable(definition->managed))return definition->managed;
    return nd_system_tool(tool);
}

#endif
