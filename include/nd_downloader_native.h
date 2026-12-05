#ifndef ND_DOWNLOADER_NATIVE_H
#define ND_DOWNLOADER_NATIVE_H

#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "nd_dependency_paths.h"

enum NDDownloader { ND_DOWN_CURL, ND_DOWN_WGET, ND_DOWN_BEBBOGET };

static int nd_downloader_path(const char *candidate,char *path,unsigned int size)
{
    size_t len=strlen(candidate);
    BPTR lock;
    int found;
    if(len>=4 && !strcmp(candidate+len-4,".020") && !(SysBase->AttnFlags&AFF_68020))return 0;
    if(len>=4 && !strcmp(candidate+len-4,".060") &&
       (SysBase->AttnFlags&(AFF_68060|AFF_FPU40))!=(AFF_68060|AFF_FPU40))return 0;
    lock=Lock((STRPTR)candidate,ACCESS_READ);
    if(!lock)return 0;
    found=NameFromLock(lock,path,size)!=0;
    UnLock(lock);
    return found;
}

static const char *nd_bundled_downloader(void)
{
    char type[12],path[180];
    int prefer_bebbo=GetVar(ND_DEPENDENCY_MANAGED_ENGINE_VAR,type,sizeof(type),GVF_GLOBAL_ONLY)>0;
    type[sizeof(type)-1]=0;
    if(prefer_bebbo && !strcmp(type,"BEBBOGET") &&
       nd_downloader_path(ND_DEPENDENCY_BEBBOGET,path,sizeof(path)))return ND_DEPENDENCY_BEBBOGET;
    if(nd_downloader_path(ND_DEPENDENCY_CURL,path,sizeof(path)))return ND_DEPENDENCY_CURL;
    if(nd_downloader_path(ND_DEPENDENCY_BEBBOGET,path,sizeof(path)))return ND_DEPENDENCY_BEBBOGET;
    return NULL;
}

static int nd_downloader_type(const char *path)
{
    const char *file=FilePart((STRPTR)path);
    char name[96],type[12];
    unsigned int i;
    for(i=0;file[i] && i+1<sizeof(name);++i)name[i]=(char)tolower((unsigned char)file[i]);
    name[i]=0;file=name;
    if(!strncmp(file,"weather-",8))file+=8;
    if(!strncmp(file,"bebboget",8))return ND_DOWN_BEBBOGET;
    if(!strncmp(file,"wget",4))return ND_DOWN_WGET;
    if(!strncmp(file,"curl",4))return ND_DOWN_CURL;
    /* Older installations may have selected a renamed executable. */
    if(GetVar(ND_DEPENDENCY_ENGINE_VAR,type,sizeof(type),GVF_GLOBAL_ONLY)>0){
        type[sizeof(type)-1]=0;
        if(!strcmp(type,"WGET"))return ND_DOWN_WGET;
        if(!strcmp(type,"BEBBOGET"))return ND_DOWN_BEBBOGET;
    }
    return ND_DOWN_CURL;
}

static int nd_downloader_resolve(char *path,unsigned int size,int *engine)
{
    static const struct {const char *path;int engine;} defaults[]={
        {"PROGDIR:Weather-curl.020",ND_DOWN_CURL},{"PROGDIR:Weather-bebboget00",ND_DOWN_BEBBOGET},
        {"C:curl",ND_DOWN_CURL},{"C:curl.020",ND_DOWN_CURL},{"C:curl.060",ND_DOWN_CURL},
        {"C:wget",ND_DOWN_WGET},{"C:bebboget00",ND_DOWN_BEBBOGET}
    };
    char custom[96];
    const char *bundled;
    unsigned int i;
    if(GetVar(ND_DEPENDENCY_PROGRAM_VAR,custom,sizeof(custom),GVF_GLOBAL_ONLY)>0){
        custom[sizeof(custom)-1]=0;
        *engine=nd_downloader_type(custom);
        return nd_downloader_path(custom,path,size);
    }
    bundled=nd_bundled_downloader();
    if(bundled && nd_downloader_path(bundled,path,size)){
        *engine=nd_downloader_type(bundled);
        return 1;
    }
    for(i=0;i<sizeof(defaults)/sizeof(defaults[0]);++i)
        if(nd_downloader_path(defaults[i].path,path,size)){
            *engine=defaults[i].engine;
            return 1;
        }
    return 0;
}

/* bebboget 1.11 can leave HTTP chunk framing in its output. Its -S
 * header log tells us when the payload needs decoding, including binaries. */
static int nd_bebboget_body(const char *directory)
{
    char path[200],temporary[200],line[256];
    unsigned char buffer[2048];
    FILE *log,*input,*output;
    int chunked=0,ok=0,status=0;
    long length=-1;
    sprintf(path,"%s/fetch.log",directory);
    log=fopen(path,"rb");if(!log)return 0;
    while(fgets(line,sizeof(line),log)){
        char *p;
        for(p=line;*p;++p)*p=(char)tolower((unsigned char)*p);
        p=line;
        while(*p=='<' || *p==' ' || *p=='\t')++p;
        if(!strncmp(p,"http/",5)){status=0;sscanf(p,"http/%*s %d",&status);chunked=0;length=-1;}
        if(!strncmp(p,"transfer-encoding:",18) && strstr(p,"chunked"))chunked=1;
        if(!strncmp(p,"content-length:",15)){
            char *end;
            unsigned long n;
            p+=15;n=strtoul(p,&end,10);
            if(end!=p && n<=2147483647UL)length=(long)n;
        }
    }
    fclose(log);
    if(status<200 || status>=300)return 0;
    sprintf(path,"%s/response",directory);
    input=fopen(path,"rb");if(!input)return 0;
    if(!chunked){
        ok=!fseek(input,0,SEEK_END) && (length<0 || ftell(input)==length);
        fclose(input);return ok;
    }
    sprintf(temporary,"%s/decoded",directory);
    output=fopen(temporary,"wb");
    if(output){
        while(fgets(line,sizeof(line),input)){
            unsigned long length=0;
            char *p=line;unsigned int digits=0;
            while(isxdigit((unsigned char)*p)){
                unsigned int value=isdigit((unsigned char)*p) ? *p-'0':tolower((unsigned char)*p)-'a'+10;
                if(++digits>8)break;
                length=length*16UL+value;++p;
            }
            if(!digits || digits>8 || !strstr(p,"\r\n") ||
               (*p!=';' && strcmp(p,"\r\n")))break;
            if(!length){
                while(fgets(line,sizeof(line),input))
                    if(!strcmp(line,"\r\n")){ok=fgetc(input)==EOF && !ferror(input);break;}
                break;
            }
            while(length){
                unsigned int n=length>sizeof(buffer) ? sizeof(buffer):(unsigned int)length;
                if(fread(buffer,1,n,input)!=n || fwrite(buffer,1,n,output)!=n)break;
                length-=n;
            }
            if(length || fgetc(input)!='\r' || fgetc(input)!='\n')break;
        }
        if(fclose(output))ok=0;
    }
    fclose(input);
    if(ok)ok=DeleteFile(path) && Rename(temporary,path);
    if(!ok)DeleteFile(temporary);
    return ok;
}

#endif
