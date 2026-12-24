/*
 * The in-game overlay: the one C++ translation unit in this project, so Dear ImGui
 * (third_party/imgui/) stays out of every other file. overlay.h is the plain-C contract the rest of
 * the host (window.c, mainly) calls through; this file never reaches back into window.c's own
 * statics -- it calls the small getters/setters window.c, gfx_gpu.c, metrics.c and settings.c each
 * expose for it, declared locally below, the same way every other file in this project declares an
 * `extern` for a function it needs instead of sharing a header (see e.g. window.c's own use of
 * gfx_gpu_render_scale_cycle).
 *
 * Two states, one ImGui frame per present (window.c's present loop calls overlay_frame, then
 * overlay_marks; exactly one of them builds, keyed on overlay_is_open()):
 *   - the full menu (build_ui; F1, Escape, Back+Start or Guide in window.c): a tabbed window with
 *     every setting, the controls reference and the help page. The game is paused while it's up
 *     (display.c), every event is ImGui's (window.c), keyboard and gamepad navigation are on.
 *   - closed (build_closed): the HUD -- the performance overlay's lines and the gamepad-touch
 *     markers -- plus the MENU BAR: a strip that slides down from the window's top edge when the
 *     pointer rests within a few pixels of it (or the pull tab at the top centre is tapped: touch
 *     has no hover), stays while the pointer is over it or one of its menus is open, and slides
 *     away about a second after the pointer leaves. The game keeps running under it; only the full
 *     menu (which the bar's reference pages open) pauses. Its menus edit the same settings the
 *     full menu's pages do, through the same setters, and every item with a hotkey shows it, so
 *     the bar teaches the keys. Pointer-only by design (no keyboard/gamepad navigation while
 *     closed: a game's keys and pad are never ImGui's then); window.c asks overlay_mouse_captured()
 *     before it turns a mouse event into a touch, so a click or drag on the bar never reaches the
 *     game. Also here: a one-time hint toast (settings key menu_hint_shown), Game > Pause without
 *     the menu, and the OS cursor hidden after a few seconds still over the picture.
 *   - the shader prep card (build_prep): a start whose shader warm-up would take more than a few seconds (gfx_gpu.c's
 *     shader prep: a first start, an update's new recipes, a cleared OS cache) pauses the game under it with the
 *     progress and Skip; it closes by itself when the builds are done. Skipped (or closed any way: Escape, F1, the
 *     quit card's Keep playing), the builds go on behind the game with a line in the corner until they're done.
 *   - the quit card (build_quit): a request to close the game window (Cmd+W, Cmd+Q, the close button, Alt+F4) opens it
 *     first, the game paused: Keep playing, or Quit; a second request while it's up quits (window.c).
 *   - headless, one-shot (overlay_render_forced, RECOMP_OVERLAY_DUMP: window.c's own comment) --
 *     never touches overlay_is_open()/open/close, so it can never leave the real pause/input/audio
 *     state the rest of the host keys off that open flag for stuck on. No platform backend (no
 *     window to attach one to): the caller's own w/h stand in for a display size, there is no
 *     pointer, and RECOMP_OVERLAY_DUMP_UI picks what to force on screen (see overlay.h).
 */
#include "imgui.h"
#include "imgui_internal.h"   /* ClosePopupsExceptModals (Escape with a bar menu open: overlay_bar_dismiss below) */
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlgpu3.h"
#include "gpulock.h"   /* the SDL submit below is the locked one, and ImGui's own submits run under the same lock (render_frame): Homebrew SDL 3.4.16's Metal fence race, see that header */
#include "overlay.h"
#include "padbind.h"
#include "commondlg.h"
#include "savedlg.h"
#include "ui_theme.h"
#include "languages.h"
#include "menu_languages.h"
#include "menu_font.inc"
#include <string>
#include <atomic>
#include <cfloat>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <ctype.h>
#include <mutex>

extern "C" {
#include "online/m2.h"   /* (online_status: the Game page's Online now) */
int net_online(void); const char *net_online_needs(void);
/* display.c */
void display_set_paused(int on);
/* window.c */
int window_get_aspect(void); void window_set_aspect(int mode);
int window_get_fullscreen(void); void window_set_fullscreen(int on);
int window_vsync_mode(void);
int display_fps_switchable(void); int display_fps_wanted(void); void display_fps_request(int on);

int window_raw_look(void); void window_set_raw_look(int on);
int window_controls_count(void);
int window_gyro_present(void);
void motion_recenter(void);
void window_controls_row(int i, const char **action, const char **key, const char **pad);
/* gfx_gpu.c: the GPU backend's internal resolution (1-gfx_gpu_render_scale_max) and F2's own cycle */
int gfx_gpu_render_scale(void); int gfx_gpu_render_scale_wanted(void); void gfx_gpu_render_scale_request(int n); void gfx_gpu_render_scale_cycle(void); int gfx_gpu_render_scale_max(void);
int gfx_gpu_hud_supported(void);   /* the game names its HUD draws (RECOMP_HUD_DRAWS): the HUD row applies */
int gfx_gpu_ssao_supported(void);   /* the game names its main 3D scene (RECOMP_SSAO): the ambient occlusion rows apply */
int gfx_gpu_fsr_supported(void);   /* the game's pack verified FSR 3.1 (RECOMP_FSR_SUPPORTED): the anti-aliasing row offers it */
int gfx_gpu_fsr_upscale_mode(void); void gfx_gpu_fsr_upscale_set(int m); int gfx_gpu_fsr_internal_scale(int rs, int m);   /* local: FSR upscaling (gfx_gpu.c) */
int gfx_gpu_target_scale_supported(void);   /* the game names buffers it draws below the screen's resolution (RECOMP_TARGET_SCALE) */
int gfx_gpu_shader_prep(int *done, int *total, double *eta_s); void gfx_gpu_shader_prep_skip(void);   /* the shader prep card's state (build_prep) */
int display_pstv_looked(void);   /* display.c: the game asked for a PS TV's pad (the controller layout row applies) */
/* window.c: the swapchain's size in pixels (0 x 0 before the first frame); wider aspect support */
void window_pixel_size(uint32_t *w, uint32_t *h);
void window_get_size(int *w, int *h); void window_set_size(int w, int h); void window_display_area(int *w, int *h);   /* the Display page's Window size */
void texrepl_request_reload(void); void texrepl_counts(unsigned *available, unsigned *exported, unsigned *replaced); void texrepl_folders(char *i, char *e, size_t n);   /* local: texture packs (texrepl.c) */
#include "innocence_version.h"
#include "fastforward.h"
#include "cheats.h"
#include "metrics.h"   /* (MetricsOsd: the HUD's numbers) */
#include "hwstats.h"   /* local: CPU / GPU use, temperatures, memory (hwstats.c) */
int window_aspect_supported(void);
float window_aspect_widen(void);
/* metrics.c: the F1 overlay's level, direct (not just cycling) and F1's cycle, and the live fps for the Performance page */
int metrics_osd_level(void); void metrics_osd_set(int level); void metrics_osd_cycle(void);
double metrics_fps(void);
int metrics_osd_lines(char (*out)[40], int max);   /* the F1 overlay's text, drawn here as the HUD (overlay_marks) */
/* settings.c */
int settings_has(const char *key);
int settings_int(const char *key, int def);
double settings_float(const char *key, double def);
void settings_set_int(const char *key, int v);
void settings_set_float(const char *key, double v);
void settings_set_str(const char *key, const char *v);
void settings_set_own(const char *key, const char *v);
const char *settings_str(const char *key, const char *def, char *buf, int bufsize);
void settings_save(void);
}

static ImGuiContext *g_ctx;
/* the whole overlay's size with the window (local): settings "ui_scale" 0 = automatic (the window's height over 620
 * points, 1x to 3x, in steps of 0.05), else a fixed percent. ui::apply re-scales the style and the font together */
static float g_ui_scale = 1.0f;
static int g_ui_scale_pref = -1;   /* settings "ui_scale", read once (the Display page sets both) */
/* settings "osd_size": the stats' size beside the overlay's own scale (0.8 small, 1 medium, 1.25 large) */
static float g_hud_size = -1;
static float hud_size(void) { if (g_hud_size < 0) { g_hud_size = (float)settings_float("osd_size", 1.0); if (g_hud_size < 0.5f || g_hud_size > 2.0f) g_hud_size = 1.0f; } return g_hud_size; }
static void ui_scale_update(SDL_Window *win) {
	if (g_ui_scale_pref < 0) g_ui_scale_pref = settings_int("ui_scale", 0);
	float s = 1.0f;
	if (g_ui_scale_pref > 0) s = g_ui_scale_pref / 100.0f;
	else if (win) { int w = 0, h = 0; SDL_GetWindowSize(win, &w, &h); if (w > 0 && h > 0) { s = fminf(h / 620.0f, w / 1100.0f); s = roundf(s * 20.0f) / 20.0f; } }
	if (s < 1.0f) s = 1.0f; if (s > 3.0f) s = 3.0f;
	if (fabsf(s - g_ui_scale) > 0.001f) { g_ui_scale = s; ui::apply(15.0f, s); }
}
static SDL_Window *g_window;   /* the window text input starts on (the text-input dialog) */
static SDL_GPUDevice *g_device;   /* (the report's GPU name) */
/* the pause menu's screens: the home (big buttons), the settings (tabs), the cheats and the help */
enum { VIEW_HOME, VIEW_SETTINGS, VIEW_CHEATS, VIEW_HELP };
static std::atomic<int> g_view{VIEW_HOME};
static bool g_has_window;      /* overlay_init was given a real SDL_Window: the platform backend is live */
/* written by the window thread, read by the game thread (display.c's pause, window.c's audio): atomic,
 * like every other flag that crosses those threads (rscale_req, osd_level_v). g_paused: Game > Pause
 * in the menu bar -- the game held (display.c, as for the menu) with nothing but a banner on screen */
static std::atomic<bool> g_open, g_want_quit, g_want_capture, g_paused, g_want_restart;
static std::atomic<bool> g_prep_card;             /* the shader prep card is up (in the menu's open state: the game paused, input to the card) */
static int g_prep_demo[3] = {-1, 0, 0};           /* RECOMP_OVERLAY_DUMP_UI=prep: the card with these numbers (done, total, seconds left) */
static void build_prep(void); static void build_prep_corner(float w, float hgt, int done, int total);
static std::atomic<bool> g_quit_card;             /* the quit card is (overlay_quit_confirm) */
static std::atomic<int> g_layout_ask, g_layout_answer;   /* the layout card: asked, and its answer (1 touch, 2 PS TV) */
static bool g_layout_card, g_layout_remember;

static int g_menu_language = menu_languages::English;
extern "C" const char *innocence_menu_text(const char *key) { return menu_languages::text(g_menu_language, key); }
static const char *tr(const char *key) { return innocence_menu_text(key); }

/* Keep ImGui IDs stable when the label changes language. */
static std::string menu_id(const char *key) {
	if (std::strstr(key, "###")) return key;
	const std::string_view text(key);
	std::string visible(text.substr(0, text.find("##")));
	return std::string(tr(visible.c_str())) + "###" + key;
}
/* ---- settings rows as cards (the 3DS recomps' look): the label on the left, its controls on the right, and the
 * explanation of the row under the pointer (or the pad's focus) in the panel beside the list */
static ImFont *g_bold;   /* headings and labels (Segoe UI Semibold when the system has it) */
static const char *g_help_title, *g_help_text;
static int g_help_rank;
static struct { bool open; ImVec2 min; float width, label_bottom, work, content; const char *title, *text; ImDrawListSplitter split; } g_card;
static void card_end() {
	if (!g_card.open) return;
	g_card.open = false;
	ImGuiWindow *w = ImGui::GetCurrentWindow();
	const float em = ImGui::GetFontSize(), pad = em * 0.7f;
	ImGui::EndGroup();
	const float bottom = fmaxf(ImGui::GetItemRectMax().y, g_card.label_bottom) + pad;
	w->WorkRect.Max.x = g_card.work; w->ContentRegionRect.Max.x = g_card.content;
	const ImVec2 min = g_card.min, max(min.x + g_card.width, bottom);
	bool focus = false;
	if (GImGui->NavWindow == w && GImGui->NavCursorVisible && GImGui->NavId) {
		const ImRect r = ImGui::WindowRectRelToAbs(w, w->NavRectRel[GImGui->NavLayer]);
		focus = ImRect(min, max).Contains(r.GetCenter());
	}
	const bool hover = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(min, max);
	const int rank = focus ? 2 : hover ? 1 : 0;
	if (rank > g_help_rank) { g_help_rank = rank; g_help_title = g_card.title; g_help_text = g_card.text; }
	ImDrawList *dl = ImGui::GetWindowDrawList();
	g_card.split.SetCurrentChannel(dl, 0);
	dl->AddRectFilled(min, max, ui::u32(ui::card), em * 0.65f);
	dl->AddRect(min, max, ui::u32(focus || hover ? ui::accent : ui::border, focus || hover ? 0.55f : 1.0f), em * 0.65f);
	g_card.split.Merge(dl);
	ImGui::SetCursorScreenPos(ImVec2(min.x, bottom));
	ImGui::Dummy(ImVec2(g_card.width, 0));
}
static void menu_row(const char *title, const char *description = nullptr) {
	card_end();
	ImGuiWindow *w = ImGui::GetCurrentWindow();
	const float em = ImGui::GetFontSize(), pad = em * 0.7f;
	g_card.open = true;
	g_card.title = tr(title); g_card.text = description && *description ? tr(description) : nullptr;
	g_card.min = ImGui::GetCursorScreenPos(); g_card.width = ImGui::GetContentRegionAvail().x;
	g_card.work = w->WorkRect.Max.x; g_card.content = w->ContentRegionRect.Max.x;
	ImDrawList *dl = ImGui::GetWindowDrawList();
	g_card.split.Split(dl, 2); g_card.split.SetCurrentChannel(dl, 1);
	const ImVec2 min = g_card.min;
	ImGui::SetCursorScreenPos(ImVec2(min.x + pad * 1.2f, min.y + pad));
	ImGui::BeginGroup();
	w->WorkRect.Max.x = w->ContentRegionRect.Max.x = min.x + g_card.width * 0.38f;
	ImGui::PushFont(g_bold, 0.0f); ImGui::AlignTextToFramePadding(); ImGui::TextWrapped("%s", g_card.title); ImGui::PopFont();
	ImGui::EndGroup();
	g_card.label_bottom = ImGui::GetItemRectMax().y;
	ImGui::SetCursorScreenPos(ImVec2(min.x + g_card.width * 0.40f, min.y + pad));
	w->WorkRect.Max.x = w->ContentRegionRect.Max.x = min.x + g_card.width - pad;
	ImGui::BeginGroup();
}
static bool cards_begin(const char *id) { ImGui::PushID(id); return true; }
static void cards_end() { card_end(); ImGui::PopID(); }
static void section_label(const char *s) {   /* a group's heading over its cards */
	card_end();
	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.25f));
	ImGui::PushStyleColor(ImGuiCol_Text, ui::accent);
	ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.05f); ImGui::TextUnformatted(s); ImGui::PopFont();
	ImGui::PopStyleColor();
}
template <size_t N> static bool menu_segmented(const char *const (&names)[N], int count, int *value) {
	if (count <= 0) return false;
	std::string widgets[N];
	const char *labels[N];
	float width = 0;
	for (int i = 0; i < count; i++) {
		widgets[i] = menu_id(names[i]); labels[i] = widgets[i].c_str();
		width += ImGui::CalcTextSize(labels[i], nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
	}
	width += (count - 1) * ImGui::GetStyle().ItemSpacing.x * 0.7f;
	const float room = ImGui::GetContentRegionAvail().x;
	if (width <= room) {
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + room - width);
		return ui::segmented(labels, count, value);
	}
	const int selected_index = *value >= 0 && *value < count ? *value : 0;
	const std::string_view selected(names[selected_index]);
	const std::string current(selected.substr(0, selected.find("##")));
	ImGui::PushID(names[0]);
	ImGui::SetNextItemWidth(-FLT_MIN);
	bool changed = false;
	if (ImGui::BeginCombo("##options", tr(current.c_str()))) {
		for (int i = 0; i < count; i++) if (ImGui::Selectable(labels[i], *value == i) && *value != i) { *value = i; changed = true; }
		ImGui::EndCombo();
	}
	ImGui::PopID();
	return changed;
}
static bool menu_toggle(const char *id, bool *on) {   /* a switch, "Yes" / "No" beside it, at the right edge */
	ImGuiWindow *w = ImGui::GetCurrentWindow();
	if (w->SkipItems) return false;
	ImGui::PushID(id);
	const ImGuiID item = w->GetID("switch");
	const char *word = tr(*on ? "Yes" : "No");
	const float h = ImGui::GetFrameHeight() * 0.82f, sw = h * 1.9f, gap = h * 0.45f;
	const float tw = ImGui::CalcTextSize(word).x, width = tw + gap + sw;
	const float room = ImGui::GetContentRegionAvail().x;
	if (room > width) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + room - width);
	const ImVec2 p = ImGui::GetCursorScreenPos();
	const ImRect bb(p, ImVec2(p.x + width, p.y + ImGui::GetFrameHeight()));
	ImGui::ItemSize(bb);
	bool changed = false;
	if (ImGui::ItemAdd(bb, item)) {
		bool hovered, held;
		if (ImGui::ButtonBehavior(bb, item, &hovered, &held)) { *on = !*on; changed = true; }
		ImGui::RenderNavCursor(bb, item);
		ImDrawList *dl = w->DrawList;
		const float cy = (bb.Min.y + bb.Max.y) * 0.5f;
		dl->AddText(ImVec2(p.x, cy - ImGui::GetFontSize() * 0.5f), ui::u32(*on ? ui::accent : ui::muted), word);
		const ImVec2 a(p.x + tw + gap, cy - h * 0.5f), b(a.x + sw, cy + h * 0.5f);
		dl->AddRectFilled(a, b, ui::u32(*on ? (hovered ? ui::accent_hi : ui::accent) : (hovered ? ui::border : ui::card_hi)), h * 0.5f);
		dl->AddCircleFilled(ImVec2(*on ? b.x - h * 0.5f : a.x + h * 0.5f, cy), h * 0.36f, ImGui::GetColorU32(ImVec4(1, 1, 1, *on ? 1.0f : 0.75f)));
	}
	ImGui::PopID();
	return changed;
}

int overlay_init(SDL_GPUDevice *device, SDL_Window *window, SDL_GPUTextureFormat color_fmt) {
	if (!device) return 0;
	if (g_ctx) return 1;   /* window.c calls this once at start-up; a repeat (shouldn't happen) is harmless */
	IMGUI_CHECKVERSION();
	g_ctx = ImGui::CreateContext();
	ImGui::SetCurrentContext(g_ctx);
	ImGuiIO &io = ImGui::GetIO();
	io.IniFilename = nullptr;   /* never write imgui.ini into the game's own run directory */
	/* (keyboard/gamepad navigation: set per frame in render_frame -- on with the full menu only) */
	ui::load_system_font(io);   /* an explicit face: without one, ImGui 1.92's own automatic choice (vector vs. bitmap)
		depends on a DPI scale the headless path never sets, and picks a degenerate (zero-size) one */
	ImFontConfig japanese;
	japanese.MergeMode = true;
	japanese.FontDataOwnedByAtlas = false;
	io.Fonts->AddFontFromMemoryTTF(const_cast<char *>(innocence_menu_font), sizeof innocence_menu_font - 1, 0.0f, &japanese);
	{	struct stat sb;
		for (const char *face : {"C:\\Windows\\Fonts\\seguisb.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"})
			if (stat(face, &sb) == 0 && (g_bold = io.Fonts->AddFontFromFileTTF(face))) {
				io.Fonts->AddFontFromMemoryTTF(const_cast<char *>(innocence_menu_font), sizeof innocence_menu_font - 1, 0.0f, &japanese);
				break;
			}
	}
	g_device = device;
	char locale[8]; settings_str("menu_language", "en", locale, sizeof locale);
	g_menu_language = menu_languages::from_code(locale);
	ui::apply(15.0f, 1.0f);     /* the launcher's look (ui_theme.h), a point smaller: the menu sits over a 960x544 game */
	g_has_window = window != nullptr; g_window = window;
	if (g_has_window && !ImGui_ImplSDL3_InitForSDLGPU(window)) { ImGui::DestroyContext(g_ctx); g_ctx = nullptr; return 0; }
	ImGui_ImplSDLGPU3_InitInfo info = {};
	info.Device = device; info.ColorTargetFormat = color_fmt; info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
	if (!ImGui_ImplSDLGPU3_Init(&info)) {
		if (g_has_window) ImGui_ImplSDL3_Shutdown();
		ImGui::DestroyContext(g_ctx); g_ctx = nullptr;
		return 0;
	}
	return 1;
}
void overlay_shutdown(void) {
	if (!g_ctx) return;
	ImGui::SetCurrentContext(g_ctx);
	ImGui_ImplSDLGPU3_Shutdown();
	if (g_has_window) ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext(g_ctx);
	g_ctx = nullptr; g_has_window = false; g_open = false; g_want_quit = false; g_want_capture = false; g_paused = false;
}

