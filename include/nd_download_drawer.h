#ifndef ND_DOWNLOAD_DRAWER_H
#define ND_DOWNLOAD_DRAWER_H

#include <dos/var.h>
#include <proto/dos.h>
#include <string.h>

#define ND_DOWNLOAD_DRAWER_VAR "NovaDock/DownloadDrawer"
#define ND_DOWNLOAD_DRAWER_DEFAULT "RAM:"
#define ND_DOWNLOAD_DRAWER_SIZE 96

static void nd_download_drawer(char path[ND_DOWNLOAD_DRAWER_SIZE])
{
    if(GetVar(ND_DOWNLOAD_DRAWER_VAR,path,ND_DOWNLOAD_DRAWER_SIZE,GVF_GLOBAL_ONLY)<=0)
        strcpy(path,ND_DOWNLOAD_DRAWER_DEFAULT);
    path[ND_DOWNLOAD_DRAWER_SIZE-1]=0;
}

#endif
