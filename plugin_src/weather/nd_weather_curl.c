/* Bootstrap curl using the native Aminet client and a pinned archive. */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include "nd_aminet_http.h"
#include "nd_dependency_paths.h"
#include "nd_interaction.h"
#include "nd_update_hash.h"
#include "nd_weather_curl.h"
#include "nd_weather_isrg_root.h"

#define AMISSL_ARCHIVE_SIZE 4294781UL
#define AMISSL_ARCHIVE_SHA256 "722476cfbf21c0caf6ff4a77e32ee8baf67d3045db0e9ff2ccce6c782bed5847"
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

struct ArchiveDependency {
    const char *archive,*member,*digest;
    unsigned long size;
};
static const struct ArchiveDependency archive_tools[]={
    {"/util/arc/Zip.lha","Zip_v2.2/Zip",
     "7dca9a8552825ddfa78879cb05bbc0c02d0d55fa9b36083788553eb2581f0820",135918UL},
    {"/util/arc/unrar-68k-amigaos-bin.lha","unrar-3.4.3-68k-amigaos-bin/unrar",
     "54d762d0b162b21b5e6270ccf383cb0ad4c320daef32b4f9719b5725ae6e0dcc",96035UL},
    {"/util/arc/UnARJ241_104.lha","UnARJ/UnARJ",
     "89d2111264b95c5e1298071d2e8d8d58a443fb6f129a07f778b30a16cd3c4ae7",110004UL},
    {"/util/arc/UnLZX2.lha","UnLZX2/UnLZX.000",
     "74c3933391720c72577ba8907e803aeb507126953e1b49d7fde1a75146fde834",97107UL},
    {"/util/arc/AmiGNUtar.lha","AmiGNUtar/bin/GNUTar",
     "3323315cd7e19d2a611a8ee214c986cab9bd7a1e143f9a09316041a8a1a66ca6",506174UL},
    {"/util/pack/gzip124x2.lha","gzip124x2/gzip",
     "84c925192bf51a36dda479d77552dc2421bef9524600d847ebf719c03ac48eb2",64302UL}
};
static unsigned int active_tool,last_percent,tool_progress[ND_DEP_LAST];
static void progress(unsigned int percent)
{
    FILE *file;
    unsigned int i;
    if(last_percent==percent)return;
    last_percent=percent;
    tool_progress[active_tool-1]=percent;
    file=fopen(ND_DEPENDENCY_PROGRESS,"w");
    if(file){
        for(i=0;i<ND_DEP_LAST;++i)fprintf(file,i+1==ND_DEP_LAST ? "%u\n":"%u ",tool_progress[i]);
        fclose(file);
    }
}
static void begin_progress(unsigned int tool)
{
    active_tool=tool;last_percent=0;progress(1);
}
static int use_bundled_tool(unsigned int tool,const char *path,int curl)
{
    if(tool==ND_DEP_DOWNLOADER &&
       !SetVar(ND_DEPENDENCY_MANAGED_ENGINE_VAR,(STRPTR)(curl ? "CURL":"BEBBOGET"),-1,
               GVF_GLOBAL_ONLY|GVF_SAVE_VAR))return 0;
    return tool==ND_DEP_AMISSL ||
           SetVar((STRPTR)nd_tools[tool].key,(STRPTR)path,-1,GVF_GLOBAL_ONLY|GVF_SAVE_VAR);
}
static int transfer_progress(unsigned long received,unsigned long total)
{
    if(total)progress(1+(unsigned int)(received*98UL/total));
    return 1;
}

static int bootstrap_lha(const char *drawer,char *log,char *error)
{
    static const char *files[]={"lha_68k","lha_68020","lha_68040","LhA.guide","lha_68k.readme"};
    char archive[280],quoted[562],extracted[280];
    BPTR lock,old;
    unsigned int i;
    int ok=0;

    begin_progress(ND_DEP_LHA);
    sprintf(archive,"%s/lha.run",drawer);
    if(nd_aminet_fetch_archive_mirror("/util/arc/lha.run",archive,173803UL,120UL,transfer_progress,error,80) &&
       verify_archive(archive,173803UL,"76bae515264fcc3e1c69058ff03a4bcb096152a732cf19fdb03cceee18932497") &&
       nd_quote_path(quoted,sizeof(quoted),archive)){
        progress(ND_DEP_INSTALLING);
        lock=Lock((STRPTR)drawer,ACCESS_READ);
        if(lock){
            old=CurrentDir(lock);
            ok=command(quoted,log);
            CurrentDir(old);UnLock(lock);
        }
        sprintf(extracted,"%s/lha_68k",drawer);
        if(ok)ok=Rename(extracted,ND_DEPENDENCY_LHA)!=0 || exists(ND_DEPENDENCY_LHA);
    }
    DeleteFile(archive);
    for(i=0;i<sizeof(files)/sizeof(files[0]);++i){
        sprintf(extracted,"%s/%s",drawer,files[i]);DeleteFile(extracted);
    }
    return ok;
}