static int g_rebind = -1;     /* the Controls page's Rebind: the next key pressed goes to this action */
static int g_prebind = -1;    /* the same for the controller: the next button (or trigger) goes to this action (padbind.h's) */
static int g_prebind_end;     /* frames until a controller rebind lets go: the press that set it is still down in ImGui's gamepad navigation */
static char g_bind_note[96];  /* what the last controller rebind took from another action */
#include "shortcuts.h"
int overlay_is_open(void) { return g_ctx && g_open; }
int overlay_cancel_rebind(void) {   /* Escape: a rebind in progress stops, the menu stays (window.c) */
	if (hk_edit >= 0) { hk_cancel(); return 1; }
	if (g_rebind < 0 && g_prebind < 0) {
		if (g_view != VIEW_HOME && !g_quit_card && !g_layout_card && !g_prep_card) { g_view = VIEW_HOME; return 1; }
		return 0;
	}
	g_rebind = g_prebind = -1; g_prebind_end = 0; return 1;
}
/* every pause goes through here: display.c freezes the game's clock for exactly the time the menu is up
 * or Game > Pause is on, whichever lasts longer (overlay_game_paused is what display.c and window.c's
 * audio actually poll) */
static void apply_pause(void) { display_set_paused(g_open || g_paused); }
void overlay_open(void) { if (g_ctx) { if (!g_open) g_view = VIEW_HOME; g_open = true; apply_pause(); } }
void overlay_close(void) {   /* closing the menu resumes: a Game > Pause doesn't outlive it */
	if (g_layout_card) { g_layout_card = false; g_layout_ask = 0; g_layout_answer = 1; }   /* (Escape on the layout card: touch, the default) */
	if (g_prep_card) { g_prep_card = false; gfx_gpu_shader_prep_skip(); }   /* (the card closed before the builds were done: Skip) */
	hk_cancel();
	g_quit_card = false; g_rebind = g_prebind = -1; g_prebind_end = 0;
	g_open = false; g_paused = false; apply_pause();
}
void overlay_toggle(void) { if (g_open) overlay_close(); else overlay_open(); }
void overlay_set_paused(int on) { if (g_ctx) { g_paused = on != 0; apply_pause(); } }
int overlay_game_paused(void) { return g_ctx && (g_open || g_paused); }
int overlay_wants_quit(void) { return g_want_quit.exchange(false); }
int overlay_wants_restart(void) { return g_want_restart.exchange(false); }
int overlay_quit_confirm(void) {   /* (window.c, on a request to close the window) 1: the card is up now; 0: it already was, or can't be: quit */
	if (!g_ctx || !g_has_window || g_quit_card) return 0;
	g_quit_card = true; overlay_open(); return 1;
}
/* quitting a game the launcher started (ATIV_LAUNCHER, hub.cpp) returns to the launcher's library, which comes to the
 * front: the button says so */
static const char *quit_label(void) { return tr(std::getenv("ATIV_LAUNCHER") ? "Back to the library" : "Quit game"); }
int overlay_wants_capture(void) { return g_want_capture.exchange(false); }

extern "C" { int window_kb_count(void); const char *window_kb_label(int i); const char *window_kb_key_name(int i);
             void window_kb_bind(int i, SDL_Keycode k); void window_kb_reset(void); int window_kbm_active(void);
             int window_pad_count(void); int window_pad_input(int a); int window_pad_bind(int a, int input); void window_pad_reset(void);
             int window_binds_own(void); void window_binds_set_own(int on); void window_set_pad_labeller(const char *(*f)(int input)); }
static const char *pad_input_label(int in);   /* (below, with pad_names) */
/* the Controls page's name for a controller action: the keyboard table's own words, then the four a keyboard has no use for */
static const char *pad_action_label(int a) {
	static const char *const extra[4] = {"Front touch cursor (PS TV: L2)", "Rear touch cursor (PS TV: R2)", "PS TV: L3", "PS TV: R3"};
	return a >= PBA_L2 ? extra[a - PBA_L2] : window_kb_label(a + 4);
}
void overlay_process_event(const SDL_Event *event) {
	if (!g_ctx || !g_has_window) return;
	if (g_rebind >= 0 && event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) { window_kb_bind(g_rebind, event->key.key); g_rebind = -1; return; }   /* (Escape cancels, F1 closes the menu: window.c) */
	if (g_prebind >= 0 && g_prebind_end == 0) {   /* (Guide opens and closes the menu before it gets here, and has no input in padbind.h) */
		int in = -9;
		if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) in = event->gbutton.button;
		else if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && event->gaxis.value > 20000) {
			if (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) in = PBI_LTRIG; else if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) in = PBI_RTRIG;
		}
		if (in != -9 && pb_input_valid(in)) {
			const int other = window_pad_bind(g_prebind, in); g_prebind_end = 2;
			if (other >= 0) std::snprintf(g_bind_note, sizeof g_bind_note, tr("%s was on that button and is now unbound."), tr(pad_action_label(other)));
			else g_bind_note[0] = 0;
			return;
		}
		if (in != -9) return;   /* (a button that can't be bound: nothing) */
	}
	ImGui::SetCurrentContext(g_ctx);
	ImGui_ImplSDL3_ProcessEvent(event);
}

/* ---- the settings both the full menu's pages and the menu bar's menus edit: read once from settings.c
 * (it has no "changed since" signal, and a slider mid-drag must not snap back to the file's value on the
 * next frame), then this copy is the live value and every edit saves at once. One setter per key, so
 * the page and the menu can't drift apart. The values with a live owner elsewhere (render scale,
 * aspect, fullscreen, the overlay level) are read from that owner every frame instead. */
static struct { bool loaded; float fov, view, scen, chr, tcs, gyro_sens, vol, deadzone; int gyro, gyro_flat; } P;
static void prefs_load(void) {
	if (P.loaded) return;
	char b[16];
	P.fov = (float)settings_float("fov", 1.0);
	P.view = (float)settings_float("view_distance", 1.0);
	P.scen = (float)settings_float("scenery_detail", 1.0);
	P.chr = (float)settings_float("character_detail", 1.0);
	P.tcs = (float)settings_float("touch_cursor_speed", 1.0);
	P.gyro = settings_int("gyro", 1); P.gyro_flat = !strcmp(settings_str("gyro_pose", "upright", b, sizeof b), "flat");
	P.gyro_sens = (float)settings_float("gyro_sens", 1.0);
	P.deadzone = (float)settings_float("stick_deadzone", 0.0) * 100.0f;
	P.vol = (float)settings_float("volume", 1.0);
	P.loaded = true;
}
static void set_fov(float v) { P.fov = v; settings_set_float("fov", v); settings_save(); }
static void set_view(float v) { P.view = v; settings_set_float("view_distance", v); settings_save(); }
static void set_scen(float v) { P.scen = v; settings_set_float("scenery_detail", v); settings_save(); }
static void set_chr(float v) { P.chr = v; settings_set_float("character_detail", v); settings_save(); }
/* the per-game options this game's hooks honour, from its conf (RECOMP_GAME_OPTIONS in RUN_ENV, e.g. "fov,view_distance"):
 * a row is shown only where it does something -- Uncharted's view distance and Killzone's scenery detail are different
 * hooks, and Shovel Knight has none */
static bool game_option(const char *name) {
	const char *e = std::getenv("RECOMP_GAME_OPTIONS"); if (!e) return false;
	const size_t n = std::strlen(name);
	for (const char *p = e; (p = std::strstr(p, name)); p += n)
		if ((p == e || p[-1] == ',' || p[-1] == ' ') && (p[n] == 0 || p[n] == ',' || p[n] == ' ')) return true;
	return false;
}
static void set_tcs(float v) { P.tcs = v; settings_set_float("touch_cursor_speed", v); settings_save(); }
static void set_gyro(int on) { P.gyro = on != 0; settings_set_int("gyro", P.gyro); settings_save(); }
static void set_gyro_pose(int flat) { P.gyro_flat = flat != 0; settings_set_str("gyro_pose", flat ? "flat" : "upright"); settings_save(); }
static void set_gyro_sens(float v) { P.gyro_sens = v; settings_set_float("gyro_sens", v); settings_save(); }
static void set_deadzone(float pct) { P.deadzone = pct; settings_set_float("stick_deadzone", pct / 100.0f); settings_save(); }
static void set_volume(float v) { P.vol = v; settings_set_float("volume", v); settings_save(); }   /* window.c applies it to every output port */
static void set_osd(int level) { metrics_osd_set(level); settings_set_int("osd", level); settings_save(); }

static void shoulder_names(const char **bumpers, const char **triggers);   /* (below, with pad_names) */

static void volume_slider(void) {   /* (the bar's Game menu) */
	prefs_load();
	float pct = P.vol * 100.0f;
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
	if (ImGui::SliderFloat("##vol", &pct, 0.0f, 100.0f, "%.0f%%")) set_volume(pct / 100.0f);
}
/* render scale labels: "3x  2880 x 1632" (the 960x544 frame's size at n), and the scale that matches the
 * window: the smallest whose frame is at least the window's pixel height (Vita frames are 16:9-ish, so
 * height decides in the fit aspect), capped at the backend's maximum */
static void scale_label(char *b, size_t n, int k) { std::snprintf(b, n, "%dx   %d x %d%s", k, 960 * k, 544 * k, k == 4 ? "  (4K)" : ""); }
static int scale_for_window(void) {
	uint32_t w, h; window_pixel_size(&w, &h);
	if (!h) return 0;
	int k = (int)((h + 543) / 544); if (k < 1) k = 1; if (k > gfx_gpu_render_scale_max()) k = gfx_gpu_render_scale_max();
	return k;
}
static const char *const g_aspect_names[3] = {"Fit", "Stretch", "Fill"};

/* ---- the full menu's pages: settings rows (ui_theme.h) -- what a setting is, a line on what it does, its
 * control on the right. Each reads its live value from its owner every frame (gfx_gpu.c, window.c,
 * metrics.c, settings.c, or P above) and calls that owner's setter the moment the control changes. */
