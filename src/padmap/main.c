#include "padmap.h"
#include <string.h>

static const char usage[] =
"zrn-padmap: play with the keyboard as an Xbox 360 pad\n"
"  profiles                    all profiles (JSON lines)\n"
"  show P [SYSTEM]             one profile (JSON); SYSTEM: ps3 ps2 ps1 gc wii windows\n"
"  actions                     all actions (JSON lines)\n"
"  set P ACTION KEY[,KEY..]    choose the key(s) of an action; \"none\" clears\n"
"  set P pad.[SYSTEM.]ACTION CONTROL\n"
"  set P steering.attack_ms|release_ms|max_percent|opposite VALUE\n"
"  reset P                     default keys again\n"
"  copy P NEW, delete P        your own profiles\n"
"  assign GAME_ID P            profile for a game; \"default\" undoes it\n"
"  match                       lines ID TAB SYSTEM TAB SERIAL TAB TITLE -> profile\n"
"  capture                     print the next key pressed\n"
"  run [--system S] [--only-device DEV] P -- CMD...\n"
"  pause, resume, status       control a running game's profile\n"
"While running, Ctrl+Alt+Esc gives the keyboard back.\n";

int main(int argc, char **argv) {
	int r = -1;
	if (argc > 1) {
		const char *c = argv[1];
		if (!strcmp(c, "run"))
			r = cmd_run(argc - 1, argv + 1);
		else if (!strcmp(c, "capture"))
			r = cmd_capture(argc - 1, argv + 1);
		else if (argc == 2 && (!strcmp(c, "pause") || !strcmp(c, "resume") || !strcmp(c, "status")))
			r = cmd_control(c);
		else if (!strcmp(c, "-h") || !strcmp(c, "--help"))
			return fputs(usage, stdout) < 0;
		else
			r = cmd_profile(argc - 1, argv + 1);
	}
	if (r < 0) {
		fputs(usage, stderr);
		return 2;
	}
	return r;
}