static int amissl_current(void)
{
    struct Library *library=OpenLibrary("amisslmaster.library",5);
    int current=0;
    if(library){
        current=library->lib_Version>5 || library->lib_Revision>=27;
        CloseLibrary(library);
    }
    return current && exists("AmiSSL:Certs");
}

static const char *run_amissl_installer(const char *drawer,const char *lha,const char *log)
{
    const char *installer=exists("SYS:System/Installer") ? "SYS:System/Installer":"C:Installer";
    const char *status="Could not unpack the AmiSSL installer archive";
    char source[280],quoted_lha[194],line[880],archive[562],destination[562];
    BPTR lock,old;

    if(!exists(installer))return "AmiSSL archive saved. Install the Amiga Installer to continue.";
    sprintf(source,"%s/",drawer);
    if(!nd_quote_path(archive,sizeof(archive),ND_DEPENDENCY_AMISSL) ||
       !nd_quote_path(destination,sizeof(destination),source) ||
       !nd_quote_path(quoted_lha,sizeof(quoted_lha),lha))return status;
    {
        char extract[1350];
        sprintf(extract,"%s x %s %s",quoted_lha,archive,destination);
        if(command(extract,log)){
            sprintf(source,"%s/AmiSSL",drawer);
            lock=Lock(source,ACCESS_READ);
            if(lock){
                old=CurrentDir(lock);
                sprintf(line,"%s Install-AmiSSL APPNAME AmiSSL MINUSER 2 DEFUSER 2 NOPRETEND NOLOG NOPRINT",installer);
                status=command(line,log) ? NULL:"AmiSSL Installer did not finish. Use Download to retry.";
                CurrentDir(old);UnLock(lock);
            }
        }
    }
    sprintf(source,"%s/AmiSSL",drawer);
    if(exists(source) && nd_quote_path(destination,sizeof(destination),source)){
        sprintf(line,"C:Delete %s ALL QUIET",destination);
        (void)command(line,log);
    }
    return status;
}