static void slider_row(const char *id, float *v, float lo, float hi, const char *fmt, ImGuiSliderFlags fl = 0) {
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::SliderFloat(id, v, lo, hi, fmt, fl);
}
/* Local window and menu sizing. */
static void display_local_rows(void) {
	menu_row("Window size", "The game window's size. Custom takes any width and height.");
	{	struct Sz { int w, h; const char *name; };
		static const Sz presets[] = {{960, 544, "Vita 1\u00d7"}, {1280, 720, "720p"}, {1600, 900, "900p"}, {1920, 1080, "1080p"}, {1920, 1088, "Vita 2\u00d7"},
			{2560, 1440, "1440p"}, {2880, 1632, "Vita 3\u00d7"}, {3200, 1800, "1800p"}, {3840, 2160, "4K"}};
		const int np = (int)(sizeof presets / sizeof presets[0]);
		static bool custom = false; static int cw = 0, ch = 0;
		int ww, wh, aw, ah; window_get_size(&ww, &wh); window_display_area(&aw, &ah);
		if (!cw) { cw = ww > 0 ? ww : 1280; ch = wh > 0 ? wh : 720; }
		int cur = -1; for (int i = 0; i < np; i++) if (presets[i].w == ww && presets[i].h == wh) cur = i;
		char preview[64];
		if (custom) std::snprintf(preview, sizeof preview, "%s", tr("Custom"));
		else if (cur >= 0) std::snprintf(preview, sizeof preview, "%d \u00d7 %d  (%s)", ww, wh, presets[cur].name);
		else std::snprintf(preview, sizeof preview, "%d \u00d7 %d", ww, wh);
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 13);
		if (ImGui::BeginCombo("##winsize", preview)) {
			for (int i = 0; i < np; i++) {
				const bool fits = !aw || (presets[i].w <= aw && presets[i].h <= ah);
				char l[160]; std::snprintf(l, sizeof l, "%d \u00d7 %d  (%s)%s", presets[i].w, presets[i].h, presets[i].name, fits ? "" : tr("  - larger than the screen"));
				ImGui::BeginDisabled(!fits);
				if (ImGui::Selectable(l, !custom && cur == i)) { custom = false; window_set_size(presets[i].w, presets[i].h); }
				ImGui::EndDisabled();
			}
			ImGui::Separator();
			if (ImGui::Selectable(menu_id("Custom\u2026").c_str(), custom)) { custom = true; cw = ww; ch = wh; }
			ImGui::EndCombo();
		}
		if (custom) {
			const float fw = ImGui::GetFontSize() * 5.5f;
			ImGui::SetNextItemWidth(fw); ImGui::InputInt("##cw", &cw, 0, 0); ImGui::SameLine(); ImGui::TextUnformatted("\u00d7"); ImGui::SameLine();
			ImGui::SetNextItemWidth(fw); ImGui::InputInt("##ch", &ch, 0, 0); ImGui::SameLine();
			if (cw < 320) cw = 320; if (ch < 180) ch = 180; if (cw > 16384) cw = 16384; if (ch > 16384) ch = 16384;
			if (ui::primary_button(menu_id("Apply##ws").c_str())) { window_set_size(cw, ch); custom = false; }
			if (aw && (cw > aw || ch > ah)) ImGui::TextColored(ui::warn, tr("Larger than this screen's usable %d \u00d7 %d."), aw, ah);
		} else if (window_get_fullscreen()) ImGui::TextDisabled(tr("Fullscreen now: a size here leaves fullscreen."));
	}
	menu_row("Menu size", "This menu, its dialogs and the stats. Automatic grows them with the window.");
	{	static const int pct[6] = {0, 100, 125, 150, 175, 200}; static const char *const names[6] = {"Auto##uis", "100%##uis", "125%##uis", "150%##uis", "175%##uis", "200%##uis"};
		int v = 0; for (int i = 0; i < 6; i++) if (pct[i] == g_ui_scale_pref) v = i;
		if (menu_segmented(names, 6, &v)) { g_ui_scale_pref = pct[v]; settings_set_int("ui_scale", pct[v]); settings_save(); }
	}
}
static void menu_language_row(void) {
	menu_row("Menu language", "Changes the Recomp menu immediately.");
	int locale = g_menu_language;
	if (ui::choice("##menu_language", menu_languages::names, menu_languages::Count, &locale)) {
		g_menu_language = locale;
		settings_set_own("menu_language", menu_languages::codes[locale]);
		settings_save();
	}
}
static void page_display(void) {
	if (!cards_begin("display")) return;
	section_label(tr("Interface"));
	menu_language_row();
	section_label(tr("Window"));
	display_local_rows();
	if (display_fps_switchable()) {
		menu_row("Frame rate", "How often the game updates and draws, switched as you play. 120 is experimental: a monitor shows at most its own refresh rate.");
		static const char *const names[2] = {"60 FPS##fpsm", "120 FPS##fpsm"}; int v = display_fps_wanted();
		if (menu_segmented(names, 2, &v)) { display_fps_request(v); settings_set_int("fps_mode", v ? 120 : 60); settings_save(); }
	}
	menu_row("VSync", "Off: frames go out as they are ready; full screen may tear. Classic: frames wait in a queue for the monitor. No queue: the newest frame at each refresh of the monitor, without holding the game back.");
	{	static const char *const names[3] = {"Off##vs", "Classic##vs", "No queue##vs"}; int v = window_vsync_mode();
		if (menu_segmented(names, 3, &v)) { settings_set_int("vsync", v); settings_save(); }
	}
	menu_row("Fullscreen");
	{ bool fs = window_get_fullscreen() != 0; if (menu_toggle("fs", &fs)) window_set_fullscreen(fs ? 1 : 0); }
	section_label(tr("Picture"));
	menu_row("Resolution", "The game drawn at a multiple of the Vita's 960 × 544. Higher is sharper; 4× and up want a fast GPU.");
	{	int rs = gfx_gpu_render_scale_wanted(), mx = gfx_gpu_render_scale_max(), v = rs - 1;   /* (a pick shows at once: it applies at the game's next scene) */
		static char names[8][16]; const char *labels[8];
		for (int n = 1; n <= mx && n <= 8; n++) { std::snprintf(names[n - 1], sizeof names[0], "%d×##rs", n); labels[n - 1] = names[n - 1]; }
		if (menu_segmented(labels, mx < 8 ? mx : 8, &v)) gfx_gpu_render_scale_request(v + 1);
		char b[48]; scale_label(b, sizeof b, rs);
		ImGui::TextDisabled("%s", b + 5);
		int mw = scale_for_window();
		if (mw && mw != rs) { ImGui::SameLine(); char l[40]; std::snprintf(l, sizeof l, tr("Match the window (%d×)"), mw); if (ImGui::TextLink(l)) gfx_gpu_render_scale_request(mw); }
	}
	menu_row("Picture fit", "How the picture fills the window.");
	{ int am = window_get_aspect(); if (menu_segmented(g_aspect_names, 3, &am)) window_set_aspect(am); }
	menu_row("Widescreen", window_aspect_supported() ? "Shows more of the game at the sides." : "This game has no widescreen support yet.");
	{	static const char *const ids[4] = {"native", "21:9", "32:9", "window"}, *const names[4] = {"Off##ar", "21:9##ar", "32:9##ar", "Window##ar"};
		char cur[16]; settings_str("aspect_ratio", "native", cur, sizeof cur);
		int v = 0; for (int i = 0; i < 4; i++) if (!strcmp(cur, ids[i])) v = i;
		ImGui::BeginDisabled(!window_aspect_supported());
		if (menu_segmented(names, 4, &v)) { settings_set_str("aspect_ratio", ids[v]); settings_save(); }
		ImGui::EndDisabled();
	}
	if (gfx_gpu_hud_supported()) {
		menu_row("HUD", "With widescreen on: the HUD at its own shape, at the screen's edges or in a 16:9 frame in the middle; or stretched to the width.");
		static const char *const ids[3] = {"edges", "16:9", "stretch"}, *const names[3] = {"Edges##hud", "16:9##hud", "Stretched##hud"};
		char cur[16]; settings_str("hud_layout", "edges", cur, sizeof cur);
		int v = 0; for (int i = 0; i < 3; i++) if (!strcmp(cur, ids[i])) v = i;
		ImGui::BeginDisabled(!window_aspect_supported() || window_aspect_widen() < 1.01f);
		if (menu_segmented(names, 3, &v)) { settings_set_str("hud_layout", ids[v]); settings_save(); }
		ImGui::EndDisabled();
	}
	if (gfx_gpu_target_scale_supported()) {
		menu_row("Full-resolution world", "The game draws its 3D world below the screen's resolution; on, at the full resolution. Sharper, at a GPU cost.");
		{ bool on = settings_int("full_res_world", 1) != 0; if (menu_toggle("frw", &on)) { settings_set_int("full_res_world", on ? 1 : 0); settings_save(); } }
	}
	if (gfx_gpu_ssao_supported()) {
		menu_row("Ambient occlusion", "Soft shadows where surfaces meet: corners, crevices, under objects.");
		{ bool on = settings_int("ssao", 1) != 0; if (menu_toggle("ssao", &on)) { settings_set_int("ssao", on ? 1 : 0); settings_save(); } }
		menu_row("Occlusion strength");
		{	float st = (float)settings_float("ssao_strength", 1.0) * 100.0f;
			ImGui::BeginDisabled(settings_int("ssao", 1) == 0);
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::SliderFloat("##ssaost", &st, 0.0f, 200.0f, "%.0f%%")) { settings_set_float("ssao_strength", st / 100.0f); settings_save(); }
			ImGui::EndDisabled();
		}
	}
	if (gfx_gpu_fsr_supported()) {   /* (this game's FSR is verified: the anti-aliasing is a choice) */
		menu_row("Anti-aliasing", "Smooths jagged edges. FXAA: a light pass on the finished frame. FSR 3.1 (experimental): AMD's temporal anti-aliasing on the 3D world, steadier and cleaner, at a GPU cost; some surfaces may still shimmer.");
		static const char *const names[3] = {"Off##aam", "FXAA##aam", "FSR 3.1 (experimental)##aam"};
		int v = settings_int("fsr", 0) ? 2 : settings_int("post_aa", 1) ? 1 : 0;
		if (menu_segmented(names, 3, &v)) { settings_set_int("fsr", v == 2); settings_set_int("post_aa", v == 1); settings_save(); }
		if (v == 2) {   /* local: FSR 3.1 as an upscaler -- the 3D world drawn below the render scale, FSR brings it up to it */
			menu_row("FSR upscaling", "With FSR 3.1 on: the 3D world drawn at a lower internal resolution and rebuilt by FSR from several frames. Quality: 1.5x per side; Performance: 2x. Needs a resolution of 2x or more.");
			static const char *const un[3] = {"Off (native AA)##fsru", "Quality##fsru", "Performance##fsru"};
			int m = gfx_gpu_fsr_upscale_mode();
			if (menu_segmented(un, 3, &m)) { gfx_gpu_fsr_upscale_set(m); settings_set_int("fsr_upscale", m); settings_save(); }
			const int rs = gfx_gpu_render_scale_wanted(), is = gfx_gpu_fsr_internal_scale(rs, m);
			if (m && !is) ImGui::TextColored(ui::warn, tr("Raise Resolution to 2\u00d7 or more to upscale."));
			else if (m) ImGui::TextDisabled(tr("3D at %d \u00d7 %d, FSR to %d \u00d7 %d"), 960 * is, 544 * is, 960 * rs, 544 * rs);
		}
	} else {
		menu_row("Anti-aliasing", "Smooths jagged edges (FXAA).");
		{ bool aa = settings_int("post_aa", 1) != 0; if (menu_toggle("aa", &aa)) { settings_set_int("post_aa", aa ? 1 : 0); settings_save(); } }
	}
	menu_row("Sharpening", "Brings back detail lost to scaling and anti-aliasing.");
	{	float sh = (float)settings_float("sharpen", 0.35) * 100.0f;
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::SliderFloat("##sharp", &sh, 0.0f, 100.0f, sh <= 0.0f ? tr("Off") : "%.0f%%")) { settings_set_float("sharpen", sh / 100.0f); settings_save(); }
	}

	menu_row("Texture filtering", "Keeps textures crisp when seen at an angle.");
	{	static const int an[5] = {1, 2, 4, 8, 16}; static const char *const names[5] = {"Off##af", "2×##af", "4×##af", "8×##af", "16×##af"};
		int cur = settings_int("anisotropy", 16), v = 4; for (int i = 0; i < 5; i++) if (an[i] == cur) v = i;
		if (menu_segmented(names, 5, &v)) { settings_set_int("anisotropy", an[v]); settings_save(); }
	}
	menu_row("Shadow edges", "How soft the edges of shadows are.");
	{	static const char *const names[3] = {"Original##sf", "Soft##sf", "Softer##sf"}; int v = settings_int("shadow_filter", 1);
		if (menu_segmented(names, 3, &v)) { settings_set_int("shadow_filter", v); settings_save(); }
	}

	section_label(tr("Textures"));
	{	/* local: texture packs, Vita3K's folders and names (texrepl.c) */
		char imp[512], ex[512]; texrepl_folders(imp, ex, sizeof imp);
		unsigned na, ne, nr; texrepl_counts(&na, &ne, &nr);
		menu_row("Custom textures", "Draws the textures in the import folder (a Vita3K texture pack for this game works as it is) instead of the game's.");
		{ bool on = settings_int("custom_textures", 0) != 0; if (menu_toggle("ctex", &on)) { settings_set_int("custom_textures", on ? 1 : 0); settings_save(); texrepl_request_reload(); } }
		if (settings_int("custom_textures", 0)) ImGui::TextDisabled(tr("%s: %u files, %u textures replaced"), imp, na, nr);
		menu_row("Export textures", "Saves every texture the game draws as a PNG named as Vita3K names it, to edit and put in the import folder.");
		{	static const char *const names[2] = {"Off##etx", "PNG##etx"}; int v = settings_int("export_textures", 0) != 0;
			if (menu_segmented(names, 2, &v)) { settings_set_int("export_textures", v); settings_save(); texrepl_request_reload(); }
			if (v) ImGui::TextDisabled(tr("%s: %u textures"), ex, ne);
		}
	}
	cards_end();
}
static void page_performance(void) {
	if (!cards_begin("perf")) return;
	menu_row("On-screen stats", "Frame rate and timings drawn over the game.");
	{ static const char *const names[3] = {"Off##osd", "FPS##osd", "Full##osd"}; int lvl = metrics_osd_level(); if (menu_segmented(names, 3, &lvl)) set_osd(lvl); }
	menu_row("Stats size", "The on-screen stats' text, beside the menu's own size.");
	{	static const float sz[3] = {0.8f, 1.0f, 1.25f}; static const char *const names[3] = {"Small##osz", "Medium##osz", "Large##osz"};
		const float cur = hud_size(); int v = cur < 0.9f ? 0 : cur > 1.1f ? 2 : 1;
		if (menu_segmented(names, 3, &v)) { g_hud_size = sz[v]; settings_set_float("osd_size", sz[v]); settings_save(); }
	}
	menu_row("Fast-forward speed", "Target speed when fast-forward is on. Change its toggle in Shortcuts.");
	int speed = fast_forward_target(settings_int("fast_forward_percent", FAST_FORWARD_DEFAULT));
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::SliderInt("##ffspeed", &speed, FAST_FORWARD_MIN, FAST_FORWARD_MAX, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
		settings_set_int("fast_forward_percent", speed);
		if (display_speed_percent() > 100) display_set_speed_percent(speed);
	}
	if (ImGui::IsItemDeactivatedAfterEdit()) settings_save();
	menu_row("Frame rate now");
	{ char b[48]; std::snprintf(b, sizeof b, "%.0f fps", metrics_fps());
	  ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.6f); ImGui::TextUnformatted(b); ImGui::PopFont(); }
	cards_end();
}
static void page_audio(void) {
	prefs_load();
	if (!cards_begin("game")) return;
	{	static const char *labels[1 + game_language_count]; static int keys[1 + game_language_count], n = -1;   /* (the languages the game was checked in) */
		if (n < 0) { n = 1; labels[0] = "Automatic (English)"; keys[0] = -1; for (int i = 0; i < game_language_count; i++) if (game_language_allowed(game_languages[i].key)) { labels[n] = game_languages[i].label; keys[n++] = i; } }
		if (n > 1) {
			menu_row("Language", "The languages this game has been checked in. Applies the next time the game starts.");
			char cur[32]; settings_str("game_language", "auto", cur, sizeof cur);
			int v = 0; for (int k = 1; k < n; k++) if (!strcmp(cur, game_languages[keys[k]].key)) v = k;
			const char *translated[1 + game_language_count];
			for (int i = 0; i < n; i++) translated[i] = tr(labels[i]);
			if (ui::choice("##lang", translated, n, &v)) { settings_set_str("game_language", v ? game_languages[keys[v]].key : "auto"); settings_save(); }
		}
	}
	if (game_option("fov")) {
		menu_row("Field of view", "A wider view. 1.00× is the game's own.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##fov", &P.fov, 0.75f, 1.5f, "%.2f×")) set_fov(P.fov);
	}
	if (game_option("view_distance")) {
		menu_row("View distance", "How far fading scenery reaches. 1.00× is the game's own.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##view", &P.view, 1.0f, 3.0f, "%.2f×")) set_view(P.view);
	}
	if (game_option("scenery_detail")) {
		menu_row("Scenery detail", "How far small scenery details stay visible. 1.00× is the game's own; walls and buildings keep the game's own detail switching.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##scen", &P.scen, 1.0f, 8.0f, "%.1f×")) set_scen(P.scen);
	}
	if (game_option("character_detail")) {
		menu_row("Character detail", "How far characters and props keep their full detail. 1.00× is the game's own.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##chr", &P.chr, 1.0f, 8.0f, "%.1f×")) set_chr(P.chr);
	}
	if (display_pstv_looked()) {   /* (display.c's PS TV mode: a game with a PS TV layout of its own) */
		menu_row("Controller layout", "How the touch screen's actions are done, chosen as the game starts and kept until you quit. Standard: the game as on a handheld, with keyboard, mouse or a controller (its touch cursor). PS TV: the game's own PS TV layout, every action on buttons and sticks, a controller only. Ask: a choice at each start while a controller is connected, Standard otherwise. Applies the next time the game starts.");
		static const char *const names[3] = {"Ask at start##cl", "Standard##cl", "PS TV##cl"};
		int v = settings_int("controller_layout", 0); if (v < 0 || v > 2) v = 0;   /* (the setting's values: 0 ask, 1 standard (touch), 2 PS TV) */
		if (menu_segmented(names, 3, &v)) { settings_set_int("controller_layout", v); settings_save(); }
	}
	if (game_option("online")) {
		menu_row("Play online", "The game's online modes with other Project Nativ players, on your network and over the internet. They see your online name and your computer's IP address, as in any peer-to-peer game. While it's on, the game looks for other players from the moment it starts (on your network, and through the public BitTorrent DHT, which lists your IP address), not only in its multiplayer menus. Applies the next time the game starts.");
		if (net_online_needs()) { char t[128]; snprintf(t, sizeof t, tr("Needs update %s: this copy is another version, and rooms only match their own. Add the update in the launcher."), net_online_needs()); ImGui::TextWrapped("%s", t); }
		else { bool on = settings_int("online", 1) != 0; if (menu_toggle("online", &on)) { settings_set_int("online", on ? 1 : 0); settings_save(); } }
		if (net_online()) {   /* how it stands (status.c), every half second */
			static OnlineStatus st; static double at = -1; const double now = ImGui::GetTime();
			if (at < 0 || now - at > 0.5) { online_status(&st); at = now; }
			char a[160], b[160], c2[160];
			if (!st.started) { snprintf(a, sizeof a, tr("Starts when the game goes online")); b[0] = c2[0] = 0; }
			else {
				if (st.linked) snprintf(a, sizeof a, tr("Linked with %d other %s"), st.linked, st.linked == 1 ? tr("copy") : tr("copies")); else snprintf(a, sizeof a, tr("Looking for other players"));
				snprintf(b, sizeof b, tr("%d %s open%s"), st.rooms_heard + st.rooms_mine, st.rooms_heard + st.rooms_mine == 1 ? tr("room") : tr("rooms"), st.rooms_mine ? tr(" (yours among them)") : "");
				if (!st.port) snprintf(c2, sizeof c2, tr("Your network only (online_overlay is off)"));
				else if (st.pub[0]) snprintf(c2, sizeof c2, tr("On the internet as %s (%d DHT nodes)"), st.pub, st.dht_nodes);
				else snprintf(c2, sizeof c2, st.dht_nodes ? tr("Reaching the internet (%d DHT nodes)") : tr("Reaching the internet"), st.dht_nodes);
			}
			menu_row("Online now", st.clash ? "Another player in this game has your online name: you get two digits after it from the next start." : nullptr);
			ImGui::TextUnformatted(a); if (b[0]) { ImGui::PushStyleColor(ImGuiCol_Text, ui::muted); ImGui::TextUnformatted(b); ImGui::TextUnformatted(c2); ImGui::PopStyleColor(); }
		}
		static char oid[32], srv[128]; static int loaded;
		if (!loaded) { loaded = 1; settings_str("online_id", "", oid, sizeof oid); for (const char *tag : {"ntv_", "nativ_", "ativ_"}) if (!strncasecmp(oid, tag, strlen(tag))) { memmove(oid, oid + strlen(tag), strlen(oid) - strlen(tag) + 1); break; } oid[10] = 0; settings_str("private_server", "", srv, sizeof srv); }
		menu_row("Online name", "Others see ntv_ and your name: up to 10 letters, digits, '-' or '_'. Empty: a tag of your own. Applies the next time the game starts.");
		{	ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("ntv_"); ImGui::SameLine(0, 0);
			ImGui::SetNextItemWidth(-FLT_MIN); ImGui::InputText("##oid", oid, 11);
			int ok = 1, n = (int)strlen(oid);
			for (int i = 0; i < n; i++) if (!isalnum((unsigned char)oid[i]) && oid[i] != '-' && oid[i] != '_') ok = 0;
			if (ImGui::IsItemDeactivatedAfterEdit() && ok) { settings_set_str("online_id", oid); settings_save(); }
			if (!ok) { ImGui::PushStyleColor(ImGuiCol_Text, ui::muted); ImGui::TextUnformatted(tr("Not saved: letters, digits, '-' or '_' only")); ImGui::PopStyleColor(); }
		}
		if (game_option("private_server")) {   /* (a game whose online needs its makers' servers) */
			menu_row("Private server", "The community server that stands in for the game's own (host, or host:port). Empty: the game's own, long offline.");
			ImGui::SetNextItemWidth(-FLT_MIN); ImGui::InputText("##srv", srv, sizeof srv); if (ImGui::IsItemDeactivatedAfterEdit()) { settings_set_str("private_server", srv); settings_save(); }
		}
	}
	menu_row("Volume");
	{ float pct = P.vol * 100.0f; ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##vol", &pct, 0.0f, 100.0f, "%.0f%%")) set_volume(pct / 100.0f); }
	cards_end();
}
extern "C" int camera_light(void); extern "C" void camera_light_set(int on);
static void reference_table(const char *id, int (*count)(void), void (*row)(int, const char **, const char **, const char **)) {
	if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
	ImGui::TableSetupColumn(tr("Action")); ImGui::TableSetupColumn(tr("Keyboard and mouse")); ImGui::TableSetupColumn(tr("Controller"));
	ImGui::PushStyleColor(ImGuiCol_Text, ui::muted); ImGui::TableHeadersRow(); ImGui::PopStyleColor();
	for (int i = 0, n = count(); i < n; i++) {
		const char *a, *k, *p; row(i, &a, &k, &p);
		ImGui::TableNextRow();
		ImGui::TableNextColumn(); ImGui::TextWrapped("%s", tr(a));
		ImGui::TableNextColumn(); ImGui::TextWrapped("%s", tr(k));
		ImGui::TableNextColumn(); ImGui::TextWrapped("%s", p);
	}
	ImGui::EndTable();
}
static void page_shortcuts(void) {
	if (!hk_loaded) hk_settings(false);
	ui::muted_wrapped(tr("Press one key, or hold one controller button and press a second. Release the first for a single button. Guide always opens the menu."));
	if (ImGui::BeginTable("shortcuts", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame)) {
		ImGui::TableSetupColumn(tr("Action")); ImGui::TableSetupColumn(tr("Keyboard")); ImGui::TableSetupColumn(tr("Controller"));
		ImGui::TableHeadersRow();
		for (int i = 0; i < HK_COUNT; ++i) {
			const Shortcut &s = shortcuts[i];
			ImGui::PushID(i);
			ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(tr(s.label));
			for (int side = 0; side < 2; ++side) {
				ImGui::TableNextColumn(); ImGui::PushID(side);
				bool waiting = hk_edit == i && hk_pad == !!side;
				char label[120];
				if (waiting) snprintf(label, sizeof label, "%s", !side ? tr("Press a key...") : hk_first < 0 ? tr("Press a button...") : tr("Release or add one"));
				else if (!side) snprintf(label, sizeof label, "%s", hk_key(i));
				else if (s.first < 0) strcpy(label, tr("Unbound"));
				else snprintf(label, sizeof label, "%s%s%s", pad_input_label(s.first), s.second < 0 ? "" : " + ", s.second < 0 ? "" : pad_input_label(s.second));
				if (waiting) ImGui::PushStyleColor(ImGuiCol_Text, ui::accent);
				if (ImGui::Button(label, ImVec2(-FLT_MIN, 0))) {
					hk_cancel();
					if (!waiting) { hk_edit = i; hk_pad = side != 0; }
				}
				if (waiting) ImGui::PopStyleColor();
				ImGui::PopID();
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (hk_edit >= 0) {
		if (ImGui::Button(menu_id("Clear binding").c_str())) hk_bind(0);
		ImGui::SameLine(); if (ImGui::Button(menu_id("Cancel").c_str())) hk_cancel();
	} else {
		if (ImGui::Button(menu_id("Reset shortcuts").c_str())) { hk_settings(true, true); hk_note = "Defaults restored."; }
		ImGui::SameLine(); ImGui::TextDisabled("%s", tr(hk_note));
	}
}

static void page_controls(void) {
	prefs_load();
	section_label(tr("Input"));
	if (cards_begin("input")) {
		menu_row("Play with", window_kbm_active() ? "Keyboard and mouse in use. Hold Alt (Option) to free the cursor -- it is then the touch screen."
		                                          : "Controller in use. Automatic follows the last device you touch.");
		{	static const char *const ids[3] = {"auto", "pad", "kbm"}, *const names[3] = {"Automatic##in", "Controller##in", "Keyboard & mouse##in"};
			char cur[8]; settings_str("input_mode", "auto", cur, sizeof cur);
			int v = 0; for (int i = 0; i < 3; i++) if (!strcmp(cur, ids[i])) v = i;
			if (menu_segmented(names, 3, &v)) { settings_set_str("input_mode", ids[v]); settings_save(); }
		}
		menu_row("Mouse look", "The mouse turns the camera and aims; left button R, right button L.");
		{ bool look = settings_int("mouse_look", 1) != 0; if (menu_toggle("ml", &look)) { settings_set_int("mouse_look", look ? 1 : 0); settings_save(); } }
		menu_row("Mouse aim", "Direct: the game turns exactly as far as the mouse moves (games with direct aim; the others use Stick by themselves). Stick: the mouse moves the right stick.");
		{ static const char *const names[2] = {"Direct##ma", "Stick##ma"}; int v = window_raw_look() ? 0 : 1; if (menu_segmented(names, 2, &v)) window_set_raw_look(v == 0); }
		menu_row("Mouse sensitivity");
		{ static float sens = -1; if (sens < 0) sens = (float)settings_float("mouse_sens", 1.0); ImGui::SetNextItemWidth(-FLT_MIN);
		  if (ImGui::SliderFloat("##ms", &sens, 0.1f, 5.0f, "%.2f×", ImGuiSliderFlags_Logarithmic)) { settings_set_float("mouse_sens", sens); settings_save(); } }
		menu_row("Invert vertical look");
		{ bool inv = settings_int("mouse_invert", 0) != 0; if (menu_toggle("mi", &inv)) { settings_set_int("mouse_invert", inv ? 1 : 0); settings_save(); } }
		menu_row("L and R buttons", "The shoulder pair that is the game's L and R (aim and fire in a shooter). The other pair holds the touch cursor, or is L2 and R2 in a PS TV layout.");
		{ const char *b, *trigger; shoulder_names(&b, &trigger);
		  char n0[96], n1[96];
		  const std::string trigger_format = std::string(tr("Triggers (%s)")) + "###shoulder_triggers";
		  const std::string bumper_format = std::string(tr("Bumpers (%s)")) + "###shoulder_bumpers";
		  snprintf(n0, sizeof n0, trigger_format.c_str(), trigger);
		  snprintf(n1, sizeof n1, bumper_format.c_str(), b);
		  const char *const names[2] = {n0, n1}; char cur[16]; int v = !strcmp(settings_str("shoulder_buttons", "bumpers", cur, sizeof cur), "bumpers");
		  if (menu_segmented(names, 2, &v)) { settings_set_str("shoulder_buttons", v ? "bumpers" : "triggers"); settings_save(); } }
		menu_row("Touch cursor speed", "Hold the shoulder pair that isn't L and R, and move a stick: the cursor is a finger on the touch screen (Cross, L or R presses). Move both sticks for two fingers.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##tcs", &P.tcs, 0.25f, 3.0f, "%.2f×")) set_tcs(P.tcs);
		menu_row("Stick deadzone", "How far a controller's stick moves before the game sees it: raise it if the camera or your character drifts on its own.");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##dz", &P.deadzone, 0.0f, 50.0f, "%.0f%%")) set_deadzone(P.deadzone);
		cards_end();
	}
	section_label(tr("Motion"));
	if (cards_begin("motion")) {
		menu_row("Gyro", window_gyro_present() ? "This controller has one: it stands in for the Vita's motion sensor." : "This controller has no gyro. Tilt sections use the keys or the left stick.");
		{ bool on = P.gyro != 0; if (menu_toggle("gy", &on)) set_gyro(on); }
		menu_row("A level controller is a Vita held", "Upright, as in your hands, or flat on a table.");
		{ static const char *const names[2] = {"Upright##gp", "Flat##gp"}; int v = P.gyro_flat ? 1 : 0; if (menu_segmented(names, 2, &v)) set_gyro_pose(v); }
		menu_row("Gyro sensitivity");
		ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderFloat("##gs", &P.gyro_sens, 0.25f, 3.0f, "%.2f×")) set_gyro_sens(P.gyro_sens);
		menu_row("Recentre", "Makes the way the controller points now the centre.");
		if (ImGui::Button(menu_id("Recentre the gyro").c_str())) motion_recenter();
		menu_row("Rear camera", "What the Vita's camera sees -- Uncharted's parchment puzzles want a light.");
		{	static const char *const ids[3] = {"light", "webcam", "dark"}, *const names[3] = {"A lamp##cam", "This computer's camera##cam", "Darkness##cam"};
			char cur[16]; settings_str("camera", "light", cur, sizeof cur);
			int v = 0; for (int i = 0; i < 3; i++) if (!strcmp(cur, ids[i])) v = i;
			if (menu_segmented(names, 3, &v)) { settings_set_str("camera", ids[v]); settings_save(); }
			if (v == 0) { bool lit = camera_light() != 0; ImGui::SameLine(); ImGui::TextDisabled(tr("lamp")); ImGui::SameLine(); if (menu_toggle(tr("lamp"), &lit)) camera_light_set(lit ? 1 : 0); }
		}
		cards_end();
	}
	section_label(tr("Buttons"));
	window_set_pad_labeller(pad_input_label);
	if (g_prebind_end > 0 && --g_prebind_end == 0) g_prebind = -1;
	if (ImGui::BeginTable("binds", 5, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn(tr("Action")); ImGui::TableSetupColumn(tr("Key")); ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn(tr("Controller")); ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
		ImGui::PushStyleColor(ImGuiCol_Text, ui::muted); ImGui::TableHeadersRow(); ImGui::PopStyleColor();
		const int nk = window_kb_count(), na = window_pad_count();
		for (int i = 0; i < nk + (na - (nk - 4)); i++) {   // (the keys' rows; the pad's, from Cross on, share them; then the pad-only ones)
			const int kb = i < nk, a = i < 4 ? -1 : i - 4;
			ImGui::TableNextRow(); ImGui::PushID(i);
			ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(tr(kb ? window_kb_label(i) : pad_action_label(a)));
			ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
			if (kb) { const char *k = window_kb_key_name(i); if (g_rebind == i) ImGui::TextColored(ui::accent, tr("Press a key…")); else ui::chip(k && *k ? k : tr("none"), ui::text); }
			ImGui::TableNextColumn();
			if (kb && ImGui::Button(menu_id("Change").c_str())) { g_rebind = i; g_prebind = -1; g_prebind_end = 0; }
			ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding();
			if (a >= 0) { const int in = window_pad_input(a); if (g_prebind == a) ImGui::TextColored(ui::accent, tr("Press a button…")); else ui::chip(tr(pad_input_label(in)), in < 0 ? ui::muted : ui::text); }
			ImGui::TableNextColumn();
			if (a >= 0) {
				ImGui::BeginDisabled(g_prebind >= 0);   // (disabled while one waits: the press that ends it must not click this again)
				if (ImGui::Button(menu_id("Change##p").c_str())) { g_prebind = a; g_prebind_end = 0; g_rebind = -1; g_bind_note[0] = 0; }
				ImGui::EndDisabled();
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (g_rebind >= 0 || g_prebind >= 0) ImGui::TextDisabled(tr("Esc cancels. Guide is reserved for the menu."));
	else if (g_bind_note[0]) ImGui::TextDisabled("%s", g_bind_note);
	if (ImGui::Button(menu_id("Reset keys to the defaults").c_str())) { window_kb_reset(); g_rebind = -1; }
	ImGui::SameLine(); if (ImGui::Button(menu_id("Reset controller buttons").c_str())) { window_pad_reset(); g_prebind = -1; g_prebind_end = 0; g_bind_note[0] = 0; }
	if (cards_begin("bindscope")) {
		menu_row("Different buttons for this game", "Off: every game uses the same keys and controller buttons. On: this game keeps its own, starting from the ones now.");
		{ bool own = window_binds_own() != 0; if (menu_toggle("bo", &own)) window_binds_set_own(own ? 1 : 0); }
		cards_end();
	}
	section_label(tr("The game's controls"));
	reference_table("controls", window_controls_count, window_controls_row);

}
static void page_help(void) {
	ImGui::TextWrapped(tr("Tales of Innocence R Recomp uses Project Nativ to build a native PC version from your own copy of the PS Vita game. It supports 60 FPS exploration and battles, remappable shortcuts, and fast-forward."));
	ImGui::TextLinkOpenURL(menu_id("Tales of Innocence R Recomp on GitHub").c_str(), "https://github.com/joao-rab/tales-of-innocence-r-recomp");
	const char *title = std::getenv("RECOMP_TITLE");
	int v = SDL_GetVersion();
	ImGui::TextDisabled("%s  ·  Dear ImGui %s  ·  SDL %d.%d.%d", title && *title ? title : tr("unknown title"), IMGUI_VERSION, SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.3f));
	ui::muted_wrapped(tr("Move the pointer to the top edge for the menu bar. Edit key and controller bindings in Shortcuts."));
}

static void page_cheats(void) {
	static bool loaded;
	static const char *error;
	const bool reload = ImGui::Button(menu_id("Reload cheats").c_str());
	if (!loaded || reload) {
		error = innocence_cheats_reload();
		loaded = true;
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%s", CHEATS_PATH);
	if (error) ImGui::TextWrapped("%s", tr(error));
	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.2f));
	for (int i = 0; i < innocence_cheats_count(); i++) {
		const InnocenceCheat cheat = innocence_cheat_info(i);
		bool enabled = cheat.enabled != 0;
		ImGui::PushID(i);
		menu_row(cheat.name, cheat.error);
		ImGui::BeginDisabled(cheat.error != nullptr);
		if (menu_toggle("cheat", &enabled)) {
			innocence_cheat_enable(i, enabled);
		}
		ImGui::EndDisabled();
		card_end();
		ImGui::PopID();
	}
}

/* ---- the full menu (build_ui), laid out as the 3DS recomps': over the dimmed, paused game, a home screen (the big
 * buttons, the shortcuts beside them), and from it the settings (tabs, the options as cards, the explanation in a side
 * panel, Done), the cheats and the help */
enum { TAB_DISPLAY, TAB_PERF, TAB_AUDIO, TAB_CONTROLS, TAB_SHORTCUTS, TAB_CHEATS, TAB_HELP, TAB_N };
enum { TAB_SETTINGS_N = TAB_SHORTCUTS + 1 };
static const char *const g_tab_names[TAB_N] = {"Display", "Performance", "Audio", "Controls", "Shortcuts", "Cheats", "Help"};
static const char *const g_tab_blurbs[TAB_N] = {"Resolution, picture and image quality", "Frame rate and on-screen stats",
	"Game volume", "Keyboard, mouse, controller, gyro and camera", "Select a key or controller binding to change it.",
	"Toggle VitaCheat codes for JP 1.00", nullptr};

static int g_select_tab = -1;   /* the bar asked for this page (open_page): shown on the menu's next frame, then -1 */
static int g_section = TAB_DISPLAY;
static void open_page(int tab) { overlay_open(); g_select_tab = tab; }

static const ImGuiWindowFlags MENU_WINDOW = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
	ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;

static void menu_window_begin(const char *id, ImVec2 size, ImGuiWindowFlags extra = 0) {
	ImGuiIO &io = ImGui::GetIO();
	const float em = ImGui::GetFontSize();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.2f, em));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::surface);
	ImGui::Begin(id, nullptr, MENU_WINDOW | extra);
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
}
static void bold_text(const char *s, float scale, const ImVec4 &color) {
	ImGui::PushStyleColor(ImGuiCol_Text, color);
	ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * scale); ImGui::TextUnformatted(s); ImGui::PopFont();
	ImGui::PopStyleColor();
}
static void text_right(const char *s, const ImVec4 &color) {   /* on the current line, against the right edge */
	const float x = ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(s).x;
	ImGui::SameLine(x);
	ImGui::TextColored(color, "%s", s);
}
/* one of the home screen's big buttons. kind 0 plain, 1 the accent (Resume), 2 leaving the game */
static bool big_button(const char *id, const char *label, float width, int kind) {
	const float em = ImGui::GetFontSize();
	const std::string full = std::string(label) + "###" + id;
	const ImVec4 quit_bg(0.204f, 0.118f, 0.149f, 1), quit_hi(0.290f, 0.140f, 0.180f, 1);
	ImGui::PushStyleColor(ImGuiCol_Button, kind == 1 ? ui::accent : kind == 2 ? quit_bg : ui::card_hi);
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kind == 1 ? ui::accent_hi : kind == 2 ? quit_hi : ImVec4(0.149f, 0.220f, 0.306f, 1));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, kind == 1 ? ui::accent : kind == 2 ? quit_hi : ImVec4(0.180f, 0.263f, 0.365f, 1));
	ImGui::PushStyleColor(ImGuiCol_Text, kind == 1 ? ui::accent_ink : kind == 2 ? ui::error : ui::text);
	ImGui::PushStyleColor(ImGuiCol_Border, kind == 1 ? ui::accent : kind == 2 ? quit_hi : ui::border);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, em * 0.6f);
	ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 1.05f);
	const bool hit = ImGui::Button(full.c_str(), ImVec2(width, em * 2.45f));
	ImGui::PopFont();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(5);
	return hit;
}
static void key_chip(const char *key, const char *what) {
	const float em = ImGui::GetFontSize();
	ImGui::PushFont(g_bold, ImGui::GetStyle().FontSizeBase * 0.88f);
	const ImVec2 ts = ImGui::CalcTextSize(key), p = ImGui::GetCursorScreenPos();
	const float w = fmaxf(ts.x + em * 0.9f, em * 2.9f), h = em * 1.55f;
	/* (a long chord leaves no room beside it: the action goes on the line below) */
	const bool below = w + em * 0.6f + ImGui::CalcTextSize(what).x > ImGui::GetContentRegionAvail().x;
	ImDrawList *dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ui::u32(ui::card_hi), em * 0.4f);
	dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), ui::u32(ui::text), key);
	ImGui::PopFont();
	ImGui::Dummy(ImVec2(w, h));
	if (!below) {
		ImGui::SameLine(0, em * 0.6f);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (h - ImGui::GetTextLineHeight()) * 0.5f);
	}
	ImGui::PushStyleColor(ImGuiCol_Text, ui::muted); ImGui::TextUnformatted(what); ImGui::PopStyleColor();
}
/* the home screen's list: every shortcut with something bound to it */
static void shortcut_list() {
	if (!hk_loaded) hk_settings(false);
	for (int i = 0; i < HK_COUNT; i++) {
		const Shortcut &s = shortcuts[i];
		std::string key = s.key ? SDL_GetKeyName(s.key) : "";
		if (i == HK_MENU) key += key.empty() ? "Esc" : " / Esc";
		if (s.first >= 0) {
			if (!key.empty()) key += " / ";
			key += pad_input_label(s.first);
			if (s.second >= 0) { key += " + "; key += pad_input_label(s.second); }
		}
		if (!key.empty()) key_chip(key.c_str(), tr(s.label));
	}
}
static double g_report_copied = -1e9;
static void copy_report() {
	const char *gpu = "?", *driver = g_device ? SDL_GetGPUDeviceDriver(g_device) : "?";
	if (g_device) gpu = SDL_GetStringProperty(SDL_GetGPUDeviceProperties(g_device), SDL_PROP_GPU_DEVICE_NAME_STRING, "?");
	int ww = 0, wh = 0; window_get_size(&ww, &wh);
	const int rs = gfx_gpu_render_scale_wanted();
	char fps[24] = "game's own";
	if (display_fps_switchable()) std::snprintf(fps, sizeof fps, "%d", display_fps_wanted() ? 120 : 60);
	char b[640];
	std::snprintf(b, sizeof b, "%s\nSystem: %s, %d threads, %d MB RAM\nGPU: %s (%s)\nFrame rate mode: %s, measured %.0f fps\nVSync: %d\nWindow: %d x %d%s\nResolution: %dx (%d x %d)\n",
		INNOCENCE_RECOMP_TITLE, SDL_GetPlatform(), SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM(), gpu, driver ? driver : "?", fps, metrics_fps(),
		window_vsync_mode(), ww, wh, window_get_fullscreen() ? " (fullscreen)" : "", rs, 960 * rs, 544 * rs);
	SDL_SetClipboardText(b);
	g_report_copied = ImGui::GetTime();
}
static void build_home(bool appearing) {
	ImGuiIO &io = ImGui::GetIO();
	const float em = ImGui::GetFontSize();
	const float W = fminf(io.DisplaySize.x - 2 * em, 44 * em), H = fminf(io.DisplaySize.y - em, 31.5f * em);
	menu_window_begin("##home", ImVec2(W, H));
	const float top = ImGui::GetCursorPosY();
	bold_text("Tales of Innocence R", 1.55f, ui::text);
	const float after = ImGui::GetCursorPosY();
	ImGui::SetCursorPosY(top + em * 0.6f); ImGui::Dummy(ImVec2(0, 0));
	std::string paused = tr("Paused");
	for (char &c : paused) if (c >= 'a' && c <= 'z') c -= 32;
	text_right(paused.c_str(), ui::muted);
	ImGui::SetCursorPosY(after - em * 0.25f);
	bold_text("v" INNOCENCE_VERSION, 0.9f, ui::accent);
	ImGui::Dummy(ImVec2(0, em * 0.15f));

	const float left = fminf(20 * em, ImGui::GetContentRegionAvail().x * 0.48f);
	ImGui::BeginChild("buttons", ImVec2(left, 0), ImGuiChildFlags_NavFlattened);
	const float bw = ImGui::GetContentRegionAvail().x;
	if (appearing) ImGui::SetKeyboardFocusHere();
	if (big_button("resume", tr("Resume"), bw, 1)) overlay_close();
	if (big_button("settings", tr("Settings"), bw, 0)) g_view = VIEW_SETTINGS;
	if (big_button("cheats", tr("Cheats"), bw, 0)) g_view = VIEW_CHEATS;
	/* Restart: Windows only. Opened by itself, the game starts its next copy; under RecompLauncher the play program does
	 * (RECOMP_RELAUNCH, setup/launcher.h), as a copy of the game's own would run outside the launcher */
#ifdef _WIN32
	const bool can_restart = std::getenv("RECOMP_RELAUNCH") || (!std::getenv("ATIV_LAUNCHER") && !std::getenv("RECOMPLAUNCHER_DATA"));
#else
	const bool can_restart = false;
#endif
	if (can_restart)
	{	static double armed = -1e9;   /* Restart loses unsaved progress: a second press within 4 s does it */
		const bool sure = ImGui::GetTime() - armed < 4.0;
		if (big_button("restart", tr(sure ? "Press again to restart" : "Restart"), bw, sure ? 2 : 0)) {
			if (sure) { g_want_restart = true; armed = -1e9; } else armed = ImGui::GetTime();
		}
	}
	if (big_button("fullscreen", tr("Fullscreen"), bw, 0)) window_set_fullscreen(window_get_fullscreen() ? 0 : 1);
	if (big_button("help", tr("Help"), bw, 0)) g_view = VIEW_HELP;
	if (big_button("quit", quit_label(), bw, 2)) g_want_quit = true;
	ImGui::EndChild();
	ImGui::SameLine(0, em * 1.3f);
	ImGui::BeginChild("side", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
	bold_text(tr("Shortcuts"), 1.05f, ui::accent);
	/* the list scrolls on its own, so the two report buttons under it always show */
	ImGui::BeginChild("list", ImVec2(0, -(ImGui::GetTextLineHeightWithSpacing() * 2 + em * 0.8f)), ImGuiChildFlags_NavFlattened);
	shortcut_list();
	ImGui::EndChild();
	ImGui::Dummy(ImVec2(0, em * 0.2f));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, ui::muted);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, em * 0.1f));
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 0.88f);
	const bool copied = ImGui::GetTime() - g_report_copied < 3.0;
	if (ImGui::Button((std::string(tr(copied ? "Copied" : "Copy information for a report")) + "###report").c_str())) copy_report();
	if (ImGui::Button(menu_id("Capture frame").c_str())) g_want_capture = true;
	ImGui::PopFont();
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(2);
	ImGui::EndChild();
	ImGui::End();
}
/* the settings, the cheats and the help: a heading, (tabs), the body, Done */
static void build_screen(bool appearing) {
	ImGuiIO &io = ImGui::GetIO();
	const float em = ImGui::GetFontSize();
	const int view = g_view;
	const bool settings = view == VIEW_SETTINGS;
	const float W = fminf(io.DisplaySize.x - 2 * em, 58 * em), H = fminf(io.DisplaySize.y - em, 40 * em);
	menu_window_begin("##screen", ImVec2(W, H));
	const int tab = settings ? g_section : view == VIEW_CHEATS ? TAB_CHEATS : TAB_HELP;
	bold_text(tr(settings ? "Settings" : g_tab_names[tab]), 1.5f, ui::accent);
	text_right("Tales of Innocence R  \xc2\xb7  v" INNOCENCE_VERSION, ui::muted);

	static bool focus_page;
	if (appearing) focus_page = true;
	if (settings) {
		/* L1 / R1 (or Ctrl+Tab, Ctrl+Shift+Tab) step the tabs */
		if (hk_edit < 0 && !hk_block && !ImGui::IsAnyItemActive()) {
			const bool ctrl = io.KeyCtrl, shift = io.KeyShift; int step = 0;
			if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_Tab, false))) step = -1;
			if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_Tab, false))) step = 1;
			if (step) { g_section = (g_section + step + TAB_SETTINGS_N) % TAB_SETTINGS_N; focus_page = true; }
		}
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.85f, em * 0.4f));
		ImGui::PushFont(g_bold, 0.0f);
		for (int i = 0; i < TAB_SETTINGS_N; i++) {
			const bool on = g_section == i;
			if (i) ImGui::SameLine(0, em * 0.4f);
			ImGui::PushStyleColor(ImGuiCol_Button, on ? ui::accent : ui::card);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? ui::accent_hi : ui::card_hi);
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, on ? ui::accent : ui::card_hi);
			ImGui::PushStyleColor(ImGuiCol_Text, on ? ui::accent_ink : ui::text);
			ImGui::PushStyleColor(ImGuiCol_Border, on ? ui::accent : ui::border);
			if (ImGui::Button((std::string(tr(g_tab_names[i])) + "###tab" + std::to_string(i)).c_str())) g_section = i;
			ImGui::PopStyleColor(5);
		}
		ImGui::PopFont();
		ImGui::PopStyleVar(2);
	}
	{	const ImVec2 p = ImGui::GetCursorScreenPos();   /* the rule under the heading or the tabs */
		ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, p.y - em * 0.25f), ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y - em * 0.12f), ui::u32(ui::accent, 0.35f));
		ImGui::Dummy(ImVec2(0, em * 0.15f));
	}
	if (tab != TAB_SHORTCUTS && hk_edit >= 0) hk_cancel();
	if (tab != TAB_CONTROLS) { g_rebind = g_prebind = -1; g_prebind_end = 0; }

	const float foot = ImGui::GetFrameHeight() * 1.25f + em * 0.7f;
	const bool panel = tab != TAB_SHORTCUTS;   /* (the shortcuts' table takes the whole width) */
	const float side = panel ? fminf(17 * em, ImGui::GetContentRegionAvail().x * 0.30f) : 0;
	g_help_rank = 0; g_help_title = g_help_text = nullptr;
	static int last_tab = -1;
	if (last_tab != tab) { ImGui::SetNextWindowScroll(ImVec2(0, 0)); last_tab = tab; }
	ImGui::BeginChild("body", ImVec2(panel ? -(side + em * 0.9f) : 0, -foot), ImGuiChildFlags_NavFlattened);
	if (focus_page) { ImGui::SetKeyboardFocusHere(); focus_page = false; }
	static void (*const pages[TAB_N])(void) = {page_display, page_performance, page_audio, page_controls, page_shortcuts, page_cheats, page_help};
	pages[tab]();
	card_end();
	ImGui::EndChild();
	if (panel) {
		ImGui::SameLine(0, em * 0.9f);
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::card);
		ImGui::BeginChild("explain", ImVec2(0, -foot), ImGuiChildFlags_AlwaysUseWindowPadding);
		ImGui::PopStyleColor();
		if (g_help_title && g_help_text) {
			ImGui::PushFont(g_bold, 0.0f); ImGui::TextWrapped("%s", g_help_title); ImGui::PopFont();
			ImGui::TextWrapped("%s", g_help_text);
		} else if (g_tab_blurbs[tab]) ImGui::TextWrapped("%s", tr(g_tab_blurbs[tab]));
		else ImGui::TextWrapped("%s", INNOCENCE_RECOMP_TITLE);
		ImGui::EndChild();
	}
	/* the foot */
	ImGui::Dummy(ImVec2(0, em * 0.1f));
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%s", tr(hk_edit >= 0 ? "Esc cancels binding" : settings ? "L / R: tabs    Esc: back" : "Esc: back"));
	const float dw = fmaxf(ImGui::CalcTextSize(tr("Done")).x + em * 3.0f, 8 * em);
	ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - dw);
	if (big_button("done", tr("Done"), dw, 1)) g_view = VIEW_HOME;
	/* (B on a pad goes back, unless a list is open or a binding is waiting) */
	if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) && hk_edit < 0 && g_rebind < 0 && g_prebind < 0 && !ImGui::IsAnyItemActive() &&
	    !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) g_view = VIEW_HOME;
	ImGui::End();
}
static void build_ui(void) {
	ImGuiIO &io = ImGui::GetIO();
	if (g_select_tab >= 0) {
		if (g_select_tab == TAB_CHEATS) g_view = VIEW_CHEATS;
		else if (g_select_tab == TAB_HELP) g_view = VIEW_HELP;
		else { g_view = VIEW_SETTINGS; g_section = g_select_tab; }
		g_select_tab = -1;
	}
	ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, ui::u32(ui::bg, 0.72f));   /* the paused game, dimmed behind */
	static int shown = -1; static int last_frame = -10;
	const int view = g_view, frame = ImGui::GetFrameCount();
	const bool appearing = view != shown || frame != last_frame + 1;
	shown = view; last_frame = frame;
	if (view == VIEW_HOME) { if (hk_edit >= 0) hk_cancel(); g_rebind = g_prebind = -1; g_prebind_end = 0; build_home(appearing); }
	else build_screen(appearing);
}

