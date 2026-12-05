/* Bootstrap curl using the native Aminet client and a pinned archive. */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include "nd_aminet_http.h"
#include "nd_interaction.h"
#include "nd_update_hash.h"
#include "nd_weather_curl.h"
#include "nd_weather_isrg_root.h"

#define CURL_ARCHIVE "/comm/tcp/curl-8.23.0.lha"
#define CURL_ARCHIVE_SIZE 4278873UL
#define BEBBOGET_ARCHIVE "/comm/net/bebboget.lha"
#define BEBBOGET_ARCHIVE_SIZE 411813UL
#define BEBBOGET_ARCHIVE_SHA256 "8afd8c9ede1c51ec6b14bbdc79d32335bae0ec55e5d5b245c8e1cb516bf29d34"
#define CURL_ARCHIVE_SHA256 "59933f7edad64d43a98ab3c07a33b62b70e141a08f5149fa1c8ac9128c3b1e95"

extern struct ExecBase *SysBase;

static int exists(const char *name)
{
    BPTR lock=Lock((STRPTR)name,ACCESS_READ);
    if(!lock)return 0;
    UnLock(lock);
    return 1;
}

static int install_bebboget_root(void)
{
    static const char *target="ENVARC:certs/ISRG_Root_X1_.cer";
    char staging[64],temporary[80];
    BPTR lock;
    FILE *file;
    int ok=0;

    if(exists(target))return 1;
    if(!exists("ENVARC:certs")){
        lock=CreateDir("ENVARC:certs");
        if(lock)UnLock(lock);
        else if(!exists("ENVARC:certs"))return 0;
    }
    sprintf(staging,"ENVARC:certs/Weather-%08lx",(ULONG)FindTask(NULL));
    lock=CreateDir(staging);
    if(!lock)return 0;
    UnLock(lock);
    sprintf(temporary,"%s/root",staging);
    file=fopen(temporary,"wb");
    if(file){
        ok=fwrite(weather_isrg_root,1,sizeof(weather_isrg_root),file)==sizeof(weather_isrg_root);
        if(fclose(file))ok=0;
        if(ok)ok=Rename(temporary,(STRPTR)target)!=0 || exists(target);
    }
    DeleteFile(temporary);
    DeleteFile(staging);
    return ok;
}

static int verify_archive(const char *path,unsigned long expected_size,const char *expected_digest)
{
    FILE *file=fopen(path,"rb");
    struct NDUpdateHash hash;
    unsigned char buffer[4096];
    char digest[65];
    unsigned long total=0;
    size_t size;
    int complete;
    if(!file)return 0;
    nd_update_hash_init(&hash);
    while((size=fread(buffer,1,sizeof(buffer),file))!=0){
        total+=(unsigned long)size;
        nd_update_hash_add(&hash,buffer,(unsigned int)size);
    }
    complete=!ferror(file) && total==expected_size;
    fclose(file);
    nd_update_hash_end(&hash,digest);
    return complete && !strcmp(digest,expected_digest);
}

static int command(const char *line,const char *log)
{
    BPTR input=Open("NIL:",MODE_OLDFILE),output=Open((STRPTR)log,MODE_NEWFILE);
    LONG result=-1;
    if(input && output)result=SystemTags((STRPTR)line,SYS_Input,input,SYS_Output,output,
                NP_Error,output,NP_CloseError,FALSE,NP_StackSize,131072UL,TAG_DONE);
    if(input)Close(input);
    if(output)Close(output);
    return result==0;
}

static int supports_https(const char *log)
{
    char line[512];
    FILE *file=fopen(log,"rb");
    int supported=0;
    if(!file)return 0;
    while(fgets(line,sizeof(line),file)){
        line[strcspn(line,"\r\n")]=0;
        if(!strncmp(line,"Protocols:",10)){
            const char *https=strstr(line," https");
            if(https && (!https[6] || https[6]==' '))supported=1;
        }
    }
    fclose(file);
    return supported;
}

