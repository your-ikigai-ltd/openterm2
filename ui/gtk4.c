// openTerm2 with GTK 4, for GNOME and the desktops like it.
#include <dlfcn.h>
#include <gdk/wayland/gdkwayland.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <math.h>
#include <string.h>

#include "openterm2.h"

#define WHEEL_STEP 48.0

static struct ot *ot;
#include "desktop-font.h"

// GNOME's own widgets, where libadwaita is installed. It is found at run time, so one program does with and without it.
#define ADW(IT) \
	IT(GtkWidget *, application_window_new, (GtkApplication *)) \
	IT(void, application_window_set_content, (GtkWidget *, GtkWidget *)) \
	IT(GtkWidget *, header_bar_new, (void)) \
	IT(void, header_bar_pack_start, (GtkWidget *, GtkWidget *)) \
	IT(void, header_bar_pack_end, (GtkWidget *, GtkWidget *)) \
	IT(GtkWidget *, toolbar_view_new, (void)) \
	IT(void, toolbar_view_add_top_bar, (GtkWidget *, GtkWidget *)) \
	IT(void, toolbar_view_add_bottom_bar, (GtkWidget *, GtkWidget *)) \
	IT(void, toolbar_view_remove, (GtkWidget *, GtkWidget *)) \
	IT(void, toolbar_view_set_bottom_bar_style, (GtkWidget *, int)) \
	IT(gboolean, tab_bar_get_tabs_revealed, (GtkWidget *)) \
	IT(void, toolbar_view_set_content, (GtkWidget *, GtkWidget *)) \
	IT(void, toolbar_view_set_top_bar_style, (GtkWidget *, int)) \
	IT(GtkWidget *, tab_bar_new, (void)) \
	IT(void, tab_bar_set_view, (GtkWidget *, GtkWidget *)) \
	IT(void, tab_bar_set_autohide, (GtkWidget *, gboolean)) \
	IT(GtkWidget *, tab_view_new, (void)) \
	IT(void, tab_view_set_shortcuts, (GtkWidget *, int)) \
	IT(int, tab_view_get_n_pages, (GtkWidget *)) \
	IT(GObject *, tab_view_get_nth_page, (GtkWidget *, int)) \
	IT(GObject *, tab_view_get_selected_page, (GtkWidget *)) \
	IT(void, tab_view_set_selected_page, (GtkWidget *, GObject *)) \
	IT(GObject *, tab_view_insert, (GtkWidget *, GtkWidget *, int)) \
	IT(gboolean, tab_view_reorder_page, (GtkWidget *, GObject *, int)) \
	IT(void, tab_view_close_page, (GtkWidget *, GObject *)) \
	IT(void, tab_view_close_page_finish, (GtkWidget *, GObject *, gboolean)) \
	IT(void, tab_page_set_title, (GObject *, const char *)) \
	IT(void, tab_page_set_needs_attention, (GObject *, gboolean)) \
	IT(GtkWidget *, alert_dialog_new, (const char *, const char *)) \
	IT(void, alert_dialog_add_response, (GtkWidget *, const char *, const char *)) \
	IT(void, alert_dialog_set_response_appearance, (GtkWidget *, const char *, int)) \
	IT(void, alert_dialog_set_default_response, (GtkWidget *, const char *)) \
	IT(void, alert_dialog_set_close_response, (GtkWidget *, const char *)) \
	IT(void, dialog_present, (GtkWidget *, GtkWidget *)) \
	IT(GtkWidget *, dialog_new, (void)) \
	IT(void, dialog_set_child, (GtkWidget *, GtkWidget *)) \
	IT(void, dialog_set_title, (GtkWidget *, const char *)) \
	IT(void, dialog_set_content_width, (GtkWidget *, int)) \
	IT(void, dialog_set_content_height, (GtkWidget *, int)) \
	IT(void, dialog_force_close, (GtkWidget *)) \
	IT(void, tab_page_set_tooltip, (GObject *, const char *)) \
	IT(void, tab_page_set_indicator_icon, (GObject *, GIcon *)) \
	IT(void, tab_page_set_indicator_tooltip, (GObject *, const char *)) \
	IT(void, tab_page_set_loading, (GObject *, gboolean)) \
	IT(void, tab_view_set_page_pinned, (GtkWidget *, GObject *, gboolean)) \
	IT(gboolean, tab_page_get_pinned, (GObject *)) \
	IT(void, tab_bar_set_expand_tabs, (GtkWidget *, gboolean))
#define ADW_FIELD(type, name, arguments) type (*name) arguments;
static struct { ADW(ADW_FIELD) } adw;
static bool has_adw;
enum { TOOLBAR_FLAT = 0, TOOLBAR_RAISED = 1, RESPONSE_DESTRUCTIVE = 2 }; // As in its headers.

static void start_adw(void) {
	void *library = dlopen("libadwaita-1.so.0", RTLD_NOW);
	// This alone makes GTK's widgets look like GNOME's, and follow its light and dark setting.
	void (*start)(void) = library ? (void (*)(void))dlsym(library, "adw_init") : NULL;
	if (!start) return;
	start();
	has_adw = true;
#define ADW_FIND(type, name, arguments) has_adw = has_adw && (adw.name = (type (*) arguments)dlsym(library, "adw_" #name));
	ADW(ADW_FIND)
}

static GtkApplication *application;
static GHashTable *windows, *watches; // Views by window, and sources by descriptor.
static guint timer, menu_idle;
static GMenu *menu;
static GSimpleActionGroup *actions;

// The widget that shows the core's picture.
typedef struct {
	GtkWidget parent;
	uint64_t id;
	GtkWindow *window;
	GtkIMContext *input;
	GdkTexture *texture;
	double x, y;
	bool has_scale_signal;
	GtkWidget *context;
	GtkWidget *bar, *button; // The tab bar, and the button of the menu.
	GtkWidget *over, *side; // An overlay around this widget, and a box beside it, both for panels.
	guint awake;
	GtkWidget *tabs; // An AdwTabView, of which only the bar is seen. Its pages are empty, since this widget shows them all.
	guint tabs_idle;
	bool is_syncing;
	GtkWidget *frame, *header; // An AdwToolbarView, and the title bar in it.
	GtkWidget *compact, *heading, *name, *compact_button; // The title bar with the tabs, what is in it, the window's name, and its menu.
	GtkCssProvider *colors; // Those of the terminal, for the minimal look.
	enum { UNARRANGED, REGULAR, REGULAR_BELOW, COMPACT, COMPACT_BELOW } arranged;
	bool is_bare;
} OtView;
typedef GtkWidgetClass OtViewClass;
G_DEFINE_TYPE(OtView, ot_view, GTK_TYPE_WIDGET)

static OtView *view_of(uint64_t id) {
	return g_hash_table_lookup(windows, GSIZE_TO_POINTER(id));
}

static double scale_of(OtView *view) {
	GtkNative *native = gtk_widget_get_native(GTK_WIDGET(view));
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	return surface ? gdk_surface_get_scale(surface) : 1;
}

static uint32_t held(GdkModifierType state) {
	return (state & GDK_SHIFT_MASK ? OT_SHIFT : 0) | (state & GDK_CONTROL_MASK ? OT_CONTROL : 0) |
		(state & GDK_ALT_MASK ? OT_ALT : 0) | (state & (GDK_SUPER_MASK | GDK_META_MASK) ? OT_LOGO : 0);
}

// ---- The picture ----

