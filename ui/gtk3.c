// openTerm2 with GTK 3, for Xfce, MATE, Cinnamon and the desktops like them: a menu bar, and the desktop's own title bar.
#include <gdk/gdkwayland.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <string.h>

#include "blur.h"
#include "openterm2.h"

#define WHEEL_STEP 48.0

typedef struct window {
	uint64_t id;
	GtkWidget *window, *bar, *view;
	GtkWidget *over, *side; // An overlay around the view, and a box beside it, both for panels.
	GtkIMContext *input;
	int ground; // As OT_GROUND says it.
	struct blurred blurred;
	bool is_full, is_compact; // Compact is without a title bar and a menu bar, since the core draws one bar for all.
} OtView;

static struct ot *ot;
static GHashTable *windows, *watches; // Windows by number, and sources by descriptor.
static guint timer, menu_idle;
#include "desktop-font.h"

static uint32_t held(guint state) {
	return (state & GDK_SHIFT_MASK ? OT_SHIFT : 0) | (state & GDK_CONTROL_MASK ? OT_CONTROL : 0) |
		(state & GDK_MOD1_MASK ? OT_ALT : 0) | (state & (GDK_SUPER_MASK | GDK_META_MASK) ? OT_LOGO : 0);
}

static struct window *window_of(uint64_t id) {
	return g_hash_table_lookup(windows, GSIZE_TO_POINTER(id));
}
static struct window *view_of(uint64_t id) { return window_of(id); }
static void take_focus(struct window *window) { gtk_widget_grab_focus(window->view); }

static struct window *front(void) {
	GHashTableIter all;
	gpointer window, any = NULL;
	g_hash_table_iter_init(&all, windows);
	while (g_hash_table_iter_next(&all, NULL, &window)) {
		any = window;
		if (gtk_window_is_active(GTK_WINDOW(((struct window *)window)->window))) return window;
	}
	return any;
}

static void tell_size(struct window *window) {
	int width = gtk_widget_get_allocated_width(window->view), height = gtk_widget_get_allocated_height(window->view);
	ot_resize(ot, window->id, width, height, gtk_widget_get_scale_factor(window->view));
}

static void allocated(GtkWidget *view, GdkRectangle *area, struct window *window) { tell_size(window); }
static void scale_changed(GtkWidget *view, GParamSpec *what, struct window *window) { tell_size(window); }

// A surface of Wayland is only there while the window is on the screen, and is another one the next time.
static void place_blur(struct window *window) {
	GdkWindow *own = gtk_widget_get_window(window->window);
	if (window->ground < 2 || !own || !GDK_IS_WAYLAND_WINDOW(own)) return blur_end(&window->blurred);
	int x = 0, y = 0;
	gtk_widget_translate_coordinates(window->view, window->window, 0, 0, &x, &y);
	blur_place(&window->blurred, gdk_wayland_window_get_wl_surface(own), x, y, gtk_widget_get_allocated_width(window->view), gtk_widget_get_allocated_height(window->view), 0);
}

static void unmapped(GtkWidget *widget, struct window *window) { blur_end(&window->blurred); }

