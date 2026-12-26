// openTerm2's core, for the programs in ui/ that give it a window. The core has the terminals, tabs, panes and drawing,
// and the host has the real window, its menus, the clipboard and the event loop.
//
// Call everything from one thread. Sizes and places are in points, and pictures in pixels.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ot;

// What the core asks of the host. It asks at the end of a call, so the host may call the core from here.
enum ot_request {
	OT_WATCH,       // a: a descriptor. b: whether to call ot_ready when it can be read, or to stop.
	OT_TIMER,       // a: milliseconds until ot_tick, once, instead of an earlier one. -1 is never.
	OT_REDRAW,      // The window has something new, so call ot_draw soon, at most once for each frame.
	OT_OPEN,        // A new window: a and b are its width and height.
	OT_CLOSE,       // The window is gone. When it was the last one, the app ends.
	OT_TITLE,       // text: the window's title.
	OT_MENUS,       // ot_menus has something new.
	OT_COPY,        // text: to the clipboard, or if a is 1, to the primary selection.
	OT_PASTE,       // Call ot_paste with the clipboard's text, or if a is 1, that of the primary selection.
	OT_POINTER,     // a: an ot_pointer.
	OT_URL,         // text: something to open with the desktop's app for it.
	OT_FULL_SCREEN, // Go in or out of full screen.
	OT_BELL,
	OT_BUS,         // text: our name on the session bus, a newline, and the path of a com.canonical.dbusmenu.
	OT_TABS,        // ot_tabs or ot_frame has something new. Only after ot_own_controls, like the next one.
	OT_ASK,         // text: what is still running in something that the user closes. Tell ot_answer.
	OT_CONTEXT,     // Show the menu of ot_context at a, b.
	OT_SHOW_SETTINGS, // Show the settings window, with what ot_settings describes, or bring it to the front.
	OT_SETTINGS,    // ot_settings has something new, or ot_setting has.
	OT_PANEL,       // a: a panel that is new or has something new. The window is the one that it belongs to, or 0. Only after
	                // ot_own_panels, like the next one.
	OT_PANEL_GONE,  // a: a panel.
	OT_RAISE,       // Bring the window to the front.
	OT_RESIZE,      // a, b: the width and height that the window's picture should have.
	OT_STYLE,       // text: hidden, maximized, minimized, bare, centered, bottom_wide and so on. a: whether to turn it on.
	OT_ATTENTION,   // a: whether to draw the user's eye to the window.
	OT_FILE,        // Ask for a file, and call ot_file. text: < to read, > to write, / for a folder, * to read several. Then a
	                // name, or for reading a label, | and a pattern.
	OT_COPY_STYLED, // text: plain text of a bytes, and then the same as HTML.
	OT_PRINT,       // text: HTML to print on paper.
	OT_WEB,         // A web page in a session, only after ot_own_web. a: the session. text: what to do: open or open private,
	                // go ADDRESS, place X Y WIDTH HEIGHT in points, hide, close, back, forward, reload, zoom + - or 0, copy, paste,
	                // select, print, location, toolbar yes or no, find TEXT, find-next, find-before, script NUMBER JAVASCRIPT, or for all pages
	                // block RULES, in the JSON of WebKit's content filters.
	OT_POINTER_NAME, // text: the pointer over the window, by its name in CSS.
	OT_AWAKE,       // a: whether the system has to stay awake.
	OT_QUIT,
	OT_HIDE,        // a: whether to hide all windows, or show them again.
	OT_SOUND,       // text: a file to play.
	OT_TOKEN,       // text: what the desktop wants to see for the next OT_RAISE, as xdg-activation has it.
	OT_DRAG,        // The pointer moves the window from here on, or if a isn't 0, resizes it: 1 is its top, 2 its bottom, 4 its
	                // left and 8 its right. Only after ot_own_frame.
	OT_GROUND,      // a: 0 if nothing behind the window can be seen, as at first. 1 if it can, so nothing may be drawn under
	                // the window's picture. 2 if it can, and has to be blurred.
};

enum ot_pointer { OT_ARROW, OT_TEXT, OT_HAND, OT_ACROSS, OT_DOWNWARD };

// Bits for held keys. They are X11's.
enum { OT_SHIFT = 1, OT_CONTROL = 4, OT_ALT = 8, OT_LOGO = 64 };

typedef void (*ot_host)(void *data, int request, uint64_t window, int64_t a, int64_t b, const char *text, size_t length);

// With mac_keys, shortcuts use the logo key as ⌘. Those with Control and Shift always work.
struct ot *ot_start(ot_host host, void *data, int count, char *const *arguments, bool mac_keys);
void ot_open(struct ot *ot);
// Connects to the session bus, for notifications, and for a global menu if the host uses OT_BUS.
void ot_connect(struct ot *ot);
// How the desktop looks. Colours are 0xAARRGGBB, or 0 to leave them, and font is a family's name or empty.
void ot_look(struct ot *ot, bool dark, uint32_t accent, uint32_t window, uint32_t text, const char *font);
// The desktop's font for terminals, and its size in points. What the settings say comes first.
void ot_font(struct ot *ot, const char *family, double size);

