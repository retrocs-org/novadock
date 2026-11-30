#ifndef ND_CONTROL_CLIENT_H
#define ND_CONTROL_CLIENT_H
#include "nd_control.h"
struct NDConfig;
LONG nd_control_send(UWORD action);
LONG nd_control_plugin_resources(struct NDControlPluginResourcesMessage *);
LONG nd_control_alerts(struct NDControlAlertsMessage *request);
int nd_control_sync_settings(void);
int nd_control_write_config(const struct NDConfig *cfg,const char *path);
/* Reload normally.  If an already-running older NovaDock rejects the current
 * configuration schema, replace it with the installed binary and retry. */
LONG nd_control_reload(void);
LONG nd_control_health_list(struct NDHealthSnapshot *health);
LONG nd_control_plugin_retry(const char *id);
LONG nd_control_plugin_health(const char *id,struct NDControlPluginHealthMessage *health);
LONG nd_control_diagnostics(struct NDDiagnosticsSnapshot *snapshot);
/* Start the dock asynchronously; 1 if it was launched (not yet registered). */
int nd_control_launch_dock(void);
int nd_control_check_updates(void);
#endif