static void view_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
	OtView *view = (OtView *)widget;
	struct ot_picture picture;
	if (!ot_draw(ot, view->id, &picture)) return;
	bool is_same = view->texture && gdk_texture_get_width(view->texture) == picture.width && gdk_texture_get_height(view->texture) == picture.height;
	if (!is_same || picture.top < picture.bottom) {
		GBytes *bytes = g_bytes_new(picture.pixels, (gsize)picture.width * picture.height * 4);
		GdkMemoryTextureBuilder *builder = gdk_memory_texture_builder_new();
		gdk_memory_texture_builder_set_bytes(builder, bytes);
		gdk_memory_texture_builder_set_stride(builder, (gsize)picture.width * 4);
		gdk_memory_texture_builder_set_width(builder, picture.width);
		gdk_memory_texture_builder_set_height(builder, picture.height);
		gdk_memory_texture_builder_set_format(builder, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED);
		if (is_same) {
			// Only these rows have to go to the graphics card.
			cairo_rectangle_int_t rows = {0, picture.top, picture.width, picture.bottom - picture.top};
			cairo_region_t *region = cairo_region_create_rectangle(&rows);
			gdk_memory_texture_builder_set_update_texture(builder, view->texture);
			gdk_memory_texture_builder_set_update_region(builder, region);
			cairo_region_destroy(region);
		}
		GdkTexture *texture = gdk_memory_texture_builder_build(builder);
		g_set_object(&view->texture, texture);
		g_object_unref(texture);
		g_object_unref(builder);
		g_bytes_unref(bytes);
	}
	double scale = scale_of(view);
	// With a scale like 1.25, the bars above may end between two pixels of the screen. Letters are only sharp if the
	// picture starts on one.
	GtkNative *native = gtk_widget_get_native(widget);
	graphene_point_t at = GRAPHENE_POINT_INIT(0, 0);
	double left = 0, top = 0;
	if (native && gtk_widget_compute_point(widget, GTK_WIDGET(native), &at, &at)) {
		gtk_native_get_surface_transform(native, &left, &top);
		left = (left + at.x) * scale, top = (top + at.y) * scale;
		left = (round(left) - left) / scale, top = (round(top) - top) / scale;
	}
	graphene_rect_t area = GRAPHENE_RECT_INIT(left, top, picture.width / scale, picture.height / scale);
	// Not append_scaled_texture: that makes the picture as small as the area is in points, and enlarges it again.
	gtk_snapshot_append_texture(snapshot, view->texture, &area);
}

static void tell_size(OtView *view) {
	int width = gtk_widget_get_width(GTK_WIDGET(view)), height = gtk_widget_get_height(GTK_WIDGET(view));
	if (width > 0 && height > 0) ot_resize(ot, view->id, width, height, scale_of(view));
}

static void view_allocate(GtkWidget *widget, int width, int height, int baseline) {
	OtView *view = (OtView *)widget;
	tell_size(view);
	GtkNative *native = gtk_widget_get_native(widget);
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	if (surface && !view->has_scale_signal) {
		view->has_scale_signal = true;
		g_signal_connect_object(surface, "notify::scale", G_CALLBACK(tell_size), view, G_CONNECT_SWAPPED);
	}
	if (view->context) gtk_popover_present(GTK_POPOVER(view->context));
}

static void view_measure(GtkWidget *widget, GtkOrientation way, int other, int *least, int *natural, int *a, int *b) {
	*least = *natural = way == GTK_ORIENTATION_HORIZONTAL ? 160 : 80;
}

// The theme's own colours, so that tabs look as if GTK had drawn them.
static void tell_look(GtkWidget *widget) {
	GdkRGBA text, color;
	gtk_widget_get_color(widget, &text);
	bool is_dark = text.red * 0.3 + text.green * 0.6 + text.blue * 0.1 > 0.5;
	uint32_t found[2] = {0, 0};
	const char *names[2][3] = {{"accent_bg_color", "theme_selected_bg_color", NULL}, {"headerbar_bg_color", "theme_bg_color", NULL}};
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	for (int which = 0; which < 2; which++)
		for (int it = 0; names[which][it] && !found[which]; it++)
			if (gtk_style_context_lookup_color(context, names[which][it], &color))
				found[which] = 0xff000000u | (uint32_t)(color.red * 255 + 0.5) << 16 | (uint32_t)(color.green * 255 + 0.5) << 8 | (uint32_t)(color.blue * 255 + 0.5);
	G_GNUC_END_IGNORE_DEPRECATIONS
	uint32_t letters = 0xff000000u | (uint32_t)(text.red * 255) << 16 | (uint32_t)(text.green * 255) << 8 | (uint32_t)(text.blue * 255);
	PangoContext *pango = gtk_widget_get_pango_context(widget);
	const char *family = pango_font_description_get_family(pango_context_get_font_description(pango));
	// This is called for every change of style, and most don't matter.
	static char *before;
	char *now = g_strdup_printf("%d %x %x %x %s", is_dark, found[0], found[1], letters, family ? family : "");
	if (g_strcmp0(before, now) == 0) {
		g_free(now);
		return;
	}
	g_free(before);
	before = now;
	ot_look(ot, is_dark, found[0], found[1], letters, family ? family : "");
}

static void view_css_changed(GtkWidget *widget, GtkCssStyleChange *change) {
	GTK_WIDGET_CLASS(ot_view_parent_class)->css_changed(widget, change);
	if (gtk_widget_get_mapped(widget)) tell_look(widget);
}

static void view_map(GtkWidget *widget) {
	GTK_WIDGET_CLASS(ot_view_parent_class)->map(widget);
	tell_look(widget);
}

static void view_dispose(GObject *object) {
	OtView *view = (OtView *)object;
	g_clear_handle_id(&view->tabs_idle, g_source_remove);
	g_clear_pointer(&view->context, gtk_widget_unparent);
	g_clear_object(&view->input);
	g_clear_object(&view->texture);
	g_clear_object(&view->compact);
	if (view->colors) gtk_style_context_remove_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(view->colors));
	g_clear_object(&view->colors);
	G_OBJECT_CLASS(ot_view_parent_class)->dispose(object);
}

static void ot_view_class_init(OtViewClass *class) {
	class->snapshot = view_snapshot;
	class->size_allocate = view_allocate;
	class->measure = view_measure;
	class->css_changed = view_css_changed;
	class->map = view_map;
	G_OBJECT_CLASS(class)->dispose = view_dispose;
	gtk_widget_class_set_css_name(class, "textview");
}

// ---- Input ----

// With another alphabet, shortcuts are where the Latin letters would be.
static guint latin(GtkWidget *widget, guint code, guint sym) {
	GdkKeymapKey *places;
	guint *syms;
	int count;
	if (gdk_keyval_to_unicode(sym) <= 0x7e || !gdk_display_map_keycode(gtk_widget_get_display(widget), code, &places, &syms, &count)) return sym;
	for (int it = 0; it < count; it++) {
		if (places[it].level != 0 || syms[it] <= 0x20 || syms[it] >= 0x7f) continue;
		sym = syms[it];
		break;
	}
	g_free(places);
	g_free(syms);
	return sym;
}

// The input method's own window is beside the cursor.
static void place_input(OtView *view) {
	double place[3];
	ot_caret(ot, view->id, place);
	gtk_im_context_set_cursor_location(view->input, &(GdkRectangle){place[0], place[1], 1, MAX(1, place[2])});
}

static gboolean key_pressed(GtkEventControllerKey *keys, guint sym, guint code, GdkModifierType state, OtView *view) {
	uint32_t bits = held(state);
	// The input method gets text first, and shortcuts are ours.
	place_input(view);
	if (!(bits & (OT_CONTROL | OT_ALT | OT_LOGO)) &&
			gtk_im_context_filter_keypress(view->input, gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(keys)))) return TRUE;
	if (bits & (OT_CONTROL | OT_ALT)) sym = latin(GTK_WIDGET(view), code, sym);
	char text[8] = "";
	gunichar letter = gdk_keyval_to_unicode(sym);
	if (letter) text[g_unichar_to_utf8(letter, text)] = 0;
	return ot_key(ot, view->id, sym, bits, text);
}

static void key_released(GtkEventControllerKey *keys, guint sym, guint code, GdkModifierType state, OtView *view) {
	ot_key_up(ot, view->id, sym, held(state));
}

static gboolean dropped(GtkDropTarget *target, const GValue *value, double x, double y, OtView *view) {
	if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
		GString *paths = g_string_new("");
		GSList *files = g_value_get_boxed(value);
		for (; files; files = files->next) {
			char *path = g_file_get_path(files->data);
			if (path) g_string_append_printf(paths, "%s\n", path);
			g_free(path);
		}
		uint32_t bits = held(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(target)));
		ot_drop(ot, view->id, x, y, paths->str, bits);
		g_string_free(paths, TRUE);
	} else if (G_VALUE_HOLDS_STRING(value)) {
		const char *text = g_value_get_string(value);
		ot_paste(ot, view->id, text, strlen(text));
	}
	gtk_widget_grab_focus(GTK_WIDGET(view));
	return TRUE;
}

static void input_commit(GtkIMContext *input, const char *text, OtView *view) { ot_text(ot, view->id, text); }

