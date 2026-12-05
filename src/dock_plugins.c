#include "nd_aminotis.h"
#include "nd_plugin_labels.h"
#include "nd_trace.h"
/* NovaDock: Plugin processes, the plugin protocol and the watchdog. */
#include "dock_internal.h"
#include "nd_reply.h"
#include "nd_artwork.h"

/* Defined below, private to this file. */
static int launch_plugin(struct NDDock *dock,int index,int restarted);
static void wake_plugin(struct NDDock *dock,int index);
static int find_wake_port(struct NDDock *dock,int index,struct Task *task);

/* Is PLUGIN_TASK the owner of the plugin's public wake port?  Called under
 * Forbid() by the caller or for a fresh task; never signals. */
static int find_wake_port(struct NDDock *dock,int index,struct Task *task)
{
    char name[ND_ID_LEN+16];
    struct MsgPort *port;
    int owned;
    if (!task) return 0;
    strcpy(name,ND_WAKE_PORT_PREFIX);
    strcat(name,dock->conf.items[index].id);
    Forbid();
    port=FindPort((STRPTR)name);
    owned=port && port->mp_SigTask==task;
    Permit();
    return owned;
}
/* Wake the plugin of tile INDEX.  A plugin with a wake port is signalled
 * only while that port still names its task, so a task that has exited is
 * never signalled even if Exec reused its memory.  Legacy plugins keep the
 * ready/wait-list check. */
static void wake_plugin(struct NDDock *dock,int index)
{
    struct Task *task=dock->plugin_task[index];
    if (!task) return;
    Forbid();
    if (dock->plugin_wake_port[index] ? find_wake_port(dock,index,task) :
                                        task_exists(task))
        Signal(task,ND_WAKE_SIGNAL);
    else {dock->plugin_task[index]=NULL;dock->plugin_wake_port[index]=0;}
    Permit();
}

/* PROGDIR belongs to this process, not the asynchronous Shell. Resolve
 * every executable before handing it to that Shell; suppress missing-volume
 * requesters so absent plugins fail quietly and the watchdog can retry. */
static int resolve_plugin_executable(struct NDDock *dock,const char *configured,
                                      char *path,unsigned int size)
{
    char candidate[520];size_t length;BPTR lock;APTR requesters;int ok;
    if(!configured || !*configured)return 0;
    if(strchr(configured,':')){
        if(strlen(configured)>=sizeof(candidate))return 0;
        strcpy(candidate,configured);
    }else{
        length=strlen(dock->directory);
        if(!length || length+strlen(configured)+2>=sizeof(candidate))return 0;
        strcpy(candidate,dock->directory);
        if(candidate[length-1]!=':' && candidate[length-1]!='/')strcat(candidate,"/");
        strcat(candidate,configured);
    }
    requesters=quiet_requesters();lock=Lock((STRPTR)candidate,ACCESS_READ);
    ok=lock && NameFromLock(lock,path,(LONG)size);
    if(lock)UnLock(lock);restore_requesters(requesters);
    return ok;
}

/* Seasonal history is written only on a startup or settings change, never
 * in the animation loop. Keep settings on uninstall preserves this record. */
#include "nd_seasonal.h"
#include "nd_calendar.h"
void remember_christmas(const struct NDConfig *cfg)
{
 int i=nd_christmas_index(cfg),year,month,day;BPTR lock;
 struct DateStamp stamp;char history[80];
 if(i<0 || !cfg->items[i].enabled)return;
 lock=CreateDir("ENVARC:NovaDock");if(lock)UnLock(lock);
 (void)nd_christmas_remember("ENVARC:NovaDock/Christmas.history");
 DateStamp(&stamp);calendar_date_from_days(stamp.ds_Days,&year,&month,&day);
 if(month==11 && day>=10 && day<=25){
  sprintf(history,"ENVARC:NovaDock/Christmas-%d.history",year);
  (void)nd_christmas_remember(history);
 }
}
void christmas_startup(struct NDDock *dock)
{
 struct DateStamp stamp;int year,month,day,index,status;BPTR lock;
 struct NDConfig *next,*permanent;char executable[520];
 char history[80];
 remember_christmas(&dock->conf);
 DateStamp(&stamp);calendar_date_from_days(stamp.ds_Days,&year,&month,&day);
 sprintf(history,"ENVARC:NovaDock/Christmas-%d.history",year);
 if(!nd_christmas_eligible(&dock->conf,month+1,day,1,history))return;
 index=nd_christmas_index(&dock->conf);
 if(!resolve_plugin_executable(dock,index>=0 ? dock->conf.items[index].command:
                  "Plugins/Christmas",executable,sizeof(executable)))return;
 next=(struct NDConfig *)alloc_data(sizeof(*next));
 permanent=(struct NDConfig *)alloc_data(sizeof(*permanent));
 if(!next || !permanent)goto done;
 *next=dock->conf;
 status=nd_load_config(permanent,"ENVARC:NovaDock/novadock.cfg");
 if(status>0)goto done; /* Never replace a damaged permanent profile. */
 if(status<0)*permanent=dock->conf;
 if(!nd_christmas_enable(next) || !nd_christmas_enable(permanent))goto done;
 lock=CreateDir("ENVARC:NovaDock");if(lock)UnLock(lock);
 /* Apply only this addition to the permanent profile; unrelated Use-only
  * changes remain session-only. Write complete configurations with backups. */
 if(!nd_write_config(permanent,"ENVARC:NovaDock/novadock.cfg"))goto done;
 lock=CreateDir("ENV:NovaDock");if(lock)UnLock(lock);
 (void)nd_write_config(next,"ENV:NovaDock/novadock.cfg");
 (void)nd_christmas_remember(history);
 dock->conf=*next;invalidate_settings_cache(dock);
done:
 if(next)FreeVec(next);if(permanent)FreeVec(permanent);
}

static int plugin_launch_feedback(struct NDDock *dock,int index,const char *status,int result)
{
    struct NDItem *item=&dock->conf.items[index];
    item->online=0;strcpy(item->value,status);item->meter=ND_NO_METER;
    sync_plugin_twins(dock,index);mark_tile_dirty(dock,index);return result;
}
/* Removed clients may still be running a worker. Keep their IDs unavailable
 * until the producer task exits, even if a later profile adds the ID back. */
