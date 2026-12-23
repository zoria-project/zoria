// sandboxed.c SOCKET — tests: opens SOCKET to the compositor for sandboxed programs, as Flatpak does (security-context-v1),
// and holds it until its input ends. Built by wayfire_guard.py.
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-client.h>
#include "security-context.h"
static struct wp_security_context_manager_v1 *manager;
static void on(void *d, struct wl_registry *r, uint32_t name, const char *what, uint32_t v) {
    if (!strcmp(what, wp_security_context_manager_v1_interface.name)) manager = wl_registry_bind(r, name, &wp_security_context_manager_v1_interface, 1);
}
static void off(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener listener = {on, off};
int main(int c, char **v) {
    struct wl_display *d = wl_display_connect(NULL);
    if (!d || c < 2) return 1;
    wl_registry_add_listener(wl_display_get_registry(d), &listener, NULL);
    wl_display_roundtrip(d);
    if (!manager) { puts("no security context"); return 2; }
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    snprintf(a.sun_path, sizeof a.sun_path, "%s", v[1]);
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0), p[2];
    if (bind(s, (void *)&a, sizeof a) || listen(s, 4) || pipe(p)) return 3;
    struct wp_security_context_v1 *x = wp_security_context_manager_v1_create_listener(manager, s, p[0]);
    wp_security_context_v1_set_sandbox_engine(x, "org.flatpak");
    wp_security_context_v1_set_app_id(x, "org.example.Fenced");
    wp_security_context_v1_set_instance_id(x, "1");
    wp_security_context_v1_commit(x);
    wl_display_roundtrip(d);
    puts("open"); fflush(stdout);
    while (getchar() != EOF) {}
    return 0;
}