static void focus_in(GtkEventController *focus, OtView *view) {
	gtk_im_context_focus_in(view->input);
	ot_focus(ot, view->id, true);
}
static void focus_out(GtkEventController *focus, OtView *view) {
	gtk_im_context_focus_out(view->input);
	ot_focus(ot, view->id, false);
}

static void moved(GtkEventController *motion, double x, double y, OtView *view) {
	view->x = x, view->y = y;
	ot_move(ot, view->id, x, y, held(gtk_event_controller_get_current_event_state(motion)));
}
static void left(GtkEventController *motion, OtView *view) { ot_leave(ot, view->id); }

static void click(GtkGesture *gesture, bool pressed, int count, double x, double y, OtView *view) {
	int button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(gesture));
	if (button < 1 || button > 3) return;
	uint32_t bits = held(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture)));
	if (pressed) gtk_widget_grab_focus(GTK_WIDGET(view));
	ot_button(ot, view->id, button - 1, pressed, (count - 1) % 4 + 1, x, y, bits);
}
static void click_pressed(GtkGesture *gesture, int count, double x, double y, OtView *view) { click(gesture, true, count, x, y, view); }
static void click_released(GtkGesture *gesture, int count, double x, double y, OtView *view) { click(gesture, false, MAX(count, 1), x, y, view); }

static gboolean scrolled(GtkEventControllerScroll *scroll, double dx, double dy, OtView *view) {
	double step = gtk_event_controller_scroll_get_unit(scroll) == GDK_SCROLL_UNIT_WHEEL ? WHEEL_STEP : 1;
	ot_scroll(ot, view->id, dx * step, dy * step, held(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(scroll))));
	return TRUE;
}

static void ot_view_init(OtView *view) {
	GtkWidget *widget = GTK_WIDGET(view);
	gtk_widget_set_focusable(widget, TRUE);
	gtk_widget_set_hexpand(widget, TRUE);
	gtk_widget_set_vexpand(widget, TRUE);
	view->input = gtk_im_multicontext_new();
	gtk_im_context_set_client_widget(view->input, widget);
	gtk_im_context_set_use_preedit(view->input, FALSE);
	g_signal_connect(view->input, "commit", G_CALLBACK(input_commit), view);

	GtkEventController *keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), view);
	g_signal_connect(keys, "key-released", G_CALLBACK(key_released), view);
	gtk_widget_add_controller(widget, keys);
	GtkDropTarget *drop = gtk_drop_target_new(G_TYPE_INVALID, GDK_ACTION_COPY);
	gtk_drop_target_set_gtypes(drop, (GType[]){GDK_TYPE_FILE_LIST, G_TYPE_STRING}, 2);
	g_signal_connect(drop, "drop", G_CALLBACK(dropped), view);
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(drop));
	GtkEventController *focus = gtk_event_controller_focus_new();
	g_signal_connect(focus, "enter", G_CALLBACK(focus_in), view);
	g_signal_connect(focus, "leave", G_CALLBACK(focus_out), view);
	gtk_widget_add_controller(widget, focus);
	GtkEventController *motion = gtk_event_controller_motion_new();
	g_signal_connect(motion, "enter", G_CALLBACK(moved), view);
	g_signal_connect(motion, "motion", G_CALLBACK(moved), view);
	g_signal_connect(motion, "leave", G_CALLBACK(left), view);
	gtk_widget_add_controller(widget, motion);
	GtkGesture *clicks = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(clicks), 0);
	g_signal_connect(clicks, "pressed", G_CALLBACK(click_pressed), view);
	g_signal_connect(clicks, "released", G_CALLBACK(click_released), view);
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(clicks));
	GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
	g_signal_connect(scroll, "scroll", G_CALLBACK(scrolled), view);
	gtk_widget_add_controller(widget, scroll);
}

// ---- Menus ----

static OtView *front(void) {
	GtkWindow *window = gtk_application_get_active_window(application);
	GHashTableIter all;
	gpointer view, any = NULL;
	g_hash_table_iter_init(&all, windows);
	while (g_hash_table_iter_next(&all, NULL, &view)) {
		any = view;
		if (((OtView *)view)->window == window) return view;
	}
	return any;
}

static void chosen(GSimpleAction *action, GVariant *value, gpointer number) {
	OtView *view = front();
	if (view) ot_choose(ot, view->id, GPOINTER_TO_INT(number));
}

// "Ctrl+Shift+T" is "<Control><Shift>T".
static char *accelerator(const char *shortcut) {
	GString *text = g_string_new("");
	char **parts = g_strsplit(shortcut, "+", -1);
	guint count = g_strv_length(parts);
	for (guint it = 0; it < count; it++) {
		const char *part = parts[it];
		if (it + 1 < count) g_string_append_printf(text, "<%s>", strcmp(part, "Ctrl") == 0 ? "Control" : part);
		else if (strcmp(part, "PgUp") == 0) g_string_append(text, "Page_Up");
		else if (strcmp(part, "PgDown") == 0) g_string_append(text, "Page_Down");
		else if (*part && !part[1]) g_string_append(text, gdk_keyval_name(gdk_unicode_to_keyval(g_ascii_tolower(*part))));
		else g_string_append(text, part);
	}
	g_strfreev(parts);
	return g_string_free(text, FALSE);
}

// Adds what ot_menus and ot_context have a line for. Actions of the two have names of their own, since a context menu
// also knows whether there is something to copy.
static void add_item(GMenu *section, char **fields, char prefix) {
	// Without a section, this only brings the entry's action up to date.
	int number = atoi(fields[1]);
	bool can_be_checked = *fields[3] != '-';
	char *name = g_strdup_printf("%c%d", prefix, number), *full = g_strconcat("ot.", name, NULL);
	GAction *action = g_action_map_lookup_action(G_ACTION_MAP(actions), name);
	if (!action) {
		// One with a state gets a box for a check mark, so most have none.
		action = G_ACTION(can_be_checked ? g_simple_action_new_stateful(name, NULL, g_variant_new_boolean(FALSE)) : g_simple_action_new(name, NULL));
		g_signal_connect(action, "activate", G_CALLBACK(chosen), GINT_TO_POINTER(number));
		g_action_map_add_action(G_ACTION_MAP(actions), action);
		g_object_unref(action);
	}
	g_simple_action_set_enabled(G_SIMPLE_ACTION(action), *fields[2] == '1');
	if (can_be_checked) g_simple_action_set_state(G_SIMPLE_ACTION(action), g_variant_new_boolean(*fields[3] == '1'));
	if (section) {
		GMenuItem *item = g_menu_item_new(fields[5], full);
		if (*fields[4]) {
			char *accel = accelerator(fields[4]);
			g_menu_item_set_attribute(item, "accel", "s", accel);
			g_free(accel);
		}
		g_menu_append_item(section, item);
		g_object_unref(item);
	}
	g_free(name), g_free(full);
}

static GMenu *add_section(GMenu *to) {
	GMenu *section = g_menu_new();
	g_menu_append_section(to, NULL, G_MENU_MODEL(section));
	g_object_unref(section);
	return section;
}

// The keyboard belongs to the terminal again after a menu or a question.
static void take_focus(OtView *view) { gtk_widget_grab_focus(GTK_WIDGET(view)); }

// GTK gives it to the menu's button once the menu is gone, so this waits for that.
static gboolean focus_later(gpointer view) {
	if (gtk_widget_get_root(view)) take_focus(view);
	return G_SOURCE_REMOVE;
}
static void menu_closed(OtView *view) { g_idle_add_full(G_PRIORITY_HIGH_IDLE, focus_later, g_object_ref(view), g_object_unref); }

// A menu with other entries has to be a new one: GTK mixes up submenus that come back with the same names.
static void give_menu(OtView *view) {
	GtkWidget *both[] = {view->button, view->compact_button};
	for (int it = 0; it < 2; it++) {
		if (!both[it]) continue;
		GtkMenuButton *button = GTK_MENU_BUTTON(both[it]);
		gtk_menu_button_set_menu_model(button, G_MENU_MODEL(menu));
		g_signal_connect_object(gtk_menu_button_get_popover(button), "closed", G_CALLBACK(menu_closed), view, G_CONNECT_SWAPPED);
	}
}