static const char *install(char *error,unsigned int tool)
{
    char staging[64],drawer[256],archive[280],binary[280],log[280];
    char line[1200],quoted_archive[562],quoted_path[562];
    const char *status="Could not create downloader staging drawer";
    char custom_lha[96],quoted_lha[194];
    const char *lha=ND_DEPENDENCY_LHA,*target,*member;
    int shared=exists("NovaDock:"),curl=0;
    struct Library *ssl=NULL;
    BPTR lock;
    unsigned long size;
    const char *archive_url,*digest;
    if(SysBase->AttnFlags&AFF_68020)ssl=OpenLibrary("amisslmaster.library",5);
    if(ssl){curl=exists("AmiSSL:Certs");CloseLibrary(ssl);}
    target=shared ? (curl ? ND_DEPENDENCY_CURL:ND_DEPENDENCY_BEBBOGET):
                    (curl ? ND_WEATHER_CURL:ND_WEATHER_BEBBOGET);
    member=curl ? "curl/C/curl.020":"bebboget/bebboget00";
    size=curl ? CURL_ARCHIVE_SIZE:BEBBOGET_ARCHIVE_SIZE;
    archive_url=curl ? CURL_ARCHIVE:BEBBOGET_ARCHIVE;
    digest=curl ? CURL_ARCHIVE_SHA256:BEBBOGET_ARCHIVE_SHA256;
    if(tool==ND_DEP_UNZIP){
        target=ND_DEPENDENCY_UNZIP;member="UnZip/UnZip";
        archive_url="/util/arc/UnZip-6.0.lha";size=371243UL;
        digest="fdde08377acb028552603b69c7939ac3fac7b555ec962910c1979d3264faa449";
    }else if(tool==ND_DEP_AMISSL){
        if(!(SysBase->AttnFlags&AFF_68020))return "AmiSSL requires a 68020 or newer";
        if(amissl_current())return NULL;
        target=ND_DEPENDENCY_AMISSL;member="";
        archive_url="/util/libs/AmiSSL-v5-OS3.lha";size=AMISSL_ARCHIVE_SIZE;
        digest=AMISSL_ARCHIVE_SHA256;
    }
    if(tool>=ND_DEP_ZIP&&tool<=ND_DEP_LAST){
        const struct ArchiveDependency *package=&archive_tools[tool-ND_DEP_ZIP];
        target=nd_tools[tool].managed;member=package->member;
        archive_url=package->archive;size=package->size;digest=package->digest;
    }
    if(!shared && tool!=ND_DEP_DOWNLOADER)return "Install NovaDock before downloading shared tools";
    if(GetVar(ND_DEPENDENCY_LHA_VAR,custom_lha,sizeof(custom_lha),GVF_GLOBAL_ONLY)>0 && exists(custom_lha))
        lha=custom_lha;
    else if(!shared && exists("C:LhA"))lha="C:LhA";
    if(!shared && !exists(lha))return "Install a compatible C:LhA for this portable copy";

    if(shared && !exists(ND_DEPENDENCY_DRAWER)){
        lock=CreateDir(ND_DEPENDENCY_DRAWER);
        if(lock)UnLock(lock);
        else if(!exists(ND_DEPENDENCY_DRAWER))return status;
    }
    if(shared)sprintf(staging,ND_DEPENDENCY_DRAWER "/Weather-%08lx",(ULONG)FindTask(NULL));
    else sprintf(staging,"PROGDIR:WeatherCurl-%08lx",(ULONG)FindTask(NULL));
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
    if(tool==ND_DEP_LHA)lha=ND_DEPENDENCY_LHA;
    if(!exists(lha)){
        if(!bootstrap_lha(drawer,log,error)){
            status="Could not install managed LhA";
            goto cleanup;
        }
        if(tool!=ND_DEP_LHA){
            if(!use_bundled_tool(ND_DEP_LHA,ND_DEPENDENCY_LHA,0)){
                status="LhA downloaded. Could not select the bundled copy.";
                goto cleanup;
            }
            progress(100);
        }
    }
    begin_progress(tool);
    if(tool==ND_DEP_LHA){status=NULL;goto cleanup;}
    if(tool==ND_DEP_AMISSL && verify_archive(target,size,digest)){
        progress(ND_DEP_INSTALLING);
        status=run_amissl_installer(drawer,lha,log);
        goto cleanup;
    }
    if(tool!=ND_DEP_AMISSL && exists(target)){
        status=tool==ND_DEP_DOWNLOADER && !curl && !install_bebboget_root() ? "Could not set up the bebboget CA certificate":NULL;
        goto cleanup;
    }
    if(!nd_aminet_fetch_archive_mirror(archive_url,archive,size,300UL,transfer_progress,error,80)){
        status=error;
        goto cleanup;
    }
    status="Aminet tool archive checksum mismatch";
    if(!verify_archive(archive,size,digest))goto cleanup;
    progress(ND_DEP_INSTALLING);
    if(tool==ND_DEP_AMISSL){
        status="Could not save the AmiSSL installer archive";
        if((!exists(target) || DeleteFile((STRPTR)target)) && Rename(archive,(STRPTR)target))
            status=run_amissl_installer(drawer,lha,log);
        goto cleanup;
    }
    status="LhA could not extract the tool";
    sprintf(line,"%s/",drawer);
    if(!nd_quote_path(quoted_archive,sizeof(quoted_archive),archive) ||
       !nd_quote_path(quoted_path,sizeof(quoted_path),line) ||
       !nd_quote_path(quoted_lha,sizeof(quoted_lha),lha))goto cleanup;
    sprintf(line,"%s -q x %s %s %s",quoted_lha,quoted_archive,member,quoted_path);
    if(!command(line,log) || !exists(binary))goto cleanup;
    if(tool==ND_DEP_DOWNLOADER && curl){
        status="curl needs a working AmiSSL 5.27+ installation";
        if(!nd_quote_path(quoted_path,sizeof(quoted_path),binary))goto cleanup;
        sprintf(line,"%s --disable --version",quoted_path);
        if(!command(line,log) || !supports_https(log))goto cleanup;
    }
    if(tool==ND_DEP_DOWNLOADER && !curl && !install_bebboget_root()){
        status="Could not set up the bebboget CA certificate";
        goto cleanup;
    }
    status="Could not install the downloaded tool";
    if(!Rename(binary,(STRPTR)target))goto cleanup;
    status=NULL;
cleanup:
    if(!status){
        if(shared && !use_bundled_tool(tool,tool==ND_DEP_LHA ? ND_DEPENDENCY_LHA:target,curl))status="Tool downloaded. Could not select the bundled copy.";
        else progress(100);
    }
    DeleteFile(archive);
    if(*member){
        char *slash;
        DeleteFile(binary);
        while((slash=strrchr(binary,'/'))!=NULL&&slash>binary+strlen(drawer)){
            *slash=0;
            DeleteFile(binary);
        }
    }
    DeleteFile(log);
    DeleteFile(drawer);
    return status;
}

int nd_weather_install_dependency(const char *response,unsigned int tool)
{
    char error[80];
    const char *status;
    int installed_ssl=0;
    unsigned int archive_tool;
    if(tool>ND_DEP_LAST)return 10;
    if(tool==ND_DEP_ALL){
        status=install(error,ND_DEP_LHA);
        if(!status)status=install(error,ND_DEP_DOWNLOADER);
        if(!status)status=install(error,ND_DEP_UNZIP);
        if(!status && (SysBase->AttnFlags&AFF_68020) && !amissl_current()){
            status=install(error,ND_DEP_AMISSL);
            installed_ssl=!status;
        }
        for(archive_tool=ND_DEP_ZIP;!status&&archive_tool<=ND_DEP_LAST;++archive_tool)
            status=install(error,archive_tool);
    }else{
        installed_ssl=tool==ND_DEP_AMISSL && (SysBase->AttnFlags&AFF_68020) && !amissl_current();
        status=install(error,tool);
    }
    FILE *file=fopen(response,"wb");
    int written;
    if(!file)return 10;
    written=fputs(status ? status:(installed_ssl ? "AmiSSL Installer finished. Follow its reboot instructions.":"Tools ready"),file)>=0;
    if(fclose(file))written=0;
    return written && !status ? 0:10;
}
