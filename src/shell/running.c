#include "running.h"
#include "util.h"
#include <string.h>

static void do_quit(const char *arg, int n)
{
    (void)arg, (void)n;
    if (app.close_active)
        app.close_active();
}

static void ask_quit(Item *it)
{
    (void)it;
    dialog_confirm(app.app_title, tr("impose_plugin/msg_game_quit_ask", "Do you want to quit the game?"),
                   NULL, do_quit, NULL, 0);
}

static void act_return(Item *it)
{
    (void)it;
    if (app.return_to_app)
        app.return_to_app();
    else
        app_set_mode(MODE_HIDDEN);
}

void running_add_items(Level *l)
{
    if (!app.running)
        return;
    const char *name = app.app_title && *app.app_title ? app.app_title
                       : app.app_id && *app.app_id ? app.app_id : "Application";
    Item *it = ui_item(l, "running", name, "Return to the running software");
    it->activate = act_return;
    if (app.app_id && *app.app_id)
        item_icon(it, IMG_THEME, app.app_id, "app");
    else
        item_icon(it, IMG_BUILTIN, "app", NULL);
    it = ui_item(l, "quit", tr("explore_category_game/msg_game_quit2", "Quit Game"), NULL);
    it->activate = ask_quit;
    item_icon(it, IMG_BUILTIN, "close", NULL);
}

bool running_is_game(const char *title)
{
    return app.running && app.app_title && strcasestr(app.app_title, title);
}