// Entries from `line` on that are deeper than `depth`, with their submenus. Returns where it stopped. Without a menu, only
// the states of the entries are brought up to date.
static char **fill_level(GMenu *to, char **line, int depth, char prefix) {
	GMenu *section = NULL;
	while (*line && **line) {
		char **fields = g_strsplit(*line, "\t", 6);
		int own = atoi(fields[0]);
		if (own < depth) {
			g_strfreev(fields);
			break;
		}
		char **next = line + 1;
		bool has_more = *next && **next && atoi(*next) > own;
		if (strcmp(fields[5], "-") == 0) {
			section = NULL;
		} else {
			if (to && !section) section = add_section(to);
			if (has_more) {
				GMenu *inner = to ? g_menu_new() : NULL;
				next = fill_level(inner, next, own + 1, prefix);
				if (inner) {
					g_menu_append_submenu(section, fields[5], G_MENU_MODEL(inner));
					g_object_unref(inner);
				}
			} else {
				add_item(section, fields, prefix);
			}
		}
		g_strfreev(fields);
		line = next;
	}
	return line;
}

// The menu of the button: what is needed most is at hand, and then come all menus as submenus, with the settings last, where
// GNOME has them. It is made again only when it gets other entries, as with a new profile, and otherwise their states change.
static gboolean fill_menu(gpointer data) {
	static char *before;
	menu_idle = 0;
	char *all = ot_menus(ot);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	GString *shape = g_string_new("");
	for (char **line = lines; *line && **line; line++) {
		char **fields = g_strsplit(*line, "\t", 6);
		g_string_append_printf(shape, "%s\t%s\t%s\t%s\t%d\n", fields[0], fields[1], fields[4], fields[5], *fields[3] != '-');
		g_strfreev(fields);
	}
	bool is_new = g_strcmp0(before, shape->str) != 0;
	g_free(before);
	before = g_string_free(shape, FALSE);
	static const char *const usual[] = {"New Window", "New Tab", "Split Vertically with Current Profile", "Split Horizontally with Current Profile", "Find…", "Open Quickly…", "Toolbelt", NULL};
	GMenu *first = NULL, *others = NULL, *last = NULL;
	if (is_new) {
		g_object_unref(menu);
		menu = g_menu_new();
		first = add_section(menu), others = add_section(menu), last = add_section(menu);
	}
	for (char **line = lines; *line && **line;) {
		char **fields = g_strsplit(*line, "\t", 6);
		GMenu *own = is_new ? g_menu_new() : NULL;
		for (char **it = line + 1; is_new && *it && atoi(*it) > 0; it++) {
			char **entry = g_strsplit(*it, "\t", 6);
			if (g_strv_contains(usual, entry[5]) && atoi(entry[1]) > 0) add_item(first, entry, 'n');
			if (g_str_has_prefix(entry[5], "Settings")) add_item(last, entry, 'n');
			g_strfreev(entry);
		}
		line = fill_level(own, line + 1, 1, 'n');
		if (own) {
			g_menu_append_submenu(others, fields[5], G_MENU_MODEL(own));
			g_object_unref(own);
		}
		g_strfreev(fields);
	}
	g_strfreev(lines);
	GHashTableIter all_views;
	gpointer view;
	g_hash_table_iter_init(&all_views, windows);
	while (is_new && g_hash_table_iter_next(&all_views, NULL, &view)) give_menu(view);
	return G_SOURCE_REMOVE;
}

static void show_context(OtView *view, int x, int y) {
	GMenu *context = g_menu_new();
	char *all = ot_context(ot, view->id);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	for (char **line = lines; *line && **line;) line = fill_level(context, line, 1, 'c');
	g_strfreev(lines);
	if (!view->context) {
		view->context = gtk_popover_menu_new_from_model(NULL);
		gtk_widget_set_parent(view->context, GTK_WIDGET(view));
		gtk_popover_set_has_arrow(GTK_POPOVER(view->context), FALSE);
		gtk_widget_set_halign(view->context, GTK_ALIGN_START);
		g_signal_connect_swapped(view->context, "closed", G_CALLBACK(menu_closed), view);
	}
	gtk_popover_menu_set_menu_model(GTK_POPOVER_MENU(view->context), G_MENU_MODEL(context));
	g_object_unref(context);
	gtk_popover_set_pointing_to(GTK_POPOVER(view->context), &(GdkRectangle){x, y, 1, 1});
	gtk_popover_popup(GTK_POPOVER(view->context));
}

// ---- Tabs ----

// The core has the tabs, and GNOME's tab bar shows them. What the user does to the bar goes to the core, and what the
// core has then comes back here.

static bool has_word(const char *words, const char *word);
static void arrange_bars(OtView *view);
static uint64_t tab_of(GObject *page) { return GPOINTER_TO_SIZE(g_object_get_data(page, "tab")); }

static GObject *page_of(OtView *view, uint64_t tab, int *place) {
	for (*place = 0; *place < adw.tab_view_get_n_pages(view->tabs); ++*place) {
		GObject *page = adw.tab_view_get_nth_page(view->tabs, *place);
		if (tab_of(page) == tab) return page;
	}
	return NULL;
}

// A dot in a colour, for what a session says about itself, or for the group of its tab.
static GIcon *dot_icon(const char *color, bool is_group) {
	char *svg = is_group ? g_strdup_printf("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'><rect x='1' y='6' width='14' height='4' rx='2' fill='%s'/></svg>", color)
		: g_strdup_printf("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'><circle cx='8' cy='8' r='4.5' fill='%s'/></svg>", color);
	GIcon *icon = g_bytes_icon_new(g_bytes_new_take(svg, strlen(svg)));
	return icon;
}

enum { TAB_KIND, TAB_ID, TAB_ACTIVE, TAB_NEWS, TAB_TITLE, TAB_SUBTITLE, TAB_COLOR, TAB_DOT, TAB_PROGRESS, TAB_GROUP, TAB_FLAGS, TAB_KEY, TAB_ICON, TAB_FIELDS };

static gboolean sync_tabs(gpointer data) {
	OtView *view = data;
	view->tabs_idle = 0;
	arrange_bars(view);
	char *all = ot_tabs(ot, view->id);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	GPtrArray *tabs = g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);
	char *group = NULL;
	for (char **line = lines; *line && **line; line++) {
		char **fields = g_strsplit(*line, "\t", TAB_FIELDS);
		bool is_tab = g_strv_length(fields) == TAB_FIELDS && strcmp(fields[TAB_KIND], "tab") == 0;
		if (is_tab) {
			g_ptr_array_add(tabs, fields);
			// The name of the group is in front of the first of its tabs.
			if (group && *fields[TAB_GROUP]) {
				char *title = g_strdup_printf("%s: %s", group, fields[TAB_TITLE]);
				g_free(fields[TAB_TITLE]);
				fields[TAB_TITLE] = title;
			}
			g_clear_pointer(&group, g_free);
		} else {
			g_free(group);
			group = g_strv_length(fields) > TAB_TITLE ? g_strdup(fields[TAB_TITLE]) : NULL;
			g_strfreev(fields);
		}
	}
	g_free(group);
	g_strfreev(lines);

	view->is_syncing = true;
	int place;
	for (int it = adw.tab_view_get_n_pages(view->tabs) - 1; it >= 0; it--) {
		GObject *page = adw.tab_view_get_nth_page(view->tabs, it);
		bool is_there = false;
		for (guint other = 0; other < tabs->len; other++) is_there |= g_ascii_strtoull(((char **)tabs->pdata[other])[TAB_ID], NULL, 10) == tab_of(page);
		if (!is_there) adw.tab_view_close_page(view->tabs, page);
	}
	for (guint it = 0; it < tabs->len; it++) {
		char **fields = tabs->pdata[it];
		uint64_t id = g_ascii_strtoull(fields[TAB_ID], NULL, 10);
		GObject *page = page_of(view, id, &place);
		if (!page) {
			page = adw.tab_view_insert(view->tabs, gtk_box_new(GTK_ORIENTATION_VERTICAL, 0), it);
			g_object_set_data(page, "tab", GSIZE_TO_POINTER(id));
		}
		bool is_pinned = has_word(fields[TAB_FLAGS], "pinned");
		if (adw.tab_page_get_pinned(page) != is_pinned) adw.tab_view_set_page_pinned(view->tabs, page, is_pinned);
		page_of(view, id, &place);
		if (place != (int)it) adw.tab_view_reorder_page(view->tabs, page, it);
		char *tip = *fields[TAB_SUBTITLE] ? g_markup_printf_escaped("%s\n%s", fields[TAB_TITLE], fields[TAB_SUBTITLE]) : g_markup_escape_text(fields[TAB_TITLE], -1);
		adw.tab_page_set_title(page, fields[TAB_TITLE]);
		adw.tab_page_set_tooltip(page, tip);
		g_free(tip);
		adw.tab_page_set_needs_attention(page, *fields[TAB_NEWS] == '1' || has_word(fields[TAB_FLAGS], "bell"));
		adw.tab_page_set_loading(page, strcmp(fields[TAB_PROGRESS], "101") == 0);
		// One sign has to do: what the session says comes first, then its own colour, and then that of its group.
		const char *color = *fields[TAB_DOT] ? fields[TAB_DOT] : *fields[TAB_COLOR] ? fields[TAB_COLOR] : fields[TAB_GROUP];
		char *known = g_object_get_data(page, "color");
		if (g_strcmp0(known, color) != 0) {
			GIcon *icon = *color ? dot_icon(color, !*fields[TAB_DOT] && !*fields[TAB_COLOR]) : NULL;
			adw.tab_page_set_indicator_icon(page, icon);
			g_clear_object(&icon);
			g_object_set_data_full(page, "color", g_strdup(color), g_free);
		}
		adw.tab_page_set_indicator_tooltip(page, fields[TAB_SUBTITLE]);
		if (*fields[TAB_ACTIVE] == '1') adw.tab_view_set_selected_page(view->tabs, page);
	}
	view->is_syncing = false;
	g_ptr_array_unref(tabs);
	return G_SOURCE_REMOVE;
}

