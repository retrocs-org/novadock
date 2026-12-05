#ifndef ND_DEPENDENCY_PATHS_H
#define ND_DEPENDENCY_PATHS_H

/* The Installer assigns NovaDock: to the selected shared drawer. */
#define ND_DEPENDENCY_DRAWER "NovaDock:Dependencies"
#define ND_DEPENDENCY_LHA ND_DEPENDENCY_DRAWER "/LhA"
#define ND_DEPENDENCY_UNZIP ND_DEPENDENCY_DRAWER "/UnZip"
#define ND_DEPENDENCY_AMISSL ND_DEPENDENCY_DRAWER "/AmiSSL-v5-OS3.lha"
#define ND_DEPENDENCY_CURL ND_DEPENDENCY_DRAWER "/Weather-curl.020"
#define ND_DEPENDENCY_BEBBOGET ND_DEPENDENCY_DRAWER "/Weather-bebboget00"

#define ND_DEPENDENCY_PROGRAM_VAR "NovaDock/Downloader"
#define ND_DEPENDENCY_ENGINE_VAR "NovaDock/DownloaderEngine"
#define ND_DEPENDENCY_MANAGED_ENGINE_VAR "NovaDock/BundledDownloaderEngine"
#define ND_DEPENDENCY_LHA_VAR "NovaDock/LhA"
#define ND_DEPENDENCY_UNZIP_VAR "NovaDock/UnZip"
#define ND_DEP_INSTALLING 101
#define ND_DEPENDENCY_JOB_PORT "NovaDock.Dependency.Install"
#define ND_DEPENDENCY_JOB_RESULT "T:NovaDock-Dependency.result"

#define ND_DEPENDENCY_ONLINE "T:NovaDock-Dependency.online"
#define ND_DEPENDENCY_PROBE_PORT "NovaDock.Dependency.Probe"
#define ND_DEPENDENCY_PROGRESS "T:NovaDock-Dependency.progress"
enum NDDependency {
    ND_DEP_ALL, ND_DEP_DOWNLOADER, ND_DEP_LHA, ND_DEP_UNZIP, ND_DEP_AMISSL,
    ND_DEP_ZIP, ND_DEP_UNRAR, ND_DEP_UNARJ, ND_DEP_UNLZX, ND_DEP_TAR, ND_DEP_GZIP,
    ND_DEP_LAST=ND_DEP_GZIP
};

#include <stddef.h>

#define ND_DEP_PATH_SIZE 96

struct NDToolDefinition {
    const char *label,*key,*managed,*version;
    const char *commands[7];
};
static const struct NDToolDefinition nd_tools[ND_DEP_LAST+1]={
    {NULL,NULL,NULL,NULL,{NULL}},
    {"Downloader",ND_DEPENDENCY_PROGRAM_VAR,NULL,NULL,
        {"C:curl","C:curl.020","C:curl.060","C:wget","C:bebboget00","C:bebboget",NULL}},
    {"LhA",ND_DEPENDENCY_LHA_VAR,ND_DEPENDENCY_LHA,"2.15",
        {"C:LhA","C:lha_68k","C:lha_68020","C:lha_68040",NULL}},
    {"UnZip",ND_DEPENDENCY_UNZIP_VAR,ND_DEPENDENCY_UNZIP,"6.0",{"C:UnZip",NULL}},
    {"AmiSSL",NULL,NULL,NULL,{NULL}},
    {"Zip","NovaDock/Zip",ND_DEPENDENCY_DRAWER "/Zip","2.2",{"C:Zip",NULL}},
    {"UnRAR","NovaDock/UnRAR",ND_DEPENDENCY_DRAWER "/UnRAR","3.4.3",{"C:UnRAR","C:RAR",NULL}},
    {"UnARJ","NovaDock/UnARJ",ND_DEPENDENCY_DRAWER "/UnARJ","1.04",{"C:UnARJ","C:ARJ",NULL}},
    {"UnLZX","NovaDock/UnLZX",ND_DEPENDENCY_DRAWER "/UnLZX","2.16",{"C:LZX","C:UnLZX",NULL}},
    {"Tar","NovaDock/Tar",ND_DEPENDENCY_DRAWER "/Tar","1.8",{"C:tar","C:GNUTar",NULL}},
    {"gzip","NovaDock/Gzip",ND_DEPENDENCY_DRAWER "/gzip","1.2.4",{"C:gzip",NULL}}
};

#endif