static void prune_retired_plugins(struct NDDock *dock)
{
    int i=0;
    while (i<dock->retired_plugins_count) {
        if (task_exists(dock->retired_plugins[i].task)) ++i;
        else {
            --dock->retired_plugins_count;
            dock->retired_plugins[i]=dock->retired_plugins[dock->retired_plugins_count];
        }
    }
}

static int plugin_id_retired(const struct NDDock *dock,const char *id)
{
    int i;
    for (i=0;i<dock->retired_plugins_count;++i)
        if (!strcmp(dock->retired_plugins[i].id,id)) return 1;
    return 0;
}

int retire_removed_plugins(struct NDDock *dock,const struct NDConfig *old,
                           const struct NDConfig *next,struct Task **tasks,int commit)
{
    int i,j,count;
    prune_retired_plugins(dock);
    count=dock->retired_plugins_count;
    for (i=0;i<old->count;++i) {
        const struct NDItem *item=&old->items[i];
        if (item->kind!=ND_ITEM_PLUGIN || !tasks[i] || !task_exists(tasks[i]) ||
            plugin_id_retired(dock,item->id)) continue;
        for (j=0;j<i;++j)
            if (old->items[j].kind==ND_ITEM_PLUGIN && tasks[j] &&
                !strcmp(old->items[j].id,item->id) && task_exists(tasks[j])) break;
        if (j<i) continue;
        for (j=0;j<next->count;++j)
            if (next->items[j].kind==ND_ITEM_PLUGIN && !strcmp(next->items[j].id,item->id)) break;
        if (j<next->count) continue;
        if (count==ND_MAX_ITEMS) return 0;
        if (commit) {
            strcpy(dock->retired_plugins[count].id,item->id);
            dock->retired_plugins[count].task=tasks[i];
            ++dock->retired_plugins_count;
            Forbid();
            if (task_exists(tasks[i])) Signal(tasks[i],ND_WAKE_SIGNAL);
            Permit();
        }
        ++count;
    }
    return 1;
}

static int launch_plugin(struct NDDock *dock,int index,int restarted)
{
    char cmd[1100], path[520];
    ULONG now=diagnostic_ticks();
    struct NDItem *it;
    if (!dock || index<0 || index>=dock->conf.count) return 0;
    it=&dock->conf.items[index];
    if (it->kind!=ND_ITEM_PLUGIN) return 0;
    prune_retired_plugins(dock);
    if (plugin_id_retired(dock,it->id)) {
        dock->watchdog_retry_after[index]=now+ND_WATCHDOG_TICKS_PER_SECOND;
        if (strcmp(it->value,"STOPPING"))
            return plugin_launch_feedback(dock,index,"STOPPING",0);
        return 0;
    }
    if (restarted) {
        fire_hook(dock,"PLUGIN_STALE",it->id);
        ++dock->watchdog_total_restarts;
        ++dock->watchdog_restarts[index];
        if (dock->watchdog_failures[index]<65535U)
            ++dock->watchdog_failures[index];
    }
    dock->watchdog_retry_after[index]=now+
        (ULONG)nd_watchdog_backoff_ticks(dock->watchdog_failures[index]);
    /* "@..." plugin commands are passive tiles fed by ARexx SETVALUE. */
    if (it->command[0]=='@') return 0;
    if (!resolve_plugin_executable(dock,it->command,path,sizeof(path)))
        return plugin_launch_feedback(dock,index,"MISSING PLUGIN",0);
    if (!nd_quote_path(cmd,sizeof(cmd)-ND_ID_LEN-2,path))
        return plugin_launch_feedback(dock,index,"FAILED TO START",0);
    strcat(cmd," ");strcat(cmd,it->id);
    dock->plugin_task[index]=NULL;
    dock->plugin_woken[index]=0;
    dock->plugin_wake_port[index]=0;
    if(!launch_command(cmd))return plugin_launch_feedback(dock,index,"FAILED TO START",0);
    return plugin_launch_feedback(dock,index,"STARTING",1);
}
int plugin_can_retry(const struct NDItem *item)
{
    return item->kind==ND_ITEM_PLUGIN && !item->online && item->command[0]!='@' &&
        (!strcmp(item->value,"MISSING PLUGIN") || !strcmp(item->value,"FAILED TO START"));
}

int retry_failed_plugin(struct NDDock *dock,int index)
{
    int i;
    if (!plugin_can_retry(&dock->conf.items[index])) return 0;
    for (i=0;i<index;++i)
        if (dock->conf.items[i].kind==ND_ITEM_PLUGIN &&
            !strcmp(dock->conf.items[i].id,dock->conf.items[index].id)) break;
    if (!plugin_can_retry(&dock->conf.items[i])) return 0;
    if (dock->plugin_task[i] &&
        (dock->plugin_wake_port[i] ? find_wake_port(dock,i,dock->plugin_task[i]) :
                                    task_exists(dock->plugin_task[i]))) return 0;
    return launch_plugin(dock,i,0);
}

/* Run plugin tile INDEX's program as a helper: "<program> ID VERB [path]",
 * then wake the resident so it notices the work at once.  PATH must be
 * quoted with the AmigaDOS path encoder. Legacy drop helpers retain their
 * existing path restrictions; BitSkim accepts literal quotes and stars. */