static gboolean tab_closing(GtkWidget *tabs, GObject *page, OtView *view) {
	uint64_t tab = tab_of(page);
	adw.tab_view_close_page_finish(tabs, page, view->is_syncing);
	// The core may have to ask first.
	if (!view->is_syncing) ot_close_tab(ot, tab);
	return GDK_EVENT_STOP;
}

static void tab_selected(GtkWidget *tabs, GParamSpec *spec, OtView *view) {
	GObject *page = adw.tab_view_get_selected_page(tabs);
	if (page && !view->is_syncing) ot_show_tab(ot, tab_of(page));
}

// It was moved in its bar, or came from another window's.
static void tab_placed(GtkWidget *tabs, GObject *page, int at, OtView *view) {
	if (!view->is_syncing) ot_place_tab(ot, tab_of(page), view->id, at);
}

static GtkWidget *tab_leaving(GtkWidget *tabs, OtView *view) {
	OtView *other = view_of(ot_open_empty(ot));
	return other ? other->tabs : NULL;
}

// Whether a single tab has a bar.
static void show_bar(OtView *view) {
	char *always = ot_setting(ot, "tab_bar_always");
	char *stretch = ot_setting(ot, "stretch_tabs");
	if (view->bar) adw.tab_bar_set_autohide(view->bar, strcmp(always, "yes") != 0);
	if (view->bar) adw.tab_bar_set_expand_tabs(view->bar, strcmp(stretch, "yes") == 0);
	ot_free(always), ot_free(stretch);
}

// ---- The title bar ----

static bool is_set(const char *name) {
	char *value = ot_setting(ot, name);
	bool is_on = strcmp(value, "yes") == 0;
	ot_free(value);
	return is_on;
}

// Full screen is for the terminal, and only the tabs stay there, if the settings say so. In the compact look, the bar with the
// tabs takes the place of the header bar, which is there as long as there are no tabs.
static void show_parts(OtView *view) {
	bool is_full = gtk_window_is_fullscreen(view->window), keeps_tabs = is_set("tabs_in_full");
	bool has_tabs = view->bar && adw.tab_bar_get_tabs_revealed(view->bar), is_compact = view->arranged >= COMPACT;
	gtk_widget_set_visible(view->header, !view->is_bare && !is_full && !(is_compact && has_tabs));
	if (view->bar) gtk_widget_set_visible(view->bar, !is_full || keeps_tabs);
	if (view->compact) gtk_widget_set_visible(view->compact, is_compact && has_tabs && (!is_full || keeps_tabs));
}

static void clear_bars(OtView *view) {
	switch (view->arranged) {
	case UNARRANGED: return;
	case REGULAR: case REGULAR_BELOW: adw.toolbar_view_remove(view->frame, view->bar); break;
	case COMPACT: case COMPACT_BELOW:
		gtk_box_remove(GTK_BOX(view->heading), view->bar);
		adw.toolbar_view_remove(view->frame, view->compact);
		break;
	}
	adw.toolbar_view_remove(view->frame, view->header);
}

// Puts the tabs where the settings want them: below the title bar, in it, or at the bottom. In the compact look the title bar
// goes with them, so that there is only one bar.
static void arrange_bars(OtView *view) {
	if (!has_adw) return;
	char *all = ot_frame(ot, view->id), *place = ot_setting(ot, "tab_bar_place");
	char **parts = g_strsplit(all, "\t", 4);
	ot_free(all);
	bool is_compact = strcmp(parts[0], "regular") != 0, is_minimal = strcmp(parts[0], "minimal") == 0, is_below = strcmp(place, "bottom") == 0;
	ot_free(place);
	int wanted = is_compact ? is_below ? COMPACT_BELOW : COMPACT : is_below ? REGULAR_BELOW : REGULAR;
	if ((int)view->arranged != wanted) {
		GtkWidget *own[] = {view->header, view->bar, view->compact};
		for (int it = 0; it < 3; it++) g_object_ref(own[it]);
		clear_bars(view);
		void (*put)(GtkWidget *, GtkWidget *) = is_below ? adw.toolbar_view_add_bottom_bar : adw.toolbar_view_add_top_bar;
		if (is_compact) {
			put(view->frame, view->header);
			put(view->frame, view->compact);
			gtk_box_insert_child_after(GTK_BOX(view->heading), view->bar, view->name);
		} else {
			adw.toolbar_view_add_top_bar(view->frame, view->header);
			put(view->frame, view->bar);
		}
		for (int it = 0; it < 3; it++) g_object_unref(own[it]);
		view->arranged = wanted;
	}
	adw.toolbar_view_set_top_bar_style(view->frame, is_minimal ? TOOLBAR_FLAT : TOOLBAR_RAISED);
	adw.toolbar_view_set_bottom_bar_style(view->frame, is_minimal ? TOOLBAR_FLAT : TOOLBAR_RAISED);
	const char *looks[] = {"ot-compact", "ot-minimal"};
	for (int it = 0; it < 2; it++) {
		if (it ? is_minimal : is_compact) gtk_widget_add_css_class(GTK_WIDGET(view->window), looks[it]);
		else gtk_widget_remove_css_class(GTK_WIDGET(view->window), looks[it]);
	}
	gtk_label_set_text(GTK_LABEL(view->name), parts[3]);
	gtk_widget_set_visible(view->name, *parts[3] != 0);
	// Every window has a terminal with colours of its own.
	char *css = g_strdup("");
	if (is_minimal && *parts[1] && *parts[2]) {
		g_free(css);
		css = g_strdup_printf(".ot-w%" G_GUINT64_FORMAT " headerbar { background: %s; color: %s; }\n", view->id, parts[1], parts[2]);
	}
	const char *before = g_object_get_data(G_OBJECT(view), "css");
	if (g_strcmp0(before, css) != 0) {
		gtk_css_provider_load_from_string(view->colors, css);
		g_object_set_data_full(G_OBJECT(view), "css", g_strdup(css), g_free);
	}
	g_free(css), g_strfreev(parts);
	show_parts(view);
}

static void name_pressed(GtkGestureClick *gesture, int times, double x, double y, OtView *view) {
	if (times != 2) return;
	gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
	ot_run(ot, "window_title");
}

static const char *own_icon(const char *name); // In gtk-both.h.

static void new_tab(GtkButton *button, OtView *view) {
	ot_run(ot, "new_tab");
	gtk_widget_grab_focus(GTK_WIDGET(view));
}

static GtkWidget *new_plus(OtView *view) {
	GtkWidget *plus = gtk_button_new_from_icon_name(own_icon("tab-new-symbolic"));
	gtk_widget_set_tooltip_text(plus, "New Tab");
	gtk_widget_set_focus_on_click(plus, FALSE);
	g_signal_connect(plus, "clicked", G_CALLBACK(new_tab), view);
	return plus;
}

