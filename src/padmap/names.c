#include "padmap.h"
#include <libevdev/libevdev.h>
#include <string.h>
#include <strings.h>

const struct named control_names[C_COUNT] = {
	[C_NONE] = {"none", "Not used"},
	[C_A] = {"a", "Cross / A"}, [C_B] = {"b", "Circle / B"},
	[C_X] = {"x", "Square / X"}, [C_Y] = {"y", "Triangle / Y"},
	[C_LB] = {"lb", "L1 / LB"}, [C_RB] = {"rb", "R1 / RB"},
	[C_BACK] = {"back", "SELECT / Back"}, [C_START] = {"start", "START"},
	[C_GUIDE] = {"guide", "PS / Guide"},
	[C_LS] = {"ls", "L3"}, [C_RS] = {"rs", "R3"},
	[C_LT] = {"lt", "L2 / LT"}, [C_RT] = {"rt", "R2 / RT"},
	[C_DPAD_LEFT] = {"dpad_left", "Left button"}, [C_DPAD_RIGHT] = {"dpad_right", "Right button"},
	[C_DPAD_UP] = {"dpad_up", "Up button"}, [C_DPAD_DOWN] = {"dpad_down", "Down button"},
	[C_LS_LEFT] = {"ls_left", "Left stick left"}, [C_LS_RIGHT] = {"ls_right", "Left stick right"},
	[C_LS_UP] = {"ls_up", "Left stick up"}, [C_LS_DOWN] = {"ls_down", "Left stick down"},
	[C_RS_LEFT] = {"rs_left", "Right stick left"}, [C_RS_RIGHT] = {"rs_right", "Right stick right"},
	[C_RS_UP] = {"rs_up", "Right stick up"}, [C_RS_DOWN] = {"rs_down", "Right stick down"},
	[C_KEY] = {"key", "Keyboard key"},
};

const struct named action_names[] = {
	{"throttle", "Accelerate"}, {"brake", "Brake / reverse"},
	{"steer_left", "Steer left"}, {"steer_right", "Steer right"},
	{"nitrous", "Nitrous"}, {"handbrake", "Handbrake"},
	{"gear_up", "Gear up"}, {"gear_down", "Gear down"},
	{"speedbreaker", "Speedbreaker"}, {"look_back", "Look back"},
	{"camera", "Change camera"},
	{"ls_up", "Left stick up"}, {"ls_down", "Left stick down"},
	{"ls_left", "Left stick left"}, {"ls_right", "Left stick right"},
	{"rs_up", "Right stick up"}, {"rs_down", "Right stick down"},
	{"rs_left", "Right stick left"}, {"rs_right", "Right stick right"},
	{"south", "Cross / A"}, {"east", "Circle / B"},
	{"west", "Square / X"}, {"north", "Triangle / Y"},
	{"l1", "L1"}, {"r1", "R1"}, {"l2", "L2"}, {"r2", "R2"}, {"l3", "L3"}, {"r3", "R3"},
	{"menu_up", "Up button"}, {"menu_down", "Down button"},
	{"menu_left", "Left button"}, {"menu_right", "Right button"},
	{"confirm", "Enter"}, {"back", "Back"},
	{"select", "SELECT button"}, {"start", "START button"}, {"guide", "PS button"},
};
const int action_count = sizeof action_names / sizeof *action_names;
_Static_assert(sizeof action_names / sizeof *action_names <= MAX_ACTIONS, "MAX_ACTIONS");

int action_find(const char *id) {
	for (int i = 0; i < action_count; i++)
		if (!strcmp(action_names[i].id, id))
			return i;
	return -1;
}

int key_parse(const char *s) {
	char name[48];
	if (strlen(s) > 40)
		return -1;
	snprintf(name, sizeof name, "%s%s", strncasecmp(s, "KEY_", 4) ? "KEY_" : "", s);
	for (char *c = name; *c; c++)
		if (*c >= 'a' && *c <= 'z')
			*c -= 32;
	int code = libevdev_event_code_from_name(EV_KEY, name);
	return code > 0 && code < KEY_CNT ? code : -1;
}

const char *key_name(int code) {
	const char *n = libevdev_event_code_get_name(EV_KEY, code);
	return !n ? "?" : strncmp(n, "KEY_", 4) ? n : n + 4;
}

bool control_parse(const char *s, enum control *c, int *outkey) {
	*outkey = 0;
	if (!strncmp(s, "key:", 4)) {
		*c = C_KEY;
		*outkey = key_parse(s + 4);
		return *outkey > 0;
	}
	for (int i = 0; i < C_KEY; i++)
		if (!strcmp(control_names[i].id, s)) {
			*c = i;
			return true;
		}
	return false;
}

void control_format(enum control c, int outkey, char *buf, size_t n) {
	if (c == C_KEY)
		snprintf(buf, n, "key:%s", key_name(outkey));
	else
		snprintf(buf, n, "%s", control_names[c].id);
}

bool key_reserved(int code) {
	switch (code) {
	case KEY_LEFTMETA: case KEY_RIGHTMETA:
	case KEY_MUTE: case KEY_VOLUMEDOWN: case KEY_VOLUMEUP: case KEY_MICMUTE:
	case KEY_POWER: case KEY_SLEEP: case KEY_SUSPEND: case KEY_WAKEUP: case KEY_COFFEE:
	case KEY_NEXTSONG: case KEY_PLAYPAUSE: case KEY_PREVIOUSSONG: case KEY_STOPCD:
	case KEY_PLAYCD: case KEY_PAUSECD: case KEY_PLAY: case KEY_REWIND: case KEY_FASTFORWARD:
	case KEY_RECORD: case KEY_EJECTCD: case KEY_MEDIA: case KEY_HOMEPAGE:
	case KEY_BRIGHTNESSDOWN: case KEY_BRIGHTNESSUP: case KEY_BRIGHTNESS_AUTO:
	case KEY_BRIGHTNESS_CYCLE: case KEY_BRIGHTNESS_MIN: case KEY_BRIGHTNESS_MAX:
	case KEY_DISPLAY_OFF: case KEY_SWITCHVIDEOMODE:
	case KEY_KBDILLUMTOGGLE: case KEY_KBDILLUMDOWN: case KEY_KBDILLUMUP:
	case KEY_WLAN: case KEY_BLUETOOTH: case KEY_RFKILL:
	case KEY_TOUCHPAD_TOGGLE: case KEY_TOUCHPAD_ON: case KEY_TOUCHPAD_OFF:
	case KEY_SYSRQ: case KEY_FN: case KEY_PROG1: case KEY_PROG2: case KEY_PROG3: case KEY_PROG4:
		return true;
	}
	return false;
}