int launch_plugin_helper(struct NDDock *dock,int index,const char *verb,
                         const char *path)
{
    const struct NDItem *item;
    char executable[520],command[2400];
    size_t length;
    int launched;
    if (!dock || index<0 || index>=dock->conf.count || !verb) return 0;
    item=&dock->conf.items[index];
    if (item->kind!=ND_ITEM_PLUGIN) return 0;
    if(path && strcmp(item->id,"BITSKIM") && !nd_shelf_plugin_path(item->command) && !nd_archive_safe_path(path))return 0;
    if (!resolve_plugin_executable(dock,item->command,executable,sizeof(executable)))return 0;
    if (!nd_quote_path(command,sizeof(command)-80,executable))return 0;
    length=strlen(command);
    if(length+strlen(item->id)+strlen(verb)+4>=sizeof(command))return 0;
    sprintf(command+length," %s %s",item->id,verb);
    if(path){length=strlen(command);command[length++]=' ';command[length]=0;
        if(!nd_quote_path(command+length,sizeof(command)-length,path))return 0;}
    launched=launch_command(command);
    /* The resident normally sleeps for five seconds while idle. Wake it as
     * soon as a helper is launched so EXTRACTING appears without busy polls. */
    if (launched && dock->plugin_task[index]) wake_plugin(dock,index);
    return launched;
}
int launch_archive_helper(struct NDDock *dock,int index,const char *archive)
{
    if (!dock || index<0 || index>=dock->conf.count ||
        !nd_archive_safe_path(archive) ||
        strcmp(dock->conf.items[index].id,"ARCHIVE")) return 0;
    return launch_plugin_helper(dock,index,"HANDLE",archive);
}
int launch_archive_drop(struct NDDock *dock,int index,const struct AppMessage *message)
{
    static ULONG serial=0;
    char path[ND_COMMAND_LEN],directory[96],list[110];
    char (*paths)[260];BPTR created,file;unsigned int i;int kind,ok=1,attempt,shelf;
    if(!dock || index<0 || index>=dock->conf.count ||
       (strcmp(dock->conf.items[index].id,"ARCHIVE") && !nd_shelf_plugin_path(dock->conf.items[index].command)) || !message ||
       message->am_NumArgs<1 || message->am_NumArgs>ND_ARCHIVE_MAX_SOURCES)return 0;
    shelf=nd_shelf_plugin_path(dock->conf.items[index].command);if(shelf && message->am_NumArgs>32)return 0;
    if(message->am_NumArgs==1){
        return build_wb_path(&message->am_ArgList[0],path,sizeof(path),&kind) &&
               (shelf ? launch_plugin_helper(dock,index,"PUT",path):launch_archive_helper(dock,index,path));
    }
    paths=AllocVec(message->am_NumArgs*sizeof(*paths),MEMF_PUBLIC|MEMF_CLEAR);
    if(!paths)return 0;
    for(i=0;i<message->am_NumArgs;++i){
        if(!build_wb_path(&message->am_ArgList[i],path,sizeof(path),&kind) ||
           strlen(path)>=sizeof(paths[0]) || strchr(path,'\n') || strchr(path,'\r') || (!shelf && !nd_archive_safe_path(path))){ok=0;break;}
        strcpy(paths[i],path);
    }
    created=0;
    if(ok)for(attempt=0;attempt<20;++attempt){
        sprintf(directory,shelf ? "T:NovaDockShelfDrop-%08lx-%lu":"T:NovaDockArchiveDrop-%08lx-%lu",(unsigned long)FindTask(NULL),(unsigned long)++serial);
        created=CreateDir(directory);if(created){UnLock(created);break;}
    }
    if(!created){FreeVec(paths);return 0;}
    sprintf(list,"%s/items",directory);file=Open(list,MODE_NEWFILE);
    if(!file)ok=0;
    else{
        for(i=0;i<message->am_NumArgs;++i)
            if(FPuts(file,paths[i])<0 || FPuts(file,"\n")<0){ok=0;break;}
        if(!Close(file))ok=0;
    }
    FreeVec(paths);
    if(ok)ok=launch_plugin_helper(dock,index,"HANDLELIST",list);
    if(!ok){DeleteFile(list);DeleteFile(directory);}
    return ok;
}
void start_plugins(struct NDDock *dock, const struct NDConfig *previous)
{
    int i,j;
    for (i = 0; i < dock->conf.count; ++i) {
        struct NDItem *it = &dock->conf.items[i];
        if (it->kind != ND_ITEM_PLUGIN) continue;
        /* Repeated tiles are views of one logical plugin.  Starting a second
         * process with the same ID would make both clients race for one IPC
         * state and one settings namespace. */
        for (j=0;j<i;++j)
            if (dock->conf.items[j].kind==ND_ITEM_PLUGIN &&
                !strcmp(dock->conf.items[j].id,it->id)) break;
        if (j<i) continue;
        if (previous) {
            int j, known = 0;
            for (j = 0; j < previous->count; ++j) {
                const struct NDItem *old = &previous->items[j];
                if (old->kind == ND_ITEM_PLUGIN && !strcmp(old->id, it->id)) {
                    /* A changed executable with the SAME ID cannot be
                     * hot-replaced safely by ABI v1/v2; restart dock. */
                    known = 1;
                    break;
                }
            }
            if (known) continue;
        }
        (void)launch_plugin(dock,i,0);
    }
}
void plugin_watchdog_tick(struct NDDock *dock,int quantum)
{
    ULONG now;
    int i;
    dock->watchdog_timer_ticks+=quantum;
    if (dock->watchdog_timer_ticks<ND_WATCHDOG_CHECK_TIMER_TICKS) return;
    dock->watchdog_timer_ticks=0;
    now=diagnostic_ticks();
    for (i=0;i<dock->conf.count;++i) {
        struct NDItem *item=&dock->conf.items[i];
        int stale=0,j;
        if (item->kind!=ND_ITEM_PLUGIN || item->command[0]=='@') continue;
        for (j=0;j<i;++j)
            if (dock->conf.items[j].kind==ND_ITEM_PLUGIN &&
                !strcmp(dock->conf.items[j].id,item->id)) break;
        if (j<i) continue;
        if (item->online && dock->diagnostic_plugin_updates[i])
            stale=nd_watchdog_elapsed(now,dock->diagnostic_plugin_last[i],
                                      ND_WATCHDOG_STALE_TICKS);
        if (item->online && !stale) continue;
        if (dock->watchdog_retry_after[i] &&
            !nd_watchdog_deadline_reached(now,dock->watchdog_retry_after[i]))
            continue;
        if (item->online) {
            item->online=0;
            /* Recovery is normally shorter than one redraw.  Preserve the
             * last valid value, meter and graph rather than flashing STALE
             * and clearing useful history while the replacement starts.
             * The badge belongs to the stalled process, though: the new one
             * starts without and sends its own, so clear it on every tile. */
            item->badge[0]='\0';
            sync_plugin_twins(dock,i);
            mark_tile_dirty(dock,i);
        }
        /* A stalled process still owns its resources. Never start another
         * copy over it or kill its task. A late heartbeat recovers normally. */
        if (dock->plugin_task[i] &&
            (dock->plugin_wake_port[i] ? find_wake_port(dock,i,dock->plugin_task[i]) :
                                        task_exists(dock->plugin_task[i]))) {
            item->clicks=0;item->media_event=0;dock->plugin_event2[i]=0;
            if(strcmp(item->value,"NOT RESPONDING")){
                strcpy(item->value,"NOT RESPONDING");item->meter=ND_NO_METER;
                sync_plugin_twins(dock,i);mark_tile_dirty(dock,i);
            }
            continue;
        }
        /* A dead client cannot still be doing the last reported job. Keep
         * the tile explicitly offline until a replacement sends a heartbeat. */
        if(strcmp(item->value,"OFFLINE") || item->meter!=ND_NO_METER){
            strcpy(item->value,"OFFLINE");item->meter=ND_NO_METER;
            item->clicks=0;item->media_event=0;dock->plugin_event2[i]=0;
            sync_plugin_twins(dock,i);mark_tile_dirty(dock,i);
        }
        (void)launch_plugin(dock,i,1);
    }
}
struct NDItem *item_by_id(struct NDDock *dock, const char *id)
{
    int i;
    for (i = 0; i < dock->conf.count; ++i)
        if (dock->conf.items[i].kind == ND_ITEM_PLUGIN &&
            !strcmp(dock->conf.items[i].id, id)) return &dock->conf.items[i];
    return NULL;
}
static void sync_plugin_twin(struct NDDock *dock,int source,int i)
{
    const struct NDItem *from=&dock->conf.items[source];
    int changed;
    {
        struct NDItem *to=&dock->conf.items[i];
        changed=to->online!=from->online || to->meter!=from->meter ||
                strcmp(to->caption,from->caption) || strcmp(to->value,from->value) ||
                to->media_capabilities!=from->media_capabilities ||
                to->media_state!=from->media_state ||
                to->media_volume!=from->media_volume ||
                strcmp(to->badge,from->badge);
        if(dock->plugin_art_key[i]!=dock->plugin_art_key[source] || dock->plugin_art_state[i]!=dock->plugin_art_state[source])changed=1;
        dock->plugin_art_key[i]=dock->plugin_art_key[source];dock->plugin_art_state[i]=dock->plugin_art_state[source];
        if(dock->plugin_art_key[i])load_plugin_artwork(dock,i);
        strcpy(to->badge,from->badge);
        strcpy(to->caption,from->caption);
        strcpy(to->value,from->value);
        to->meter=from->meter;
        to->online=from->online;
        to->media_capabilities=from->media_capabilities;
        to->media_state=from->media_state;
        to->media_volume=from->media_volume;
        dock->history[i]=dock->history[source];
        dock->graph_samples[i]=dock->graph_samples[source];
        if (dock->graph_step[source]) dock->graph_step[i]=1;
        dock->diagnostic_plugin_updates[i]=dock->diagnostic_plugin_updates[source];
        dock->diagnostic_plugin_last[i]=dock->diagnostic_plugin_last[source];
        if (changed) mark_tile_dirty(dock,i);
    }
}
void sync_plugin_twins(struct NDDock *dock,int source)
{
    const struct NDItem *from=&dock->conf.items[source];
    int i;
    for (i=0;i<dock->conf.count;++i) {
        const struct NDItem *to=&dock->conf.items[i];
        if (i==source || to->kind!=ND_ITEM_PLUGIN || strcmp(to->id,from->id))
            continue;
        sync_plugin_twin(dock,source,i);
    }
}
/* ID classes the packet path tests on every update.  One strcmp against the
 * cached ID replaces up to eight string compares per packet. */