/* ---- the menu bar and everything else the closed state shows (build_closed). All of it runs on the
 * window thread (window.c's present loop), like the full menu. Times are ImGui's own clock (GetTime:
 * io.DeltaTime summed), so the headless path's fixed 1/60 s steps work the same way. */
enum {
	HOT_PX = 4,          /* the top-edge zone: the pointer resting within this many points of the edge opens the bar */
	TAB_NEAR_PX = 48,    /* the pull tab shows while the pointer is within this of the top */
};
static const float HOT_DWELL_S = 0.18f, HIDE_S = 1.0f, SLIDE_S = 0.16f, PIN_S = 4.0f, TOAST_S = 4.5f, CURSOR_HIDE_S = 3.0f;
static float g_bar_vis;                 /* 0 hidden (parked above the window's top edge) .. 1 fully down */
static bool g_bar_want;                 /* where it's heading */
static double g_hot_since = -1;         /* when the pointer entered the top-edge zone (-1: it isn't there) */
static bool g_hot_block;                /* Escape hid the bar: the pointer must leave the zone before it can re-open it */
static double g_bar_active_t = -1e9;    /* the last moment the pointer was over the bar, a menu was open, or the tab pinned it */
static double g_bar_pin_until = -1e9;   /* the pull tab was tapped: the bar stays at least until then */
static float g_tab_a;                   /* the pull tab's alpha */
static double g_toast_until = -1e9; static bool g_toast_checked;   /* the first-launch menu hint's end (the pull tab shows with it) */
/* the toasts: badges at the top right, newest on top (overlay_toast_titled: posted by any thread, taken in by the next frame) */
struct Toast { char title[48]; char body[224]; double start, until; };
static Toast g_toasts[3]; static int g_ntoasts;
static Toast g_toast_q[8]; static int g_toast_qn; static std::mutex g_toast_mx;
static double g_idle_since; static ImVec2 g_last_mouse(-1, -1);
static bool g_dismiss_req;              /* overlay_bar_dismiss (Escape in window.c): close the menus, hide the bar */
static bool g_mouse_captured;           /* io.WantCaptureMouse as of this thread's last ImGui frame (overlay_mouse_captured) */
static const char *g_force_menu; static bool g_force_bar, g_force_toast;   /* RECOMP_OVERLAY_DUMP_UI (overlay_render_forced) */
static bool g_touch_cursor;             /* overlay_touch_cursor: the pointer is a touch mark this frame -- no arrow */
static bool g_skip_draw;                /* overlay_render_forced's warm-up frames: built (ImGui sizes its windows) but not drawn */
static float g_bar_h;                   /* the bar's height this frame, in points (0: none drawn) -- the HUD moves down by it */