static gboolean draw(GtkWidget *view, cairo_t *cairo, struct window *window) {
	struct ot_picture picture;
	if (!ot_draw(ot, window->id, &picture)) return FALSE;
	place_blur(window);
	int scale = gtk_widget_get_scale_factor(view);
	cairo_surface_t *surface = cairo_image_surface_create_for_data((unsigned char *)picture.pixels, CAIRO_FORMAT_ARGB32,
		picture.width, picture.height, picture.width * 4);
	cairo_surface_set_device_scale(surface, scale, scale);
	cairo_set_operator(cairo, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_surface(cairo, surface, 0, 0);
	cairo_paint(cairo);
	cairo_surface_destroy(surface);
	return TRUE;
}

static uint32_t spell(const GdkRGBA *color) {
	return 0xff000000u | (uint32_t)(color->red * 255 + 0.5) << 16 | (uint32_t)(color->green * 255 + 0.5) << 8 | (uint32_t)(color->blue * 255 + 0.5);
}

static void tell_look(GtkWidget *view, struct window *window) {
	GtkStyleContext *context = gtk_widget_get_style_context(window->window);
	GdkRGBA text, color;
	gtk_style_context_get_color(context, gtk_style_context_get_state(context), &text);
	uint32_t ground = gtk_style_context_lookup_color(context, "theme_bg_color", &color) ? spell(&color) : 0;
	uint32_t accent = gtk_style_context_lookup_color(context, "theme_selected_bg_color", &color) ? spell(&color) : 0;
	PangoFontDescription *font = NULL;
	gtk_style_context_get(context, GTK_STATE_FLAG_NORMAL, "font", &font, NULL);
	const char *family = font ? pango_font_description_get_family(font) : NULL;
	bool is_dark = text.red * 0.3 + text.green * 0.6 + text.blue * 0.1 > 0.5;
	static char *before;
	char *now = g_strdup_printf("%d %x %x %x %s", is_dark, accent, ground, spell(&text), family ? family : "");
	if (g_strcmp0(before, now) != 0) ot_look(ot, is_dark, accent, ground, spell(&text), family ? family : "");
	g_free(before);
	before = now;
	if (font) pango_font_description_free(font);
}

// ---- Input ----

// With another alphabet, shortcuts are where the Latin letters would be.
static guint latin(GtkWidget *widget, guint code, guint sym) {
	GdkKeymapKey *places;
	guint *syms;
	int count;
	GdkKeymap *keymap = gdk_keymap_get_for_display(gtk_widget_get_display(widget));
	if (gdk_keyval_to_unicode(sym) <= 0x7e || !gdk_keymap_get_entries_for_keycode(keymap, code, &places, &syms, &count)) return sym;
	for (int it = 0; it < count; it++) {
		if (places[it].level != 0 || syms[it] <= 0x20 || syms[it] >= 0x7f) continue;
		sym = syms[it];
		break;
	}
	g_free(places);
	g_free(syms);
	return sym;
}

static gboolean key(GtkWidget *view, GdkEventKey *event, struct window *window) {
	uint32_t bits = held(event->state);
	if (!(bits & (OT_CONTROL | OT_ALT | OT_LOGO)) && gtk_im_context_filter_keypress(window->input, event)) return TRUE;
	guint sym = event->keyval;
	if (bits & (OT_CONTROL | OT_ALT)) sym = latin(view, event->hardware_keycode, sym);
	char text[8] = "";
	gunichar letter = gdk_keyval_to_unicode(sym);
	if (letter) text[g_unichar_to_utf8(letter, text)] = 0;
	// Tab and the arrows would move to the menu bar, so nothing goes on from here.
	ot_key(ot, window->id, sym, bits, text);
	return TRUE;
}

static gboolean key_released(GtkWidget *view, GdkEventKey *event, struct window *window) {
	ot_key_up(ot, window->id, event->keyval, held(event->state));
	return gtk_im_context_filter_keypress(window->input, event);
}

static void input_commit(GtkIMContext *input, const char *text, struct window *window) { ot_text(ot, window->id, text); }

static gboolean focus(GtkWidget *view, GdkEventFocus *event, struct window *window) {
	if (event->in) gtk_im_context_focus_in(window->input);
	else gtk_im_context_focus_out(window->input);
	ot_focus(ot, window->id, event->in);
	return FALSE;
}

static gboolean motion(GtkWidget *view, GdkEventMotion *event, struct window *window) {
	ot_move(ot, window->id, event->x, event->y, held(event->state));
	return TRUE;
}

// A click may come before the pointer moves in here.
static gboolean enter(GtkWidget *view, GdkEventCrossing *event, struct window *window) {
	ot_move(ot, window->id, event->x, event->y, held(event->state));
	return FALSE;
}

static gboolean leave(GtkWidget *view, GdkEventCrossing *event, struct window *window) {
	ot_leave(ot, window->id);
	return FALSE;
}

static gboolean button(GtkWidget *view, GdkEventButton *event, struct window *window) {
	if (event->button < 1 || event->button > 3) return FALSE;
	int clicks = event->type == GDK_3BUTTON_PRESS ? 3 : event->type == GDK_2BUTTON_PRESS ? 2 : 1;
	bool pressed = event->type != GDK_BUTTON_RELEASE;
	if (pressed) gtk_widget_grab_focus(view);
	ot_button(ot, window->id, event->button - 1, pressed, clicks, event->x, event->y, held(event->state));
	return TRUE;
}

static gboolean scroll(GtkWidget *view, GdkEventScroll *event, struct window *window) {
	double dx = 0, dy = 0;
	if (event->direction == GDK_SCROLL_SMOOTH) gdk_event_get_scroll_deltas((GdkEvent *)event, &dx, &dy);
	else if (event->direction == GDK_SCROLL_UP) dy = -1;
	else if (event->direction == GDK_SCROLL_DOWN) dy = 1;
	ot_scroll(ot, window->id, dx * WHEEL_STEP, dy * WHEEL_STEP, held(event->state));
	return TRUE;
}

static void dropped(GtkWidget *view, GdkDragContext *drag, int x, int y, GtkSelectionData *data, guint info, guint time, struct window *window) {
	char **uris = gtk_selection_data_get_uris(data);
	if (uris) {
		GString *paths = g_string_new("");
		for (char **uri = uris; *uri; uri++) {
			char *path = g_filename_from_uri(*uri, NULL, NULL);
			if (path) g_string_append_printf(paths, "%s\n", path);
			g_free(path);
		}
		ot_drop(ot, window->id, x, y, paths->str, 0);
		g_string_free(paths, TRUE);
		g_strfreev(uris);
	} else {
		guchar *text = gtk_selection_data_get_text(data);
		if (text) ot_paste(ot, window->id, (char *)text, strlen((char *)text));
		g_free(text);
	}
	take_focus(window);
}

// ---- Menus ----

static void chosen(GtkMenuItem *item, struct window *window) {
	ot_choose(ot, window->id, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "number")));
}