#define ND_IPC_NETWORK   0x01U  /* NET or ROADSHOW: online/offline hooks */
#define ND_IPC_NO_GRAPH  0x02U  /* DOPUS4/ARCHIVE never scroll a graph */
#define ND_IPC_BITSKIM   0x04U
#define ND_IPC_CPU       0x08U
#define ND_IPC_ARCHIVE   0x20U
static unsigned int ipc_kind(struct NDDock *dock,int index)
{
    const char *id=dock->conf.items[index].id;
    if (strcmp(dock->ipc_kind_id[index],id) || !dock->ipc_kind[index]) {
        unsigned int k=0x80U;   /* computed */
        if (!strcmp(id,"NET") || !strcmp(id,"ROADSHOW")) k|=ND_IPC_NETWORK;
        if (!strcmp(id,"DOPUS4")) k|=ND_IPC_NO_GRAPH;
        if (!strcmp(id,"ARCHIVE")) k|=ND_IPC_NO_GRAPH|ND_IPC_ARCHIVE;
        if (!strcmp(id,"BITSKIM")) k|=ND_IPC_BITSKIM;
        if (!strcmp(id,"CPU")) k|=ND_IPC_CPU;
        strncpy(dock->ipc_kind_id[index],id,ND_ID_LEN-1);
        dock->ipc_kind_id[index][ND_ID_LEN-1]='\0';
        dock->ipc_kind[index]=(unsigned char)k;
    }
    return dock->ipc_kind[index];
}
/* sync_plugin_twins() for twins the caller already found. */
static void sync_twin_list(struct NDDock *dock,int source,const unsigned char *twins,int count)
{
    int t;
    for (t=0;t<count;++t) sync_plugin_twin(dock,source,twins[t]);
}
static int receive_plugin_artwork(struct NDDock *dock,int index,const struct NDExtMessage *ext)
{
    struct NDItem *item=&dock->conf.items[index];
    ULONG key=ext && (ext->flags&ND_EXT_HAS_ARTWORK) && ext->reserved<=255 ? ext->reserved2[0]:0;
    UWORD state=key ? ext->reserved:0;
    int changed;
    if(!key && !strcmp(item->id,"MUSIC"))key=nd_artwork_key("music");
    changed=dock->plugin_art_key[index]!=key || dock->plugin_art_state[index]!=state;
    dock->plugin_art_key[index]=key;dock->plugin_art_state[index]=state;
    if(key || !strncmp(item->caption,"ART:",4))load_plugin_artwork(dock,index);
    return changed;
}
/* Limit each dispatch so a flooding client cannot starve input/control or
 * the shutdown grace timer. Reassert the port signal for the next turn. */