void overlay_bar_dismiss(void) { if (g_ctx) g_dismiss_req = true; }
int overlay_mouse_captured(void) { return g_ctx && g_has_window && g_mouse_captured; }

static void menu_game(void) {
	if (ImGui::MenuItem(g_paused ? tr("Resume") : tr("Pause"))) overlay_set_paused(!g_paused);
	ImGui::TextUnformatted(tr("Volume")); ImGui::SameLine(); volume_slider();
	if (ImGui::MenuItem(menu_id("Capture frame").c_str(), hk_key(HK_CAPTURE))) g_want_capture = true;
	if (ImGui::MenuItem(menu_id("Full menu…").c_str(), hk_key(HK_MENU))) overlay_open();
	ImGui::Separator();
	if (ImGui::MenuItem(quit_label())) g_want_quit = true;
}
static void menu_view(void) {
	if (ImGui::BeginMenu(menu_id("Resolution").c_str())) {
		int rs = gfx_gpu_render_scale_wanted();
		for (int n = 1; n <= gfx_gpu_render_scale_max(); n++) { char l[48]; scale_label(l, sizeof l, n); if (ImGui::MenuItem(l, nullptr, rs == n)) gfx_gpu_render_scale_request(n); }
		ImGui::Separator();
		int mw = scale_for_window();
		if (mw) { char l[48]; std::snprintf(l, sizeof l, tr("Match window (%dx)"), mw); if (ImGui::MenuItem(l)) gfx_gpu_render_scale_request(mw); }
		if (ImGui::MenuItem(menu_id("Cycle").c_str(), hk_key(HK_SCALE))) gfx_gpu_render_scale_cycle();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu(menu_id("Picture fit").c_str())) {
		int am = window_get_aspect();
		for (int i = 0; i < 3; i++) if (ImGui::MenuItem(menu_id(g_aspect_names[i]).c_str(), nullptr, am == i)) window_set_aspect(i);
		ImGui::EndMenu();
	}
	bool fs = window_get_fullscreen() != 0;
	if (ImGui::MenuItem(menu_id("Fullscreen").c_str(), nullptr, &fs)) window_set_fullscreen(fs ? 1 : 0);
	ImGui::Separator();
	prefs_load();
	if (game_option("fov")) { ImGui::TextDisabled(tr("Field of view")); ImGui::SetNextItemWidth(170); if (ImGui::SliderFloat("##fov", &P.fov, 0.75f, 1.5f, "%.2fx")) set_fov(P.fov); }
	if (game_option("view_distance")) { ImGui::TextDisabled(tr("View distance")); ImGui::SetNextItemWidth(170); if (ImGui::SliderFloat("##view", &P.view, 1.0f, 3.0f, "%.2fx")) set_view(P.view); }
	if (game_option("scenery_detail")) { ImGui::TextDisabled(tr("Scenery detail")); ImGui::SetNextItemWidth(170); if (ImGui::SliderFloat("##scen", &P.scen, 1.0f, 8.0f, "%.1fx")) set_scen(P.scen); }
	if (game_option("character_detail")) { ImGui::TextDisabled(tr("Character detail")); ImGui::SetNextItemWidth(170); if (ImGui::SliderFloat("##chr", &P.chr, 1.0f, 8.0f, "%.1fx")) set_chr(P.chr); }
	if (ImGui::BeginMenu(menu_id("On-screen stats").c_str())) {
		static const char *const names[3] = {"Off", "FPS", "Full"};
		int lvl = metrics_osd_level();
		for (int i = 0; i < 3; i++) if (ImGui::MenuItem(menu_id(names[i]).c_str(), nullptr, lvl == i)) set_osd(i);
		ImGui::Separator();
		if (ImGui::MenuItem(menu_id("Cycle").c_str(), hk_key(HK_STATS))) metrics_osd_cycle();
		ImGui::EndMenu();
	}
}
static void menu_controls(void) {
	prefs_load();
	ImGui::TextDisabled(tr("Touch cursor speed (hold L1/R1, either stick)"));
	ImGui::SetNextItemWidth(170);
	if (ImGui::SliderFloat("##tcs", &P.tcs, 0.25f, 3.0f, "%.2fx")) set_tcs(P.tcs);
	ImGui::Separator();
	bool gy = P.gyro != 0;
	if (ImGui::MenuItem(menu_id("Gyro as the Vita's motion sensor").c_str(), nullptr, &gy)) set_gyro(gy);
	if (ImGui::BeginMenu(menu_id("A level pad is a Vita held").c_str())) {
		if (ImGui::MenuItem(menu_id("upright").c_str(), nullptr, !P.gyro_flat)) set_gyro_pose(0);
		if (ImGui::MenuItem(menu_id("flat").c_str(), nullptr, P.gyro_flat != 0)) set_gyro_pose(1);
		ImGui::EndMenu();
	}
	ImGui::TextDisabled(tr("Gyro sensitivity"));
	ImGui::SetNextItemWidth(170);
	if (ImGui::SliderFloat("##gs", &P.gyro_sens, 0.25f, 3.0f, "%.2fx")) set_gyro_sens(P.gyro_sens);
	if (ImGui::MenuItem(menu_id("Recentre the gyro").c_str(), "R3")) motion_recenter();
	ImGui::Separator();
	if (ImGui::MenuItem(menu_id("Controls reference…").c_str())) open_page(TAB_CONTROLS);   /* (the full menu: pauses) */
}
static void menu_help(void) {
	if (ImGui::MenuItem(menu_id("Shortcuts…").c_str())) open_page(TAB_SHORTCUTS);
	if (ImGui::MenuItem(menu_id("About…").c_str())) open_page(TAB_HELP);
}
/* the bar: a window the width of the display, exactly one menu-bar high, parked above the top edge by
 * (1 - vis) of its height -- the slide. Its menus are ImGui popups below it. */
static void build_bar(float w) {
	const float h = ImGui::GetFrameHeight();
	g_bar_h = h;
	const float e = g_bar_vis * g_bar_vis * (3.0f - 2.0f * g_bar_vis);   /* smoothstep: eases in and out */
	ImGui::SetNextWindowPos(ImVec2(0, -(1.0f - e) * (h + 1)));
	ImGui::SetNextWindowSize(ImVec2(w, h));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	const ImVec4 bg = ui::with_alpha(ui::surface, 0.96f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, bg);
	ImGui::PushStyleColor(ImGuiCol_MenuBarBg, bg);
	const ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
		ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
	const bool open = ImGui::Begin("##menubar", nullptr, fl);
	ImGui::PopStyleVar(4);   /* (the bar window's own: the menus it opens get the theme's padding, a little tighter) */
	if (open && ImGui::BeginMenuBar()) {
		const float em = ImGui::GetFontSize();
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 0.7f, em * 0.55f));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(em * 0.6f, em * 0.45f));
		/* (headless dump: a menu forced open -- OpenPopup here shares BeginMenu's ID scope, so the ids match) */
		if (g_force_menu) { ImGui::OpenPopup(menu_id(g_force_menu).c_str()); g_force_menu = nullptr; }
		if (ImGui::BeginMenu(menu_id("Game").c_str())) { menu_game(); ImGui::EndMenu(); }
		if (ImGui::BeginMenu(menu_id("View").c_str())) { menu_view(); ImGui::EndMenu(); }
		if (ImGui::BeginMenu(menu_id("Controls").c_str())) { menu_controls(); ImGui::EndMenu(); }
		if (ImGui::BeginMenu(menu_id("Help").c_str())) { menu_help(); ImGui::EndMenu(); }
		ImGui::PopStyleVar(2);
		ImGui::EndMenuBar();
	}
	ImGui::End();
	ImGui::PopStyleColor(2);
}
/* the pull tab: a small rounded tongue at the top centre with a chevron, in a window of its own size so
 * it's hoverable and tappable (touch has no top-edge hover); a tap brings the bar down and pins it a while */
static void build_tab(float w, double t) {
	const float tw = 72, th = 14;
	ImGui::SetNextWindowPos(ImVec2(w * 0.5f - tw * 0.5f, 0));
	ImGui::SetNextWindowSize(ImVec2(tw, th));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	const ImGuiWindowFlags fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
		ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;
	if (ImGui::Begin("##pulltab", nullptr, fl)) {
		if (ImGui::InvisibleButton("tab", ImVec2(tw, th))) { g_bar_want = true; g_bar_pin_until = t + PIN_S; g_bar_active_t = t; }
		const bool hov = ImGui::IsItemHovered();
		/* the window is the hit area; the picture goes on the foreground list, over anything else (the HUD
		 * panel sits at the top-left on the background list). NB ImGui 1.92.8+ takes AddRect(..., rounding,
		 * THICKNESS, flags): flags passed in the thickness slot draw a 192-px-thick outline (a star burst). */
		ImDrawList *dl = ImGui::GetForegroundDrawList();
		const ImVec2 p0 = ImGui::GetItemRectMin(), p1 = ImGui::GetItemRectMax();
		dl->AddRectFilled(p0, p1, IM_COL32(30, 30, 36, (int)(g_tab_a * (hov ? 240 : 190))), 6.0f, ImDrawFlags_RoundCornersBottom);
		dl->AddRect(p0, p1, IM_COL32(255, 255, 255, (int)(g_tab_a * 60)), 6.0f, 1.0f, ImDrawFlags_RoundCornersBottom);
		const ImU32 c = IM_COL32(230, 230, 240, (int)(g_tab_a * 235));
		const float cx = (p0.x + p1.x) * 0.5f, cy = p0.y + th * 0.3f;
		dl->AddLine(ImVec2(cx - 6, cy), ImVec2(cx, cy + 5), c, 2.0f);
		dl->AddLine(ImVec2(cx, cy + 5), ImVec2(cx + 6, cy), c, 2.0f);
	}
	ImGui::End();
	ImGui::PopStyleVar(3);
}
extern "C" void overlay_touch_cursor(int on) { g_touch_cursor = on != 0; }
extern "C" void overlay_toast_titled(const char *title, const char *body, double seconds) {
	std::lock_guard<std::mutex> l(g_toast_mx);
	if (g_toast_qn == 8) { std::memmove(g_toast_q, g_toast_q + 1, sizeof g_toast_q[0] * 7); g_toast_qn--; }   /* (a burst: the oldest unseen goes) */
	Toast &q = g_toast_q[g_toast_qn++];
	std::snprintf(q.title, sizeof q.title, "%s", title ? title : ""); std::snprintf(q.body, sizeof q.body, "%s", body ? body : "");
	q.start = 0; q.until = seconds;   /* (a duration until taken in) */
}
extern "C" void overlay_toast(const char *msg, double seconds) { overlay_toast_titled(nullptr, msg, seconds); }
/* the posted toasts into the stack: one already showing (same title and text) runs on instead of stacking twice;
 * three at most, the oldest dropped; each gone when its time is up */
static void toasts_take(double t) {
	{
		std::lock_guard<std::mutex> l(g_toast_mx);
		for (int i = 0; i < g_toast_qn; i++) {
			Toast q = g_toast_q[i]; double dur = q.until;
			int k = 0; while (k < g_ntoasts && (std::strcmp(g_toasts[k].title, q.title) || std::strcmp(g_toasts[k].body, q.body))) k++;
			if (k < g_ntoasts) { g_toasts[k].until = t + dur; continue; }
			if (g_ntoasts == 3) g_ntoasts--;
			std::memmove(g_toasts + 1, g_toasts, sizeof g_toasts[0] * g_ntoasts); g_ntoasts++;
			q.start = t; q.until = t + dur; g_toasts[0] = q;
		}
		g_toast_qn = 0;
	}
	int n = 0; for (int i = 0; i < g_ntoasts; i++) if (t < g_toasts[i].until) g_toasts[n++] = g_toasts[i];
	g_ntoasts = n;
}
/* A toast as a badge at the top right (below the menu bar when it's down): a dark card with an amber edge, the
 * title in amber, the text under it, wrapped to a third of the window; "[F1]" in the text draws as a key cap.
 * It slides in, and fades over its last 0.4 s. */
struct ToastTok { const char *s; int n; bool key, brk; float w; };
static int toast_tokens(const char *body, ImFont *font, float fs, float cap_pad, ToastTok *out, int max) {
	int n = 0;
	for (const char *p = body; *p && n < max; ) {
		if (*p == '\n') { out[n++] = {p, 0, false, true, 0}; p++; continue; }
		if (*p == ' ') { p++; continue; }
		const char *e = p; bool key = *p == '[' && std::strchr(p, ']');
		if (key) { e = std::strchr(p, ']') + 1; out[n] = {p + 1, (int)(e - p - 2), true, false, 0}; }
		else { while (*e && *e != ' ' && *e != '\n' && !(*e == '[' && e > p)) e++; out[n] = {p, (int)(e - p), false, false, 0}; }
		out[n].w = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, out[n].s, out[n].s + out[n].n).x + (key ? 2 * cap_pad : 0);
		n++; p = e;
	}
	return n;
}
static void build_toasts(float w, float hgt, double t) {
	(void)hgt;
	ImFont *font = ImGui::GetFont(); const float fs = ImGui::GetFontSize();   /* (the overlay's own scale, g_ui_scale, follows the window) */
	const float pad = fs * 0.75f, edge = fs * 0.3f, cap_pad = fs * 0.3f, space = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, " ").x, lh = fs * 1.35f;
	const float maxw = fmaxf(w / 3.0f, fs * 18.0f);
	float y = fs * 0.75f + g_bar_h * g_bar_vis;
	ImDrawList *dl = ImGui::GetForegroundDrawList();
	for (int i = 0; i < g_ntoasts; i++) {
		const Toast &q = g_toasts[i];
		const float in = g_has_window ? (float)fmin(1.0, (t - q.start) / 0.15) : 1.0f, a = (float)fmin(1.0, (q.until - t) / 0.4) * in;   /* (a headless dump: as it settles) */
		ToastTok tok[64]; const int nt = toast_tokens(q.body, font, fs, cap_pad, tok, 64);
		/* the lines: tokens laid left to right, a new line at a "\n" or where the next would pass maxw */
		float lx = 0, widest = q.title[0] ? font->CalcTextSizeA(fs, FLT_MAX, 0.0f, q.title).x : 0; int lines = nt ? 1 : 0;
		float tx[64], ty_line[64];
		for (int k = 0; k < nt; k++) {
			if (tok[k].brk) { lines++; lx = 0; tx[k] = 0; ty_line[k] = (float)(lines - 1); continue; }
			if (lx > 0 && lx + space + tok[k].w > maxw) { lines++; lx = 0; }
			if (lx > 0) lx += space;
			tx[k] = lx; ty_line[k] = (float)(lines - 1); lx += tok[k].w; if (lx > widest) widest = lx;
		}
		const float cw = widest + 2 * pad + edge, ch = (q.title[0] ? lh : 0) + lines * lh + 2 * pad - (lh - fs);
		const float x0 = w - fs * 0.75f - cw + (1 - in) * fs * 1.5f;
		const ImVec2 p0(x0, y), p1(x0 + cw, y + ch);
		dl->AddRectFilled(p0, p1, IM_COL32(18, 20, 26, (int)(a * 235)), fs * 0.4f);
		dl->AddRectFilled(p0, ImVec2(p0.x + edge, p1.y), IM_COL32(255, 186, 72, (int)(a * 255)), fs * 0.4f, ImDrawFlags_RoundCornersLeft);
		dl->AddRect(p0, p1, IM_COL32(255, 255, 255, (int)(a * 40)), fs * 0.4f);
		float cy = y + pad, cx = x0 + edge + pad;
		if (q.title[0]) { dl->AddText(font, fs, ImVec2(cx, cy), IM_COL32(96, 209, 234, (int)(a * 255)), q.title); cy += lh; }
		for (int k = 0; k < nt; k++) {
			if (tok[k].brk) continue;
			const ImVec2 at(cx + tx[k], cy + ty_line[k] * lh);
			if (tok[k].key) {   /* a key cap */
				dl->AddRectFilled(ImVec2(at.x, at.y - fs * 0.12f), ImVec2(at.x + tok[k].w, at.y + fs * 1.12f), IM_COL32(58, 62, 74, (int)(a * 255)), fs * 0.2f);
				dl->AddRect(ImVec2(at.x, at.y - fs * 0.12f), ImVec2(at.x + tok[k].w, at.y + fs * 1.12f), IM_COL32(150, 156, 172, (int)(a * 255)), fs * 0.2f);
				dl->AddText(font, fs, ImVec2(at.x + cap_pad, at.y), IM_COL32(255, 255, 255, (int)(a * 255)), tok[k].s, tok[k].s + tok[k].n);
			} else dl->AddText(font, fs, at, IM_COL32(232, 234, 240, (int)(a * 255)), tok[k].s, tok[k].s + tok[k].n);
		}
		y = p1.y + fs * 0.5f;
	}
}
/* Game > Pause (not the menu): the picture stays, with this over it */
static void build_pause_banner(float w, float hgt) {
	ImFont *font = ImGui::GetFont(); const float fs = ImGui::GetFontSize() * 1.6f;
	static const char l1[] = "PAUSED", l2[] = "Game > Resume in the menu bar (mouse to the top)";
	const ImVec2 s1 = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, l1), s2 = font->CalcTextSizeA(fs * 0.5f, FLT_MAX, 0.0f, l2);
	const float pad = 12, bw = fmaxf(s1.x, s2.x) + 2 * pad, bh = s1.y + s2.y + 3 * pad;
	const ImVec2 p0(w * 0.5f - bw * 0.5f, hgt * 0.5f - bh * 0.5f), p1(p0.x + bw, p0.y + bh);
	ImDrawList *dl = ImGui::GetBackgroundDrawList();   /* (under the bar's menus, like the HUD) */
	dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 170), 8.0f);
	dl->AddText(font, fs, ImVec2(w * 0.5f - s1.x * 0.5f, p0.y + pad), IM_COL32(255, 255, 255, 255), l1);
	dl->AddText(font, fs * 0.5f, ImVec2(w * 0.5f - s2.x * 0.5f, p0.y + 2 * pad + s1.y), IM_COL32(205, 205, 215, 255), l2);
}
/* the HUD while the menu is closed: the touch markers (window.c's gamepad touch) and the performance overlay
 * (metrics.c's F1 lines) -- no window, no input, the foreground draw list only */