// Adds menus to the window's bar, or entries to a menu.
static void add_items(struct window *window, GtkWidget *first, char **lines) {
	// The menu of each depth. The bar has the first, and a menu at the pointer starts one deeper.
	GtkWidget *menus[8] = {window->bar, first};
	for (char **line = lines; *line && **line; line++) {
		char **fields = g_strsplit(*line, "\t", 6);
		const char *label = fields[5];
		int depth = CLAMP(atoi(fields[0]), 0, 6);
		GtkWidget *menu = menus[depth];
		bool has_more = line[1] && *line[1] && atoi(line[1]) > depth;
		if (!menu) {
			g_strfreev(fields);
			continue;
		}
		if (depth == 0 || has_more) {
			GtkWidget *title = gtk_menu_item_new_with_label(label);
			gtk_menu_item_set_submenu(GTK_MENU_ITEM(title), menus[depth + 1] = gtk_menu_new());
			gtk_menu_shell_append(GTK_MENU_SHELL(menu), title);
		} else if (strcmp(label, "-") == 0) {
			gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
		} else {
			bool is_checked = *fields[3] == '1';
			GtkWidget *item = is_checked ? gtk_check_menu_item_new() : gtk_menu_item_new();
			if (is_checked) gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), TRUE);
			GtkWidget *text = gtk_accel_label_new(label);
			gtk_label_set_xalign(GTK_LABEL(text), 0);
			guint sym = 0;
			GdkModifierType state = 0;
			// This only shows the shortcut. The core knows it already.
			GString *accel = g_string_new("");
			char **parts = g_strsplit(fields[4], "+", -1);
			for (char **part = parts; *part; part++) {
				if (part[1]) g_string_append_printf(accel, "<%s>", strcmp(*part, "Ctrl") == 0 ? "Control" : *part);
				else if (strcmp(*part, "PgUp") == 0) g_string_append(accel, "Page_Up");
				else if (strcmp(*part, "PgDown") == 0) g_string_append(accel, "Page_Down");
				else if (**part && !(*part)[1]) g_string_append(accel, gdk_keyval_name(gdk_unicode_to_keyval(g_ascii_tolower(**part))));
				else g_string_append(accel, *part);
			}
			gtk_accelerator_parse(accel->str, &sym, &state);
			if (sym) gtk_accel_label_set_accel(GTK_ACCEL_LABEL(text), sym, state);
			g_string_free(accel, TRUE);
			g_strfreev(parts);
			gtk_container_add(GTK_CONTAINER(item), text);
			gtk_widget_set_sensitive(item, *fields[2] == '1');
			g_object_set_data(G_OBJECT(item), "number", GINT_TO_POINTER(atoi(fields[1])));
			g_signal_connect(item, "activate", G_CALLBACK(chosen), window);
			gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
		}
		g_strfreev(fields);
	}
}

static void fill_bar(struct window *window, char **lines) {
	gtk_container_foreach(GTK_CONTAINER(window->bar), (GtkCallback)gtk_widget_destroy, NULL);
	add_items(window, NULL, lines);
	// The bar itself may be hidden.
	gtk_container_foreach(GTK_CONTAINER(window->bar), (GtkCallback)gtk_widget_show_all, NULL);
}

