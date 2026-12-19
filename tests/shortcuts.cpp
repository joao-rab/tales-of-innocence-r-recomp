// Run against SDL3 with synthetic events. No game, GPU or physical controller required.
#include "overlay.h"
#include "padbind.h"
#include <cassert>
#include <map>
#include <string>
static std::map<std::string, int> prefs;
static int settings_int(const char *k, int d) { return prefs.count(k) ? prefs[k] : d; }
static void settings_set_int(const char *k, int v) { prefs[k] = v; }
static void settings_save() {}
static int g_rebind = -1, g_prebind = -1;
static bool g_open, dialog;
int overlay_dialog_active() { return dialog; }
#include "shortcuts.h"

static int pad(int id, bool down, int device = 1) {
	SDL_Event e = {};
	if (id == 32 || id == 33) {
		e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
		e.gaxis.which = device;
		e.gaxis.axis = id == 32 ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
		e.gaxis.value = down ? 20000 : 0;
	} else {
		e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
		e.gbutton.which = device; e.gbutton.button = id; e.gbutton.down = down;
	}
	return overlay_shortcut(&e);
}
static int key(SDL_Keycode k, bool repeat = false) {
	SDL_Event e = {};
	e.type = SDL_EVENT_KEY_DOWN; e.key.key = k; e.key.repeat = repeat;
	return overlay_shortcut(&e);
}
int main() {
	assert(key(SDLK_F1) == HK_MENU && key(SDLK_F9) == HK_RELOAD);
	assert(key(SDLK_TAB) == HK_FAST_FORWARD);
	assert(key(SDLK_TAB, true) == HK_CONSUMED);
	assert(pad(4,true) == HK_NONE && pad(6,true) == HK_MENU);
	pad(4,false); pad(6,false);
	g_open = true; hk_edit = HK_MENU; hk_pad = false;
	assert(key(SDLK_F10) == HK_CONSUMED);
	assert(key(SDLK_TAB) == HK_NONE);
	hk_edit = HK_FAST_FORWARD;
	assert(key(SDLK_F11) == HK_CONSUMED);
	hk_pad = true; hk_edit = HK_MENU;
	assert(pad(8,true) == HK_CONSUMED && pad(7,true) == HK_CONSUMED);
	pad(8,false); pad(7,false);
	hk_edit = HK_STATS;
	pad(32,true); pad(32,true); pad(33,true); pad(32,false); pad(33,false);
	hk_edit = HK_SCALE;
	pad(2,true); pad(2,false);
	hk_loaded = false; g_open = false;
	assert(key(SDLK_F1) == HK_NONE && key(SDLK_F10) == HK_MENU);
	assert(key(SDLK_F10,true) == HK_CONSUMED);
	assert(key(SDLK_TAB) == HK_NONE && key(SDLK_F11) == HK_FAST_FORWARD);
	assert(pad(8,true) == HK_CONSUMED && pad(8,false) == HK_GYRO);
	for (int i = 0; i < 2; ++i) {
		assert(pad(7+i,true) < 0 && pad(8-i,true) == HK_MENU);
		assert(pad(7+i,false) < 0 && pad(8-i,false) < 0);
		assert(pad(32+i,true) < 0 && pad(33-i,true) == HK_STATS);
		assert(pad(33-i,true) < 0);
		pad(32,false); pad(33,false);
	}
	assert(pad(2,true) == HK_SCALE && pad(2,false) < 0);
	assert(pad(7,true) < 0 && pad(8,true,2) < 0);
	pad(7,false);
	dialog = true;
	assert(pad(2,true) == HK_NONE && key(SDLK_F10) == HK_NONE);
	pad(2,false); dialog = false;
	hk_settings(true,true);
	assert(key(SDLK_F1) == HK_MENU && key(SDLK_F10) == HK_NONE);
	assert(key(SDLK_TAB) == HK_FAST_FORWARD && key(SDLK_F11) == HK_NONE);
	puts("Shortcut tests passed");
}