// The host shows the tabs and asks the questions, with controls of its own. Call it before ot_open.
void ot_own_controls(struct ot *ot);
// A line for each tab and each name of a group, in their order, with tabs between the fields. Free it with ot_free.
//   tab, its number, whether it is in front, whether it has something new, title, subtitle, colour, colour of its dot,
//   progress (0 to 100, or 101 if nobody knows), colour of its group, flags (pinned bell ended), shortcut, icon
//   group, its number, 0, 0, name, nothing, colour, nothing, how many tabs it hides
char *ot_tabs(struct ot *ot, uint64_t window);
void ot_show_tab(struct ot *ot, uint64_t tab);
void ot_close_tab(struct ot *ot, uint64_t tab);
// Moves a tab in its window or to another one. A window whose last tab goes closes.
void ot_place_tab(struct ot *ot, uint64_t tab, uint64_t window, int at);
// Opens a window without tabs, for ot_place_tab to fill at once.
uint64_t ot_open_empty(struct ot *ot);
void ot_answer(struct ot *ot, uint64_t window, bool closes);

// The host can leave out its title bars, so that the core can draw their buttons beside the tabs. Call it before ot_open, or
// when they change. buttons has their names as GNOME spells them, like "menu:minimize,maximize,close", where menu is for a
// host without a menu bar then. With edges, the core also sees to resizing.
void ot_own_frame(struct ot *ot, const char *buttons, bool edges);
// How a window's title bar has to be, with tabs between: regular, compact (it is also the bar with the tabs) or minimal (and
// has the colours of the terminal), those two colours, and a name to show beside the tabs. The last three may be empty. Free
// it with ot_free.
char *ot_frame(struct ot *ot, uint64_t window);

// Whether the desktop can blur what is behind a window. The settings only offer it then.
void ot_can_blur(struct ot *ot, bool can);

// The host can show web pages. Call it before ot_open.
void ot_own_web(struct ot *ot);
// What a page has to say: missing (there is no browser after all), address, title, focus, typed (as an address by the user),
// tab, beside or below (an address to open there), and result (NUMBER JSON, or NUMBER !WHY if the script failed).
void ot_web(struct ot *ot, uint64_t session, const char *name, const char *value);
// A key that was pressed in a page. Returns whether it was a shortcut of ours.
bool ot_web_key(struct ot *ot, uint64_t session, uint32_t sym, uint32_t held);

// The host shows panels with widgets of its own. Call it before ot_open.
void ot_own_panels(struct ot *ot);
// For a host without widgets: the core draws panels over its windows and in windows of their own, and menus too.
void ot_draw_panels(struct ot *ot);
// A panel. Its first line has, with tabs between them: panel, its kind, its window, its place (x,y,width,height in points),
// its title and its flags. The other lines are like those of ot_settings. Free it with ot_free. The kinds are window, sheet
// (over a window until it is done), side (beside the terminal) and over (over it, at its place). A height of 0 is what the
// panel needs. The flags are focus, quiet (doesn't take the keyboard), movable, resizable and modal. More kinds of lines:
//   search     a field that tells every letter. Return is NAME! with "shift" if that was held.
//   rows       a list. value: the keys of the chosen ones, with \x1f between them. more: a menu for them, like choice.
//   row        one of the list before: its key as the name, its text as the label, more below it, and marks with | between
//              them: dot=#rrggbb icon=NAME right=TEXT key=SHORTCUT check=0 depth=1 bold=1 mono=1 dim=1 head=1.
//   area       text with lines, which have \x1e between them. code: the same to read only. password: a hidden text.
//   bar, endbar  what is between them is beside each other. fill: room between things there.
//   tool       a button with an icon. value: yes or no if it stays down.
//   say        something that was said: who as the label, Markdown as the value, a menu as more, and its look: user, tool,
//              dim or error.
//   web        a page: its address, or with more = html the page itself, with \x1e for ends of lines. The label is its title.
//   fact       a label and its value. section: a heading. label: plain text.
// A button that has "default" as its explanation is the one for Return, and a field with "focus" gets the keyboard.
char *ot_panel(struct ot *ot, uint64_t panel);
// Something in a panel changed: NAME for a new value, NAME! for Return or a double click, NAME:OPTION for its menu, !close, and
// !place with x,y,width,height.
void ot_panel_set(struct ot *ot, uint64_t panel, const char *name, const char *value);
// What the user has chosen after OT_FILE, with ends of lines between several, or nothing.
void ot_file(struct ot *ot, const char *path);
// Files were dropped on a window. paths has ends of lines between them.
void ot_drop(struct ot *ot, uint64_t window, double x, double y, const char *paths, uint32_t held);
// A key was let go, which some programs want to know.
void ot_key_up(struct ot *ot, uint64_t window, uint32_t sym, uint32_t held);
// A state of a window: "full", "maximized" or "hidden".
void ot_state(struct ot *ot, uint64_t window, const char *name, bool on);
// Where the cursor is, for input methods: x, y and height, in points.
void ot_caret(struct ot *ot, uint64_t window, double *place);
// Does something by its name, as in the settings' key bindings: new_tab, or send_text: ls.
void ot_run(struct ot *ot, const char *action);
// The app ends. Call it last.
void ot_end(struct ot *ot);