static void show_context(struct window *window, int x, int y) {
	char *all = ot_context(ot, window->id);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	GtkWidget *menu = gtk_menu_new();
	add_items(window, menu, lines);
	g_strfreev(lines);
	gtk_widget_show_all(menu);
	// It goes when the next one replaces it, or with the window.
	GtkWidget *old = g_object_get_data(G_OBJECT(window->view), "context");
	if (old) gtk_widget_destroy(old);
	gtk_menu_attach_to_widget(GTK_MENU(menu), window->view, NULL);
	g_object_set_data(G_OBJECT(window->view), "context", menu);
	gtk_menu_popup_at_rect(GTK_MENU(menu), gtk_widget_get_window(window->view), &(GdkRectangle){x, y, 1, 1},
		GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, NULL);
}

static gboolean fill_menus(gpointer data) {
	menu_idle = 0;
	char *all = ot_menus(ot);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	GHashTableIter each;
	gpointer window;
	g_hash_table_iter_init(&each, windows);
	while (g_hash_table_iter_next(&each, NULL, &window)) fill_bar(window, lines);
	g_strfreev(lines);
	return G_SOURCE_REMOVE;
}

static bool has_word(const char *words, const char *word);
#define HAS_NEW_NAMES false
#define PANELS
static const char PANEL_STYLE[];
#include "settings-gtk.h"

static GtkWidget *new_panel_window(GtkWidget *body) {
	GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_type_hint(GTK_WINDOW(window), GDK_WINDOW_TYPE_HINT_DIALOG);
	gtk_container_add(GTK_CONTAINER(window), body);
	return window;
}
#include "panels-gtk.h"
#include "web-gtk.h"

static GtkWidget *new_settings_window(GtkWidget *toolbar, GtkWidget *pages) {
	GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL), *box = new_box(GTK_ORIENTATION_VERTICAL, 0);
	add(box, toolbar);
	add(box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
	add(box, pages);
	gtk_container_add(GTK_CONTAINER(window), box);
	gtk_widget_show_all(box);
	return window;
}

// ---- What the core asks ----

static gboolean fd_ready(int fd, GIOCondition condition, gpointer data) {
	ot_ready(ot, fd);
	return G_SOURCE_CONTINUE;
}

static gboolean timer_done(gpointer data) {
	timer = 0;
	ot_tick(ot);
	return G_SOURCE_REMOVE;
}

static gboolean close_asked(GtkWidget *widget, GdkEvent *event, struct window *window) {
	ot_close(ot, window->id);
	return TRUE;
}

static gboolean state_changed(GtkWidget *widget, GdkEventWindowState *event, struct window *window) {
	window->is_full = event->new_window_state & GDK_WINDOW_STATE_FULLSCREEN;
	gtk_widget_set_visible(window->bar, !window->is_full && !window->is_compact);
	if (event->changed_mask & GDK_WINDOW_STATE_FULLSCREEN) ot_state(ot, window->id, "full", window->is_full);
	if (event->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) ot_state(ot, window->id, "maximized", event->new_window_state & GDK_WINDOW_STATE_MAXIMIZED);
	return FALSE;
}

// The desktop's buttons, as the core wants to know them, with one for the menu bar's menus.
static void tell_buttons(void) {
	char *layout = NULL;
	g_object_get(gtk_settings_get_default(), "gtk-decoration-layout", &layout, NULL);
	char **sides = g_strsplit(layout && strchr(layout, ':') ? layout : ":minimize,maximize,close", ":", 2);
	GString *own[2] = {g_string_new(""), g_string_new("menu")};
	for (int side = 0; side < 2; side++) {
		char **names = g_strsplit(sides[side], ",", -1);
		for (char **it = names; *it; it++)
			if (strcmp(*it, "close") == 0 || strcmp(*it, "minimize") == 0 || strcmp(*it, "maximize") == 0) g_string_append_printf(own[side], ",%s", *it);
		g_strfreev(names);
	}
	char *all = g_strdup_printf("%s:%s", own[0]->str, own[1]->str);
	ot_own_frame(ot, all, false);
	g_free(all), g_free(layout), g_strfreev(sides);
	g_string_free(own[0], TRUE), g_string_free(own[1], TRUE);
}