#define ND_PLUGIN_IPC_BATCH 32U
static struct NDMessage *next_plugin_packet(struct NDDock *dock,unsigned int *count)
{
    if(*count>=ND_PLUGIN_IPC_BATCH){
        Forbid();
        if(dock->ipc->mp_MsgList.lh_Head->ln_Succ)
            Signal(FindTask(NULL),1UL<<dock->ipc->mp_SigBit);
        Permit();return NULL;
    }
    ++*count;return (struct NDMessage *)GetMsg(dock->ipc);
}
void process_ipc(struct NDDock *dock, int quitting)
{
    struct NDMessage *m;
    struct NDItem *item;
    struct NDGraphMessage *gm;
    struct NDMediaMessage *media;
    struct NDExtMessage *ext;
    struct Task *task;
    unsigned int sample_a, sample_b;
    unsigned int new_meter;
    int index, changed,i,packet_abandoned,graph_only,has_graph,has_media;
    unsigned int packets=0;
    unsigned char abandoned[ND_MAX_ITEMS];
    unsigned char twins[ND_MAX_ITEMS];
    int twin_count=0;
    unsigned int kind;
    ND_TRACE_START(render_start);
    memset(abandoned,0,sizeof(abandoned));
    while ((m = next_plugin_packet(dock,&packets)) != NULL) {
#if defined(ND_TRACE) || defined(ND_RUNTIME_TRACE)
        ULONG trace_start=nd_trace_level ? nd_trace_now():0;int trace_slot=-1;
#endif
        ND_TRACE_END(NDT_PACKET,nd_trace_now());
        if (m->exec_msg.mn_Length < sizeof(struct NDMessage)) {
            dock->diagnostic_reclaimed_replies+=(ULONG)nd_reply_finish((struct Message *)m);
            continue;
        }
        m->event = ND_EVENT_QUIT;
        if (!quitting && m->magic == ND_MAGIC &&
            (m->version == ND_ABI_VERSION ||
             (m->version == ND_GRAPH_ABI_VERSION &&
              m->exec_msg.mn_Length >= sizeof(struct NDGraphMessage)) ||
             (m->version == ND_MEDIA_ABI_VERSION &&
              m->exec_msg.mn_Length >= sizeof(struct NDMediaMessage)) ||
             (m->version == ND_EXT_ABI_VERSION &&
              m->exec_msg.mn_Length >= sizeof(struct NDExtMessage)))) {
            m->id[ND_ID_LEN - 1] = '\0';
            m->caption[ND_TEXT_LEN - 1] = '\0';
            m->value[ND_TEXT_LEN - 1] = '\0';
            item = item_by_id(dock, m->id);
            if (item && plugin_id_retired(dock,m->id)) item=NULL;
            /* A configured executable that could not be opened has no live
             * client. Do not let packets from a previous binding revive it. */
            if (item && !item->online && !strcmp(item->value,"MISSING PLUGIN"))
                item=NULL;
            if(!item && m->command==ND_MSG_UPDATE &&
               (!strcmp(m->id,"WHDLOAD") || !strncmp(m->id,"WHDLOAD_",8) || !strcmp(m->id,"MUSICLIB") || !strncmp(m->id,"MUSICLIB_",9) || !strcmp(m->id,"SENSORS") || !strncmp(m->id,"SENSORS_",8)))
                (void)nd_games_forget_cache(m->id);
            ext = m->version==ND_EXT_ABI_VERSION ? (struct NDExtMessage *)m : NULL;
            /* Capabilities describe the host, not this message's command.
             * Badge/notice replies must not revoke negotiated artwork support. */
            if (ext) ext->event2=ND_EVENT2_HOST_LONG_NOTICE|ND_EVENT2_HOST_THUMBNAIL|ND_EVENT2_HOST_ALERTS|ND_EVENT2_HOST_ARTWORK|ND_EVENT2_HOST_ARTWORK_META|ND_EVENT2_HOST_SUPPORT|
                (nd_trace_level==2 ? ND_EVENT2_SUPPORT_TRACE:nd_trace_level==1 ? ND_EVENT2_SUPPORT_LOGGING:0)|
                (dock->plugin_sampler ? ND_EVENT2_SUPPORT_SAMPLE:0);
            has_graph = m->version==ND_GRAPH_ABI_VERSION ||
                        (ext && (ext->flags&ND_EXT_HAS_GRAPH));
            has_media = m->version==ND_MEDIA_ABI_VERSION ||
                        (ext && (ext->flags&ND_EXT_HAS_MEDIA));
            if (item) {
#if defined(ND_TRACE) || defined(ND_RUNTIME_TRACE)
                trace_slot=(int)(item-dock->conf.items);
#endif
                ND_TRACE_TILE_KIND((unsigned int)(item-dock->conf.items),nd_option_schema_id(&dock->conf,item->id));
                ND_TRACE_PACKET((unsigned int)(item-dock->conf.items),m->command==ND_MSG_BADGE,has_graph);
                m->event = ND_EVENT_NONE;
                if(m->command==ND_MSG_SUPPORT){
                    const struct NDPluginSupportStats *stats=&((struct NDPluginSupportMessage *)m)->stats;
                    index=(int)(item-dock->conf.items);
                    if(!ext || m->exec_msg.mn_Length<sizeof(struct NDPluginSupportMessage) || stats->version!=ND_PLUGIN_SUPPORT_VERSION || stats->operation>=ND_PLUGIN_OP_COUNT || stats->phase>3)m->event=ND_EVENT_QUIT;
                    else{
                        ULONG now=diagnostic_ticks(),period=nd_trace_level==2 ? 50UL:250UL;
                        if(!dock->plugin_support_stamp[index] || now-dock->plugin_support_stamp[index]>=period){
                            dock->plugin_support[index]=*stats;strcpy(dock->plugin_support_id[index],item->id);dock->plugin_support_stamp[index]=now;
                            nd_trace_plugin_support((unsigned int)index,stats);
                        }
                    }
                    /* Metadata must not consume pending click, media or settings actions. */
                }else if(m->command==ND_MSG_THUMBNAIL){
                    index=(int)(item-dock->conf.items);
                    if(!ext||m->exec_msg.mn_Length<sizeof(struct NDThumbnailMessage)||!nd_thumbnail_valid(&((struct NDThumbnailMessage *)m)->picture))m->event=ND_EVENT_QUIT;
                    else if(receive_thumbnail(dock,index,&((struct NDThumbnailMessage *)m)->picture))mark_tile_dirty(dock,index);
                }else if(m->command==ND_MSG_NOTICE_LONG){
                    if(!ext || m->exec_msg.mn_Length<sizeof(struct NDNoticeMessage))m->event=ND_EVENT_QUIT;
                    else{struct NDNoticeMessage *notice=(struct NDNoticeMessage *)m;notice->title[80]=0;notice->text[512]=0;dock_alert(dock,m->id,notice->title,notice->text,m->meter);}
                }else if(m->command==ND_MSG_NOTICE){
                    dock_alert(dock,m->id,m->caption,m->value,m->meter);
                } else if (m->command == ND_MSG_UPDATE) {
                    packet_abandoned=0;
                    index = (int)(item - dock->conf.items);
                    /* Repeated tiles share this first logical client.  Fold
                     * actions raised on any view into the client reply so a
                     * settings change made from the second Eyes tile is not
                     * stranded on a tile which owns no process.  This runs
                     * before the media branch below, so a control pressed on
                     * a second view goes out in this reply, not the next. */
                    twin_count=0;
                    for (i=0;i<dock->conf.count;++i) {
                        struct NDItem *view=&dock->conf.items[i];
                        if (i==index || view->kind!=ND_ITEM_PLUGIN ||
                            strcmp(view->id,item->id)) continue;
                        twins[twin_count++]=(unsigned char)i;
                        item->clicks+=view->clicks;
                        view->clicks=0;
                        dock->plugin_event2[index]|=dock->plugin_event2[i];
                        dock->plugin_event2[i]=0;
                        if (view->settings_dirty) {
                            item->settings_dirty=1;
                            view->settings_dirty=0;
                        }
                        if (view->media_event) {
                            item->media_event=(unsigned short)nd_media_merge(
                                item->media_event,view->media_event,
                                ND_EVENT_MEDIA_PLAY_PAUSE);
                            if ((view->media_event&ND_EVENT_MEDIA_VOLUME) &&
                                view->media_volume_request<=100U)
                                item->media_volume_request=
                                    view->media_volume_request;
                            view->media_event=0;
                            view->media_volume_request=
                                ND_MEDIA_VOLUME_UNKNOWN;
                        }
                    }
                    /* Discard actions clicked during a stall rather than
                     * executing them unexpectedly when the client recovers.
                     * Settings notifications remain pending and are safe. */
                    if(!item->online && !strcmp(item->value,"NOT RESPONDING")){
                        item->clicks=0;item->media_event=0;dock->plugin_event2[index]=0;
                    }
                    changed = !item->online;
                    /* Scrolling also redraws the graph heading/value rows. A
                     * changing meter therefore needs no full tile repaint. */
                    graph_only = item->online;
                    if (m->caption[0]) {
                        const char *caption=nd_plugin_name_equal(m->caption,item->label) ? item->label:m->caption;
                        if (strcmp(item->caption,caption)) changed = 1;
                        strncpy(item->caption,caption,sizeof(item->caption) - 1);
                        item->caption[sizeof(item->caption) - 1] = '\0';
                    }
                    if(receive_plugin_artwork(dock,index,ext))changed=1;
                    if (strcmp(item->value, m->value)) changed = 1;
                    strncpy(item->value, m->value, sizeof(item->value) - 1);
                    item->value[sizeof(item->value) - 1] = '\0';
                    item->online = 1;
                    new_meter = m->meter <= 100 ? m->meter : ND_NO_METER;
                    if (item->meter != new_meter) changed = 1;

                    item->meter = new_meter;
                    sample_a = item->meter;
                    sample_b = ND_GRAPH_NO_SAMPLE;
                    if (has_graph && ext) {
                        sample_a = ext->graph_a;
                        sample_b = ext->graph_b;
                    } else if (has_graph) {
                        gm = (struct NDGraphMessage *)m;
                        sample_a = gm->graph_a;
                        sample_b = gm->graph_b;
                    } else if (has_media) {
                        media = (struct NDMediaMessage *)m;
                        if (item->media_capabilities != media->capabilities ||
                            item->media_state != media->state ||
                            item->media_volume != media->volume) changed = 1;
                        item->media_capabilities = media->capabilities;
                        item->media_state = media->state;
                        item->media_volume = media->volume <= 100U ?
                            media->volume : ND_MEDIA_VOLUME_UNKNOWN;
                        media->requested_volume = ND_MEDIA_VOLUME_UNKNOWN;
                        if (item->media_event) {
                            m->event |= item->media_event;
                            if ((item->media_event & ND_EVENT_MEDIA_VOLUME) &&
                                item->media_volume_request <= 100U) {
                                media->requested_volume = item->media_volume_request;
                                item->media_volume = item->media_volume_request;
                            }
                            if (item->media_event & ND_EVENT_MEDIA_PLAY_PAUSE)
                                item->media_state ^= ND_MEDIA_STATE_PLAYING;
                            item->media_event = 0;
                            item->media_volume_request = ND_MEDIA_VOLUME_UNKNOWN;
                        }
                    }
                    task=m->exec_msg.mn_ReplyPort ?
                        m->exec_msg.mn_ReplyPort->mp_SigTask : NULL;
                    /* Look for its wake port only when the process changed. */
                    if (task!=dock->plugin_task[index])
                        dock->plugin_wake_port[index]=
                            (unsigned char)find_wake_port(dock,index,task);
                    dock->plugin_task[index]=task;
                    /* Second-word events go out only in a v5 reply; an
                     * older client could never receive them. */
                    if (ext) ext->event2|=dock->plugin_event2[index];
                    dock->plugin_event2[index]=0;
                    kind=ipc_kind(dock,index);
                    if (kind&ND_IPC_NETWORK) {
                        /* OFFLINE, or packet rates / ONLINE.  Transitions
                         * only: the first report after start-up sets the
                         * state without running a hook. */
                        unsigned char state=!strcmp(item->value,"OFFLINE") ? 2 :
                            (strstr(item->value,"p/s") ||
                             !strcmp(item->value,"ONLINE")) ? 1 : 0;
                        if (state && dock->net_state[index] &&
                            state!=dock->net_state[index])
                            fire_hook(dock,state==1 ? "NET_ONLINE" : "NET_OFFLINE",
                                      item->id);
                        if (state) dock->net_state[index]=state;
                    }
                    /* A timed-out client deliberately leaves an inert reply
                     * port (PA_IGNORE/no signal task) so this queued packet
                     * remains memory-safe.  Its process is exiting, however,
                     * so do not mistake the late packet for a healthy client
                     * and wait for the stale watchdog before replacing it. */
                    if (!m->exec_msg.mn_ReplyPort ||
                        m->exec_msg.mn_ReplyPort->mp_Flags==PA_IGNORE ||
                        !dock->plugin_task[index]) {
                        abandoned[index]=1;
                        packet_abandoned=1;
                    }
                    dock->plugin_woken[index]=0;
                    ++dock->diagnostic_updates;
                    ++dock->diagnostic_plugin_updates[index];
                    if (!packet_abandoned) {
                        dock->diagnostic_plugin_last[index]=diagnostic_ticks();
                        dock->watchdog_failures[index]=0;
                        dock->watchdog_retry_after[index]=0;
                    }
                    nd_graph_push(&dock->history[index], sample_a, sample_b);
                    ++dock->graph_samples[index];
                    if (item->graph && !(kind&ND_IPC_NO_GRAPH)) {
                        if (graph_only) {
                            dock->graph_step[index]=1;
                            changed=0;
                        } else changed = 1;
                    } else graph_only = 0;
                    if(kind&ND_IPC_BITSKIM){
                        m->event|=item->media_event&ND_EVENT_BITSKIM_ACTIONS;
                        item->media_event&=~ND_EVENT_BITSKIM_ACTIONS;
                    }
                    if(item->media_event&(ND_EVENT_NETWORK_ONLINE|ND_EVENT_NETWORK_OFFLINE)){
                        m->event|=item->media_event&(ND_EVENT_NETWORK_ONLINE|ND_EVENT_NETWORK_OFFLINE);
                        item->media_event&=~(ND_EVENT_NETWORK_ONLINE|ND_EVENT_NETWORK_OFFLINE);
                    }
                    if (item->media_event&ND_EVENT_MANAGE_HISTORY) {
                        m->event|=ND_EVENT_MANAGE_HISTORY;
                        item->media_event&=~ND_EVENT_MANAGE_HISTORY;
                    }
                    if (item->clicks) {
                        --item->clicks;
                        m->event |= ND_EVENT_CLICK;
                    }
                    if (item->settings_dirty) {
                        item->settings_dirty=0;
                        m->event |= ND_EVENT_SETTINGS;
                    }
                    if(changed && (kind&ND_IPC_NETWORK) &&
                       (!strcmp(item->value,"ACTION FAILED") || !strcmp(item->value,"WORKER FAILED")))
                        show_feedback(dock,"Could not change network state - check Network settings",1);
                    if(dock->tip_item==index && ((kind&ND_IPC_CPU) || (changed && ((kind&ND_IPC_ARCHIVE) || nd_collection_plugin_path(item->command)))))
                        close_tooltip(dock);
                    if (changed) {
                        if (dock->dirty_tiles[index])
                            ++dock->diagnostic_coalesced_updates;
                        mark_tile_dirty(dock,index);
                    } else if (!graph_only) ++dock->diagnostic_unchanged_updates;
                    sync_twin_list(dock,index,twins,twin_count);
                } else if (m->command == ND_MSG_BADGE) {
                    char badge[ND_BADGE_LEN];
                    strncpy(badge,m->value,ND_BADGE_LEN-1);
                    badge[ND_BADGE_LEN-1]='\0';
                    index = (int)(item - dock->conf.items);
                    if (strcmp(item->badge,badge)) {
                        strcpy(item->badge,badge);
                        mark_tile_dirty(dock,index);
                    }
                    sync_plugin_twins(dock,index);
                } else if (m->command == ND_MSG_GOODBYE) {
                    changed = item->online || strcmp(item->value, "OFFLINE") ||
                              dock->history[(int)(item - dock->conf.items)].count;
                    item->online = 0;
                    item->badge[0] = '\0';
                    strcpy(item->value, "OFFLINE");
                    item->meter = ND_NO_METER;
                    item->media_capabilities = 0;
                    item->media_state = 0;
                    item->media_volume = ND_MEDIA_VOLUME_UNKNOWN;
                    item->media_event = 0;
                    item->media_volume_request = ND_MEDIA_VOLUME_UNKNOWN;
                    index = (int)(item - dock->conf.items);
                    release_thumbnail(dock,index);
                    dock->plugin_task[index]=NULL;
                    dock->plugin_woken[index]=0;
                    dock->plugin_wake_port[index]=0;
                    dock->plugin_event2[index]=0;
                    dock->watchdog_retry_after[index]=diagnostic_ticks()+
                        ND_WATCHDOG_GOODBYE_TICKS;
                    nd_graph_reset(&dock->history[index]);
                    if (changed) mark_tile_dirty(dock, index);
                    sync_plugin_twins(dock,index);
                } else m->event = ND_EVENT_QUIT;
                if ((dock->hidden || dock->covered) && !(m->event&ND_EVENT_QUIT))
                    m->event|=ND_EVENT_THROTTLE;
                /* Tell plugins this dock understands ND_MSG_BADGE. */
                if (!(m->event&ND_EVENT_QUIT))
                    m->event|=ND_EVENT_HOST_BADGES;
            }
        }
        dock->diagnostic_reclaimed_replies+=(ULONG)nd_reply_finish((struct Message *)m);
#if defined(ND_TRACE) || defined(ND_RUNTIME_TRACE)
        if(trace_slot>=0)nd_trace_packet_time((unsigned int)trace_slot,trace_start);
#endif
    }
    if (!quitting) for (i=0;i<dock->conf.count;++i)
        if (abandoned[i] &&
            dock->conf.items[i].kind==ND_ITEM_PLUGIN) {
            dock->plugin_task[i]=NULL;
            dock->plugin_wake_port[i]=0;
            /* Do not immediately relaunch a client which has timed out.  Its
             * existing retry deadline and the stale watchdog provide bounded
             * recovery with backoff; immediate replacement created an
             * unbounded restart storm when a late timer signal was observed. */
        }
    /* A running timer coalesces simultaneous plugin messages into one paint
     * pass. If timer.device is unavailable, retain the immediate fallback. */
    if (!dock->timer_open && !quitting) flush_dirty_tiles(dock);
    ND_TRACE_END(NDT_IPC,render_start);
}
int register_port(struct NDDock *dock)
{
    int registered = 0;
    dock->ipc = CreateMsgPort();
    if (!dock->ipc) return 0;
    dock->ipc->mp_Node.ln_Name = (STRPTR)ND_PORT_NAME;
    /* Advertises the highest plugin ABI understood (see nd_protocol.h). */
    dock->ipc->mp_Node.ln_Pri = ND_HOST_ABI;
    Forbid();
    if (!FindPort(ND_PORT_NAME)) {
        AddPort(dock->ipc);
        registered = 1;
    }
    Permit();
    dock->is_public = registered;
    if (!registered) return 0;
    dock->control = CreateMsgPort();
    if (!dock->control) return 0;
    dock->control->mp_Node.ln_Name = (STRPTR)ND_CONTROL_PORT;
    Forbid();
    if (!FindPort(ND_CONTROL_PORT)) {
        AddPort(dock->control);
        dock->control_public = 1;
    }
    Permit();
    return dock->control_public;
}
/* Wake sleeping clients while the old host still answers QUIT. Otherwise
 * a quick restart lets an old client attach to the new dock and keep its
 * windows open beside the freshly started plugin. The grace period is
 * bounded; third-party clients cannot prevent dock shutdown. */