void ot_ready(struct ot *ot, int fd);
void ot_tick(struct ot *ot);

void ot_resize(struct ot *ot, uint64_t window, int width, int height, double scale);
void ot_focus(struct ot *ot, uint64_t window, bool on);
// The window's close button was pressed. The core sends OT_CLOSE, or first asks the user.
void ot_close(struct ot *ot, uint64_t window);

// sym is an X11 keysym, and text what the key types. Returns whether the key was used.
bool ot_key(struct ot *ot, uint64_t window, uint32_t sym, uint32_t held, const char *text);
// Text from an input method.
void ot_text(struct ot *ot, uint64_t window, const char *text);
void ot_paste(struct ot *ot, uint64_t window, const char *text, size_t length);

void ot_move(struct ot *ot, uint64_t window, double x, double y, uint32_t held);
void ot_leave(struct ot *ot, uint64_t window);
// button: 0 is left, 1 middle and 2 right.
void ot_button(struct ot *ot, uint64_t window, int button, bool pressed, int clicks, double x, double y, uint32_t held);
void ot_scroll(struct ot *ot, uint64_t window, double dx, double dy, uint32_t held);

// The window's picture: premultiplied ARGB, 32 bits each, without gaps between rows. It is good until the next call.
// Only the rows from top to bottom have changed since the last call.
struct ot_picture {
	const uint32_t *pixels;
	int width, height, top, bottom;
};
bool ot_draw(struct ot *ot, uint64_t window, struct ot_picture *picture);

// The menus: a line for each entry, with tabs between its depth, its number, whether it is enabled, whether it is
// checked or "-" if it never is, its shortcut and its label. A label of "-" is a line between groups. Free it with ot_free.
char *ot_menus(struct ot *ot);
// The menu for a click with the right button, in the same form.
char *ot_context(struct ot *ot, uint64_t window);
void ot_choose(struct ot *ot, uint64_t window, int number);
// The settings window: a line for each thing in it, with tabs between its kind, name, value, whether it can be used (0 or
// 1), label, more, and an explanation. Free it with ot_free. The kinds, and what `more` is for them:
//   page       starts a page of the toolbar. Its name is that of its icon.
//   tab        starts a tab of the page.
//   side, main start what is beside a page's tabs, and then the tabs.
//   column     starts a column, beside the one before. end: what follows is below the columns.
//   title      a heading. note: small text. heads: the labels over the two wells of a pair, with | between them.
//   check      a check box, with yes or no.
//   choice, radio  one of some values, as VALUE=LABEL with | between them.
//   number     MIN|MAX|UNIT.
//   slider     MIN|MAX|LABEL|LABEL, with the labels at its ends. % as the last one shows the number.
//   text       a hint. folder: the same, with a button that asks for a folder.
//   ask        a field that is used once, with its button: HINT|LABEL.
//   color      #rrggbb. maybe: with a check box, and `more` is whether it is on. An empty value turns it off.
//   pair       two colours, with commas between their names and values.
//   key        a shortcut. ot_shortcut makes its new value of a key that was pressed, and none is no shortcut.
//   list       names to select, like those of choice.
//   button     sets its name to its value. menu: a button with a menu, like choice. A value - is a line, a value < asks
//              for a file to read and > for one to write, and then the sign and the file's path are the value.
//   raw        a setting's name, and its value as the file has it.
char *ot_settings(struct ot *ot);
// For a host without widgets: the core opens a window with OT_OPEN and draws the settings in it, like a terminal's.
void ot_open_settings(struct ot *ot);
// Changes something of it. The new value is used at once, everywhere, and OT_SETTINGS follows.
void ot_set(struct ot *ot, const char *name, const char *value);
// What a setting of the whole app is now. Free it with ot_free.
char *ot_setting(struct ot *ot, const char *name);
// The name of a shortcut, or nothing if a key can't be one. Free it with ot_free.
char *ot_shortcut(uint32_t sym, uint32_t held);
// Draws the icon of a page, with sides of `side` pixels, as premultiplied ARGB. The colour is opaque.
void ot_icon(const char *name, int side, uint32_t color, uint32_t *to);
// What the first window's active terminal shows, for tests. Free it with ot_free.
char *ot_screen(struct ot *ot);
void ot_free(char *text);

#ifdef __cplusplus
}
#endif