// An empty title bar instead of the desktop's. GTK then still draws a shadow, and sees to resizing at the edges.
static void apply_frame(struct window *window) {
	char *frame = ot_frame(ot, window->id);
	bool wanted = !g_str_has_prefix(frame, "regular");
	ot_free(frame);
	if (wanted == window->is_compact) return;
	window->is_compact = wanted;
	gtk_widget_set_visible(window->bar, !window->is_full && !wanted);
	GtkWidget *empty = NULL;
	if (wanted) {
		empty = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_style_context_add_class(gtk_widget_get_style_context(empty), "ot-no-title");
		gtk_widget_show(empty);
	}
	bool was_there = gtk_widget_get_realized(window->window), was_seen = gtk_widget_get_visible(window->window);
	int width, height;
	gtk_window_get_size(GTK_WINDOW(window->window), &width, &height);
	// This can't change while a window is on the screen.
	if (was_there) {
		gtk_im_context_set_client_window(window->input, NULL);
		gtk_widget_hide(window->window);
		gtk_widget_unrealize(window->window);
	}
	gtk_window_set_titlebar(GTK_WINDOW(window->window), empty);
	if (!was_there) return;
	gtk_window_resize(GTK_WINDOW(window->window), width, height);
	gtk_widget_realize(window->window);
	if (was_seen) gtk_widget_show(window->window);
	gtk_im_context_set_client_window(window->input, gtk_widget_get_window(window->view));
	gtk_widget_grab_focus(window->view);
}

static void drag_window(struct window *window, int edges) {
	GdkEvent *event = gtk_get_current_event();
	double x = 0, y = 0;
	if (!event) return;
	gdk_event_get_root_coords(event, &x, &y);
	guint time = gdk_event_get_time(event);
	gdk_event_free(event);
	static const GdkWindowEdge names[] = {
		[1] = GDK_WINDOW_EDGE_NORTH, [2] = GDK_WINDOW_EDGE_SOUTH, [4] = GDK_WINDOW_EDGE_WEST, [8] = GDK_WINDOW_EDGE_EAST, [5] = GDK_WINDOW_EDGE_NORTH_WEST,
		[9] = GDK_WINDOW_EDGE_NORTH_EAST, [6] = GDK_WINDOW_EDGE_SOUTH_WEST, [10] = GDK_WINDOW_EDGE_SOUTH_EAST,
	};
	if (edges > 0 && edges <= 10) gtk_window_begin_resize_drag(GTK_WINDOW(window->window), names[edges], 1, x, y, time);
	else gtk_window_begin_move_drag(GTK_WINDOW(window->window), 1, x, y, time);
}

static void open_window(uint64_t id, int width, int height) {
	struct window *window = g_new0(struct window, 1);
	window->id = id;
	g_hash_table_insert(windows, GSIZE_TO_POINTER(id), window);
	window->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
	gtk_window_set_title(GTK_WINDOW(window->window), "openTerm2");
	gtk_window_set_icon_name(GTK_WINDOW(window->window), "openterm2");
	GdkVisual *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(window->window));
	if (visual) gtk_widget_set_visual(window->window, visual);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	window->bar = gtk_menu_bar_new();
	window->view = gtk_drawing_area_new();
	gtk_widget_set_can_focus(window->view, TRUE);
	gtk_widget_add_events(window->view, GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK | GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
		GDK_POINTER_MOTION_MASK | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_FOCUS_CHANGE_MASK);
	gtk_box_pack_start(GTK_BOX(box), window->bar, FALSE, FALSE, 0);
	GtkWidget *room = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	window->over = gtk_overlay_new(), window->side = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_container_add(GTK_CONTAINER(window->over), window->view);
	gtk_box_pack_start(GTK_BOX(room), window->over, TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(room), window->side, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), room, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(window->window), box);

	window->input = gtk_im_multicontext_new();
	gtk_im_context_set_use_preedit(window->input, FALSE);
	g_signal_connect(window->input, "commit", G_CALLBACK(input_commit), window);
	g_signal_connect(window->window, "delete-event", G_CALLBACK(close_asked), window);
	g_signal_connect(window->window, "unmap", G_CALLBACK(unmapped), window);
	g_signal_connect(window->window, "window-state-event", G_CALLBACK(state_changed), window);
	struct { const char *name; GCallback call; } signals[] = {
		{"size-allocate", G_CALLBACK(allocated)}, {"notify::scale-factor", G_CALLBACK(scale_changed)}, {"draw", G_CALLBACK(draw)},
		{"style-updated", G_CALLBACK(tell_look)}, {"map", G_CALLBACK(tell_look)}, {"key-press-event", G_CALLBACK(key)},
		{"key-release-event", G_CALLBACK(key_released)}, {"focus-in-event", G_CALLBACK(focus)}, {"focus-out-event", G_CALLBACK(focus)},
		{"motion-notify-event", G_CALLBACK(motion)}, {"enter-notify-event", G_CALLBACK(enter)}, {"leave-notify-event", G_CALLBACK(leave)}, {"button-press-event", G_CALLBACK(button)},
		{"button-release-event", G_CALLBACK(button)}, {"scroll-event", G_CALLBACK(scroll)}, {"drag-data-received", G_CALLBACK(dropped)},
	};
	gtk_drag_dest_set(window->view, GTK_DEST_DEFAULT_ALL, NULL, 0, GDK_ACTION_COPY);
	gtk_drag_dest_add_uri_targets(window->view);
	gtk_drag_dest_add_text_targets(window->view);
	for (gsize it = 0; it < G_N_ELEMENTS(signals); it++) g_signal_connect(window->view, signals[it].name, signals[it].call, window);

	// The size is that of the terminal, and then the window can be made smaller again.
	gtk_widget_set_size_request(window->view, width, height);
	gtk_widget_show_all(box);
	int whole_width, whole_height;
	gtk_widget_get_preferred_width(box, NULL, &whole_width);
	gtk_widget_get_preferred_height(box, NULL, &whole_height);
	int bar;
	gtk_widget_get_preferred_height(window->bar, NULL, &bar);
	apply_frame(window);
	gtk_window_set_default_size(GTK_WINDOW(window->window), whole_width, height + (window->is_compact ? 0 : MAX(bar, 26)));
	gtk_widget_set_size_request(window->view, 160, 80);
	gtk_widget_show(window->window);
	gtk_im_context_set_client_window(window->input, gtk_widget_get_window(window->view));
	gtk_widget_grab_focus(window->view);
}