static void finish_plugin_clients(struct NDDock *dock)
{
    int i;char name[ND_ID_LEN+16];struct MsgPort *port;
    if(!dock->ipc || !dock->is_public)return;
    for(i=0;i<dock->conf.count && i<ND_MAX_ITEMS;++i){
        if(dock->conf.items[i].kind!=ND_ITEM_PLUGIN)continue;
        wake_plugin(dock,i);
        strcpy(name,ND_WAKE_PORT_PREFIX);strcat(name,dock->conf.items[i].id);
        Forbid();port=FindPort(name);
        if(port && port->mp_SigTask)Signal(port->mp_SigTask,ND_WAKE_SIGNAL);
        Permit();
    }
    for(i=0;i<50;++i){process_ipc(dock,1);Delay(1);}
    process_ipc(dock,1);
}
void remove_port(struct NDDock *dock)
{
    finish_plugin_clients(dock);
    if (dock->control) {
        if (dock->control_public) {
            Forbid(); RemPort(dock->control); Permit();
            dock->control_public = 0;
        }
        process_control(dock, 1);
        DeleteMsgPort(dock->control);
        dock->control = NULL;
    }
    if (!dock->ipc) return;
    if (dock->is_public) {
        Forbid();
        RemPort(dock->ipc);
        Permit();
        dock->is_public = 0;
    }
    /* No new writers after RemPort; drain queued sends before freeing port. */
    /* Port is unpublished. Freeze senders while draining the finite final
     * queue; no client can keep replenishing it during teardown. */
    Forbid();
    while(dock->ipc->mp_MsgList.lh_Head->ln_Succ)process_ipc(dock,1);
    Permit();
    DeleteMsgPort(dock->ipc);
    dock->ipc = NULL;
}
/* Standard Classic Amiga ARexx host: no MUI or external Rexx GUI needed.
 * If rexxsyslib.library is absent, the dock runs normally without ARexx. */
