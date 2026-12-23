/* Network Settings: connection status, and joining Wi-Fi networks that need
 * no new password. nmcli does the work, always in the background. */
#include "settings.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

typedef struct { char *dev, *type, *state, *conn, *ip, *gw, *mac; } Dev;
typedef struct { char *ssid, *sec; int signal; bool active, saved; } Net;

static GPtrArray *devs, *nets, *saved;
static bool scanning;

/* nmcli -t output: fields split by ':', with "\:" and "\\" inside them. */
static char **fields(const char *line, int max)
{
    GPtrArray *a = g_ptr_array_new();
    GString *s = g_string_new(NULL);
    for (const char *p = line;; p++) {
        if (*p == '\\' && p[1]) {
            g_string_append_c(s, *++p);
        } else if (!*p || (*p == ':' && (int)a->len < max - 1)) {
            g_ptr_array_add(a, g_strdup(s->str));
            g_string_truncate(s, 0);
            if (!*p)
                break;
        } else {
            g_string_append_c(s, *p);
        }
    }
    g_string_free(s, TRUE);
    g_ptr_array_add(a, NULL);
    return (char **)g_ptr_array_free(a, FALSE);
}

static void dev_free(void *p)
{
    Dev *d = p;
    g_free(d->dev), g_free(d->type), g_free(d->state), g_free(d->conn);
    g_free(d->ip), g_free(d->gw), g_free(d->mac);
    g_free(d);
}

static void net_free(void *p)
{
    Net *n = p;
    g_free(n->ssid), g_free(n->sec);
    g_free(n);
}

static char *no_dashes(const char *s) { return strcmp(s, "--") && *s ? g_strdup(s) : NULL; }