static void ask_file(const char *how) {
	struct window *window = front();
	char sign = *how, **parts = g_strsplit(sign ? how + 1 : "", "|", 2);
	GtkFileChooserAction kind = sign == '>' ? GTK_FILE_CHOOSER_ACTION_SAVE : sign == '/' ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_OPEN;
	GtkFileChooserNative *dialog = gtk_file_chooser_native_new(NULL, window ? GTK_WINDOW(window->window) : NULL, kind, NULL, NULL);
	GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
	gtk_file_chooser_set_do_overwrite_confirmation(chooser, TRUE);
	gtk_file_chooser_set_select_multiple(chooser, sign == '*');
	if (sign == '>' && parts[0]) gtk_file_chooser_set_current_name(chooser, parts[0]);
	if (parts[0] && parts[1]) {
		GtkFileFilter *filter = gtk_file_filter_new();
		char **patterns = g_strsplit(parts[1], ";", -1);
		for (char **it = patterns; *it; it++) gtk_file_filter_add_pattern(filter, *it);
		gtk_file_filter_set_name(filter, parts[0]);
		gtk_file_chooser_add_filter(chooser, filter);
		g_strfreev(patterns);
	}
	GString *paths = g_string_new("");
	if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
		GSList *all = gtk_file_chooser_get_filenames(chooser);
		for (GSList *it = all; it; it = it->next) g_string_append_printf(paths, "%s%s", paths->len ? "\n" : "", (char *)it->data);
		g_slist_free_full(all, g_free);
	}
	ot_file(ot, paths->str);
	g_string_free(paths, TRUE);
	g_strfreev(parts);
	g_object_unref(dialog);
}

// Text with its looks, for apps that want them, and plain for the others.
struct styled { char *plain, *html; };
static void give_styled(GtkClipboard *clipboard, GtkSelectionData *data, guint info, gpointer it) {
	struct styled *own = it;
	if (info == 1) gtk_selection_data_set(data, gdk_atom_intern("text/html", FALSE), 8, (guchar *)own->html, strlen(own->html));
	else gtk_selection_data_set_text(data, own->plain, -1);
}
static void drop_styled(GtkClipboard *clipboard, gpointer it) {
	struct styled *own = it;
	g_free(own->plain), g_free(own->html), g_free(own);
}
static void copy_styled(const char *text, size_t plain, size_t length) {
	struct styled *own = g_new(struct styled, 1);
	*own = (struct styled){g_strndup(text, plain), g_strndup(text + plain, length - plain)};
	GtkTargetList *list = gtk_target_list_new(NULL, 0);
	gtk_target_list_add_text_targets(list, 0);
	gtk_target_list_add(list, gdk_atom_intern("text/html", FALSE), 0, 1);
	int count;
	GtkTargetEntry *targets = gtk_target_table_new_from_list(list, &count);
	gtk_clipboard_set_with_data(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), targets, count, give_styled, drop_styled, own);
	gtk_target_table_free(targets, count);
	gtk_target_list_unref(list);
}

static char *token; // For the next window that comes to the front.