static const char *install(char *error)
{
    char staging[64],drawer[256],archive[280],binary[280],log[280];
    char line[1200],quoted_archive[562],quoted_path[562];
    const char *status="Could not create curl staging drawer";
    struct Library *ssl;
    BPTR lock;
    int curl=(SysBase->AttnFlags&AFF_68020)!=0;
    const char *target=curl ? ND_WEATHER_CURL:ND_WEATHER_BEBBOGET;
    const char *member=curl ? "curl/C/curl.020":"bebboget/bebboget00";
    unsigned long size=curl ? CURL_ARCHIVE_SIZE:BEBBOGET_ARCHIVE_SIZE;
    if(exists(target)){
        if(!curl)return install_bebboget_root() ? NULL:"Could not set up the bebboget CA certificate";
        return "Weather downloader is already installed";
    }
    if(curl){
        ssl=OpenLibrary("amisslmaster.library",5);
        if(!ssl)return "Install AmiSSL 5.27+ and its certificates first";
        CloseLibrary(ssl);
        if(!exists("AmiSSL:Certs"))return "Install AmiSSL 5.27+ and its certificates first";
    }
    if(!exists("C:LhA"))return "Install LhA in C: before installing a downloader";

    sprintf(staging,"PROGDIR:WeatherCurl-%08lx",(ULONG)FindTask(NULL));
    lock=CreateDir(staging);
    if(!lock)return status;
    if(!NameFromLock(lock,drawer,sizeof(drawer))){
        UnLock(lock);
        DeleteFile(staging);
        return status;
    }
    UnLock(lock);
    sprintf(archive,"%s/downloader.lha",drawer);
    sprintf(binary,"%s/%s",drawer,member);
    sprintf(log,"%s/install.log",drawer);
    if(!nd_aminet_fetch_archive_mirror(curl ? CURL_ARCHIVE:BEBBOGET_ARCHIVE,archive,size,300UL,error,80)){
        status=error;
        goto cleanup;
    }
    status="Aminet downloader checksum mismatch";
    if(!verify_archive(archive,size,curl ? CURL_ARCHIVE_SHA256:BEBBOGET_ARCHIVE_SHA256))goto cleanup;
    status="LhA could not extract the downloader";
    sprintf(line,"%s/",drawer);
    if(!nd_quote_path(quoted_archive,sizeof(quoted_archive),archive) ||
       !nd_quote_path(quoted_path,sizeof(quoted_path),line))goto cleanup;
    sprintf(line,"C:LhA x %s %s %s",quoted_archive,quoted_path,member);
    if(!command(line,log) || !exists(binary))goto cleanup;
    if(curl){
        status="curl needs a working AmiSSL 5.27+ installation";
        if(!nd_quote_path(quoted_path,sizeof(quoted_path),binary))goto cleanup;
        sprintf(line,"%s --disable --version",quoted_path);
        if(!command(line,log) || !supports_https(log))goto cleanup;
    }
    if(!curl && !install_bebboget_root()){
        status="Could not set up the bebboget CA certificate";
        goto cleanup;
    }
    status="Could not install Weather downloader";
    if(!Rename(binary,(STRPTR)target))goto cleanup;
    status=NULL;
cleanup:
    DeleteFile(archive);
    DeleteFile(binary);
    if(curl){
        sprintf(binary,"%s/curl/C",drawer);
        DeleteFile(binary);
    }
    sprintf(binary,"%s/%s",drawer,curl ? "curl":"bebboget");
    DeleteFile(binary);
    DeleteFile(log);
    DeleteFile(drawer);
    return status;
}

int nd_weather_install_curl(const char *response)
{
    char error[80];
    const char *status=install(error);
    FILE *file=fopen(response,"wb");
    int written;
    if(!file)return 10;
    written=fputs(status ? status:((SysBase->AttnFlags&AFF_68020) ?
                 "Curl installed for Weather":"Bebboget installed for Weather"),file)>=0;
    if(fclose(file))written=0;
    return written && !status ? 0:10;
}