/* A plugin's task is only signalled while it still exists: the scan runs
 * under Forbid/Disable so it cannot exit between the check and Signal(). */
int task_exists(struct Task *task)
{
    struct List *lists[2];
    struct Node *node;
    int list,found=0;
    if (!task) return 0;
    lists[0]=&SysBase->TaskReady;
    lists[1]=&SysBase->TaskWait;
    Disable();
    for (list=0;list<2 && !found;++list)
        for (node=lists[list]->lh_Head;node->ln_Succ;node=node->ln_Succ)
            if (node==(struct Node *)task) {found=1;break;}
    Enable();
    return found;
}
void wake_pending_plugins(struct NDDock *dock)
{
    int i;
    for (i=0;i<dock->conf.count && i<ND_MAX_ITEMS;++i) {
        struct NDItem *item=&dock->conf.items[i];
        if (item->kind!=ND_ITEM_PLUGIN || !dock->plugin_task[i] ||
            dock->plugin_woken[i] ||
            !(item->clicks || item->media_event || item->settings_dirty ||
              dock->plugin_event2[i]))
            continue;
        wake_plugin(dock,i);
        dock->plugin_woken[i]=1;
    }
}

void dock_alert(struct NDDock *dock,const char *source,const char *title,const char *text,unsigned int severity)
{
    const char *notification=source ? nd_option_get(&dock->conf,source,"AMINOTIS_ALERTS"):NULL;
    unsigned long before=dock->alerts.sequence;
    int forward=dock->conf.send_alerts_aminotis;
    if(notification && (!strcmp(notification,"OFF") ||
       (!strcmp(notification,"ERRORS") && severity<2)))forward=0;
    nd_alerts_add(&dock->alerts,source,title,text,severity,
        (diagnostic_ticks()-dock->alerts_started)/ND_DIAGNOSTIC_TICKS_PER_SECOND);
    if(dock->alerts.sequence!=before)nd_aminotis_post(forward,source,title,text,severity);
}