static void style_window(struct window *window, const char *style, bool on) {
	if (strcmp(style, "hidden") == 0) {
		gtk_widget_set_visible(window->window, !on);
		return;
	}
	GtkWindow *own = GTK_WINDOW(window->window);
	if (strcmp(style, "minimized") == 0 && on) gtk_window_iconify(own);
	if (strcmp(style, "maximized") == 0) {
		if (on) gtk_window_maximize(own); else gtk_window_unmaximize(own);
	}
	if (strstr(style, "bare")) apply_frame(window), gtk_window_set_decorated(own, !on);
	GdkWindow *surface = gtk_widget_get_window(window->window);
	GdkMonitor *monitor = surface ? gdk_display_get_monitor_at_window(gdk_window_get_display(surface), surface) : NULL;
	if (!on || !monitor) return;
	GdkRectangle screen;
	gdk_monitor_get_workarea(monitor, &screen);
	int width, height;
	gtk_window_get_size(own, &width, &height);
	if (g_str_has_suffix(style, "_wide")) width = screen.width;
	if (g_str_has_suffix(style, "_tall")) height = screen.height;
	gtk_window_resize(own, width, height);
	// With X11 a window can also say where it wants to be.
	bool is_left = g_str_has_prefix(style, "left"), is_right = g_str_has_prefix(style, "right"), is_top = g_str_has_prefix(style, "top"), is_bottom = g_str_has_prefix(style, "bottom");
	int x = is_left ? screen.x : is_right ? screen.x + screen.width - width : screen.x + (screen.width - width) / 2;
	int y = is_top ? screen.y : is_bottom ? screen.y + screen.height - height : screen.y + (screen.height - height) / 2;
	if (is_left || is_right || is_top || is_bottom || g_str_has_prefix(style, "centered")) gtk_window_move(own, x, y);
}

static void pasted(GtkClipboard *clipboard, const char *text, gpointer id) {
	if (text) ot_paste(ot, GPOINTER_TO_SIZE(id), text, strlen(text));
}