static GtkWidget *make_menu_button(void) {
	GtkWidget *button = gtk_menu_button_new();
	gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(button), own_icon("open-menu-symbolic"));
	gtk_widget_set_tooltip_text(button, "Main Menu");
	return button;
}

// The title bar that has the tabs. An AdwHeaderBar would keep them in the middle, with as much room on its left as its buttons
// take on the right. This has the same names as one, so that themes find it.
static void make_compact(OtView *view) {
	view->compact = g_object_ref_sink(g_object_new(GTK_TYPE_BOX, "css-name", "headerbar", NULL));
	GtkWidget *handle = gtk_window_handle_new(), *heading = view->heading = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_hexpand(handle, TRUE);
	gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), heading);
	gtk_box_append(GTK_BOX(view->compact), handle);
	view->name = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(view->name), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(view->name), 28);
	gtk_widget_add_css_class(view->name, "heading");
	gtk_widget_set_tooltip_text(view->name, "Double-click to rename the window");
	GtkGesture *click = gtk_gesture_click_new();
	g_signal_connect(click, "pressed", G_CALLBACK(name_pressed), view);
	gtk_widget_add_controller(view->name, GTK_EVENT_CONTROLLER(click));
	// The tabs go after the name. What is empty after them is for holding the window.
	GtkWidget *grip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_size_request(grip, 24, -1);
	view->compact_button = make_menu_button();
	GtkWidget *all[] = {gtk_window_controls_new(GTK_PACK_START), new_plus(view), view->name, grip, view->compact_button, gtk_window_controls_new(GTK_PACK_END)};
	for (gsize it = 0; it < G_N_ELEMENTS(all); it++) {
		if (all[it] != grip) gtk_widget_set_valign(all[it], GTK_ALIGN_CENTER);
		gtk_box_append(GTK_BOX(heading), all[it]);
	}
	view->colors = gtk_css_provider_new();
	gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(view->colors), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
	char *name = g_strdup_printf("ot-w%" G_GUINT64_FORMAT, view->id);
	gtk_widget_add_css_class(GTK_WIDGET(view->window), name);
	g_free(name);
}

static GtkWidget *make_tabs(OtView *view) {
	view->tabs = adw.tab_view_new();
	gtk_widget_set_visible(view->tabs, FALSE);
	adw.tab_view_set_shortcuts(view->tabs, 0);
	g_signal_connect(view->tabs, "close-page", G_CALLBACK(tab_closing), view);
	g_signal_connect(view->tabs, "notify::selected-page", G_CALLBACK(tab_selected), view);
	g_signal_connect(view->tabs, "page-reordered", G_CALLBACK(tab_placed), view);
	g_signal_connect(view->tabs, "page-attached", G_CALLBACK(tab_placed), view);
	g_signal_connect(view->tabs, "create-window", G_CALLBACK(tab_leaving), view);
	GtkWidget *bar = view->bar = adw.tab_bar_new();
	adw.tab_bar_set_view(bar, view->tabs);
	// A click on a tab would take the keyboard from the terminal. GTK then has shortcuts of its own, and Control, Shift
	// and D is one for debugging.
	gtk_widget_set_can_focus(bar, FALSE);
	gtk_widget_set_hexpand(bar, TRUE);
	g_signal_connect_swapped(bar, "notify::tabs-revealed", G_CALLBACK(show_parts), view);
	show_bar(view);
	return bar;
}

static void answered(GtkWidget *dialog, const char *answer, gpointer id) {
	ot_answer(ot, GPOINTER_TO_SIZE(id), strcmp(answer, "close") == 0);
	OtView *view = view_of(GPOINTER_TO_SIZE(id));
	if (view) menu_closed(view);
}

static void ask(OtView *view, const char *text) {
	GtkWidget *dialog = adw.alert_dialog_new(text, "Closing this ends it, and what it hasn’t saved is lost.");
	adw.alert_dialog_add_response(dialog, "cancel", "_Cancel");
	adw.alert_dialog_add_response(dialog, "close", "C_lose");
	adw.alert_dialog_set_response_appearance(dialog, "close", RESPONSE_DESTRUCTIVE);
	adw.alert_dialog_set_default_response(dialog, "cancel");
	adw.alert_dialog_set_close_response(dialog, "cancel");
	g_signal_connect(dialog, "response", G_CALLBACK(answered), GSIZE_TO_POINTER(view->id));
	adw.dialog_present(dialog, GTK_WIDGET(view));
}

#define HAS_NEW_NAMES has_adw
#define PANELS
static const char PANEL_STYLE[];
#include "settings-gtk.h"

static GtkWidget *new_panel_window(GtkWidget *body) {
	GtkWidget *window = has_adw ? adw.application_window_new(application) : gtk_application_window_new(application);
	if (has_adw) {
		GtkWidget *frame = adw.toolbar_view_new();
		adw.toolbar_view_add_top_bar(frame, adw.header_bar_new());
		adw.toolbar_view_set_content(frame, body);
		adw.application_window_set_content(window, frame);
	} else {
		gtk_window_set_child(GTK_WINDOW(window), body);
	}
	return window;
}
#include "panels-gtk.h"
#include "web-gtk.h"

