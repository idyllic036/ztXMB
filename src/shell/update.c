#include "update.h"
#include "app.h"
#include "boot.h"
#include "pages.h"
#include "ui.h"
#include "util.h"
#include <string.h>

/* zrn-update tells here how far it is: {"state": "run|done|failed", "part": 0..1} */
#define WHERE "/run/zrn-update.json"
#define LOOK_MS 250
#define LOOKS 80            /* it starts together with us: 20 s, then there is none */

static bool shown, finished;
static int looks;

static gboolean look(void *unused)
{
    (void)unused;
    const char *env = g_getenv("ZRN_UPDATE_STATE"); /* for tests */
    Json *j = json_load(env ? env : WHERE);
    const char *state = j ? json_str(j, "state", "") : "";
    bool more = shown || ++looks < LOOKS;
    if (!strcmp(state, "run") || !strcmp(state, "done")) {
        more = true;
        if (!boot_locked() && app.mode == MODE_HOME) { /* the start-up comes first */
            if (!shown) {
                page_close();
                dialog_close();
                progress_show("Updating the system software...\nDo not turn off the system.", NULL);
            }
            shown = true;
            finished = !strcmp(state, "done");
            progress_update(json_num(j, "part", 0), NULL);
        }
    } else if (shown) { /* failed, or it is gone */
        page_close();
        if (!finished)
            dialog_message(NULL, "The system software could not be updated.\nThe version that was installed is still there.");
        shown = more = false;
    }
    json_free(j);
    return more;
}

void update_init(void)
{
    if (!app.offscreen || g_getenv("ZRN_UPDATE_STATE")) /* zrn-update itself tries the new menu offscreen */
        g_timeout_add(LOOK_MS, look, NULL);
}
