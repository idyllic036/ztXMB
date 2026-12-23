/* Accessory Settings > Manage Bluetooth Devices, through bluetoothctl. */
#include "settings.h"
#include "util.h"
#include <string.h>

typedef struct { char *mac, *name, *icon; bool paired, connected; } Dev;

static GPtrArray *list;      /* NULL until first read */
static bool scanning;

bool bluetooth_available(void)
{
    static int have = -1;
    if (have < 0) {
        GDir *d = g_dir_open("/sys/class/bluetooth", 0, NULL);
        have = d && g_dir_read_name(d) && have_program("bluetoothctl");
        if (d)
            g_dir_close(d);
    }
    return have == 1;
}

static void dev_free(void *p)
{
    Dev *d = p;
    g_free(d->mac), g_free(d->name), g_free(d->icon);
    g_free(d);
}

static Dev *find(const char *mac)
{
    for (unsigned i = 0; list && i < list->len; i++)
        if (!strcmp(((Dev *)list->pdata[i])->mac, mac))
            return list->pdata[i];
    return NULL;
}

/* "Device AA:BB:CC:DD:EE:FF Name" lines; what says which list it is. */
enum { ALL, PAIRED, CONNECTED };

static void got(bool ok, const char *out, void *what)
{
    int w = GPOINTER_TO_INT(what);
    if (!ok && w != ALL)
        return;
    if (w == ALL) {
        if (list)
            g_ptr_array_free(list, TRUE);
        list = g_ptr_array_new_with_free_func(dev_free);
    }
    char **lines = g_strsplit(out, "\n", -1);
    for (char **l = lines; *l; l++) {
        if (!g_str_has_prefix(*l, "Device ") || strlen(*l) < 25)
            continue;
        char *mac = g_strndup(*l + 7, 17);
        Dev *d = find(mac);
        if (!d && w == ALL) {
            d = g_new0(Dev, 1);
            d->mac = g_strdup(mac);
            d->name = g_strdup(strlen(*l) > 25 ? *l + 25 : mac);
            g_ptr_array_add(list, d);
        }
        if (d && w == PAIRED)
            d->paired = true;
        if (d && w == CONNECTED)
            d->connected = true;
        g_free(mac);
    }
    g_strfreev(lines);
    if (w == ALL) { /* the marks need the list first */
        proc_run(ARGV("bluetoothctl", "devices", "Paired"), 5000, got, GINT_TO_POINTER(PAIRED));
        proc_run(ARGV("bluetoothctl", "devices", "Connected"), 5000, got, GINT_TO_POINTER(CONNECTED));
    }
    ui_rebuild("set:bt");
}

static void refresh(void) { proc_run(ARGV("bluetoothctl", "devices"), 5000, got, GINT_TO_POINTER(ALL)); }

static void finished(bool ok, const char *out, void *u)
{
    (void)out;
    const char *what = u;
    if (ok && dialog_is_busy())
        dialog_close();
    else if (!ok)
        dialog_message(NULL, what);
    refresh();
}

static void do_connect(const char *mac, int on)
{
    dialog_busy(WAIT_TEXT);
    proc_change(ARGV("bluetoothctl", on ? "connect" : "disconnect", mac), 30000, finished,
                on ? "The device could not be connected." : "The device could not be disconnected.");
}

static void trusted(bool ok, const char *out, void *mac)
{
    (void)ok, (void)out;
    do_connect(mac, 1);
    g_free(mac);
}

static void paired(bool ok, const char *out, void *mac)
{
    (void)out;
    if (!ok) {
        g_free(mac);
        dialog_message(NULL, SYS("msg_error_register", "An error occurred during the register operation."));
        return;
    }
    proc_change(ARGV("bluetoothctl", "trust", mac), 8000, trusted, mac);
}

static void do_register(const char *mac, int n)
{
    (void)n;
    dialog_busy(SYS("msg_registering2", "Registering...\nPlease wait."));
    proc_change(ARGV("bluetoothctl", "--agent", "NoInputNoOutput", "pair", mac), 40000, paired, g_strdup(mac));
}

static void do_remove(const char *mac, int n)
{
    (void)n;
    proc_change(ARGV("bluetoothctl", "remove", mac), 8000, finished, "An error occurred during the delete operation.");
}

static void ask_remove(const char *mac, int n)
{
    (void)n;
    dialog_confirm(NULL, SYS("msg_delete_selected_device_ask", "Registration with the selected device will be "
                             "deleted.\nAre you sure you want to continue?"), NULL, do_remove, mac, 0);
}

static void options(Item *it)
{
    const Dev *d = find(it->arg);
    if (!d)
        return;
    if (d->paired) {
        panel_add(d->connected ? "Disconnect" : "Connect", false, do_connect, d->mac, !d->connected);
        panel_add(SYS("msg_del", "Delete"), false, ask_remove, d->mac, 0);
    } else {
        panel_add("Register", false, do_register, d->mac, 0);
    }
}

static void act_device(Item *it)
{
    panel_begin(it->title);
    options(it);
    if (find(it->arg))
        panel_show();
}

static void scan_done(bool ok, const char *out, void *u)
{
    (void)ok, (void)out, (void)u;
    scanning = false;
    refresh();
}

static void act_scan(Item *it)
{
    (void)it;
    if (scanning)
        return;
    scanning = true;
    proc_change(ARGV("bluetoothctl", "--timeout", "12", "scan", "on"), 20000, scan_done, NULL);
    ui_rebuild("set:bt");
}

static void populate(Level *l)
{
    Item *it = ui_item(l, "scan", SYS("msg_bt_device_register", "Register Bluetooth\xC2\xAE Device"),
                       scanning ? "Scanning..." : "Make the device ready to be found, and then select this.");
    it->activate = act_scan;
    item_icon(it, IMG_BUILTIN, "search", NULL);
    for (int want = 1; want >= 0; want--)
        for (unsigned i = 0; list && i < list->len; i++) {
            const Dev *d = list->pdata[i];
            if (d->paired != want)
                continue;
            it = ui_item(l, d->mac, d->name, d->mac);
            it->arg = g_strdup(d->mac);
            it->value = g_strdup(d->connected ? "Connected" : d->paired ? SYS("msg_disconnect", "Not Connected")
                                                                        : "Not Registered");
            it->activate = act_device;
            it->options = options;
            item_icon(it, IMG_BUILTIN, "bluetooth", NULL);
        }
}

void bluetooth_open(Item *it)
{
    ui_push("set:bt", it->title, populate, NULL);
    refresh();
}
