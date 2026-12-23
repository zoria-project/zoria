// ZORIA ext-workspace-v1 client. Build against the system Wayland protocol XML.
//   zoria-workspaces state | switch N   -> "CUR n" and "COUNT n", then exit
//   zoria-workspaces watch              -> the same two lines now and after every change, until labwc goes away
#include <wayland-client.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include "workspace.h"
static struct ext_workspace_manager_v1 *manager;
static struct { struct ext_workspace_handle_v1 *handle; unsigned state, caps; } spaces[128];
static int count;
static int noop(const void *impl, void *target, uint32_t op, const struct wl_message *msg, union wl_argument *args) { return 0; }
static int ws_event(const void *impl, void *target, uint32_t op, const struct wl_message *msg, union wl_argument *args) {
    for (int i=0;i<count;i++) if (spaces[i].handle == target) {
        if (!strcmp(msg->name,"state")) spaces[i].state=args[0].u;
        if (!strcmp(msg->name,"capabilities")) spaces[i].caps=args[0].u;
        if (!strcmp(msg->name,"removed")) {                            // the place is given back, the others keep their order
            ext_workspace_handle_v1_destroy(spaces[i].handle);
            memmove(&spaces[i], &spaces[i+1], (size_t)(count-i-1)*sizeof spaces[0]);
            count--;
            memset(&spaces[count], 0, sizeof spaces[0]);
            return 0;
        }
    }
    return 0;
}
static void group(void *data, struct ext_workspace_manager_v1 *m, struct ext_workspace_group_handle_v1 *g) {
    wl_proxy_add_dispatcher((struct wl_proxy*)g, noop, NULL, NULL);
}
static void workspace(void *data, struct ext_workspace_manager_v1 *m, struct ext_workspace_handle_v1 *w) {
    if (count >= 128) return;
    spaces[count++].handle=w;
    wl_proxy_add_dispatcher((struct wl_proxy*)w, ws_event, NULL, NULL);
}
static int watching, shown_active = -1, shown_count = -1;
static int live(void) { int n = 0; for (int i=0;i<count;i++) if (spaces[i].handle) n++; return n; }
static int active_index(void) { int a = 1, k = 0; for (int i=0;i<count;i++) if (spaces[i].handle) { k++; if (spaces[i].state & 1) a = k; } return a; }
static void done(void *data, struct ext_workspace_manager_v1 *m) {
    if (!watching) return;
    int a = active_index(), c = live();
    if (a == shown_active && c == shown_count) return;
    shown_active = a; shown_count = c;
    printf("CUR %d\nCOUNT %d\n", a, c);
    fflush(stdout);
}
static void finished(void *data, struct ext_workspace_manager_v1 *m) { manager=NULL; }
static const struct ext_workspace_manager_v1_listener listener={group, workspace, done, finished};
static void global(void *data, struct wl_registry *reg, uint32_t id, const char *name, uint32_t ver) {
    if (!strcmp(name,"ext_workspace_manager_v1")) {
        manager=wl_registry_bind(reg,id,&ext_workspace_manager_v1_interface,1);
        ext_workspace_manager_v1_add_listener(manager,&listener,NULL);
    }
}
static void removed(void *data, struct wl_registry *reg, uint32_t id) {}
static const struct wl_registry_listener registry_listener={global,removed};
int main(int argc, char **argv) {
    alarm(5);
    struct wl_display *display=wl_display_connect(NULL);
    if (!display) { fputs("Cannot connect to Wayland\n",stderr); return 1; }
    struct wl_registry *reg=wl_display_get_registry(display);
    wl_registry_add_listener(reg,&registry_listener,NULL);
    wl_display_roundtrip(display); wl_display_roundtrip(display);
    if (!manager) { fputs("ext-workspace-v1 unavailable\n",stderr); return 1; }
    if (argc==2 && !strcmp(argv[1],"watch")) {
        alarm(0);
        watching = 1;
        done(NULL, manager);
        while (wl_display_dispatch(display) != -1 && manager) {}
        return 0;
    }
    if (argc==3 && !strcmp(argv[1],"switch")) {
        int n=atoi(argv[2])-1;
        if (n<0 || n>=count || !spaces[n].handle || !(spaces[n].caps & 1)) return 2;
        ext_workspace_handle_v1_activate(spaces[n].handle);
        ext_workspace_manager_v1_commit(manager);
        wl_display_roundtrip(display);
    }
    int active=1;
    for(int i=0;i<count;i++) if(spaces[i].state & 1) active=i+1;
    printf("CUR %d\nCOUNT %d\n",active,count);
    wl_display_disconnect(display); return 0;
}
