/* Five-day weather with cached data and isolated HTTPS downloader workers. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nd_plugin_versions.h"
#include "nd_client.h"
#include "nd_option_runtime.h"
#include "nd_interaction.h"
#include "nd_weather_window.h"
#include "nd_weather.h"
#include "nd_weather_codes.h"
#include "nd_weather_art.h"
#include "nd_fetch_worker.h"
#include "nd_weather_curl.h"
#if defined(ND_PLUGIN_RESOURCES)
#include "nd_plugin_resources.h"
#endif
const char nd_version[]=ND_PLUGIN_VER_STRING(WEATHER,"Weather");
long __stack=32768;
struct WeatherSettings {char location[96],program[96],engine[8],units[8];unsigned int minutes;};
enum WeatherPhase { WEATHER_GEOCODE=1, WEATHER_FORECAST, WEATHER_INSTALL_CURL };
struct WeatherJob {struct MsgPort *port;char name[80],directory[160],command[1800];ULONG started;int transferred,phase,engine;};
static struct NDWeather forecast;
static struct WeatherJob job;
static char response[ND_WEATHER_RESPONSE+2],latitude[20],longitude[20],status[80];
static int have,stale;
extern struct ExecBase *SysBase;
enum WeatherDownloader { USE_WGET, USE_CURL, USE_BEBBOGET };
static const struct {const char *path; int engine;} downloaders[]={
    {ND_WEATHER_CURL,USE_CURL},{ND_WEATHER_BEBBOGET,USE_BEBBOGET},
    {"C:curl",USE_CURL},{"C:curl.020",USE_CURL},{"C:curl.060",USE_CURL},
    {"C:wget",USE_WGET},{"C:bebboget00",USE_BEBBOGET}
};
#define DOWNLOADER_COUNT (1+sizeof(downloaders)/sizeof(downloaders[0]))
static unsigned int preferred,attempts;
static int compatible(const char *path)
{
    size_t length=strlen(path);
    if(length>=4 && !strcmp(path+length-4,".020"))
        return (SysBase->AttnFlags&AFF_68020)!=0;
    if(length>=4 && !strcmp(path+length-4,".060"))
        return (SysBase->AttnFlags&(AFF_68060|AFF_FPU40))==(AFF_68060|AFF_FPU40);
    return 1;
}
static int resolve_downloader(const struct WeatherSettings *s,char *path,size_t size,int *engine)
{
    unsigned int candidate;
    char lower[180];
    int configured=!strcmp(s->engine,"WGET") ? USE_WGET :
                   (!strcmp(s->engine,"BEBBOGET") ? USE_BEBBOGET:USE_CURL);
    /* Rotate through the configured downloader and the built-in candidates. */
    while(attempts<DOWNLOADER_COUNT){
        BPTR lock;
        const char *name;
        size_t i;
        candidate=(preferred+attempts++)%DOWNLOADER_COUNT;
        name=candidate ? downloaders[candidate-1].path:s->program;
        *engine=candidate ? downloaders[candidate-1].engine:configured;
        if(!name[0] || (candidate && !strcmp(name,s->program) && *engine==configured))continue;
        lock=Lock((STRPTR)name,ACCESS_READ);
        if(lock){
            LONG ok=NameFromLock(lock,path,size);
            UnLock(lock);
            if(!ok)continue;
            for(i=0;path[i];++i)lower[i]=(char)tolower((unsigned char)path[i]);
            lower[i]=0;
            if(compatible(lower))return 1;
        }
    }
    return 0;
}
static ULONG received;
static void settings_read(const char *id,struct WeatherSettings *s)
{
    struct NDOptionString fields[5];char minutes[12];
    fields[0].key="LOCATION";fields[0].fallback="";fields[0].out=s->location;fields[0].limit=sizeof(s->location);
    fields[1].key="PROGRAM";fields[1].fallback="C:curl";fields[1].out=s->program;fields[1].limit=sizeof(s->program);
    fields[2].key="ENGINE";fields[2].fallback="CURL";fields[2].out=s->engine;fields[2].limit=sizeof(s->engine);
    fields[3].key="UNITS";fields[3].fallback="C";fields[3].out=s->units;fields[3].limit=sizeof(s->units);
    fields[4].key="REFRESH_MINUTES";fields[4].fallback="30";fields[4].out=minutes;fields[4].limit=sizeof(minutes);
    nd_plugin_option_strings(id,fields,5);s->minutes=(unsigned int)atoi(minutes);
    if(s->minutes<15 || s->minutes>360)s->minutes=30;
}
static int read_response(const char *path)
{
    FILE *f=fopen(path,"rb");size_t size;if(!f)return 0;
    size=fread(response,1,ND_WEATHER_RESPONSE+1,f);
    if(ferror(f) || size>ND_WEATHER_RESPONSE || memchr(response,0,size)){fclose(f);return 0;}
    fclose(f);response[size]=0;return size>0;
}
static void cache_load(unsigned long key)
{
    FILE *f=fopen("ENVARC:NovaDock/Weather.cache","rb");char header[96];unsigned long stored,stamp;size_t size;
    if(!f)return;
    if(!fgets(header,sizeof(header),f) || sscanf(header,"NDWEATHER1 %lx %lu",&stored,&stamp)!=2 || stored!=key){fclose(f);return;}
    size=fread(response,1,ND_WEATHER_RESPONSE+1,f);fclose(f);
    if(size>ND_WEATHER_RESPONSE || memchr(response,0,size))return;response[size]=0;
    if(nd_weather_parse(response,&forecast)){have=1;received=stamp;}
}
static void cache_save(unsigned long key)
{
    BPTR lock;char dir[160],path[180],old[180];FILE *f;int serial,ok,backed=0;
    lock=Lock("ENVARC:NovaDock",ACCESS_READ);if(lock)UnLock(lock);
    else{lock=CreateDir("ENVARC:NovaDock");if(!lock)return;UnLock(lock);}
    for(serial=0;serial<20;++serial){sprintf(dir,"ENVARC:NovaDock/WeatherSave-%08lx-%d",(ULONG)FindTask(NULL),serial);lock=CreateDir(dir);if(lock){UnLock(lock);break;}}
    if(serial==20)return;sprintf(path,"%s/new",dir);sprintf(old,"%s/old",dir);f=fopen(path,"wb");
    if(!f){DeleteFile(dir);return;}
    ok=fprintf(f,"NDWEATHER1 %08lx %lu\n",key,(unsigned long)received)>0 && fputs(response,f)>=0;
    if(fclose(f))ok=0;
    if(ok){lock=Lock("ENVARC:NovaDock/Weather.cache",ACCESS_READ);if(lock){UnLock(lock);backed=Rename("ENVARC:NovaDock/Weather.cache",old)!=0;if(!backed)ok=0;}}
    if(ok && !Rename(path,"ENVARC:NovaDock/Weather.cache"))ok=0;
    if(ok){if(backed)DeleteFile(old);}else if(backed && !Rename(old,"ENVARC:NovaDock/Weather.cache")){DeleteFile(path);return;}
    DeleteFile(path);DeleteFile(dir);
}
static void job_close(void)
{
    if(job.port)fetch_close_port(job.port);job.port=NULL;
    if(!job.transferred && job.directory[0])fetch_clean(job.directory);
    memset(&job,0,sizeof(job));
}
static int job_start(const char *program,const struct WeatherSettings *s,const char *url,int phase)
{
    BPTR lock,input,output;char executable[180],tool[370],quoted[1800],self[370],command[600],path[200];
    int serial,engine;size_t n;LONG rc;
    if(job.port)return 0;
    if(phase!=WEATHER_INSTALL_CURL && !resolve_downloader(s,executable,sizeof(executable),&engine)){
        if(!status[0])strcpy(status,"No HTTPS downloader found; use Install HTTPS");
        return 0;
    }
    memset(&job,0,sizeof(job));job.phase=phase;job.started=weather_ticks();
    if(phase!=WEATHER_INSTALL_CURL)job.engine=engine;
    for(serial=0;serial<20;++serial){sprintf(job.directory,"T:NovaDockWeather-%08lx-%08lx-%d",(ULONG)FindTask(NULL),job.started,serial);lock=CreateDir(job.directory);if(lock){UnLock(lock);break;}}
    if(serial==20){job.directory[0]=0;return 0;}
    if(phase==WEATHER_INSTALL_CURL){
        if(!nd_quote_path(self,sizeof(self),program))goto fail;
        sprintf(job.command,"%s INSTALL %s",self,job.directory);
    }else{
        if(!nd_quote_path(tool,sizeof(tool),executable))goto fail;
        sprintf(path,"%s/response",job.directory);if(!nd_quote_path(quoted,sizeof(quoted),path))goto fail;
        sprintf(job.command,"%s %s %s",tool,engine==USE_CURL ? "--disable --fail --silent --show-error --connect-timeout 90 --max-time 120 --output":
                engine==USE_BEBBOGET ? "-q -T 120 --redir 1 -o":"--no-verbose --timeout=30 --tries=1 --output-document",quoted);
        if(engine==USE_WGET){
            sprintf(path,"%s/fetch.log",job.directory);
            if(!nd_quote_path(quoted,sizeof(quoted),path))goto fail;
            strcat(job.command," --output-file ");strcat(job.command,quoted);
        }
        n=strlen(job.command);if(!nd_quote_path(quoted,sizeof(quoted),url) || n+strlen(quoted)+2>=sizeof(job.command))goto fail;
        strcat(job.command," ");strcat(job.command,quoted);
    }
    job.port=CreateMsgPort();if(!job.port)goto fail;
    sprintf(job.name,"NovaDock.Weather.%08lx.%08lx.%d",(ULONG)FindTask(NULL),job.started,serial);job.port->mp_Node.ln_Name=job.name;
    Forbid();AddPort(job.port);Permit();
    if(!nd_quote_path(self,sizeof(self),program))goto fail;sprintf(command,"%s WORK %s",self,job.name);
    input=Open("NIL:",MODE_OLDFILE);output=Open("NIL:",MODE_NEWFILE);
    if(!input || !output){if(input)Close(input);if(output)Close(output);goto fail;}
    rc=SystemTags(command,SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,NP_StackSize,32768UL,TAG_DONE);
    if(rc==-1){Close(input);Close(output);goto fail;}strcpy(status,phase==WEATHER_INSTALL_CURL ? "Installing downloader from Aminet":"Updating forecast");return 1;
fail:job_close();return 0;
}
/* 0 waiting, 1 valid response ready, -1 failure. */
static int job_events(void)
{
    struct FetchMessage *m;int result=0;char path[200];
    if(!job.port)return 0;
    while((m=(struct FetchMessage *)GetMsg(job.port))!=NULL){
        if(m->magic!=FETCH_MAGIC || m->msg.mn_Length!=sizeof(*m)){
            if(m->msg.mn_ReplyPort)ReplyMsg((struct Message *)m);continue;
        }
        if(m->kind==1){
            if(job.transferred)m->kind=-1;
            else{strcpy(m->command,job.command);strcpy(m->directory,job.directory);job.transferred=1;}
            ReplyMsg((struct Message *)m);
        }else if(m->kind==2){
            int message;
            sprintf(path,"%s/response",m->directory);
            message=read_response(path);
            if(message && job.engine==USE_BEBBOGET)message=nd_weather_decode_chunks(response);
            result=m->result==0 && message ? 1:-1;
            if(job.phase==WEATHER_INSTALL_CURL){
                snprintf(status,sizeof(status),"%s",message ? response:"Downloader installation failed");
            }else if(result<0){
                FILE *log;char detail[4097];size_t size=0;const char *problem;
                sprintf(path,"%s/fetch.log",m->directory);log=fopen(path,"rb");
                if(log){size=fread(detail,1,sizeof(detail)-1,log);fclose(log);}detail[size]=0;
                problem=nd_weather_download_problem(detail);
                if(problem){strncpy(status,problem,sizeof(status)-1);status[sizeof(status)-1]=0;}
                else if(m->result)sprintf(status,"HTTPS downloader failed (code %ld)",m->result);
                else strcpy(status,"Weather service returned an empty or oversized response");
            }
            fetch_clean(m->directory);FreeVec(m);break;
        }
    }
    if(!result && (ULONG)(weather_ticks()-job.started)>=(job.phase==WEATHER_INSTALL_CURL ? 21000UL:7500UL)){strcpy(status,job.phase==WEATHER_INSTALL_CURL ? "Downloader installation timed out":"Weather download timed out");result=-1;}
    return result;
}
static struct NDWeatherView *panel_open(const struct WeatherSettings *s)
{return nd_weather_view_open(s->location,!strcmp(s->units,"F"),&forecast,have,stale,status);}
static void panel_update(struct NDWeatherView *panel,const struct WeatherSettings *s)
{nd_weather_view_update(panel,!strcmp(s->units,"F"),&forecast,have,stale,status);}
int main(int argc,char **argv)
{
    struct NDClient client;struct NDWeatherView *panel=NULL;struct WeatherSettings settings,next;
    unsigned int event,elapsed=0;unsigned long key=0,until=0,last_attempt=0,interval,extra;
    char url[1000],caption[32],value[32],badge[2];int reread=1,pending=0,install_pending=0,result,phase,action,changed,downloader_changed;
    if(argc==3 && !strcmp(argv[1],"WORK"))return fetch_worker(argv[2]);
    if(argc==3 && !strcmp(argv[1],"INSTALL") && FETCH_DIR_VALID(argv[2]) &&
       strlen(argv[2])<sizeof(job.directory)){
        char path[200];
        ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
        sprintf(path,"%s/response",argv[2]);
        return nd_weather_install_curl(path);
    }
    if(argc<2)return 20;((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    if(!nd_client_init(&client,argv[1]))return 20;memset(&settings,0,sizeof(settings));strcpy(status,"Set location in Weather settings");
    for(;;){
        if(reread){settings_read(argv[1],&next);changed=strcmp(next.location,settings.location) || strcmp(next.units,settings.units);
            downloader_changed=strcmp(next.program,settings.program) || strcmp(next.engine,settings.engine);
            if(downloader_changed){if(job.phase!=WEATHER_INSTALL_CURL)job_close();preferred=attempts=0;until=0;}
            settings=next;key=nd_weather_key(settings.location,!strcmp(settings.units,"F"));reread=0;
            if(changed){if(job.phase!=WEATHER_INSTALL_CURL)job_close();attempts=0;have=0;stale=0;latitude[0]=longitude[0]=0;cache_load(key);pending=settings.location[0]!=0;until=0;}
            interval=(unsigned long)settings.minutes*3000UL;
            if(have && (ULONG)(weather_ticks()-received)>=interval)stale=1;
            if(have && !stale && (ULONG)(weather_ticks()-received)<interval){until=interval-(ULONG)(weather_ticks()-received);pending=0;if(job.phase!=WEATHER_INSTALL_CURL)strcpy(status,"Cached forecast");}
            if(panel){nd_weather_view_close(panel);panel=panel_open(&settings);}
        }
        until=until>elapsed ? until-elapsed:0;
        if(settings.location[0] && !until && !job.port)pending=1;
        if(install_pending && !job.port){
            install_pending=0;pending=0;
            if(!job_start(argv[0],&settings,NULL,WEATHER_INSTALL_CURL)){
                strcpy(status,"Could not start downloader installation");until=15000UL;
            }
            panel_update(panel,&settings);
        }
        if(pending && !job.port){pending=0;last_attempt=weather_ticks();
            result=latitude[0] ? nd_weather_forecast_url(latitude,longitude,!strcmp(settings.units,"F"),url,sizeof(url)):nd_weather_search_url(settings.location,url,sizeof(url));
            if(!attempts)status[0]=0;
            if(!result || !job_start(argv[0],&settings,url,latitude[0] ? WEATHER_FORECAST:WEATHER_GEOCODE)){
                until=15000UL;stale=have;preferred=attempts=0;
                if(!status[0])strcpy(status,"Could not start update");
            }
            panel_update(panel,&settings);
        }
        phase=job.phase;result=job_events();
        if(result){job_close();
            if(phase==WEATHER_INSTALL_CURL){
                if(result>0)preferred=(SysBase->AttnFlags&AFF_68020) ? 1:2;
                attempts=0;pending=0;until=result>0 ? 150UL:15000UL;
            }else{
                if(result==1){
                    preferred=(preferred+attempts-1)%DOWNLOADER_COUNT;
                    attempts=0;
                }
                if(result==1 && phase==WEATHER_GEOCODE){
                    if(nd_weather_geocode(response,latitude,longitude,sizeof(latitude))){pending=1;until=0;}
                    else{strcpy(status,"Location not found");until=15000UL;stale=have;}
                }else if(result==1 && phase==WEATHER_FORECAST && nd_weather_parse(response,&forecast)){
                    have=1;stale=0;received=weather_ticks();until=(ULONG)settings.minutes*3000UL;
                    strcpy(status,"Updated");cache_save(key);
                }else if(result<0 && attempts<DOWNLOADER_COUNT && strcmp(status,"Weather download timed out")){
                    pending=1;until=0;
                }else{
                    if(result>0)strcpy(status,"Weather service returned an invalid forecast");
                    stale=have;until=15000UL;preferred=attempts=0;
                }
            }
            panel_update(panel,&settings);
        }
        if(have){sprintf(caption,"WX:%d %.24s",forecast.code,settings.location);nd_weather_temperature(forecast.temperature,!strcmp(settings.units,"F"),value);}
        else{sprintf(caption,"WX:-1 %.24s",settings.location);strcpy(value,settings.location[0] ? "NO DATA":"SET LOCATION");}
        event=nd_client_update_art_quiet(&client,caption,value,"weather",(unsigned int)nd_weather_art_state(have ? forecast.code:-1),elapsed,500U);
        badge[0]=stale ? '*':0;badge[1]=0;if(!(event&ND_EVENT_QUIT))event|=nd_client_set_badge(&client,badge);
        if(event&ND_EVENT_QUIT)break;if(event&ND_EVENT_SETTINGS)reread=1;
        if(event&ND_EVENT_CLICK){if(panel)nd_weather_view_raise(panel);else panel=panel_open(&settings);}
        action=nd_weather_view_event(panel);
        if(action==-1 || action==101){nd_weather_view_close(panel);panel=NULL;}
        else if(action==102 && job.phase!=WEATHER_INSTALL_CURL)install_pending=1;
        else if(action==100 && !job.port && (ULONG)(weather_ticks()-last_attempt)>=3000UL){until=0;pending=settings.location[0]!=0;}
        extra=nd_weather_view_signals(panel)|(job.port ? 1UL<<job.port->mp_SigBit:0);
        elapsed=nd_client_wait_signals(&client,500U,extra);
    }
    job_close();nd_weather_view_close(panel);nd_client_close(&client);return 0;
}