static const OverlayMark *g_marks; static int g_nmarks;
static float g_rear[4];   /* the rear panel's rows on the picture, in window points (x, y, w, h); w 0: none */
static char g_osd[7][40]; static int g_nosd;   /* the overlay's lines this frame (metrics_osd_lines) */
static MetricsOsd g_ms;   /* the same overlay as numbers (metrics_osd_stats), drawn by draw_hud */
/* the HUD's palette: a muted label, each figure its own colour; the frame rate green / amber / red against its target */
static inline ImU32 hc(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
static const ImU32 HUD_LABEL = IM_COL32(140, 148, 162, 255), HUD_DIM = IM_COL32(110, 116, 128, 255), HUD_TEXT = IM_COL32(232, 234, 240, 255),
	HUD_GOOD = IM_COL32(96, 222, 132, 255), HUD_WARN = IM_COL32(250, 198, 76, 255), HUD_BAD = IM_COL32(242, 98, 92, 255),
	HUD_FRAME = IM_COL32(98, 204, 250, 255), HUD_GPU = IM_COL32(182, 150, 255, 255), HUD_TIME = IM_COL32(255, 184, 90, 255),
	HUD_CPU = IM_COL32(255, 142, 84, 255), HUD_AUDIO = IM_COL32(92, 224, 200, 255), HUD_WIN = IM_COL32(150, 190, 255, 255);
static ImU32 fps_colour(double fps) {
	const double target = fps > 45 ? 60 : 30, r = fps / target;
	return r >= 0.95 ? HUD_GOOD : r >= 0.85 ? HUD_WARN : HUD_BAD;
}
struct HudSeg { char t[32]; ImU32 c; };
struct HudRow { const char *label; HudSeg seg[8]; int n; };
static void seg_add(HudRow &r, ImU32 c, const char *fmt, ...) {
	if (r.n >= 8) return;
	va_list ap; va_start(ap, fmt); std::vsnprintf(r.seg[r.n].t, sizeof r.seg[0].t, fmt, ap); va_end(ap);
	r.seg[r.n++].c = c;
}
static void draw_hud(ImDrawList *dl, float x, float y) {
	const MetricsOsd &m = g_ms;
	ImFont *font = ImGui::GetFont();
	const float fs = ImGui::GetFontSize() * 0.82f * hud_size(), big = fs * 1.55f, pad = fs * 0.7f, gap = fs * 0.35f, round = fs * 0.55f;
	const ImU32 fc = fps_colour(m.fps);
	auto tw = [&](float size, const char *t) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, t).x; };
	char fpsb[16]; std::snprintf(fpsb, sizeof fpsb, "%.0f", m.fps);
	if (metrics_osd_level() < 2) {   /* the FPS level: one pill -- the frame rate large, FPS, the frame time */
		char ms[24]; std::snprintf(ms, sizeof ms, "%.1f ms", m.avg_ms);
		char gen[24] = ""; if (m.frame_gen) std::snprintf(gen, sizeof gen, "  +gen %u", m.frame_gen);
		const float w = tw(big, fpsb) + gap + tw(fs, "FPS") + gap * 2.5f + tw(fs, ms) + (gen[0] ? tw(fs, gen) : 0);
		const float h = big + pad * 0.9f;
		dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w + pad * 2, y + h), hc(10, 12, 18, 190), round);
		dl->AddRectFilled(ImVec2(x, y + round * 0.6f), ImVec2(x + fs * 0.18f, y + h - round * 0.6f), fc);
		float cx = x + pad, by = y + (h - big) * 0.5f, sy = by + (big - fs) * 0.78f;
		dl->AddText(font, big, ImVec2(cx, by), fc, fpsb); cx += tw(big, fpsb) + gap;
		dl->AddText(font, fs, ImVec2(cx, sy), HUD_LABEL, "FPS"); cx += tw(fs, "FPS") + gap * 2.5f;
		dl->AddText(font, fs, ImVec2(cx, sy), HUD_FRAME, ms); cx += tw(fs, ms);
		if (gen[0]) dl->AddText(font, fs, ImVec2(cx, sy), HUD_DIM, gen);
		return;
	}
	/* local (2026-12-14): the full level, as a hardware monitor's overlay -- the frame rate and frame time, their graph,
	 * then GPU, CPU and RAM (hwstats.c): use and memory (no temperatures: Windows gives them only through a kernel driver); a figure with no source on this machine is left out */
	HwStats hw; hwstats_get(&hw);
	HudRow rows[3]; int nr = 0;
	{ HudRow &r = rows[nr++]; r = {"GPU"};
	  if (hw.has_gpu_pct) { seg_add(r, HUD_GPU, "%.0f%%", hw.gpu_pct); seg_add(r, HUD_DIM, "   "); }
	  if (hw.has_vram) seg_add(r, HUD_TEXT, "%.1f GB", hw.vram_gb);
	  if (!r.n) seg_add(r, HUD_DIM, "--"); }
	{ HudRow &r = rows[nr++]; r = {"CPU"};
	  if (hw.has_cpu_pct) seg_add(r, HUD_CPU, "%.0f%%", hw.cpu_pct); else seg_add(r, HUD_DIM, "--"); }
	if (hw.has_ram) { HudRow &r = rows[nr++]; r = {"RAM"}; seg_add(r, HUD_TEXT, "%.1f", hw.ram_gb); seg_add(r, HUD_DIM, " / %.0f GB", hw.ram_total_gb); }
	const float lfs = fs * 0.78f, lh = fs * 1.32f;
	float lw = 0; for (int i = 0; i < nr; i++) lw = fmaxf(lw, tw(lfs, rows[i].label));
	float vw = 0;
	for (int i = 0; i < nr; i++) { float w = 0; for (int k = 0; k < rows[i].n; k++) w += tw(fs, rows[i].seg[k].t); vw = fmaxf(vw, w); }
	char ftb[24]; std::snprintf(ftb, sizeof ftb, "%.1f ms", m.avg_ms);
	char gen[24] = ""; if (m.frame_gen) std::snprintf(gen, sizeof gen, "  +gen %u", m.frame_gen);
	const float head_w = tw(big, fpsb) + gap + tw(fs, "FPS") + gap * 3 + tw(fs, ftb) + (gen[0] ? tw(fs, gen) : 0);
	const float W = fmaxf(fmaxf(head_w, lw + gap * 2 + vw), fs * 11.0f) + pad * 2, gh = fs * 2.2f;
	const float H = pad * 0.8f + big + gap + gh + gap * 1.5f + nr * lh + pad * 0.5f;
	dl->AddRectFilled(ImVec2(x, y), ImVec2(x + W, y + H), hc(10, 12, 18, 192), round);
	dl->AddRect(ImVec2(x, y), ImVec2(x + W, y + H), hc(255, 255, 255, 22), round, 0, 1.0f);
	dl->AddRectFilled(ImVec2(x, y + round * 0.6f), ImVec2(x + fs * 0.18f, y + H - round * 0.6f), fc);
	float cy = y + pad * 0.8f;
	{	float cx = x + pad, sy = cy + (big - fs) * 0.78f;
		dl->AddText(font, big, ImVec2(cx, cy), fc, fpsb); cx += tw(big, fpsb) + gap;
		dl->AddText(font, fs, ImVec2(cx, sy), HUD_LABEL, "FPS"); cx += tw(fs, "FPS") + gap * 3;
		dl->AddText(font, fs, ImVec2(cx, sy), HUD_FRAME, ftb); cx += tw(fs, ftb);
		if (gen[0]) dl->AddText(font, fs, ImVec2(cx, sy), HUD_DIM, gen);
	}
	cy += big + gap;
	{	/* the frame time graph: the last frames, newest at the right; the target's line (16.7 or 33.3 ms) dim, and a frame
		 * over 1.5x the average in red */
		static float ftimes[240]; const int n = metrics_frame_times(ftimes, 240);
		const float gx0 = x + pad, gx1 = x + W - pad, gy0 = cy, gy1 = cy + gh;
		dl->AddRectFilled(ImVec2(gx0, gy0), ImVec2(gx1, gy1), hc(255, 255, 255, 10), fs * 0.2f);
		const float target = m.fps > 45 ? 1000.0f / 60.0f : 1000.0f / 30.0f;
		float top = target * 2.0f; for (int i = 0; i < n; i++) top = fmaxf(top, ftimes[i] * 1.1f);
		auto ypos = [&](float v) { return gy1 - (gy1 - gy0) * fminf(v / top, 1.0f); };
		dl->AddLine(ImVec2(gx0, ypos(target)), ImVec2(gx1, ypos(target)), hc(255, 255, 255, 40), 1.0f);
		if (n >= 2) {
			const float step = (gx1 - gx0) / (float)(240 - 1), sx0 = gx1 - step * (float)(n - 1);
			const float avg = m.avg_ms > 0 ? (float)m.avg_ms : target;
			for (int i = 1; i < n; i++) {
				const bool spike = ftimes[i] > avg * 1.5f;
				dl->AddLine(ImVec2(sx0 + step * (i - 1), ypos(ftimes[i - 1])), ImVec2(sx0 + step * i, ypos(ftimes[i])), spike ? HUD_BAD : HUD_FRAME, fmaxf(1.0f, fs * 0.09f));
			}
		}
		cy = gy1 + gap * 1.5f;
	}
	for (int i = 0; i < nr; i++) {
		dl->AddText(font, lfs, ImVec2(x + pad, cy + (fs - lfs) * 0.7f), HUD_LABEL, rows[i].label);
		float cx = x + pad + lw + gap * 2;
		for (int k = 0; k < rows[i].n; k++) { dl->AddText(font, fs, ImVec2(cx, cy), rows[i].seg[k].c, rows[i].seg[k].t); cx += tw(fs, rows[i].seg[k].t); }
		cy += lh;
	}
}
int overlay_draws_hud(void) { return g_ctx && g_has_window; }
static void build_marks(void) {
	ImDrawList *dl = ImGui::GetBackgroundDrawList();   /* over the game's frame (LOAD), under the bar and its menus */
	if (g_nosd) {   /* the overlay: a rounded panel at the top-left corner, each figure in its own colour (draw_hud); below the bar while that's down */
		const float y = 8 * g_ui_scale + g_bar_h * g_bar_vis;
		if (g_ms.valid) draw_hud(dl, 8 * g_ui_scale, y);
		else {   /* (no numbers yet: the text lines, as before) */
			ImFont *font = ImGui::GetFont(); float fs = ImGui::GetFontSize() * 0.9f * hud_size();
			const float x = 8 * g_ui_scale, pad = fs * 0.4f, lh = fs * 1.25f; float wmax = 0;
			for (int i = 0; i < g_nosd; i++) { ImVec2 sz = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, g_osd[i]); if (sz.x > wmax) wmax = sz.x; }
			dl->AddRectFilled(ImVec2(x, y), ImVec2(x + wmax + 2 * pad, y + g_nosd * lh + 2 * pad), IM_COL32(10, 12, 18, 185), fs * 0.4f);
			for (int i = 0; i < g_nosd; i++) dl->AddText(font, fs, ImVec2(x + pad, y + pad + i * lh), IM_COL32(235, 235, 240, 255), g_osd[i]);
		}
	}
	if (g_rear[2] > 0) dl->AddRect(ImVec2(g_rear[0], g_rear[1]), ImVec2(g_rear[0] + g_rear[2], g_rear[1] + g_rear[3]), IM_COL32(255, 170, 60, 140), 0.0f, 2.0f);   /* (rounding 0, thickness 2: ImGui 1.92.8+ argument order -- the old (0, 0, 2.0f) put 2 in `flags`, an ImGui user-error assert) */
	for (int i = 0; i < g_nmarks; i++) {
		const OverlayMark &m = g_marks[i];
		ImU32 col = m.rear ? IM_COL32(255, 170, 60, 230) : IM_COL32(80, 200, 255, 230);   /* rear orange, front blue */
		float r = m.cursor ? 14.f : 10.f;
		if (m.pressed) dl->AddCircleFilled(ImVec2(m.x, m.y), r, (col & 0x00ffffff) | IM_COL32(0, 0, 0, 120));
		dl->AddCircle(ImVec2(m.x, m.y), r, col, 0, 2.5f);
		if (m.cursor) { dl->AddLine(ImVec2(m.x - r - 4, m.y), ImVec2(m.x + r + 4, m.y), col, 1.5f); dl->AddLine(ImVec2(m.x, m.y - r - 4), ImVec2(m.x, m.y + r + 4), col, 1.5f); }
	}
}
/* the save-data dialog (apputil.c through savedlg.h): the game's save / load / delete list, a yes/no question,
 * or a card the game closes itself (Saving..., a progress bar) -- over the picture while the game waits on it,
 * the game running underneath (it polls the dialog every frame; nothing pauses). The pad: up/down (left/right
 * on a question), Cross to choose, Circle to go back; the keyboard: arrows, Enter or Space, Escape or
 * Backspace; the mouse: hover and click. window.c hands this the keys and the pad while overlay_dialog_active (the message
 * and text-input dialogs below count too)
 * (ImGui's SDL backend polls the pad itself, so its buttons arrive whatever the routing). */
static int g_sd_seq = -1, g_sd_sel; static bool g_sd_armed;
int overlay_dialog_active(void) {
	if (!g_ctx || !g_has_window) return 0;
	SaveDlgView v; const int k = savedlg_view(&v); savedlg_release();
	return k == SAVEDLG_LIST || k == SAVEDLG_YESNO || cdlg_active();
}
static const ImGuiKey K_UP[] = {ImGuiKey_UpArrow, ImGuiKey_W, ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp};
static const ImGuiKey K_DOWN[] = {ImGuiKey_DownArrow, ImGuiKey_S, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown};
static const ImGuiKey K_SIDE[] = {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_A, ImGuiKey_D, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight};
static const ImGuiKey K_OK[] = {ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Space, ImGuiKey_GamepadFaceDown};
static const ImGuiKey K_BACK[] = {ImGuiKey_Escape, ImGuiKey_Backspace, ImGuiKey_GamepadFaceRight};
template <size_t N> static bool keys_pressed(const ImGuiKey (&k)[N]) { for (ImGuiKey x : k) if (ImGui::IsKeyPressed(x, true)) return true; return false; }
template <size_t N> static bool keys_down(const ImGuiKey (&k)[N]) { for (ImGuiKey x : k) if (ImGui::IsKeyDown(x)) return true; return false; }
static void build_save_dialog(float w, float hgt) {
	SaveDlgView v; const int kind = savedlg_view(&v);
	if (kind == SAVEDLG_NONE) { savedlg_release(); g_sd_seq = -1; return; }
	if (v.seq != g_sd_seq) { g_sd_seq = v.seq; g_sd_sel = kind == SAVEDLG_LIST ? v.focus : 0; g_sd_armed = false; }
	/* a key already down as the step appeared (the press that asked the game to save) answers nothing */
	if (!g_sd_armed && !keys_down(K_OK) && !keys_down(K_BACK)) g_sd_armed = true;
	const bool ok = g_sd_armed && keys_pressed(K_OK), back = g_sd_armed && keys_pressed(K_BACK);
	int answer = 0; bool answered = false, moved = false;
	const float s = g_ui_scale;   /* (the font already carries it: ui_scale_update) */
	ImGui::SetNextWindowPos(ImVec2(w * 0.5f, hgt * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(fminf(w - 32, 520 * s), 0), ImGuiCond_Always);   /* (height 0: fitted every frame) */
	ImGui::SetNextWindowBgAlpha(0.95f);
	ImGui::Begin("##savedlg", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
	const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled), txt = ImGui::GetColorU32(ImGuiCol_Text);
	if (kind == SAVEDLG_LIST) {
		ImGui::TextUnformatted(v.title[0] ? v.title : "Saved data");
		ImGui::Separator();
		if (g_sd_armed && v.nrows) {
			if (keys_pressed(K_UP) && g_sd_sel > 0) { g_sd_sel--; moved = true; }
			if (keys_pressed(K_DOWN) && g_sd_sel < v.nrows - 1) { g_sd_sel++; moved = true; }
		}
		if (g_sd_sel >= v.nrows) g_sd_sel = v.nrows ? v.nrows - 1 : 0;
		if (!v.nrows) ImGui::TextDisabled("There is no saved data.");
		else {
			const float lh = ImGui::GetTextLineHeight(), rowh = 3 * lh + 12 * s;
			ImGui::BeginChild("rows", ImVec2(0, (rowh + ImGui::GetStyle().ItemSpacing.y) * (float)(v.nrows < 5 ? v.nrows : 5)));
			ImFont *font = ImGui::GetFont(); const float fs = ImGui::GetFontSize();
			for (int i = 0; i < v.nrows; i++) {
				const SaveDlgRow &r = v.rows[i];
				ImGui::PushID(i);
				const ImVec2 p = ImGui::GetCursorScreenPos(); const float rw = ImGui::GetContentRegionAvail().x;
				if (ImGui::Selectable("##row", i == g_sd_sel, 0, ImVec2(0, rowh))) { answer = i; answered = true; }
				if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x || ImGui::GetIO().MouseDelta.y)) g_sd_sel = i;
				if (moved && i == g_sd_sel) ImGui::SetScrollHereY(0.5f);
				ImDrawList *dl = ImGui::GetWindowDrawList();
				dl->AddText(font, fs, ImVec2(p.x + 6 * s, p.y + 4 * s), txt, r.title);
				if (r.exists) {
					const float dw = font->CalcTextSizeA(fs, FLT_MAX, 0, r.date).x;
					dl->AddText(font, fs, ImVec2(p.x + rw - dw - 6 * s, p.y + 4 * s), dim, r.date);
					if (r.sub[0]) dl->AddText(font, fs, ImVec2(p.x + 6 * s, p.y + 6 * s + lh), txt, r.sub);
					if (r.detail[0]) dl->AddText(font, fs, ImVec2(p.x + 6 * s, p.y + 8 * s + 2 * lh), dim, r.detail);
				} else dl->AddText(font, fs, ImVec2(p.x + 6 * s, p.y + 6 * s + lh), dim, "(empty)");
				ImGui::PopID();
			}
			ImGui::EndChild();
		}
		if (ok && v.nrows) { answer = g_sd_sel; answered = true; }
		ImGui::Separator();
		if (ImGui::Button("Back") || back) { answer = SAVEDLG_CANCEL; answered = true; }
		ImGui::SameLine(); ImGui::TextDisabled("  Cross / Enter: choose    Circle / Esc: back");
	} else if (kind == SAVEDLG_YESNO) {
		ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(v.msg[0] ? v.msg : "Continue?"); ImGui::PopTextWrapPos();
		ImGui::Spacing();
		if (g_sd_armed && (keys_pressed(K_SIDE) || keys_pressed(K_UP) || keys_pressed(K_DOWN))) g_sd_sel ^= 1;
		static const char *const names[2] = {"Yes", "No"};
		for (int b = 0; b < 2; b++) {
			if (b) ImGui::SameLine();
			const bool sel = g_sd_sel == b;
			if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			if (ImGui::Button(names[b], ImVec2(90 * s, 0))) { answer = b ? SAVEDLG_NO : SAVEDLG_YES; answered = true; }
			if (sel) ImGui::PopStyleColor();
			if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x || ImGui::GetIO().MouseDelta.y)) g_sd_sel = b;
		}
		if (ok) { answer = g_sd_sel ? SAVEDLG_NO : SAVEDLG_YES; answered = true; }
		if (back) { answer = SAVEDLG_CANCEL; answered = true; }
		ImGui::SameLine(); ImGui::TextDisabled("  Cross / Enter    Circle / Esc: back");
	} else {   /* SAVEDLG_WAIT: the game closes it */
		ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(v.msg[0] ? v.msg : "Please wait..."); ImGui::PopTextWrapPos();
		if (v.percent >= 0) ImGui::ProgressBar(v.percent / 100.0f, ImVec2(-1, 0));
	}
	ImGui::End();
	const int seq = v.seq;
	savedlg_release();   /* (before answering: savedlg_answer takes the same lock) */
	if (answered) savedlg_answer(seq, answer);
}
/* the message dialog (sceMsgDialog, apputil.c through commondlg.h): the game's text over the picture with its
 * buttons (a card with none, a wait or a progress bar, shows until the game closes it), drawn like the save-data
 * dialog and answered the same way: left/right or up/down to move, the console's enter button (Cross, or Circle
 * when the runtime reports that) or Enter or Space to press, the other one or Esc or Backspace for the "No" /
 * "Cancel" button when there is one; the mouse: hover and click. */