/* Blocks of "GENERAL.DEVICE:wlan0" lines, one block per device. */
static void got_devs(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        return;
    if (devs)
        g_ptr_array_free(devs, TRUE);
    devs = g_ptr_array_new_with_free_func(dev_free);
    Dev *d = NULL;
    char **lines = g_strsplit(out, "\n", -1);
    for (char **l = lines; *l; l++) {
        char **f = fields(*l, 2);
        if (f[0] && f[1]) {
            if (!strcmp(f[0], "GENERAL.DEVICE")) {
                d = g_new0(Dev, 1);
                d->dev = g_strdup(f[1]);
                g_ptr_array_add(devs, d);
            } else if (d) {
                char **to = !strcmp(f[0], "GENERAL.TYPE") ? &d->type
                          : !strcmp(f[0], "GENERAL.STATE") ? &d->state
                          : !strcmp(f[0], "GENERAL.CONNECTION") ? &d->conn
                          : !strcmp(f[0], "GENERAL.HWADDR") ? &d->mac
                          : !strcmp(f[0], "IP4.GATEWAY") ? &d->gw
                          : g_str_has_prefix(f[0], "IP4.ADDRESS[1]") ? &d->ip : NULL;
                if (to && !*to)
                    *to = no_dashes(f[1]);
            }
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    for (unsigned i = devs->len; i-- > 0;) {
        const char *t = ((Dev *)devs->pdata[i])->type;
        if (!t || (strcmp(t, "wifi") && strcmp(t, "ethernet")))
            g_ptr_array_remove_index(devs, i);
    }
    ui_rebuild("set:network");
}

static bool connected(const Dev *d) { return d->state && g_str_has_prefix(d->state, "100"); }

static void got_saved(bool ok, const char *out, void *u)
{
    (void)u;
    if (!ok)
        return;
    if (saved)
        g_ptr_array_free(saved, TRUE);
    saved = g_ptr_array_new_with_free_func(g_free);
    char **lines = g_strsplit(out, "\n", -1);
    for (char **l = lines; *l; l++) {
        char **f = fields(*l, 2);
        if (f[0] && f[1] && !strcmp(f[0], "802-11-wireless"))
            g_ptr_array_add(saved, g_strdup(f[1]));
        g_strfreev(f);
    }
    g_strfreev(lines);
    ui_rebuild("set:wifi");
}

static int by_signal(const void *a, const void *b)
{
    const Net *x = *(Net *const *)a, *y = *(Net *const *)b;
    return x->active != y->active ? y->active - x->active : y->signal - x->signal;
}

static void got_nets(bool ok, const char *out, void *u)
{
    (void)u;
    scanning = false;
    if (nets)
        g_ptr_array_free(nets, TRUE);
    nets = g_ptr_array_new_with_free_func(net_free);
    char **lines = g_strsplit(ok ? out : "", "\n", -1);
    for (char **l = lines; *l; l++) {
        char **f = fields(*l, 4);
        if (g_strv_length(f) == 4 && *f[3]) {
            Net *n = NULL;
            for (unsigned i = 0; i < nets->len && !n; i++)
                if (!strcmp(((Net *)nets->pdata[i])->ssid, f[3]))
                    n = nets->pdata[i]; /* another access point of the same network */
            if (!n) {
                n = g_new0(Net, 1);
                n->ssid = g_strdup(f[3]);
                n->sec = no_dashes(f[2]);
                g_ptr_array_add(nets, n);
            }
            n->active |= f[0][0] == '*';
            n->signal = MAX(n->signal, atoi(f[1]));
        }
        g_strfreev(f);
    }
    g_strfreev(lines);
    g_ptr_array_sort(nets, by_signal);
    ui_rebuild("set:wifi");
}

void network_refresh(void)
{
    if (!have_program("nmcli"))
        return;
    proc_run(ARGV("nmcli", "-t", "-f", "GENERAL.DEVICE,GENERAL.TYPE,GENERAL.STATE,GENERAL.CONNECTION,"
                  "GENERAL.HWADDR,IP4.ADDRESS,IP4.GATEWAY", "device", "show"), 8000, got_devs, NULL);
}

static void wifi_refresh(void)
{
    if (scanning)
        return;
    scanning = true;
    proc_run(ARGV("nmcli", "-t", "-f", "TYPE,NAME", "connection", "show"), 8000, got_saved, NULL);
    proc_run(ARGV("nmcli", "-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list"), 20000,
             got_nets, NULL);
}

/* ---- status list ---- */

static void act_status(Item *it)
{
    dialog_info(it->title, NULL);
    for (unsigned i = 0; devs && i < devs->len; i++) {
        const Dev *d = devs->pdata[i];
        bool wifi = !strcmp(d->type, "wifi");
        dialog_line(wifi ? "Wireless LAN" : "Wired LAN",
                    connected(d) ? "Connected" : SYS("msg_disconnect", "Not Connected"));
        if (connected(d)) {
            dialog_line(wifi ? SYS("msg_ssid", "SSID") : "Connection", d->conn);
            dialog_line(SYS("msg_ipaddress", "IP Address"), d->ip);
            dialog_line("Default Router", d->gw);
        }
        dialog_line(SYS("msg_macaddress", "MAC Address"), d->mac);
    }
}

/* ---- wireless networks ---- */

static bool is_saved(const char *ssid)
{
    for (unsigned i = 0; saved && i < saved->len; i++)
        if (!strcmp(saved->pdata[i], ssid))
            return true;
    return false;
}

static void joined(bool ok, const char *out, void *u)
{
    (void)out;
    char *ssid = u;
    if (ok) {
        dialog_message(NULL, "Connection completed.");
    } else {
        dialog_message(ssid, "The connection could not be made.");
    }
    g_free(ssid);
    network_refresh();
    wifi_refresh();
}

static void act_join(Item *it)
{
    if (it->num) { /* secured and never used before */
        dialog_message(it->title, "This network needs a password.\n"
                       "Connect to it once with another program (for example nmtui); after that it can "
                       "be selected here.");
        return;
    }
    dialog_busy("Connecting...\nPlease wait.");
    if (is_saved(it->arg))
        proc_change(ARGV("nmcli", "connection", "up", "id", it->arg), 45000, joined, g_strdup(it->arg));
    else
        proc_change(ARGV("nmcli", "device", "wifi", "connect", it->arg), 45000, joined, g_strdup(it->arg));
}

static void wifi_populate(Level *l)
{
    for (unsigned i = 0; nets && i < nets->len; i++) {
        const Net *n = nets->pdata[i];
        char *sub = g_strdup_printf("%s   %s %d%%", n->sec ? n->sec : "None",
                                    SYS("msg_signalstrength", "Signal Strength"), n->signal);
        Item *it = ui_item(l, n->ssid, n->ssid, sub);
        g_free(sub);
        it->arg = g_strdup(n->ssid);
        it->num = n->sec && !is_saved(n->ssid);
        it->value = n->active ? g_strdup("Connected") : NULL;
        it->activate = n->active ? NULL : act_join;
        item_icon(it, IMG_BUILTIN, "wifi", NULL);
    }
    if (!l->items->len)
        ui_note(l, scanning ? WAIT_TEXT : "No networks were found.");
}

static void act_wifi(Item *it)
{
    ui_push("set:wifi", it->title, wifi_populate, NULL);
    wifi_refresh();
    ui_rebuild("set:wifi");
}

void network_populate(Level *l)
{
    const Dev *up = NULL;
    bool wifi = false;
    for (unsigned i = 0; devs && i < devs->len; i++) {
        const Dev *d = devs->pdata[i];
        wifi |= !strcmp(d->type, "wifi");
        if (connected(d) && (!up || !strcmp(d->type, "ethernet")))
            up = d;
    }
    if (!devs) {
        ui_note(l, have_program("nmcli") ? WAIT_TEXT : "NetworkManager is not installed.");
        return;
    }
    set_row(l, "status", SYS("msg_netlist_current", "Settings and Connection Status List"),
            SYS("msg_netlist_current_explanation", "Displays current network settings and the Internet "
                "connection status."),
            NULL, act_status);
    if (wifi)
        set_row(l, "wifi", SYS("msg_internet_connect_setting", "Internet Connection Settings"),
                "Selects the wireless network to connect to.", NULL, act_wifi)->submenu = true;
}