static GtkWidget *new_settings_window(GtkWidget *toolbar, GtkWidget *pages) {
	GtkWidget *window = has_adw ? adw.application_window_new(application) : gtk_application_window_new(application);
	if (has_adw) {
		GtkWidget *frame = adw.toolbar_view_new();
		adw.toolbar_view_add_top_bar(frame, adw.header_bar_new());
		adw.toolbar_view_add_top_bar(frame, toolbar);
		adw.toolbar_view_set_top_bar_style(frame, TOOLBAR_RAISED);
		adw.toolbar_view_set_content(frame, pages);
		adw.application_window_set_content(window, frame);
	} else {
		GtkWidget *box = new_box(GTK_ORIENTATION_VERTICAL, 0);
		add(box, toolbar);
		add(box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
		add(box, pages);
		gtk_window_set_titlebar(GTK_WINDOW(window), gtk_header_bar_new());
		gtk_window_set_child(GTK_WINDOW(window), box);
	}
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

static gboolean close_asked(GtkWindow *window, OtView *view) {
	ot_close(ot, view->id);
	return TRUE;
}

static void front_changed(GtkWindow *window, GParamSpec *spec, OtView *view) {
	// While a menu or a question is open, that has the keyboard.
	if (gtk_window_is_active(window) && !gtk_window_get_focus(window)) take_focus(view);
}

static void full_screen_changed(GtkWindow *window, GParamSpec *spec, OtView *view) {
	show_parts(view);
	ot_state(ot, view->id, "full", gtk_window_is_fullscreen(window));
}

static void maximized_changed(GtkWindow *window, GParamSpec *spec, OtView *view) {
	ot_state(ot, view->id, "maximized", gtk_window_is_maximized(window));
}

static void open_window(uint64_t id, int width, int height) {
	OtView *view = g_object_new(ot_view_get_type(), NULL);
	view->id = id;
	GtkWidget *window = has_adw ? adw.application_window_new(application) : gtk_application_window_new(application);
	GtkWidget *header = has_adw ? adw.header_bar_new() : gtk_header_bar_new();
	view->window = GTK_WINDOW(window);
	g_hash_table_insert(windows, GSIZE_TO_POINTER(id), view);
	view->header = header;
	// Panels lie over the terminal, or stand beside it.
	GtkWidget *room = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	view->over = gtk_overlay_new();
	view->side = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_overlay_set_child(GTK_OVERLAY(view->over), GTK_WIDGET(view));
	gtk_widget_set_hexpand(view->over, TRUE);
	gtk_box_append(GTK_BOX(room), view->over);
	gtk_box_append(GTK_BOX(room), view->side);

	GtkWidget *plus = new_plus(view), *button = view->button = make_menu_button();
	if (has_adw) make_compact(view);
	give_menu(view);

	gtk_widget_insert_action_group(window, "ot", G_ACTION_GROUP(actions));
	gtk_window_set_title(GTK_WINDOW(window), "openTerm2");
	gtk_window_set_icon_name(GTK_WINDOW(window), "openterm2");
	if (has_adw) {
		adw.header_bar_pack_start(header, plus);
		adw.header_bar_pack_end(header, button);
		GtkWidget *frame = view->frame = adw.toolbar_view_new(), *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		make_tabs(view);
		arrange_bars(view);
		gtk_box_append(GTK_BOX(content), view->tabs);
		gtk_box_append(GTK_BOX(content), room);
		adw.toolbar_view_set_content(frame, content);
		adw.application_window_set_content(window, frame);
	} else {
		gtk_header_bar_pack_start(GTK_HEADER_BAR(header), plus);
		gtk_header_bar_pack_end(GTK_HEADER_BAR(header), button);
		gtk_window_set_titlebar(GTK_WINDOW(window), header);
		gtk_window_set_child(GTK_WINDOW(window), room);
	}
	int bar;
	gtk_widget_measure(header, GTK_ORIENTATION_VERTICAL, -1, NULL, &bar, NULL, NULL);
	gtk_window_set_default_size(GTK_WINDOW(window), width, height + bar);
	g_signal_connect(window, "notify::fullscreened", G_CALLBACK(full_screen_changed), view);
	g_signal_connect(window, "notify::maximized", G_CALLBACK(maximized_changed), view);
	g_signal_connect(window, "close-request", G_CALLBACK(close_asked), view);
	g_signal_connect(window, "notify::is-active", G_CALLBACK(front_changed), view);
	gtk_window_present(GTK_WINDOW(window));
	take_focus(view);
}

// GTK asks a Wayland desktop for blur since 4.24, if the style of a window has it.
static bool can_blur(void) {
	GdkDisplay *display = gdk_display_get_default();
	return !gtk_check_version(4, 23, 3) && GDK_IS_WAYLAND_DISPLAY(display) && gdk_wayland_display_query_registry(display, "ext_background_effect_manager_v1");
}

// ---- Files, printing and the like ----

static void files_done(GObject *dialog, GAsyncResult *result, gpointer kind) {
	GString *paths = g_string_new("");
	char sign = GPOINTER_TO_INT(kind);
	GtkFileDialog *it = GTK_FILE_DIALOG(dialog);
	if (sign == '*') {
		GListModel *files = gtk_file_dialog_open_multiple_finish(it, result, NULL);
		for (guint at = 0; files && at < g_list_model_get_n_items(files); at++) {
			GFile *file = g_list_model_get_item(files, at);
			char *path = g_file_get_path(file);
			if (path) g_string_append_printf(paths, "%s%s", paths->len ? "\n" : "", path);
			g_free(path), g_object_unref(file);
		}
		g_clear_object(&files);
	} else {
		GFile *file = sign == '>' ? gtk_file_dialog_save_finish(it, result, NULL) : sign == '/' ? gtk_file_dialog_select_folder_finish(it, result, NULL) : gtk_file_dialog_open_finish(it, result, NULL);
		char *path = file ? g_file_get_path(file) : NULL;
		if (path) g_string_append(paths, path);
		g_free(path);
		g_clear_object(&file);
	}
	ot_file(ot, paths->str);
	g_string_free(paths, TRUE);
	OtView *view = front();
	if (view) menu_closed(view);
}

static void ask_file(const char *how) {
	GtkFileDialog *dialog = gtk_file_dialog_new();
	OtView *view = front();
	GtkWindow *window = view ? view->window : NULL;
	char sign = *how, **parts = g_strsplit(sign ? how + 1 : "", "|", 2);
	if (parts[0] && parts[1]) {
		GtkFileFilter *filter = gtk_file_filter_new();
		char **patterns = g_strsplit(parts[1], ";", -1);
		for (char **it = patterns; *it; it++) gtk_file_filter_add_pattern(filter, *it);
		gtk_file_filter_set_name(filter, parts[0]);
		GListStore *all = g_list_store_new(GTK_TYPE_FILE_FILTER);
		g_list_store_append(all, filter);
		gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(all));
		g_object_unref(all), g_object_unref(filter), g_strfreev(patterns);
	}
	gpointer kind = GINT_TO_POINTER((int)sign);
	if (sign == '>') {
		if (parts[0]) gtk_file_dialog_set_initial_name(dialog, parts[0]);
		gtk_file_dialog_save(dialog, window, NULL, files_done, kind);
	} else if (sign == '/') gtk_file_dialog_select_folder(dialog, window, NULL, files_done, kind);
	else if (sign == '*') gtk_file_dialog_open_multiple(dialog, window, NULL, files_done, kind);
	else gtk_file_dialog_open(dialog, window, NULL, files_done, kind);
	g_strfreev(parts);
	g_object_unref(dialog);
}

// Copies text so that other apps get it with its looks, if they want that.
static void copy_styled(GdkClipboard *clipboard, const char *text, size_t plain, size_t length) {
	char *own = g_strndup(text, plain);
	GBytes *html = g_bytes_new(text + plain, length - plain);
	GdkContentProvider *both[] = {gdk_content_provider_new_for_bytes("text/html", html), gdk_content_provider_new_typed(G_TYPE_STRING, own)};
	GdkContentProvider *all = gdk_content_provider_new_union(both, 2);
	gdk_clipboard_set_content(clipboard, all);
	g_object_unref(all), g_bytes_unref(html), g_free(own);
}

// The size of the window is that of its picture and of what is around it.
static void resize_window(OtView *view, int width, int height) {
	int more_x = gtk_widget_get_width(GTK_WIDGET(view->window)) - gtk_widget_get_width(GTK_WIDGET(view));
	int more_y = gtk_widget_get_height(GTK_WIDGET(view->window)) - gtk_widget_get_height(GTK_WIDGET(view));
	if (!gtk_window_is_maximized(view->window) && !gtk_window_is_fullscreen(view->window)) gtk_window_set_default_size(view->window, width + more_x, height + more_y);
}

static char *token; // For the next window that comes to the front.

static void style_window(OtView *view, const char *style, bool on) {
	if (strcmp(style, "hidden") == 0) {
		gtk_widget_set_visible(GTK_WIDGET(view->window), !on);
		return;
	}
	if (strcmp(style, "minimized") == 0) {
		if (on) gtk_window_minimize(view->window); else gtk_window_unminimize(view->window);
	} else if (strcmp(style, "maximized") == 0) {
		if (on) gtk_window_maximize(view->window); else gtk_window_unmaximize(view->window);
	}
	if (strstr(style, "bare")) {
		view->is_bare = on;
		arrange_bars(view);
		show_parts(view);
	}
	// Where a window is, is up to the desktop. Its size at an edge can still be right.
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(view->window));
	GdkMonitor *monitor = surface ? gdk_display_get_monitor_at_surface(gdk_display_get_default(), surface) : NULL;
	if (!on || !monitor) return;
	GdkRectangle screen;
	gdk_monitor_get_geometry(monitor, &screen);
	int width = gtk_widget_get_width(GTK_WIDGET(view->window)), height = gtk_widget_get_height(GTK_WIDGET(view->window));
	if (g_str_has_suffix(style, "_wide")) gtk_window_set_default_size(view->window, screen.width, height);
	if (g_str_has_suffix(style, "_tall")) gtk_window_set_default_size(view->window, width, screen.height);
}

