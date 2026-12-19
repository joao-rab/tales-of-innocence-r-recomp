/* Included by overlay.cpp. SDL events and ImGui run on the window thread.
 * A pad binding is an unordered pair, or a single button with second == -1. */
struct Shortcut {
	const char *id, *label;
	SDL_Keycode initial, key;
	int first = -1, second = -1;
};
static Shortcut shortcuts[HK_COUNT] = {
	{"menu", "Pause menu", SDLK_F1}, {"stats", "Cycle statistics", SDLK_F2},
	{"scale", "Internal resolution", SDLK_F3}, {"fsr", "Toggle FSR", SDLK_F4},
	{"mark", "Mark the log", SDLK_F5}, {"lamp", "Camera lamp", SDLK_F7},
	{"mouse", "Raw mouse look", SDLK_F8}, {"reload", "Reload textures", SDLK_F9},
	{"capture", "Capture frame", SDLK_F12}, {"gyro", "Recenter gyro", SDLK_UNKNOWN},
	{"fast_forward", "Toggle fast-forward", SDLK_TAB}
};
static bool hk_loaded;
static int hk_edit = -1, hk_first = -1;
static bool hk_pad;
static const char *hk_note = "";
static uint64_t hk_held, hk_used, hk_block;
static SDL_JoystickID hk_device;
static uint64_t hk_bit(int id) { return id >= 0 && id < 34 ? UINT64_C(1) << id : 0; }
static uint64_t hk_mask(const Shortcut &s) { return hk_bit(s.first) | hk_bit(s.second); }
static bool hk_valid(int id) { return id == -1 || pb_input_valid(id); }

static void hk_settings(bool save, bool reset = false) {
	for (auto &s : shortcuts) {
		char k[32], p[32];
		snprintf(k, sizeof k, "hotkey_%s", s.id);
		snprintf(p, sizeof p, "hotpad_%s", s.id);
		if (!save || reset) {
			s.key = reset ? s.initial : (SDL_Keycode)settings_int(k, s.initial);
			const int def = &s == &shortcuts[HK_MENU] ? (SDL_GAMEPAD_BUTTON_BACK + 1) + (SDL_GAMEPAD_BUTTON_START + 1) * 64 : &s == &shortcuts[HK_GYRO] ? SDL_GAMEPAD_BUTTON_RIGHT_STICK + 1 : 0;
			const int code = reset ? def : settings_int(p, def);
			s.first = code % 64 - 1; s.second = code / 64 - 1;
			if (!hk_valid(s.first) || !hk_valid(s.second) || s.first == s.second) s.first = s.second = -1;
		}
		if (save) {
			settings_set_int(k, (int)s.key);
			settings_set_int(p, s.first + 1 + (s.second + 1) * 64);
		}
	}
	if (save) settings_save();
	hk_loaded = true;
}
static void hk_cancel() { hk_edit = hk_first = -1; hk_note = ""; }
static void hk_bind(SDL_Keycode key, int a = -1, int b = -1) {
	if (a > b && b >= 0) { int tmp = a; a = b; b = tmp; }
	auto &s = shortcuts[hk_edit];
	if (hk_pad) { s.first = a; s.second = b; }
	else s.key = key;
	bool conflict = false;
	for (auto &other : shortcuts) if (&other != &s) {
		if (!hk_pad && key && other.key == key) { other.key = SDLK_UNKNOWN; conflict = true; }
		if (hk_pad && a >= 0 && hk_mask(other) == hk_mask(s)) { other.first = other.second = -1; conflict = true; }
	}
	hk_settings(true);
	hk_cancel();
	hk_note = conflict ? "That shortcut was moved from another action." : "Shortcut saved.";
}
static const char *hk_key(int i) {
	if (!hk_loaded) hk_settings(false);
	return shortcuts[i].key ? SDL_GetKeyName(shortcuts[i].key) : "Unbound";
}
int overlay_shortcut_blocked(int input) { return (hk_block & hk_bit(input)) != 0; }
int overlay_shortcut(const SDL_Event *e) {
	if (!hk_loaded) hk_settings(false);
	if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_GAMEPAD_REMOVED) {
		hk_held = hk_block = hk_used = 0; hk_cancel(); return HK_NONE;
	}
	if (e->type == SDL_EVENT_KEY_DOWN) {
		if (e->key.key == SDLK_ESCAPE) return HK_NONE;
		if (hk_edit >= 0) {
			if (!e->key.repeat && !hk_pad && e->key.key) hk_bind(e->key.key);
			return HK_CONSUMED;
		}
		if (g_rebind >= 0 || g_prebind >= 0 || overlay_dialog_active()) return HK_NONE;
		for (int i = 0; i < HK_COUNT; ++i)
			if (shortcuts[i].key && e->key.key == shortcuts[i].key && (!g_open || i == HK_MENU))
				return e->key.repeat ? HK_CONSUMED : i;
		return HK_NONE;
	}
	int id; bool down; SDL_JoystickID device;
	if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
		id = e->gbutton.button; down = e->gbutton.down; device = e->gbutton.which;
	} else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
	           (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
		id = e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? PBI_LTRIG : PBI_RTRIG;
		if (e->gaxis.value >= 8000 && e->gaxis.value <= 12000) return overlay_shortcut_blocked(id) ? HK_CONSUMED : HK_NONE;
		down = e->gaxis.value > 12000; device = e->gaxis.which;
	} else return HK_NONE;
	if (id == SDL_GAMEPAD_BUTTON_GUIDE && down) {
		if (hk_edit >= 0) { hk_cancel(); return HK_CONSUMED; }
		return HK_MENU;
	}
	if (!hk_valid(id) || (hk_held && device != hk_device)) return HK_NONE;
	hk_device = device;
	const uint64_t bit = hk_bit(id);
	if (!!(hk_held & bit) == down) return hk_block & bit ? HK_CONSUMED : HK_NONE;
	const bool used = (hk_used & bit) != 0, blocked = (hk_block & bit) != 0;
	if (down) hk_held |= bit;
	else { hk_held &= ~bit; hk_used &= ~bit; hk_block &= ~bit; }
	if (hk_edit >= 0) {
		if (down) hk_block |= bit;
		if (hk_pad) {
			if (down && hk_first < 0) hk_first = id;
			else if (down && id != hk_first) hk_bind(0, hk_first, id);
			else if (!down && id == hk_first) hk_bind(0, id);
		}
		return HK_CONSUMED;
	}
	if (blocked) return HK_CONSUMED;
	if (g_rebind >= 0 || g_prebind >= 0 || overlay_dialog_active()) return HK_NONE;
	// Test pairs before singles. Delay a shared single until release so L3+R3
	// never also recenters the gyro, even when R3 goes down first.
	bool shared = false;
	for (int i = 0; i < HK_COUNT; ++i) {
		const Shortcut &s = shortcuts[i];
		if (s.second < 0 || (g_open && i != HK_MENU)) continue;
		uint64_t mask = hk_mask(s);
		if (!(mask & bit)) continue;
		shared = true;
		if (down && (hk_held & mask) == mask && !(hk_used & mask)) {
			hk_used |= mask; hk_block |= mask; return i;
		}
	}
	for (int i = 0; i < HK_COUNT; ++i) {
		const Shortcut &s = shortcuts[i];
		if (s.first != id || s.second >= 0 || (g_open && i != HK_MENU)) continue;
		if (down && !shared) { hk_block |= bit; return i; }
		if (shared && !down && !used) return i;
		if (shared && down) return HK_CONSUMED;
	}
	return HK_NONE;
}