static int g_md_seq = -1, g_md_sel; static bool g_md_armed;
static ImGuiKey pad_enter(bool circle) { return circle ? ImGuiKey_GamepadFaceRight : ImGuiKey_GamepadFaceDown; }
static ImGuiKey pad_back(bool circle) { return circle ? ImGuiKey_GamepadFaceDown : ImGuiKey_GamepadFaceRight; }
static int g_cdlg_demo;   /* RECOMP_OVERLAY_DUMP_UI=msgdlg / ime: a sample of each card, for checking their layout headless */
static void build_msg_dialog(float w, float hgt) {
	MsgDlgView v; int kind;
	if (g_cdlg_demo == 1) {
		memset(&v, 0, sizeof v); v.kind = kind = 1; v.seq = 1; v.percent = -1; v.nbuttons = 2; v.back = 1;
		snprintf(v.label[0], sizeof v.label[0], "Yes"); snprintf(v.label[1], sizeof v.label[1], "No");
		snprintf(v.msg, sizeof v.msg, "The save data is corrupted and can't be loaded.\nDelete it and start a new game?");
	} else { kind = msgdlg_view(&v); msgdlg_release(); }
	if (kind == 0) { g_md_seq = -1; return; }
	if (v.seq != g_md_seq) { g_md_seq = v.seq; g_md_sel = 0; g_md_armed = false; }
	const ImGuiKey kok = pad_enter(v.enter_circle), kback = pad_back(v.enter_circle);
	/* a key already down as the dialog appeared (the press that raised it) answers nothing */
	if (!g_md_armed && !keys_down(K_OK) && !keys_down(K_BACK) && !ImGui::IsKeyDown(kok) && !ImGui::IsKeyDown(kback)) g_md_armed = true;
	const bool arm = g_md_armed && kind == 1;
	bool ok = arm && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter) || ImGui::IsKeyPressed(ImGuiKey_Space) || ImGui::IsKeyPressed(kok));
	const bool back = arm && v.back >= 0 && (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Backspace) || ImGui::IsKeyPressed(kback));
	int answer = -1;
	const float s = g_ui_scale;
	ImGui::SetNextWindowPos(ImVec2(w * 0.5f, hgt * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(fminf(w - 32, 460 * s), 0), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.95f);
	ImGui::Begin("##msgdlg", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
	ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(v.msg[0] ? v.msg : "Please wait."); ImGui::PopTextWrapPos();
	if (v.percent >= 0) { ImGui::Spacing(); ImGui::ProgressBar(v.percent / 100.0f, ImVec2(-1, 0)); }
	if (kind == 1) {
		ImGui::Spacing();
		if (g_md_armed && v.nbuttons > 1) {
			if (keys_pressed(K_SIDE) || keys_pressed(K_UP) || keys_pressed(K_DOWN)) {
				const bool prev = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_A) || ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_W) ||
				                  ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp);
				g_md_sel = (g_md_sel + (prev ? v.nbuttons - 1 : 1)) % v.nbuttons;
			}
		}
		const float bw = fminf(130 * s, (ImGui::GetContentRegionAvail().x - 8 * s * (float)(v.nbuttons - 1)) / (float)v.nbuttons);
		for (int b = 0; b < v.nbuttons; b++) {
			if (b) ImGui::SameLine();
			const bool sel = g_md_sel == b;
			if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
			ImGui::PushID(b);
			if (ImGui::Button(v.label[b], ImVec2(bw, 0))) answer = b;
			ImGui::PopID();
			if (sel) ImGui::PopStyleColor();
			if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x || ImGui::GetIO().MouseDelta.y)) g_md_sel = b;
		}
		if (ok) answer = g_md_sel;
		if (back) answer = v.back;
		ImGui::TextDisabled(v.back >= 0 ? (v.enter_circle ? "Circle / Enter: choose    Cross / Esc: back" : "Cross / Enter: choose    Circle / Esc: back")
		                                : (v.enter_circle ? "Circle / Enter: choose" : "Cross / Enter: choose"));
	}
	ImGui::End();
	if (answer >= 0) msgdlg_answer(v.seq, answer);
}

/* the text-input dialog (sceImeDialog): the game's title over a text field with OK (the game's enter label) and
 * Cancel. The keyboard types into the field (Enter presses OK on one line; Esc cancels); a controller presses
 * OK / Cancel with the enter / back button and gets SDL's text input started, which is what raises Steam's
 * on-screen keyboard in Game Mode. The game's length limit counts UTF-16 units as the console does; Basic Latin
 * takes ASCII only and Number the digits and . , + - */
static int g_ime_seq = -1; static bool g_ime_armed, g_ime_typing; static char g_ime_buf[IME_MAX_TEXT * 4 + 8];
struct ImeFilter { unsigned maxlen; int type; };
static int ime_filter(ImGuiInputTextCallbackData *d) {
	const ImeFilter *f = (const ImeFilter *)d->UserData;
	const unsigned c = (unsigned)d->EventChar;
	if (cdlg_utf16_units(d->Buf) + (c >= 0x10000 ? 2 : 1) > f->maxlen) return 1;
	if (f->type == 1 && c >= 0x80) return 1;
	if (f->type == 2 && !((c >= '0' && c <= '9') || c == '.' || c == ',' || c == '+' || c == '-')) return 1;
	return 0;
}
static void ime_text_input(bool on) {   /* (SDL's text input: the on-screen keyboards of Steam and the phones hang off it) */
	if (!g_window || g_ime_typing == on) return;
	g_ime_typing = on;
	if (on) SDL_StartTextInput(g_window); else SDL_StopTextInput(g_window);
}
static void build_ime_dialog(float w, float hgt) {
	ImeDlgView v; int kind;
	if (g_cdlg_demo == 2) {
		memset(&v, 0, sizeof v); v.kind = kind = 1; v.seq = 1; v.maxlen = 16;
		snprintf(v.title, sizeof v.title, "Enter your name"); snprintf(v.enter_label, sizeof v.enter_label, "OK"); v.text = "Nathan";
	} else kind = imedlg_view(&v);
	if (!kind) { imedlg_release(); g_ime_seq = -1; ime_text_input(false); return; }
	const bool fresh = v.seq != g_ime_seq;
	if (fresh) { g_ime_seq = v.seq; g_ime_armed = false; snprintf(g_ime_buf, sizeof g_ime_buf, "%s", v.text); }
	const ImGuiKey kok = pad_enter(v.enter_circle), kback = pad_back(v.enter_circle);
	if (!g_ime_armed && !ImGui::IsKeyDown(kok) && !ImGui::IsKeyDown(kback) && !ImGui::IsKeyDown(ImGuiKey_Enter) && !ImGui::IsKeyDown(ImGuiKey_Escape)) g_ime_armed = true;
	const bool pad_ok = g_ime_armed && ImGui::IsKeyPressed(kok, false), cancel = g_ime_armed && (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(kback, false));
	const unsigned maxlen = v.maxlen; const int type = v.type; const bool multi = v.multiline, pass = v.password;
	char title[520], label[16]; snprintf(title, sizeof title, "%s", v.title); snprintf(label, sizeof label, "%s", v.enter_label);
	if (g_cdlg_demo != 2) imedlg_release();
	ime_text_input(true);
	const float s = g_ui_scale;
	ImGui::SetNextWindowPos(ImVec2(w * 0.5f, hgt * 0.4f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(fminf(w - 32, 560 * s), 0), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.95f);
	if (fresh) ImGui::SetNextWindowFocus();
	ImGui::Begin("##imedlg", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
	if (title[0]) { ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(title); ImGui::PopTextWrapPos(); ImGui::Separator(); }
	ImeFilter f = {maxlen, type};
	ImGuiInputTextFlags fl = ImGuiInputTextFlags_CallbackCharFilter | (pass ? ImGuiInputTextFlags_Password : 0);
	ImGui::SetNextItemWidth(-1);
	if (fresh) ImGui::SetKeyboardFocusHere();
	bool enter;
	if (multi) enter = ImGui::InputTextMultiline("##ime", g_ime_buf, sizeof g_ime_buf, ImVec2(-1, 4 * ImGui::GetTextLineHeight() + 8 * s), fl, ime_filter, &f);
	else enter = ImGui::InputText("##ime", g_ime_buf, sizeof g_ime_buf, fl | ImGuiInputTextFlags_EnterReturnsTrue, ime_filter, &f);
	ImGui::TextDisabled("%u / %u", (unsigned)cdlg_utf16_units(g_ime_buf), maxlen);
	bool ok = (enter && !multi) || pad_ok, cancelled = cancel;
	if (ImGui::Button(label, ImVec2(100 * s, 0))) ok = true;
	ImGui::SameLine(); if (ImGui::Button("Cancel", ImVec2(100 * s, 0))) cancelled = true;
	ImGui::TextDisabled(v.enter_circle ? "Enter or Circle: %s    Esc or Cross: cancel" : "Enter or Cross: %s    Esc or Circle: cancel", label);
	ImGui::End();
	if (ok) imedlg_answer(g_ime_seq, 1, g_ime_buf);
	else if (cancelled) imedlg_answer(g_ime_seq, 0, "");
}
/* everything the closed state shows, and the bar's state machine (see the file's header comment) */
static void build_closed(void) {
	ImGuiIO &io = ImGui::GetIO();
	const float w = io.DisplaySize.x, hgt = io.DisplaySize.y, dt = io.DeltaTime;
	const double t = ImGui::GetTime();
	g_bar_h = 0;
	const bool popup_open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
	if (g_dismiss_req) {   /* Escape: the menus close, the bar leaves, and the pointer sitting in the top zone doesn't bring it straight back */
		g_dismiss_req = false;
		if (popup_open) ImGui::ClosePopupsExceptModals();
		g_bar_want = false; g_bar_pin_until = -1e9; g_bar_active_t = -1e9; g_hot_since = -1; g_hot_block = true;
	}
	if (g_has_window) {
		if (!g_toast_checked) {   /* the hint, once per game, on this overlay's first windowed frame */
			g_toast_checked = true;
			if (!settings_has("menu_hint_shown")) {
				g_toast_until = t + TOAST_S;
				overlay_toast_titled("Menu", "Move the mouse to the top or press Guide", TOAST_S);
				settings_set_int("menu_hint_shown", 1);
				settings_save();
			}
		}
		const ImVec2 m = io.MousePos;
		const bool inside = ImGui::IsMousePosValid(&m) && m.x >= 0 && m.x < w && m.y >= 0 && m.y < hgt;   /* (focused but outside the window, e.g. on the title bar: the backend reports a position there too) */
		const float bar_h = ImGui::GetFrameHeight();
		const bool in_hot = inside && m.y <= HOT_PX;
		if (!in_hot) { g_hot_since = -1; g_hot_block = false; }
		else if (g_hot_since < 0) g_hot_since = t;
		if (in_hot && !g_hot_block && t - g_hot_since >= HOT_DWELL_S) { g_bar_want = true; g_bar_active_t = t; }
		const bool over_bar = inside && g_bar_vis > 0 && m.y <= bar_h * g_bar_vis + 2;
		if (over_bar || popup_open || io.WantCaptureMouse || t < g_bar_pin_until) g_bar_active_t = t;
		if (g_bar_want && t - g_bar_active_t > HIDE_S) g_bar_want = false;
		/* the pull tab: with the pointer near the top while the bar is away, and with the hint */
		const bool near_top = inside && m.y < TAB_NEAR_PX;
		const float tab_target = (near_top || t < g_toast_until) && g_bar_vis <= 0.01f ? 1.0f : 0.0f;
		g_tab_a += (tab_target - g_tab_a) * (dt > 0.1f ? 1.0f : dt * 8.0f);
		if ((tab_target == 0.0f && g_tab_a < 0.02f) || g_bar_vis > 0.01f) g_tab_a = 0;   /* (gone at once as the bar arrives: the two never overlap) */
		/* the OS cursor: hidden after a few seconds still over the picture, back the moment it moves */
		const bool moved = m.x != g_last_mouse.x || m.y != g_last_mouse.y; g_last_mouse = m;
		if (moved || ImGui::IsAnyMouseDown()) g_idle_since = t;
		if (g_bar_vis <= 0 && !popup_open && !io.WantCaptureMouse && !g_paused && t - g_idle_since > CURSOR_HIDE_S) ImGui::SetMouseCursor(ImGuiMouseCursor_None);
		if (g_touch_cursor && g_bar_vis <= 0 && !popup_open && !io.WantCaptureMouse) ImGui::SetMouseCursor(ImGuiMouseCursor_None);   /* (the touch mark stands in for it) */
	} else {   /* headless (the dump): no pointer; RECOMP_OVERLAY_DUMP_UI says what to show */
		if (g_force_bar) { g_bar_vis = 1; g_bar_want = true; }
		if (g_force_toast) { g_toast_until = t + TOAST_S; g_tab_a = 1; g_force_toast = false; overlay_toast_titled("Menu", "Move the mouse to the top or press Guide", TOAST_S); overlay_toast_titled("Balance", "[A] [D] tilt left / right", TOAST_S); }
	}
	{	/* the slide, at a fixed rate either way */
		const float target = g_bar_want ? 1.0f : 0.0f, step = dt > 0.1f ? 1.0f : dt / SLIDE_S;
		g_bar_vis += target > g_bar_vis ? fminf(step, target - g_bar_vis) : -fminf(step, g_bar_vis - target);
	}
	if (g_has_window) {   /* the shader prep (gfx_gpu.c): the card when it asks, the corner line while skipped, a toast when done */
		int done, total; double eta; const int ps = gfx_gpu_shader_prep(&done, &total, &eta);
		if (g_layout_ask && !g_layout_card && !g_open) { g_layout_card = true; g_open = true; apply_pause(); }   /* (the game waits for it: before the prep card) */
		else if (ps == 1 && !g_open && !g_layout_card) { g_prep_card = true; g_open = true; apply_pause(); }
		else if (ps == 2 && total > 0) build_prep_corner(w, hgt, done, total);
		else if (ps == 3) overlay_toast_titled("Shaders ready", "Built for this computer: no more pauses to build them.", 4.0);
	}
	if (g_bar_vis > 0) build_bar(w);
	if (g_tab_a > 0) build_tab(w, t);
	build_marks();
	if (g_has_window) { build_save_dialog(w, hgt); build_msg_dialog(w, hgt); build_ime_dialog(w, hgt); }
	if (g_paused) build_pause_banner(w, hgt);
	toasts_take(t);
	if (g_ntoasts) build_toasts(w, hgt, t);
}

/* shared by overlay_frame, overlay_marks and overlay_render_forced: builds one ImGui frame and renders
 * it into `target` with LOAD (never CLEAR -- the game's own frame, or the dump path's copy of it, is
 * already there and must show through everywhere the overlay doesn't draw). `have_window` picks
 * whether the SDL3 platform backend supplies DisplaySize/DeltaTime/mouse (interactive) or this
 * function sets them itself from the caller's w/h/dt_s (headless: see this file's own header
 * comment on the render paths). A frame that drew nothing (the bar away, no HUD) costs no render pass. */
static void render_frame(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target, uint32_t w, uint32_t h, double dt_s, bool have_window, void (*build)(void) = build_ui) {
	if (!g_ctx || !w || !h) return;
	ImGui::SetCurrentContext(g_ctx);
	ImGuiIO &io = ImGui::GetIO();
	/* keyboard and gamepad navigation only while the full menu is up: the bar is pointer-only, and while
	 * it's closed a game's keys and pad are the game's (window.c forwards only mouse events then) */
	io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
	if (g_open && hk_edit < 0 && !hk_block) io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
	else if (have_window && cdlg_active()) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   /* (the message and text-input dialogs read the pad's buttons through ImGui) */
	if (have_window) ui_scale_update(g_window);
	ImGui_ImplSDLGPU3_NewFrame();
	if (have_window) {
		ImGui_ImplSDL3_NewFrame();
	} else {
		io.DisplaySize = ImVec2((float)w, (float)h);
		io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
		io.DeltaTime = dt_s > 0 ? (float)dt_s : 1.0f / 60.0f;
	}
	ImGui::NewFrame();
	g_mouse_captured = io.WantCaptureMouse;   /* (computed by NewFrame from where the pointer was: the bar, a menu, the tab) */
	build();
	ImGui::Render();
	ImDrawData *dd = ImGui::GetDrawData();
	if (g_skip_draw || dd->DisplaySize.x <= 0 || dd->DisplaySize.y <= 0 || dd->TotalVtxCount == 0) return;
	/* RECOMP_OVERLAY_DEBUG=1: what ImGui handed the backend this frame -- per draw command, the vertices it
	 * indexes: their position box, how many are not finite, the first one's colour (a verification aid
	 * for the headless dump, where the picture can't be watched being drawn) */
	static int dbg = -1; if (dbg < 0) dbg = std::getenv("RECOMP_OVERLAY_DEBUG") != nullptr;
	if (dbg) {
		std::fprintf(stderr, "    overlay frame: %d lists, %d vtx, %d idx\n", dd->CmdListsCount, dd->TotalVtxCount, dd->TotalIdxCount);
		for (int l = 0; l < dd->CmdListsCount; l++) {
			const ImDrawList *dl = dd->CmdLists[l];
			for (int c = 0; c < dl->CmdBuffer.Size; c++) {
				const ImDrawCmd &pc = dl->CmdBuffer[c];
				if (!pc.ElemCount) continue;
				float x0 = FLT_MAX, y0 = FLT_MAX, x1 = -FLT_MAX, y1 = -FLT_MAX; int bad = 0;
				for (unsigned i = 0; i < pc.ElemCount; i++) {
					const ImDrawVert &v = dl->VtxBuffer[dl->IdxBuffer[pc.IdxOffset + i] + pc.VtxOffset];
					if (!std::isfinite(v.pos.x) || !std::isfinite(v.pos.y) || !std::isfinite(v.uv.x) || !std::isfinite(v.uv.y)) { bad++; continue; }
					x0 = fminf(x0, v.pos.x); y0 = fminf(y0, v.pos.y); x1 = fmaxf(x1, v.pos.x); y1 = fmaxf(y1, v.pos.y);
				}
				const ImDrawVert &v0 = dl->VtxBuffer[dl->IdxBuffer[pc.IdxOffset] + pc.VtxOffset];
				std::fprintf(stderr, "      list %d '%s' cmd %d: %u idx (vtx off %u, idx off %u) clip (%.0f,%.0f)-(%.0f,%.0f) pos box (%.1f,%.1f)-(%.1f,%.1f) nonfinite %d first col %08x uv (%.4f,%.4f) texdata %p (status %d, %dx%d)\n",
					l, dl->_OwnerName ? dl->_OwnerName : "?", c, pc.ElemCount, pc.VtxOffset, pc.IdxOffset, pc.ClipRect.x, pc.ClipRect.y, pc.ClipRect.z, pc.ClipRect.w, x0, y0, x1, y1, bad, v0.col, v0.uv.x, v0.uv.y,
					(void *)pc.TexRef._TexData, pc.TexRef._TexData ? (int)pc.TexRef._TexData->Status : -1, pc.TexRef._TexData ? pc.TexRef._TexData->Width : 0, pc.TexRef._TexData ? pc.TexRef._TexData->Height : 0);
			}
		}
	}
	/* mandatory before the render pass below: uploads the vertex/index buffers. It also acquires and
	 * submits a command buffer of its own whenever ImGui has a texture to create or update (the font
	 * atlas: the first frame, and any frame a new glyph is rasterised), with SDL's plain
	 * SDL_SubmitGPUCommandBuffer -- the backend is third_party code built without gpulock.h's renames
	 * -- so the whole call runs under the host's submit lock, as every submit must (gpulock.h) */
	gpu_lock(); ImGui_ImplSDLGPU3_PrepareDrawData(dd, cmd); gpu_unlock();
	SDL_GPUColorTargetInfo ti = {};
	ti.texture = target; ti.load_op = SDL_GPU_LOADOP_LOAD; ti.store_op = SDL_GPU_STOREOP_STORE; ti.cycle = false;
	SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cmd, &ti, 1, nullptr);
	ImGui_ImplSDLGPU3_RenderDrawData(dd, cmd, rp);
	SDL_EndGPURenderPass(rp);
}
/* ---- controller labels */
enum { FAM_PS, FAM_XBOX, FAM_SWITCH };
/* a Steam Deck (its firmware names the board: Jupiter, the LCD model; Galileo, the OLED one). Its controls reach a game as an
 * Xbox pad through Steam, with A / B / X / Y, but its shoulder buttons are labelled L1 / R1 and L2 / R2 */
static bool steam_deck(void) {
	static int v = -1;
	if (v < 0) {
		v = 0;
#ifdef __linux__
		char vendor[64] = {0}, product[64] = {0};
		if (FILE *f = fopen("/sys/class/dmi/id/board_vendor", "r")) { if (!fgets(vendor, sizeof vendor, f)) vendor[0] = 0; fclose(f); }
		if (FILE *f = fopen("/sys/class/dmi/id/product_name", "r")) { if (!fgets(product, sizeof product, f)) product[0] = 0; fclose(f); }
		v = !strncmp(vendor, "Valve", 5) && (!strncmp(product, "Jupiter", 7) || !strncmp(product, "Galileo", 7));
#endif
	}
	return v != 0;
}
static int pad_names(const char **l, const char **r) {
	*l = "L1"; *r = "R1";
	int family = FAM_PS, n = 0;
	SDL_JoystickID *ids = SDL_GetGamepads(&n);
	if (ids && n > 0) {
		const SDL_GamepadType t = SDL_GetGamepadTypeForID(ids[0]);
		if (t == SDL_GAMEPAD_TYPE_XBOX360 || t == SDL_GAMEPAD_TYPE_XBOXONE) {
			family = FAM_XBOX;
			if (!steam_deck()) { *l = "LB"; *r = "RB"; }
		} else if (t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO || t == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR) {
			family = FAM_SWITCH;
			*l = "L"; *r = "R";
		}
	}
	SDL_free(ids);
	return family;
}
static void shoulder_names(const char **bumpers, const char **triggers) {   /* the shoulder pairs by the same names: "L1 / R1", "LB / RB", "L / R" */
	const char *l, *r; const int fam = pad_names(&l, &r);
	*bumpers = fam == FAM_SWITCH ? "L / R" : !strcmp(l, "LB") ? "LB / RB" : "L1 / R1";
	*triggers = fam == FAM_SWITCH ? "ZL / ZR" : !strcmp(l, "LB") ? "LT / RT" : "L2 / R2";
}
/* a controller input (padbind.h's id) by this pad's own name: Xbox A / B / X / Y and LB / RB / LT / RT, a Switch's B / A / Y / X
 * and L / R / ZL / ZR, a Steam Deck's Xbox faces with its L1 / R1 and L2 / R2; the PlayStation names otherwise */
static const char *pad_input_label(int in) {
	const char *l, *r; const int fam = pad_names(&l, &r);
	const bool lb = !std::strcmp(l, "LB");
	static const char *const ps[4] = {"Cross", "Circle", "Square", "Triangle"}, *const xb[4] = {"A", "B", "X", "Y"}, *const sw[4] = {"B", "A", "Y", "X"};
	const char *const *face = fam == FAM_XBOX ? xb : fam == FAM_SWITCH ? sw : ps;
	switch (in) {
	case 0: case 1: case 2: case 3: return face[in];
	case 4: return fam == FAM_XBOX ? "View" : fam == FAM_SWITCH ? "Minus" : "Share / Create";
	case 6: return fam == FAM_XBOX ? "Menu" : fam == FAM_SWITCH ? "Plus" : "Options";
	case 7: return "L3"; case 8: return "R3";
	case 9: return l; case 10: return r;
	case 11: return "D-pad up"; case 12: return "D-pad down"; case 13: return "D-pad left"; case 14: return "D-pad right";
	case 15: return "Extra button"; case 20: return "Touchpad click";
	case PBI_LTRIG: return fam == FAM_SWITCH ? "ZL" : lb ? "LT" : "L2";
	case PBI_RTRIG: return fam == FAM_SWITCH ? "ZR" : lb ? "RT" : "R2";
	default: return "none";
	}
}
/* ---- the shader prep card and its corner line (this file's header) */
static void fmt_count(char *out, size_t n, int v) {   /* 5837 -> "5,837" */
	char d[16]; snprintf(d, sizeof d, "%d", v); const int len = (int)strlen(d); size_t o = 0;
	for (int i = 0; i < len && o + 1 < n; i++) { if (i && (len - i) % 3 == 0 && o + 1 < n) out[o++] = ','; out[o++] = d[i]; }
	out[o] = 0;
}
static void build_prep_corner(float w, float hgt, int done, int total) {
	char line[64]; snprintf(line, sizeof line, "Building shaders %d%%", total ? (int)(100.0 * done / total) : 0);
	ImFont *font = ImGui::GetFont(); const float fs = ImGui::GetFontSize(), pad = fs * 0.5f;
	const ImVec2 sz = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, line);
	const ImVec2 p0(w - sz.x - 3 * pad, hgt - sz.y - 3 * pad), p1(w - pad, hgt - pad);
	ImDrawList *dl = ImGui::GetBackgroundDrawList();   /* (under the bar and its menus, like the HUD) */
	dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 150), fs * 0.3f);
	dl->AddText(font, fs, ImVec2(p0.x + pad, p0.y + pad * 0.6f), IM_COL32(220, 220, 228, 255), line);
	const float bx0 = p0.x + pad, bx1 = p1.x - pad, by = p1.y - pad * 0.7f;
	dl->AddLine(ImVec2(bx0, by), ImVec2(bx1, by), IM_COL32(255, 255, 255, 50), 2.0f);
	if (total) dl->AddLine(ImVec2(bx0, by), ImVec2(bx0 + (bx1 - bx0) * done / total, by), ui::u32(ui::accent, 1.0f), 2.0f);
}
static void build_prep(void) {
	int done, total; double eta; int ps = 1;
	if (g_prep_demo[0] >= 0) { done = g_prep_demo[0]; total = g_prep_demo[1]; eta = g_prep_demo[2]; }
	else ps = gfx_gpu_shader_prep(&done, &total, &eta);
	if (ps != 1) {   /* the builds are done (or the card was never meant): back to the game */
		g_prep_card = false; g_open = false; g_paused = false; apply_pause();
		if (ps == 3) overlay_toast_titled("Shaders ready", "Built for this computer: no more pauses to build them.", 4.0);
		return;
	}
	const ImGuiViewport *vp = ImGui::GetMainViewport(); const float em = ImGui::GetFontSize();
	ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), ui::u32(ui::bg, 0.78f));   /* (the paused game, dimmed behind it) */
	const float cw = fminf(vp->Size.x - 2 * em, 30 * em);
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(cw, 0), ImVec2(cw, vp->Size.y - 2 * em));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.4f, em * 1.2f));
	ImGui::Begin("##prepcard", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::heading("Preparing shaders", em * 1.35f);
	const char *game = std::getenv("RECOMP_GAME_NAME"); char body[256];
	snprintf(body, sizeof body, "Building %s's shaders for this computer, so it plays without pauses. This happens once: later starts are quick.", game && *game ? game : "the game");
	ImGui::TextWrapped("%s", body);
	ImGui::Dummy(ImVec2(0, em * 0.3f));
	char a[16], b[16], over[48]; fmt_count(a, sizeof a, done); fmt_count(b, sizeof b, total); snprintf(over, sizeof over, "%s of %s", a, b);
	ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ui::accent);
	ImGui::ProgressBar(total ? (float)done / (float)total : 0.0f, ImVec2(-1, em * 1.4f), over);
	ImGui::PopStyleColor();
	char left[64];
	if (eta < 0) snprintf(left, sizeof left, "Working out the time left");
	else if (eta < 60) snprintf(left, sizeof left, "Less than a minute left");
	else snprintf(left, sizeof left, "About %d minute%s left", (int)ceil(eta / 60), eta > 60 ? "s" : "");
	ui::muted_wrapped(left);
	ImGui::Dummy(ImVec2(0, em * 0.4f));
	if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
	if (ImGui::Button("Skip")) overlay_close();   /* (closing is Skip: overlay_close) */
	ImGui::Dummy(ImVec2(0, em * 0.2f));
	ui::muted_wrapped("Skipping starts the game now. You may see short pauses until the shaders are built: they keep building while you play.");
	ImGui::End();
	ImGui::PopStyleVar();
}
/* ---- the layout card (overlay_layout_ask): Killzone 1.12 decides at boot whether it plays as a PS TV (every touch action on
 * buttons and sticks, a controller only) or a handheld (touch, with keyboard, mouse or a controller's touch cursor), and
 * keeps it. Touch is the default; the PS TV layout is the player's choice, offered before the title */