// Paper: the lines of the text, in the font of the terminal.
struct sheet { char **lines; int count, on_page; };
static void begin_print(GtkPrintOperation *print, GtkPrintContext *context, struct sheet *sheet) {
	sheet->on_page = MAX(1, (int)(gtk_print_context_get_height(context) / 12));
	gtk_print_operation_set_n_pages(print, MAX(1, (sheet->count + sheet->on_page - 1) / sheet->on_page));
}
static void draw_print(GtkPrintOperation *print, GtkPrintContext *context, int page, struct sheet *sheet) {
	cairo_t *cairo = gtk_print_context_get_cairo_context(context);
	PangoLayout *layout = gtk_print_context_create_pango_layout(context);
	PangoFontDescription *font = pango_font_description_from_string("Monospace 8");
	pango_layout_set_font_description(layout, font);
	for (int it = 0; it < sheet->on_page && page * sheet->on_page + it < sheet->count; it++) {
		const char *line = sheet->lines[page * sheet->on_page + it];
		pango_layout_set_text(layout, line, -1);
		cairo_move_to(cairo, 0, it * 12);
		pango_cairo_show_layout(cairo, layout);
	}
	pango_font_description_free(font);
	g_object_unref(layout);
}
static void end_print(gpointer data, GClosure *closure) {
	struct sheet *sheet = data;
	g_strfreev(sheet->lines);
	g_free(sheet);
}
static void print_text(OtView *view, const char *html) {
	// Only the text goes on paper, since most terminals are light on dark.
	GRegex *tags = g_regex_new("<[^>]*>", 0, 0, NULL);
	char *bare = g_regex_replace(tags, html, -1, 0, "", 0, NULL);
	const char *const names[][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&amp;", "&"}};
	GString *text = g_string_new_take(bare);
	for (guint it = 0; it < G_N_ELEMENTS(names); it++) g_string_replace(text, names[it][0], names[it][1], 0);
	struct sheet *sheet = g_new0(struct sheet, 1);
	sheet->lines = g_strsplit(text->str, "\n", -1);
	sheet->count = g_strv_length(sheet->lines);
	GtkPrintOperation *print = gtk_print_operation_new();
	g_signal_connect(print, "begin-print", G_CALLBACK(begin_print), sheet);
	g_signal_connect_data(print, "draw-page", G_CALLBACK(draw_print), sheet, end_print, 0);
	gtk_print_operation_run(print, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, view->window, NULL);
	g_object_unref(print), g_string_free(text, TRUE), g_regex_unref(tags);
}

static void destroy(gpointer window) { gtk_window_destroy(window); }

static void pasted(GObject *clipboard, GAsyncResult *result, gpointer id) {
	char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, NULL);
	if (text) ot_paste(ot, GPOINTER_TO_SIZE(id), text, strlen(text));
	g_free(text);
}

static void asked(void *data, int request, uint64_t id, int64_t a, int64_t b, const char *text, size_t length) {
	static const char *const cursors[] = {"default", "text", "pointer", "col-resize", "row-resize"};
	OtView *view = view_of(id);
	GdkDisplay *display = gdk_display_get_default();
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
	case OT_REDRAW: if (view) gtk_widget_queue_draw(GTK_WIDGET(view)); break;
	case OT_OPEN: open_window(id, a, b); break;
	case OT_CLOSE:
		if (!view) break;
		// Its panels go with it.
		leave_window(view);
		if (panels) {
			GHashTableIter all;
			gpointer panel;
			g_hash_table_iter_init(&all, panels);
			while (g_hash_table_iter_next(&all, NULL, &panel)) if (((struct panel *)panel)->window == id && strcmp(((struct panel *)panel)->kind, "window") != 0) g_hash_table_iter_remove(&all);
		}
		g_hash_table_remove(windows, GSIZE_TO_POINTER(id));
		gtk_widget_set_visible(GTK_WIDGET(view->window), FALSE);
		// Later, since this may come from a tab that is just being dragged out of the window.
		g_idle_add_once(destroy, view->window);
		if (g_hash_table_size(windows) == 0 && settings.window) gtk_window_close(GTK_WINDOW(settings.window));
		break;
	case OT_TITLE: if (view) gtk_window_set_title(view->window, text); break;
	case OT_MENUS: if (!menu_idle) menu_idle = g_idle_add(fill_menu, NULL); break;
	case OT_COPY: gdk_clipboard_set_text(a == 1 ? gdk_display_get_primary_clipboard(display) : gdk_display_get_clipboard(display), text); break;
	case OT_PASTE:
		gdk_clipboard_read_text_async(a == 1 ? gdk_display_get_primary_clipboard(display) : gdk_display_get_clipboard(display), NULL,
			pasted, GSIZE_TO_POINTER(id));
		break;
	case OT_POINTER: if (view) gtk_widget_set_cursor_from_name(GTK_WIDGET(view), cursors[a]); break;
	case OT_URL: {
		GtkUriLauncher *launcher = gtk_uri_launcher_new(text);
		OtView *any = front();
		gtk_uri_launcher_launch(launcher, any ? any->window : NULL, NULL, NULL, NULL);
		g_object_unref(launcher);
		break;
	}
	case OT_FULL_SCREEN:
		if (!view) break;
		if (gtk_window_is_fullscreen(view->window)) gtk_window_unfullscreen(view->window);
		else gtk_window_fullscreen(view->window);
		break;
	case OT_BELL: if (view) gtk_widget_error_bell(GTK_WIDGET(view)); break;
	case OT_TABS: if (view && !view->tabs_idle) view->tabs_idle = g_idle_add_full(G_PRIORITY_HIGH_IDLE, sync_tabs, view, NULL); break;
	case OT_ASK: if (view) ask(view, text); break;
	case OT_CONTEXT: if (view) show_context(view, a, b); break;
	case OT_GROUND: if (view) show_ground(GTK_WIDGET(view->window), a); break;
	case OT_SHOW_SETTINGS: show_settings(); break;
	case OT_SETTINGS: {
		GHashTableIter all;
		gpointer each;
		g_hash_table_iter_init(&all, windows);
		while (g_hash_table_iter_next(&all, NULL, &each)) show_bar(each), arrange_bars(each);
		settings_changed();
		break;
	}
	case OT_PANEL: panel_changed(a, id); break;
	case OT_PANEL_GONE: panel_gone(a); break;
	case OT_TOKEN: g_free(token), token = g_strdup(text); break;
	case OT_RAISE:
		if (view && token) gtk_window_set_startup_id(view->window, token);
		g_clear_pointer(&token, g_free);
		if (view) gtk_window_present(view->window);
		break;
	case OT_RESIZE: if (view) resize_window(view, a, b); break;
	case OT_STYLE: if (view) style_window(view, text, a); break;
	case OT_ATTENTION:
		// GNOME marks a window that wants to come to the front, instead of letting it.
		if (view && a && !gtk_window_is_active(view->window)) gtk_window_present(view->window);
		break;
	case OT_FILE: ask_file(text); break;
	case OT_COPY_STYLED: copy_styled(gdk_display_get_clipboard(display), text, a, length); break;
	case OT_PRINT: if (view) print_text(view, text); break;
	case OT_WEB: do_in_page(a, view, text); break;
	case OT_POINTER_NAME: if (view) gtk_widget_set_cursor_from_name(GTK_WIDGET(view), text); break;
	case OT_AWAKE: {
		static guint cookie;
		if (cookie) gtk_application_uninhibit(application, cookie);
		OtView *any = front();
		cookie = a ? gtk_application_inhibit(application, any ? any->window : NULL, GTK_APPLICATION_INHIBIT_SUSPEND, "A command is running") : 0;
		break;
	}
	case OT_QUIT: g_application_quit(G_APPLICATION(application)); break;
	case OT_HIDE: {
		GHashTableIter all;
		gpointer each;
		g_hash_table_iter_init(&all, windows);
		while (g_hash_table_iter_next(&all, NULL, &each)) {
			gtk_widget_set_visible(GTK_WIDGET(((OtView *)each)->window), !a);
			if (!a) gtk_window_present(((OtView *)each)->window);
		}
		break;
	}
	case OT_SOUND: {
		GtkMediaStream *sound = gtk_media_file_new_for_filename(text);
		g_signal_connect(sound, "notify::ended", G_CALLBACK(g_object_unref), NULL);
		gtk_media_stream_play(sound);
		break;
	}
	}
}

static int count;
static char **arguments;

static void activated(GApplication *it, gpointer data) {
	windows = g_hash_table_new(NULL, NULL);
	watches = g_hash_table_new(NULL, NULL);
	menu = g_menu_new();
	actions = g_simple_action_group_new();
	ot = ot_start(asked, NULL, count, arguments, false);
	if (has_adw) ot_own_controls(ot);
	ot_own_panels(ot);
	ot_own_web(ot);
	ot_can_blur(ot, can_blur());
	add_style();
	add_icons();
	follow_font();
	ot_connect(ot);
	ot_open(ot);
}

int main(int own_count, char **own_arguments) {
	count = own_count, arguments = own_arguments;
	g_set_prgname("openterm2");
	g_set_application_name("openTerm2");
	// Without a name of its own, windows have the program's, and that is the one of openterm2.desktop. GNOME finds the
	// app's icon by it.
	application = gtk_application_new(NULL, G_APPLICATION_NON_UNIQUE);
	g_signal_connect(application, "startup", G_CALLBACK(start_adw), NULL);
	g_signal_connect(application, "activate", G_CALLBACK(activated), NULL);
	int status = g_application_run(G_APPLICATION(application), 0, NULL);
	if (ot) ot_end(ot);
	return status;
}