static void asked(void *data, int request, uint64_t id, int64_t a, int64_t b, const char *text, size_t length) {
	static const char *const cursors[] = {"default", "text", "pointer", "col-resize", "row-resize"};
	struct window *window = window_of(id);
	GtkClipboard *clipboard = gtk_clipboard_get(a == 1 ? GDK_SELECTION_PRIMARY : GDK_SELECTION_CLIPBOARD);
	switch (request) {
	case OT_WATCH: {
		guint source = GPOINTER_TO_UINT(g_hash_table_lookup(watches, GINT_TO_POINTER(a)));
		if (source) g_source_remove(source);
		g_hash_table_remove(watches, GINT_TO_POINTER(a));
		// After drawing, so that a program that prints a lot doesn't keep the window from showing it.
		if (b) g_hash_table_insert(watches, GINT_TO_POINTER(a),
			GUINT_TO_POINTER(g_unix_fd_add_full(GDK_PRIORITY_REDRAW + 5, a, G_IO_IN | G_IO_HUP | G_IO_ERR, fd_ready, NULL, NULL)));
		break;
	}
	case OT_TIMER:
		if (timer) g_source_remove(timer);
		timer = a < 0 ? 0 : g_timeout_add(a, timer_done, NULL);
		break;
	case OT_REDRAW: if (window) gtk_widget_queue_draw(window->view); break;
	case OT_OPEN: open_window(id, a, b); break;
	case OT_CLOSE:
		if (!window) break;
		blur_end(&window->blurred);
		// Its panels go with it.
		leave_window(window);
		if (panels) {
			GHashTableIter each;
			gpointer panel;
			g_hash_table_iter_init(&each, panels);
			while (g_hash_table_iter_next(&each, NULL, &panel)) if (((struct panel *)panel)->window == id && strcmp(((struct panel *)panel)->kind, "window") != 0) g_hash_table_iter_remove(&each);
		}
		g_hash_table_remove(windows, GSIZE_TO_POINTER(id));
		g_object_unref(window->input);
		// Its widgets still send signals while they go.
		g_signal_handlers_disconnect_by_data(window->window, window);
		g_signal_handlers_disconnect_by_data(window->view, window);
		gtk_widget_destroy(window->window);
		g_free(window);
		if (g_hash_table_size(windows) > 0) break;
		if (settings.window) gtk_widget_destroy(settings.window);
		gtk_main_quit();
		break;
	case OT_TITLE: if (window) gtk_window_set_title(GTK_WINDOW(window->window), text); break;
	case OT_MENUS: if (!menu_idle) menu_idle = g_idle_add(fill_menus, NULL); break;
	case OT_COPY: gtk_clipboard_set_text(clipboard, text, length); break;
	case OT_PASTE: gtk_clipboard_request_text(clipboard, pasted, GSIZE_TO_POINTER(id)); break;
	case OT_POINTER: {
		GdkWindow *own = window ? gtk_widget_get_window(window->view) : NULL;
		if (!own) break;
		GdkCursor *cursor = gdk_cursor_new_from_name(gdk_window_get_display(own), cursors[a]);
		gdk_window_set_cursor(own, cursor);
		if (cursor) g_object_unref(cursor);
		break;
	}
	case OT_URL: gtk_show_uri_on_window(NULL, text, GDK_CURRENT_TIME, NULL); break;
	case OT_FULL_SCREEN:
		if (!window) break;
		if (window->is_full) gtk_window_unfullscreen(GTK_WINDOW(window->window));
		else gtk_window_fullscreen(GTK_WINDOW(window->window));
		break;
	case OT_BELL: if (window) gtk_widget_error_bell(window->view); break;
	case OT_CONTEXT: if (window) show_context(window, a, b); break;
	case OT_SHOW_SETTINGS: show_settings(); break;
	case OT_SETTINGS: {
		GHashTableIter each;
		gpointer own;
		g_hash_table_iter_init(&each, windows);
		while (g_hash_table_iter_next(&each, NULL, &own)) apply_frame(own);
		settings_changed();
		break;
	}
	case OT_DRAG: if (window) drag_window(window, a); break;
	case OT_GROUND:
		if (!window) break;
		window->ground = a;
		show_ground(window->window, a);
		gtk_widget_queue_draw(window->window);
		break;
	case OT_PANEL: panel_changed(a, id); break;
	case OT_PANEL_GONE: panel_gone(a); break;
	case OT_TOKEN: g_free(token), token = g_strdup(text); break;
	case OT_RAISE:
		if (window && token) gtk_window_set_startup_id(GTK_WINDOW(window->window), token);
		g_clear_pointer(&token, g_free);
		if (window) gtk_window_present(GTK_WINDOW(window->window));
		break;
	case OT_RESIZE:
		if (window) {
			int wide, tall;
			gtk_window_get_size(GTK_WINDOW(window->window), &wide, &tall);
			gtk_window_resize(GTK_WINDOW(window->window), wide + a - gtk_widget_get_allocated_width(window->view), tall + b - gtk_widget_get_allocated_height(window->view));
		}
		break;
	case OT_STYLE: if (window) style_window(window, text, a); break;
	case OT_ATTENTION: if (window) gtk_window_set_urgency_hint(GTK_WINDOW(window->window), a); break;
	case OT_FILE: ask_file(text); break;
	case OT_WEB: do_in_page(a, window, text); break;
	case OT_COPY_STYLED: copy_styled(text, a, length); break;
	case OT_POINTER_NAME: {
		GdkWindow *own = window ? gtk_widget_get_window(window->view) : NULL;
		GdkCursor *cursor = own ? gdk_cursor_new_from_name(gdk_window_get_display(own), text) : NULL;
		if (cursor) gdk_window_set_cursor(own, cursor), g_object_unref(cursor);
		break;
	}
	case OT_QUIT: gtk_main_quit(); break;
	case OT_HIDE: {
		GHashTableIter each;
		gpointer own;
		g_hash_table_iter_init(&each, windows);
		while (g_hash_table_iter_next(&each, NULL, &own)) {
			if (a) gtk_widget_hide(((struct window *)own)->window);
			else gtk_window_present(GTK_WINDOW(((struct window *)own)->window));
		}
		break;
	}
	}
}

int main(int count, char **arguments) {
	g_set_prgname("openterm2");
	g_set_application_name("openTerm2");
	int none = 1;
	char **own = arguments;
	gtk_init(&none, &own);
	// Programs in the terminal use F10 themselves.
	g_object_set(gtk_settings_get_default(), "gtk-menu-bar-accel", "", NULL);
	windows = g_hash_table_new(NULL, NULL);
	watches = g_hash_table_new(NULL, NULL);
	ot = ot_start(asked, NULL, count, arguments, false);
	ot_own_panels(ot);
	ot_own_web(ot);
	GdkDisplay *display = gdk_display_get_default();
	ot_can_blur(ot, GDK_IS_WAYLAND_DISPLAY(display) && blur_start(gdk_wayland_display_get_wl_display(display)));
	tell_buttons();
	g_signal_connect(gtk_settings_get_default(), "notify::gtk-decoration-layout", G_CALLBACK(tell_buttons), NULL);
	add_style();
	add_icons();
	follow_font();
	ot_connect(ot);
	ot_open(ot);
	gtk_main();
	ot_end(ot);
	return 0;
}