static void layout_choose(int v) {
	if (g_layout_remember) { settings_set_int("controller_layout", v); settings_save(); }
	g_layout_card = false; g_layout_ask = 0; g_layout_answer = v;
	g_open = false; g_paused = false; apply_pause();
}
static void build_layout(void) {
	const ImGuiViewport *vp = ImGui::GetMainViewport(); const float em = ImGui::GetFontSize();
	ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), ui::u32(ui::bg, 0.85f));
	const float cw = fminf(vp->Size.x - 2 * em, 34 * em);
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(cw, 0), ImVec2(cw, vp->Size.y - 2 * em));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.4f, em * 1.2f));
	ImGui::Begin("##layoutcard", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::heading("Controller layout", em * 1.35f);
	const char *game = std::getenv("RECOMP_GAME_NAME"); char body[320];
	snprintf(body, sizeof body, "A controller is connected. %s can also play with its own PS TV layout, which puts every touch action on buttons and sticks. It keeps the layout it starts with until you quit.", game && *game ? game : "This game");
	ImGui::TextWrapped("%s", body);
	ImGui::Dummy(ImVec2(0, em * 0.4f));
	const float bw = (ImGui::GetContentRegionAvail().x - em * 0.6f) * 0.5f;
	int chosen = 0;
	ImGui::BeginGroup();
	if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
	if (ui::primary_button("Standard##lc", ImVec2(bw, em * 2.4f))) chosen = 1;
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + bw); ui::muted_wrapped("The game as on a handheld. Keyboard, mouse and controller (its touch cursor) all work."); ImGui::PopTextWrapPos();
	ImGui::EndGroup();
	ImGui::SameLine(0, em * 0.6f);
	ImGui::BeginGroup();
	if (ImGui::Button("PS TV##lc", ImVec2(bw, em * 2.4f))) chosen = 2;
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + bw); ui::muted_wrapped("Controller only: every action on buttons and sticks. Keyboard and mouse don't play the game in it."); ImGui::PopTextWrapPos();
	ImGui::EndGroup();
	ImGui::Dummy(ImVec2(0, em * 0.4f));
	ImGui::Checkbox("Remember my choice##lc", &g_layout_remember);
	ui::muted_wrapped("Change it later in the menu: Game > Controller layout.");
	ImGui::End();
	ImGui::PopStyleVar();
	if (chosen) layout_choose(chosen);
}
extern "C" int overlay_layout_ask(void) {   /* (the game's thread) */
	if (!g_ctx || !g_has_window) return 1;
	g_layout_answer = 0; g_layout_ask = 1;
	int a; while (!(a = g_layout_answer.load())) { struct timespec ts = {0, 10000000}; nanosleep(&ts, nullptr); }
	return a;
}
/* ---- the quit card (this file's header) */
static void build_quit(void) {
	const ImGuiViewport *vp = ImGui::GetMainViewport(); const float em = ImGui::GetFontSize();
	ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), ui::u32(ui::bg, 0.55f));
	const char *game = std::getenv("RECOMP_GAME_NAME"); char title[160];
	snprintf(title, sizeof title, tr("Quit %s?"), game && *game ? game : tr("the game"));
	ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSizeConstraints(ImVec2(fminf(vp->Size.x - 2 * em, 24 * em), 0), ImVec2(fminf(vp->Size.x - 2 * em, 24 * em), vp->Size.y));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.4f, em * 1.2f));
	ImGui::Begin("##quitcard", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
	ui::heading(title, em * 1.35f);
	ui::muted_wrapped(tr("Progress since your last save will be lost."));
	ImGui::Dummy(ImVec2(0, em * 0.3f));
	if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
	if (ui::primary_button(menu_id("Keep playing").c_str())) overlay_close();
	ImGui::SameLine();
	ImGui::PushStyleColor(ImGuiCol_Text, ui::error);
	if (ImGui::Button(quit_label())) g_want_quit = true;
	ImGui::PopStyleColor();
	ImGui::End();
	ImGui::PopStyleVar();
}
void overlay_frame(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target, uint32_t w, uint32_t h, double dt_s) {
	if (!overlay_is_open()) return;
	render_frame(cmd, target, w, h, dt_s, g_has_window, g_quit_card ? build_quit : g_layout_card ? build_layout : g_prep_card ? build_prep : build_ui);
}
void overlay_marks(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *target, uint32_t w, uint32_t h, double dt_s, const OverlayMark *marks, int n, const float rear_rect[4]) {
	if (overlay_is_open()) return;   /* the menu has its own fps line (page_performance) */
	g_nosd = metrics_osd_lines(g_osd, 7);
	if (g_nosd) metrics_osd_stats(&g_ms); else g_ms.valid = 0;
	/* headless (the dump's HUD check): only with something to show. Windowed: every present -- the bar's
	 * hover and timers, the cursor and the capture flag live in this frame (a frame that draws nothing is
	 * a few microseconds of CPU and no render pass: render_frame) */
	if (!g_has_window && !n && !g_nosd && !(rear_rect && rear_rect[2] > 0)) return;
	g_marks = marks; g_nmarks = n;
	for (int i = 0; i < 4; i++) g_rear[i] = rear_rect ? rear_rect[i] : 0;
	render_frame(cmd, target, w, h, dt_s, g_has_window, build_closed);
}
/* RECOMP_OVERLAY_DUMP (window.c): deliberately bypasses overlay_is_open() -- this must never be the
 * thing that makes the rest of the host think the menu is open (display.c's pause gate, window.c's
 * input routing and audio mute all key off that flag, not off anything here). `ui` (overlay.h): NULL
 * or "menu" the full menu; "bar" the menu bar down; "Game"/"View"/"Controls"/"Help" the bar with that
 * menu open; "toast" the first-launch hint and the pull tab. */
/* one headless frame of `build`, on a command buffer of its own when drawn (the SDLGPU3 backend keeps one
 * vertex/index buffer set and one texture-upload path per frame: one drawn frame per command buffer, as
 * the interactive present loop does, keeps a later frame's uploads out of an earlier frame's draws) */
static void forced_frame(SDL_GPUDevice *device, SDL_GPUTexture *target, uint32_t w, uint32_t h, bool draw, void (*build)(void)) {
	g_skip_draw = !draw;
	SDL_GPUCommandBuffer *cmd = draw ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
	if (draw && !cmd) { g_skip_draw = false; return; }
	render_frame(cmd, target, w, h, 0, false, build);
	if (cmd) SDL_SubmitGPUCommandBuffer(cmd);
	g_skip_draw = false;
}
void overlay_render_forced(SDL_GPUDevice *device, SDL_GPUTexture *target, uint32_t w, uint32_t h, const char *ui) {
	if (!g_ctx || !device) return;
	g_nmarks = 0; g_rear[2] = 0; g_nosd = 0;
	if (!ui || !*ui || !strncmp(ui, "menu", 4)) {
		/* "menu:<tab>" opens the full menu on that page (the tab bar applies a selection on its next layout) */
		if (ui && ui[4] == ':') for (int i = 0; i < TAB_N; i++) if (!strcmp(ui + 5, g_tab_names[i])) g_select_tab = i;
		/* three frames, the last one drawn: a window ImGui has never seen before (every window here, this
		 * context's first and only frame otherwise) renders nothing on its own first Begin/End -- auto-fit
		 * sizing and the font atlas's GPU texture both need one full frame to settle before anything is
		 * visible -- and a tab selection takes one more. The interactive path (overlay_frame) never needs
		 * this: it runs every loop iteration while the menu is open, so the same one-frame blank
		 * self-corrects at ~60 Hz, imperceptibly, on its own. */
		for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, build_ui);
		return;
	}
	if (!strcmp(ui, "quit")) { for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, build_quit); return; }   /* (the quit card) */
	if (!strcmp(ui, "msgdlg") || !strcmp(ui, "ime")) {   /* (a sample message dialog / text-input dialog) */
		g_cdlg_demo = ui[0] == 'm' ? 1 : 2;
		for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, g_cdlg_demo == 1 ? +[] { ImVec2 d = ImGui::GetIO().DisplaySize; build_msg_dialog(d.x, d.y); } : +[] { ImVec2 d = ImGui::GetIO().DisplaySize; build_ime_dialog(d.x, d.y); });
		g_cdlg_demo = 0; return;
	}
	if (!strcmp(ui, "layout")) { for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, build_layout); return; }   /* (the layout card: RECOMP_GAME_NAME names the game) */
	if (!strcmp(ui, "prep")) { g_prep_demo[0] = 1240; g_prep_demo[1] = 5837; g_prep_demo[2] = 372; for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, build_prep); g_prep_demo[0] = -1; return; }   /* (the shader prep card, example numbers) */
	if (!strcmp(ui, "toast")) g_force_toast = true;
	else { g_force_bar = true; if (strcmp(ui, "bar")) g_force_menu = ui; }
	g_nosd = metrics_osd_lines(g_osd, 7); if (g_nosd) metrics_osd_stats(&g_ms); else g_ms.valid = 0;   /* the HUD too (RECOMP_OSD), in the same frame as the bar so it layers as it does live: under it */
	/* three frames: the bar's first, its menu popup's auto-fit on the second, and only the settled third
	 * drawn (the texture is LOADed into, so drawing all three would stack the bar's translucency) */
	for (int i = 0; i < 3; i++) forced_frame(device, target, w, h, i == 2, build_closed);
	g_nosd = 0;
	/* then put the closed state back the way a run finds it, inside one more (undrawn) frame so an open
	 * menu popup is closed through ImGui itself, not left in its popup stack */
	g_force_bar = false; g_force_menu = nullptr; g_bar_vis = 0; g_bar_want = false; g_toast_until = -1e9; g_tab_a = 0; g_dismiss_req = true;
	forced_frame(device, target, w, h, false, build_closed);
}
