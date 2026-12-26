// The settings window with GTK 4 or 3, in the layout of iTerm2's: a toolbar of pages, and tabs on the edge of a frame. The
// core describes what is in it, and this makes a widget for each line. It needs `ot`, `held` and `latin`, and that
// `new_settings_window` puts the toolbar and the pages into a window.
#pragma once
#include "gtk-both.h"

static GtkWidget *new_settings_window(GtkWidget *toolbar, GtkWidget *pages);

enum { KIND, NAME, VALUE, ON, LABEL, MORE, ABOUT, FIELDS };

// One line of the description, and what shows it.
struct item {
	char **fields;
	GtkWidget *widget, *other; // The control, and a second one: a check box, the second well of a pair, or a number.
	GtkWidget *row;            // What to light up when it was searched for.
	int page, tab;
};

static struct {
	GtkWidget *window, *toolbar, *pages, *search, *found, *results;
	GPtrArray *items, *tools, *tabs; // Items, buttons of the toolbar, and for each page the stack of its tabs, if any.
	char *shape;                     // The description without its values. The widgets stay while this does.
	bool is_filling;
	guint idle;
	struct item *recording; // The shortcut that waits for a key.
} settings;

static void change(const char *name, const char *value) {
	if (!settings.is_filling) ot_set(ot, name, value);
}

// ---- Icons ----

#define ICON 26

// The picture of a page in its text's colour. Free the pixels.
static guint32 *icon_pixels(const char *name, const GdkRGBA *color, int side) {
	guint32 argb = 0xff000000u | (guint32)(color->red * 255 + 0.5) << 16 | (guint32)(color->green * 255 + 0.5) << 8 | (guint32)(color->blue * 255 + 0.5);
	guint32 *pixels = g_malloc_n((gsize)side * side, 4);
	ot_icon(name, side, argb, pixels);
	return pixels;
}

#if GTK_MAJOR_VERSION == 4
typedef struct { GtkWidget parent; const char *name; int side; } OtIcon;
typedef GtkWidgetClass OtIconClass;
G_DEFINE_TYPE(OtIcon, ot_icon_widget, GTK_TYPE_WIDGET)

static void icon_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
	GtkNative *native = gtk_widget_get_native(widget);
	double scale = native ? gdk_surface_get_scale(gtk_native_get_surface(native)) : 1;
	int points = ((OtIcon *)widget)->side, side = ceil(points * scale);
	GdkRGBA color;
	gtk_widget_get_color(widget, &color);
	GBytes *bytes = g_bytes_new_take(icon_pixels(((OtIcon *)widget)->name, &color, side), (gsize)side * side * 4);
	GdkTexture *texture = gdk_memory_texture_new(side, side, GDK_MEMORY_B8G8R8A8_PREMULTIPLIED, bytes, side * 4);
	gtk_snapshot_push_opacity(snapshot, color.alpha);
	gtk_snapshot_append_texture(snapshot, texture, &GRAPHENE_RECT_INIT(0, 0, side / scale, side / scale));
	gtk_snapshot_pop(snapshot);
	g_object_unref(texture);
	g_bytes_unref(bytes);
}

static void icon_measure(GtkWidget *widget, GtkOrientation way, int other, int *least, int *natural, int *a, int *b) { *least = *natural = ((OtIcon *)widget)->side; }
static void ot_icon_widget_class_init(OtIconClass *class) { class->snapshot = icon_snapshot, class->measure = icon_measure; }
static void ot_icon_widget_init(OtIcon *icon) { icon->side = ICON; }

static GtkWidget *new_icon(const char *name) {
	OtIcon *icon = g_object_new(ot_icon_widget_get_type(), NULL);
	icon->name = name;
	gtk_widget_set_halign(GTK_WIDGET(icon), GTK_ALIGN_CENTER);
	return GTK_WIDGET(icon);
}
static void size_icon(GtkWidget *icon, int side) { ((OtIcon *)icon)->side = side; }
#else
static gboolean draw_icon(GtkWidget *widget, cairo_t *cairo, char *name) {
	int points, scale = gtk_widget_get_scale_factor(widget);
	gtk_widget_get_size_request(widget, &points, NULL);
	int side = points * scale;
	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	GdkRGBA color;
	gtk_style_context_get_color(context, gtk_style_context_get_state(context), &color);
	guint32 *pixels = icon_pixels(name, &color, side);
	cairo_surface_t *surface = cairo_image_surface_create_for_data((unsigned char *)pixels, CAIRO_FORMAT_ARGB32, side, side, side * 4);
	cairo_surface_set_device_scale(surface, scale, scale);
	cairo_set_source_surface(cairo, surface, 0, 0);
	cairo_paint_with_alpha(cairo, color.alpha);
	cairo_surface_destroy(surface);
	g_free(pixels);
	return TRUE;
}

static GtkWidget *new_icon(const char *name) {
	GtkWidget *icon = gtk_drawing_area_new();
	gtk_widget_set_size_request(icon, ICON, ICON);
	gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
	g_signal_connect(icon, "draw", G_CALLBACK(draw_icon), (gpointer)name);
	return icon;
}
static void size_icon(GtkWidget *icon, int side) {
	gtk_widget_set_size_request(icon, side, side);
	gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
}
#endif

// ---- What the controls do ----

static void on_check(struct item *item) { change(item->fields[NAME], is_checked(item->widget) ? "yes" : "no"); }

static void on_radio(GtkWidget *radio, struct item *item) {
	if (is_checked(radio)) change(item->fields[NAME], g_object_get_data(G_OBJECT(radio), "value"));
}

static void on_choice(struct item *item) {
	char **values = g_object_get_data(G_OBJECT(item->widget), "values");
	int at = chosen_in(item->widget);
	if (at >= 0) change(item->fields[NAME], values[at]);
}

static char *spell_number(double value) {
	char text[G_ASCII_DTOSTR_BUF_SIZE];
	return g_strdup(g_ascii_formatd(text, sizeof text, value == floor(value) ? "%.0f" : "%.1f", value));
}

static void on_number(GtkAdjustment *number, struct item *item) {
	char *text = spell_number(gtk_adjustment_get_value(number));
	change(item->fields[NAME], text);
	g_free(text);
}

static void on_text(struct item *item) {
	const char *text = text_in(item->widget);
	if (strcmp(text, item->fields[VALUE]) != 0) change(item->fields[NAME], text);
}
// A field that goes away with the keyboard says so late, when its item may be gone, so this looks for it.
static void text_left(GtkWidget *entry) {
	for (guint it = 0; settings.items && it < settings.items->len; it++) {
		struct item *item = settings.items->pdata[it];
		if (item->widget == entry) return on_text(item);
	}
}

static void on_ask(struct item *item) {
	const char *text = text_in(item->widget);
	if (*text) change(item->fields[NAME], text);
	set_text(item->widget, "");
}

static void on_color(GtkWidget *well) {
	GdkRGBA color = color_in(well);
	char text[16];
	g_snprintf(text, sizeof text, "#%02x%02x%02x", (int)(color.red * 255 + 0.5), (int)(color.green * 255 + 0.5), (int)(color.blue * 255 + 0.5));
	change(g_object_get_data(G_OBJECT(well), "name"), text);
}

static void on_maybe(struct item *item) {
	if (is_checked(item->other)) on_color(item->widget);
	else change(item->fields[NAME], "");
}

static void on_button(struct item *item) { change(item->fields[NAME], item->fields[VALUE]); }

static void on_row(GtkListBox *list, GtkListBoxRow *row, struct item *item) {
	if (row) change(item->fields[NAME], g_object_get_data(G_OBJECT(row), "value"));
}

static void file_chosen_plain(char sign, const char *path, char *name) {
	ot_set(ot, name, path);
	g_free(name);
}

static void file_chosen(char sign, const char *path, char *name) {
	char *value = sign ? g_strdup_printf("%c%s", sign, path) : g_strdup(path);
	ot_set(ot, name, value);
	g_free(value);
}

static void on_file(struct item *item) {
	ask_path(GTK_WINDOW(settings.window), '<', item->fields[LABEL], item->fields[MORE], file_chosen_plain, g_strdup(item->fields[NAME]));
}

static void on_folder(struct item *item) {
	ask_path(GTK_WINDOW(settings.window), 0, "Choose a Folder", NULL, file_chosen, g_strdup(item->fields[NAME]));
}

static void on_menu(GSimpleAction *action, GVariant *target, gpointer data) {
	char **parts = g_strsplit(g_variant_get_string(target, NULL), "\n", 2);
	bool reads = strcmp(parts[1], "<") == 0, writes = strcmp(parts[1], ">") == 0;
	if (reads || writes)
		ask_path(GTK_WINDOW(settings.window), *parts[1], reads ? "Import Colors" : "Export Colors", writes ? "Colors.itermcolors" : NULL, file_chosen, g_strdup(parts[0]));
	else change(parts[0], parts[1]);
	g_strfreev(parts);
}

// ---- Shortcuts ----

static void show_key(struct item *item) {
	bool is_recording = settings.recording == item;
	gtk_button_set_label(GTK_BUTTON(item->widget), is_recording ? "Press a key…" : *item->fields[VALUE] ? item->fields[VALUE] : "—");
	if (is_recording) add_class(item->widget, "ot-recording");
	else remove_class(item->widget, "ot-recording");
}

static void record(struct item *item) {
	struct item *before = settings.recording;
	settings.recording = item;
	if (before) show_key(before);
	if (item) show_key(item);
}
// Whoever goes somewhere else doesn't want to press a key any more.
static void key_left(GtkWidget *button) { if (settings.recording && settings.recording->widget == button) record(NULL); }
static void on_key_button(struct item *item) { record(settings.recording == item ? NULL : item); }

// A key for the shortcut that waits for one. Returns whether it was used.
static bool record_key(guint sym, guint code, uint32_t bits) {
	if (!settings.recording) return false;
	if ((sym >= GDK_KEY_Shift_L && sym <= GDK_KEY_Hyper_R) || sym == GDK_KEY_ISO_Level3_Shift || sym == GDK_KEY_ISO_Left_Tab) return true;
	struct item *item = settings.recording;
	char *text = bits == 0 && sym == GDK_KEY_BackSpace ? NULL : ot_shortcut(latin(settings.window, code, sym), bits);
	if (sym == GDK_KEY_Escape && bits == 0) {
		record(NULL);
	} else if (text && !*text) {
		gtk_widget_error_bell(settings.window);
	} else {
		record(NULL);
		ot_set(ot, item->fields[NAME], text ? text : "none");
	}
	if (text) ot_free(text);
	return true;
}

// Keys that nothing in the window has used.
static bool spare_key(guint sym, uint32_t bits) {
	bool closes = (sym == GDK_KEY_Escape && !bits) || (sym == GDK_KEY_w && bits == OT_CONTROL);
	if (closes) gtk_window_close(GTK_WINDOW(settings.window));
	return closes;
}

#if GTK_MAJOR_VERSION == 4
static gboolean first_key(GtkEventControllerKey *keys, guint sym, guint code, GdkModifierType state, gpointer data) { return record_key(sym, code, held(state)); }
static gboolean last_key(GtkEventControllerKey *keys, guint sym, guint code, GdkModifierType state, gpointer data) { return spare_key(sym, held(state)); }
static void take_keys(GtkWidget *window) {
	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect(keys, "key-pressed", G_CALLBACK(first_key), NULL);
	gtk_widget_add_controller(window, keys);
	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(last_key), NULL);
	gtk_widget_add_controller(window, keys);
}
#else
static gboolean window_key(GtkWidget *window, GdkEventKey *event, gpointer data) {
	uint32_t bits = held(event->state);
	return record_key(event->keyval, event->hardware_keycode, bits) || gtk_window_propagate_key_event(GTK_WINDOW(window), event) || spare_key(event->keyval, bits);
}
static void take_keys(GtkWidget *window) { g_signal_connect(window, "key-press-event", G_CALLBACK(window_key), NULL); }
#endif

// ---- Values ----

static void set_well(GtkWidget *well, const char *value) {
	GdkRGBA color, old = color_in(well);
	if (gdk_rgba_parse(&color, value) && !gdk_rgba_equal(&color, &old)) set_color(well, &color);
}

static char *area_text(GtkWidget *widget) {
	GtkTextIter from, to;
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
	gtk_text_buffer_get_bounds(buffer, &from, &to);
	return gtk_text_buffer_get_text(buffer, &from, &to, FALSE);
}
// It is saved with every change, since a text with lines has no Return that ends it.
static void on_area(struct item *item) {
	char *text = area_text(item->widget), *line = g_strdelimit(g_strdup(text), "\n", '\x1e');
	change(item->fields[NAME], line);
	g_free(text), g_free(line);
}

static void fill(struct item *item) {
	const char *kind = item->fields[KIND], *value = item->fields[VALUE];
	GtkWidget *widget = item->widget;
	if (!widget) return;
	gtk_widget_set_sensitive(item->row ? item->row : widget, *item->fields[ON] == '1');
	if (strcmp(kind, "check") == 0) {
		set_checked(widget, strcmp(value, "yes") == 0);
	} else if (strcmp(kind, "radio") == 0) {
		GList *all = children_of(widget);
		for (GList *it = all; it; it = it->next) if (strcmp(g_object_get_data(it->data, "value"), value) == 0) set_checked(it->data, true);
		g_list_free(all);
	} else if (strcmp(kind, "choice") == 0) {
		char **values = g_object_get_data(G_OBJECT(widget), "values");
		for (int it = 0; values[it]; it++) if (strcmp(values[it], value) == 0 && chosen_in(widget) != it) choose_in(widget, it);
	} else if (strcmp(kind, "number") == 0) {
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(widget), g_ascii_strtod(value, NULL));
	} else if (strcmp(kind, "slider") == 0) {
		gtk_range_set_value(GTK_RANGE(widget), g_ascii_strtod(value, NULL));
		if (item->other) {
			char *text = g_strdup_printf("%s %%", value);
			gtk_label_set_text(GTK_LABEL(item->other), text);
			g_free(text);
		}
	} else if (strcmp(kind, "area") == 0) {
		char *lines = g_strdelimit(g_strdup(value), "\x1e", '\n');
		GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
		char *old = area_text(widget);
		if (!has_keyboard(widget) && strcmp(old, lines) != 0) gtk_text_buffer_set_text(buffer, lines, -1);
		g_free(old), g_free(lines);
	} else if (strcmp(kind, "text") == 0 || strcmp(kind, "folder") == 0 || strcmp(kind, "file") == 0 || strcmp(kind, "raw") == 0) {
		// What somebody is typing stays.
		if (!has_keyboard(widget) && strcmp(text_in(widget), value) != 0) set_text(widget, value);
	} else if (strcmp(kind, "color") == 0 || strcmp(kind, "maybe") == 0) {
		set_well(widget, value);
		if (item->other) set_checked(item->other, *item->fields[MORE] == '1');
	} else if (strcmp(kind, "pair") == 0) {
		char **values = g_strsplit(value, ",", 2);
		set_well(widget, values[0]), set_well(item->other, values[1]);
		g_strfreev(values);
	} else if (strcmp(kind, "key") == 0) {
		show_key(item);
	} else if (strcmp(kind, "list") == 0) {
		GList *all = children_of(widget);
		for (GList *it = all; it; it = it->next)
			if (GTK_IS_LIST_BOX_ROW(it->data) && strcmp(g_object_get_data(it->data, "value"), value) == 0) gtk_list_box_select_row(GTK_LIST_BOX(widget), it->data);
		g_list_free(all);
	} else if (strcmp(kind, "title") == 0 || strcmp(kind, "note") == 0) {
		gtk_label_set_text(GTK_LABEL(widget), item->fields[LABEL]);
	} else if (strcmp(kind, "button") == 0) {
		gtk_widget_set_tooltip_text(widget, *item->fields[ABOUT] ? item->fields[ABOUT] : NULL);
	}
}

// ---- Widgets ----

static GtkWidget *new_label(const char *text, const char *class) {
	GtkWidget *label = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	if (class) add_class(label, class);
	return label;
}

static GtkWidget *new_box(GtkOrientation way, int gap) { return gtk_box_new(way, gap); }

// "a=A|b=B" as values, with their labels in `labels`.
static char **split_options(const char *text, char ***labels) {
	char **parts = g_strsplit(text, "|", -1), **values = g_new0(char *, g_strv_length(parts) + 1);
	*labels = g_new0(char *, g_strv_length(parts) + 1);
	for (int it = 0; parts[it]; it++) {
		char *middle = strchr(parts[it], '=');
		values[it] = middle ? g_strndup(parts[it], middle - parts[it]) : g_strdup(parts[it]);
		(*labels)[it] = g_strdup(middle ? middle + 1 : parts[it]);
	}
	g_strfreev(parts);
	return values;
}

static GtkWidget *new_well(const char *name, const char *about) {
	GtkWidget *well = new_color_button();
	add_class(well, "ot-well");
	gtk_widget_set_halign(well, GTK_ALIGN_START);
	gtk_widget_set_valign(well, GTK_ALIGN_CENTER);
	call_it(well, about);
	g_object_set_data_full(G_OBJECT(well), "name", g_strdup(name), g_free);
	g_signal_connect_swapped(well, COLORED, G_CALLBACK(on_color), well);
	return well;
}

static GtkWidget *new_entry(struct item *item, const char *hint) {
	GtkWidget *entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(entry), hint);
	gtk_widget_set_hexpand(entry, TRUE);
	return entry;
}

// Text is used once it is complete.
static void take_text(GtkWidget *entry, struct item *item) {
	g_signal_connect_swapped(entry, "activate", G_CALLBACK(on_text), item);
	when_left(entry, text_left);
}

// A list in a frame, which scrolls.
static GtkWidget *new_list(GtkWidget *list, int height) {
	GtkWidget *scroller = new_scroller(true);
	put_in(scroller, list);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroller), height);
	add_class(scroller, "ot-list");
	gtk_widget_set_vexpand(scroller, TRUE);
	return scroller;
}

// Makes an item's control. What stands before it, if anything, is in `label`.
static GtkWidget *make(struct item *item, GtkWidget **label) {
	char **fields = item->fields, **labels = NULL, **values = NULL;
	const char *kind = fields[KIND], *text = fields[LABEL];
	GtkWidget *whole = NULL;
	if (strcmp(kind, "check") == 0) {
		whole = item->widget = gtk_check_button_new_with_label(text);
		g_signal_connect_swapped(whole, TOGGLED, G_CALLBACK(on_check), item);
		return whole;
	}
	if (strcmp(kind, "title") == 0) return item->widget = new_label(text, "ot-title");
	if (strcmp(kind, "note") == 0) {
		whole = item->widget = new_label(text, "dim-label");
		g_object_set(whole, "wrap", TRUE, NULL);
		gtk_label_set_max_width_chars(GTK_LABEL(whole), 80);
		return whole;
	}
	if (*text && strcmp(kind, "button") != 0 && strcmp(kind, "menu") != 0) *label = new_label(text, NULL);

	if (strcmp(kind, "radio") == 0) {
		values = split_options(fields[MORE], &labels);
		whole = item->widget = new_box(strlen(fields[MORE]) < 52 ? GTK_ORIENTATION_HORIZONTAL : GTK_ORIENTATION_VERTICAL, strlen(fields[MORE]) < 52 ? 16 : 4);
		GtkWidget *first = NULL;
		for (int it = 0; values[it]; it++) {
			GtkWidget *radio = new_radio(first, labels[it]);
			if (!first) first = radio;
			g_object_set_data_full(G_OBJECT(radio), "value", g_strdup(values[it]), g_free);
			g_signal_connect(radio, TOGGLED, G_CALLBACK(on_radio), item);
			add(whole, radio);
		}
	} else if (strcmp(kind, "choice") == 0) {
		values = split_options(fields[MORE], &labels);
		whole = item->widget = new_choice(labels);
		g_object_set_data_full(G_OBJECT(whole), "values", g_steal_pointer(&values), (GDestroyNotify)g_strfreev);
		gtk_widget_set_halign(whole, GTK_ALIGN_START);
		g_signal_connect_swapped(whole, CHOSEN, G_CALLBACK(on_choice), item);
	} else if (strcmp(kind, "number") == 0 || strcmp(kind, "slider") == 0) {
		char **parts = g_strsplit(fields[MORE], "|", -1);
		double least = g_ascii_strtod(parts[0], NULL), most = g_ascii_strtod(parts[1], NULL);
		GtkAdjustment *number = gtk_adjustment_new(least, least, most, 1, 10, 0);
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 8);
		if (*kind == 'n') {
			item->widget = gtk_spin_button_new(number, 1, strcmp(fields[NAME], "size") == 0 ? 1 : 0);
			add(whole, item->widget);
			if (*parts[2]) add(whole, new_label(parts[2], NULL));
		} else {
			bool has_number = strcmp(parts[3], "%") == 0;
			item->widget = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, number);
			gtk_widget_set_size_request(item->widget, 190, -1);
			gtk_scale_set_draw_value(GTK_SCALE(item->widget), FALSE);
			if (*parts[2]) add(whole, new_label(parts[2], "dim-label"));
			add(whole, item->widget);
			if (*parts[3]) {
				GtkWidget *end = new_label(has_number ? "" : parts[3], "dim-label");
				if (has_number) item->other = end;
				add(whole, end);
			}
		}
		g_signal_connect(number, "value-changed", G_CALLBACK(on_number), item);
		g_strfreev(parts);
	} else if (strcmp(kind, "text") == 0 || strcmp(kind, "raw") == 0) {
		whole = item->widget = new_entry(item, fields[MORE]);
		take_text(whole, item);
	} else if (strcmp(kind, "area") == 0) {
		item->widget = gtk_text_view_new();
		gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(item->widget), GTK_WRAP_WORD_CHAR);
		gtk_text_view_set_monospace(GTK_TEXT_VIEW(item->widget), TRUE);
		g_signal_connect_swapped(gtk_text_view_get_buffer(GTK_TEXT_VIEW(item->widget)), "changed", G_CALLBACK(on_area), item);
		whole = new_scroller(true);
		put_in(whole, item->widget);
		gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(whole), 110);
		gtk_widget_set_hexpand(whole, TRUE);
	} else if (strcmp(kind, "file") == 0) {
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 6);
		item->widget = new_entry(item, "");
		take_text(item->widget, item);
		GtkWidget *button = gtk_button_new_with_label("Choose…");
		g_signal_connect_swapped(button, "clicked", G_CALLBACK(on_file), item);
		add(whole, item->widget);
		add(whole, button);
	} else if (strcmp(kind, "folder") == 0 || strcmp(kind, "ask") == 0) {
		char **parts = g_strsplit(fields[MORE], "|", 2);
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 6);
		item->widget = new_entry(item, parts[0]);
		GtkWidget *button = gtk_button_new_with_label(*kind == 'f' ? "Choose…" : parts[1]);
		if (*kind == 'f') take_text(item->widget, item);
		else g_signal_connect_swapped(item->widget, "activate", G_CALLBACK(on_ask), item);
		g_signal_connect_swapped(button, "clicked", *kind == 'f' ? G_CALLBACK(on_folder) : G_CALLBACK(on_ask), item);
		add(whole, item->widget);
		add(whole, button);
		g_strfreev(parts);
	} else if (strcmp(kind, "color") == 0) {
		whole = item->widget = new_well(fields[NAME], text);
	} else if (strcmp(kind, "maybe") == 0) {
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 4);
		item->widget = new_well(fields[NAME], text);
		item->other = gtk_check_button_new();
		gtk_widget_set_valign(item->other, GTK_ALIGN_CENTER);
		call_it(item->other, text);
		g_object_bind_property(item->other, "active", item->widget, "sensitive", G_BINDING_SYNC_CREATE);
		g_signal_connect_swapped(item->other, TOGGLED, G_CALLBACK(on_maybe), item);
		add(whole, item->widget);
		add(whole, item->other);
	} else if (strcmp(kind, "pair") == 0) {
		char **names = g_strsplit(fields[NAME], ",", 2);
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 10);
		add(whole, item->widget = new_well(names[0], text));
		add(whole, item->other = new_well(names[1], text));
		g_strfreev(names);
	} else if (strcmp(kind, "heads") == 0) {
		char **parts = g_strsplit(fields[MORE], "|", -1);
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 10);
		for (char **part = parts; *part; part++) {
			GtkWidget *head = new_label(*part, "dim-label");
			gtk_label_set_xalign(GTK_LABEL(head), 0.5);
			gtk_widget_set_size_request(head, 56, -1);
			add(whole, head);
		}
		g_strfreev(parts);
	} else if (strcmp(kind, "button") == 0) {
		whole = item->widget = gtk_button_new_with_label(text);
		if (g_utf8_strlen(text, -1) == 1) add_class(whole, "ot-sign");
		g_signal_connect_swapped(whole, "clicked", G_CALLBACK(on_button), item);
	} else if (strcmp(kind, "menu") == 0) {
		values = split_options(fields[MORE], &labels);
		GMenu *menu = g_menu_new(), *section = g_menu_new();
		for (int it = 0; values[it]; it++) {
			if (strcmp(values[it], "-") == 0) {
				g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
				g_object_unref(section);
				section = g_menu_new();
				continue;
			}
			char *target = g_strdup_printf("%s\n%s", fields[NAME], values[it]);
			GMenuItem *entry = g_menu_item_new(labels[it], NULL);
			g_menu_item_set_action_and_target(entry, "set.menu", "s", target);
			g_menu_append_item(section, entry);
			g_object_unref(entry);
			g_free(target);
		}
		g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
		g_object_unref(section);
		whole = item->widget = new_menu_button(text);
		gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(whole), G_MENU_MODEL(menu));
		g_object_unref(menu);
	} else if (strcmp(kind, "list") == 0) {
		values = split_options(fields[MORE], &labels);
		item->widget = gtk_list_box_new();
		for (int it = 0; values[it] && *fields[MORE]; it++) {
			GtkWidget *row = gtk_list_box_row_new(), *name = new_label(labels[it], NULL);
			gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
			put_in(row, name);
			g_object_set_data_full(G_OBJECT(row), "value", g_strdup(values[it]), g_free);
			gtk_list_box_insert(GTK_LIST_BOX(item->widget), row, -1);
		}
		g_signal_connect(item->widget, "row-selected", G_CALLBACK(on_row), item);
		call_it(item->widget, text);
		GtkWidget *head = new_label(text, "ot-head");
		whole = new_box(GTK_ORIENTATION_VERTICAL, 0);
		add(whole, head);
		add(whole, new_list(item->widget, 180));
		*label = NULL;
	}
	g_strfreev(values);
	g_strfreev(labels);
	return whole;
}

// ---- Pages ----

static bool is_kind(struct item *item, const char *kind) { return strcmp(item->fields[KIND], kind) == 0; }

static GtkWidget *new_grid(void) {
	GtkWidget *grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	return grid;
}

// Whether a shortcut stands among other settings, and not in a long list of them, which is a table.
static bool is_single_key(guint at) {
	guint from = at, to = at;
	while (from > 0 && is_kind(settings.items->pdata[from - 1], "key")) from--;
	while (to < settings.items->len && is_kind(settings.items->pdata[to], "key")) to++;
	return to > at && to - from < 4;
}

static GtkWidget *new_key_button(struct item *item) {
	GtkWidget *button = item->widget = gtk_button_new();
	add_class(button, "ot-key");
	g_signal_connect_swapped(button, "clicked", G_CALLBACK(on_key_button), item);
	when_left(button, key_left);
	return button;
}

// Puts the items from `at` on into a page's frame, until the next tab or page. Returns where it stopped.
static guint make_form(GtkWidget *box, guint at, int page, int tab) {
	GtkWidget *grid = new_grid(), *columns = NULL, *buttons = NULL, *list = NULL, *table = NULL;
	int row = 0;
	add(box, grid);
	for (; at < settings.items->len; at++) {
		struct item *item = settings.items->pdata[at];
		item->page = page, item->tab = tab;
		if (is_kind(item, "page") || is_kind(item, "tab") || is_kind(item, "main")) break;
		if (is_kind(item, "column") || is_kind(item, "end")) {
			bool is_end = is_kind(item, "end");
			grid = new_grid(), row = 0;
			if (is_end || !columns) {
				if (is_end) add(box, grid), columns = NULL;
				else add(box, columns = new_box(GTK_ORIENTATION_HORIZONTAL, 34));
			}
			if (!is_end) add(columns, grid);
			continue;
		}
		// Shortcuts and plain settings are in tables.
		bool is_single = is_single_key(at);
		if ((is_kind(item, "key") && !is_single) || is_kind(item, "raw")) {
			bool is_key = is_kind(item, "key");
			if (!list) {
				list = gtk_list_box_new();
				gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
				GtkWidget *head = new_box(GTK_ORIENTATION_HORIZONTAL, 12), *first = new_label(is_key ? "Key Combination" : "Setting", "ot-head");
				gtk_widget_set_size_request(first, 210, -1);
				add(head, first);
				add(head, new_label(is_key ? "Action" : "Value", "ot-head"));
				table = new_box(GTK_ORIENTATION_VERTICAL, 0);
				add(table, head);
				add(table, new_list(list, 300));
				gtk_widget_set_hexpand(table, TRUE);
				gtk_grid_attach(GTK_GRID(grid), table, 0, row++, 2, 1);
			}
			GtkWidget *line = new_box(GTK_ORIENTATION_HORIZONTAL, 12), *left, *right;
			if (is_key) {
				left = new_key_button(item);
				right = new_label(item->fields[LABEL], NULL);
			} else {
				GtkWidget *none = NULL;
				left = new_label(item->fields[NAME], NULL);
				right = make(item, &none);
				if (none) g_object_unref(g_object_ref_sink(none));
			}
			gtk_widget_set_size_request(left, 200, -1);
			add(line, left);
			add(line, right);
			GtkWidget *holder = new_plain_row(line);
			gtk_list_box_insert(GTK_LIST_BOX(list), holder, -1);
			item->row = holder;
			continue;
		}
		GtkWidget *label = NULL, *control;
		if (is_kind(item, "title") && list && strcmp(((struct item *)settings.items->pdata[at - 1])->fields[KIND], "raw") == 0) {
			// The table goes on below its next heading.
			GtkWidget *holder = new_plain_row(make(item, &label));
			gtk_list_box_insert(GTK_LIST_BOX(list), holder, -1);
			continue;
		}
		if (is_single) {
			label = new_label(item->fields[LABEL], NULL);
			control = new_key_button(item);
			gtk_widget_set_halign(control, GTK_ALIGN_START);
			gtk_widget_set_size_request(control, 200, -1);
		} else control = make(item, &label);
		if (!control) continue;
		list = NULL;
		item->row = control;
		if (*item->fields[ABOUT]) gtk_widget_set_tooltip_text(control, item->fields[ABOUT]);
		if (is_kind(item, "button") || is_kind(item, "menu")) {
			// Buttons are beside each other.
			if (!buttons) gtk_grid_attach(GTK_GRID(grid), buttons = new_box(GTK_ORIENTATION_HORIZONTAL, 6), 0, row++, 2, 1);
			add(buttons, control);
			gtk_widget_set_margin_top(buttons, 6);
			continue;
		}
		buttons = NULL;
		if (is_kind(item, "title") && row > 0) gtk_widget_set_margin_top(control, 10);
		if (label) {
			gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
			gtk_grid_attach(GTK_GRID(grid), control, 1, row++, 1, 1);
			// Its label is as dull as itself.
			g_object_bind_property(control, "sensitive", label, "sensitive", G_BINDING_SYNC_CREATE);
			if (*item->fields[ABOUT]) gtk_widget_set_tooltip_text(label, item->fields[ABOUT]);
		} else if (is_kind(item, "heads")) {
			gtk_grid_attach(GTK_GRID(grid), control, 1, row++, 1, 1);
		} else {
			if (is_kind(item, "folder") || is_kind(item, "text")) gtk_widget_set_margin_start(control, 26);
			gtk_grid_attach(GTK_GRID(grid), control, 0, row++, 2, 1);
		}
	}
	return at;
}

// What a form stands in: it scrolls if the window is small.
static GtkWidget *new_page(GtkWidget **box) {
	*box = new_box(GTK_ORIENTATION_VERTICAL, 14);
	add_class(*box, "ot-form");
	GtkWidget *scroller = new_scroller(false);
	put_in(scroller, *box);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
	return scroller;
}

static void on_tool(GtkToggleButton *tool, gpointer page) {
	if (!gtk_toggle_button_get_active(tool)) return;
	record(NULL);
	char name[8];
	g_snprintf(name, sizeof name, "%d", GPOINTER_TO_INT(page));
	gtk_stack_set_visible_child_name(GTK_STACK(settings.pages), name);
}

static GtkWidget *new_tool(struct item *item, int page) {
	GtkWidget *tool = new_tool_button(settings.tools->len ? settings.tools->pdata[0] : NULL), *box = new_box(GTK_ORIENTATION_VERTICAL, 2);
	add(box, new_icon(g_intern_string(item->fields[NAME])));
	add(box, gtk_label_new(item->fields[LABEL]));
	put_in(tool, box);
	call_it(tool, item->fields[LABEL]);
	add_class(tool, "flat");
	add_class(tool, "ot-tool");
	g_signal_connect(tool, "toggled", G_CALLBACK(on_tool), GINT_TO_POINTER(page));
	g_ptr_array_add(settings.tools, tool);
	return tool;
}

static void free_item(gpointer data) {
	struct item *item = data;
	g_strfreev(item->fields);
	g_free(item);
}

// Makes all pages again, from settings.items, and shows the page and the tab that were there.
static void build(void) {
	int page = -1, old_page = 0, old_tabs[16] = {0};
	for (guint it = 0; it < settings.tools->len; it++) if (gtk_toggle_button_get_active(settings.tools->pdata[it])) old_page = it;
	for (guint it = 0; it < settings.tabs->len && it < G_N_ELEMENTS(old_tabs); it++)
		if (settings.tabs->pdata[it]) old_tabs[it] = atoi(gtk_stack_get_visible_child_name(settings.tabs->pdata[it]));
	settings.recording = NULL;
	g_ptr_array_set_size(settings.tools, 0);
	g_ptr_array_set_size(settings.tabs, 0);
	empty(settings.toolbar);
	empty(settings.pages);

	for (guint at = 0; at < settings.items->len;) {
		struct item *item = settings.items->pdata[at];
		item->page = ++page;
		add(settings.toolbar, new_tool(item, page));
		GtkWidget *whole = new_box(GTK_ORIENTATION_HORIZONTAL, 14), *stack = NULL, *frame = NULL, *over = NULL;
		add_class(whole, "ot-page");
		at++;
		if (at < settings.items->len && is_kind(settings.items->pdata[at], "side")) {
			GtkWidget *side = new_box(GTK_ORIENTATION_VERTICAL, 0);
			gtk_widget_set_size_request(side, 230, -1);
			add_class(side, "ot-side");
			at = make_form(side, at + 1, page, 0) + 1;
			add(whole, side);
		}
		// The frame, with its tabs in the middle of its upper edge.
		over = gtk_overlay_new();
		frame = new_box(GTK_ORIENTATION_VERTICAL, 0);
		add_class(frame, "ot-frame");
		gtk_widget_set_hexpand(over, TRUE);
		gtk_widget_set_vexpand(over, TRUE);
		put_in(over, frame);
		add(whole, over);
		GtkWidget *box;
		int tab = 0;
		if (at < settings.items->len && is_kind(settings.items->pdata[at], "tab")) {
			stack = gtk_stack_new();
			gtk_widget_set_vexpand(stack, TRUE);
			add(frame, stack);
			add_class(frame, "has-tabs");
			for (; at < settings.items->len && is_kind(settings.items->pdata[at], "tab"); tab++) {
				struct item *own = settings.items->pdata[at];
				own->page = page, own->tab = tab;
				char name[8];
				g_snprintf(name, sizeof name, "%d", tab);
				GtkWidget *form = new_page(&box);
				gtk_stack_add_titled(GTK_STACK(stack), form, name, own->fields[LABEL]);
				at = make_form(box, at + 1, page, tab);
			}
			GtkWidget *switcher = gtk_stack_switcher_new();
			gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
			gtk_widget_set_halign(switcher, GTK_ALIGN_CENTER);
			gtk_widget_set_valign(switcher, GTK_ALIGN_START);
			add_class(switcher, "ot-tabs");
			gtk_overlay_add_overlay(GTK_OVERLAY(over), switcher);
		} else {
			GtkWidget *form = new_page(&box);
			gtk_widget_set_vexpand(form, TRUE);
			add(frame, form);
			at = make_form(box, at, page, 0);
		}
		g_ptr_array_add(settings.tabs, stack);
		char name[8];
		g_snprintf(name, sizeof name, "%d", page);
		gtk_stack_add_named(GTK_STACK(settings.pages), whole, name);
	}
	// GTK 3 shows only what is told to, and a stack only shows a page that is seen.
	show_all(settings.toolbar);
	show_all(settings.pages);
	for (guint it = 0; it < settings.tabs->len; it++) {
		if (!settings.tabs->pdata[it]) continue;
		char name[8];
		g_snprintf(name, sizeof name, "%d", it < G_N_ELEMENTS(old_tabs) ? old_tabs[it] : 0);
		if (gtk_stack_get_child_by_name(settings.tabs->pdata[it], name)) gtk_stack_set_visible_child_name(settings.tabs->pdata[it], name);
	}
	if (settings.tools->len) gtk_toggle_button_set_active(settings.tools->pdata[MIN((guint)old_page, settings.tools->len - 1)], TRUE);
}

// The description without what `fill` can bring up to date.
static char *shape_of(GPtrArray *items) {
	GString *shape = g_string_new("");
	for (guint it = 0; it < items->len; it++) {
		char **fields = ((struct item *)items->pdata[it])->fields;
		const char *kind = fields[KIND];
		bool is_text = strcmp(kind, "title") == 0 || strcmp(kind, "note") == 0;
		bool is_color = strcmp(kind, "color") == 0 || strcmp(kind, "maybe") == 0;
		g_string_append_printf(shape, "%s\t%s\t%s\t%s\n", kind, fields[NAME], is_text ? "" : fields[LABEL], is_color ? "" : fields[MORE]);
	}
	return g_string_free(shape, FALSE);
}

static void turn_to(const char *place) {
	char **parts = g_strsplit(place, "/", 2);
	int page = -1;
	for (guint it = 0; it < settings.items->len; it++) {
		struct item *item = settings.items->pdata[it];
		if (is_kind(item, "page") && strcmp(item->fields[NAME], parts[0]) == 0) gtk_toggle_button_set_active(settings.tools->pdata[page = item->page], TRUE);
		if (parts[1] && is_kind(item, "tab") && item->page == page && strcmp(item->fields[NAME], parts[1]) == 0 && settings.tabs->pdata[page]) {
			char name[8];
			g_snprintf(name, sizeof name, "%d", item->tab);
			gtk_stack_set_visible_child_name(settings.tabs->pdata[page], name);
		}
	}
	g_strfreev(parts);
}

static gboolean refresh_settings(gpointer data) {
	settings.idle = 0;
	if (!settings.window) return G_SOURCE_REMOVE;
	char *all = ot_settings(ot);
	char **lines = g_strsplit(all, "\n", -1);
	ot_free(all);
	GPtrArray *items = g_ptr_array_new_with_free_func(free_item);
	char *wanted = NULL; // A page to turn to, or a tab of one: profiles/colors.
	for (char **line = lines; *line && **line; line++) {
		struct item *item = g_new0(struct item, 1);
		item->fields = g_strsplit(*line, "\t", FIELDS);
		if (g_strv_length(item->fields) == FIELDS && is_kind(item, "go")) {
			g_free(wanted);
			wanted = g_strdup(item->fields[NAME]);
			free_item(item);
		} else if (g_strv_length(item->fields) == FIELDS) g_ptr_array_add(items, item);
		else free_item(item);
	}
	g_strfreev(lines);
	char *shape = shape_of(items);
	settings.is_filling = true;
	if (g_strcmp0(shape, settings.shape) == 0) {
		// The widgets know their items, so those stay and get the new fields.
		for (guint it = 0; it < items->len; it++) {
			struct item *old = settings.items->pdata[it], *new = items->pdata[it];
			char **fields = old->fields;
			old->fields = new->fields, new->fields = fields;
		}
		g_free(shape);
		g_ptr_array_unref(items);
	} else {
		// The control with the keyboard gets it again, if it is still there.
		GPtrArray *before = settings.items;
		GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(settings.window));
		char *name = NULL;
		for (guint it = 0; before && focus && it < before->len && !name; it++) {
			struct item *item = before->pdata[it];
			if (item->widget && (focus == item->widget || gtk_widget_is_ancestor(focus, item->widget))) name = g_strdup(item->fields[NAME]);
		}
		settings.items = items;
		build();
		if (before) g_ptr_array_unref(before);
		for (guint it = 0; name && *name && it < items->len; it++) {
			struct item *item = items->pdata[it];
			if (item->widget && strcmp(item->fields[NAME], name) == 0 && !is_kind(item, "raw")) gtk_widget_grab_focus(item->widget);
		}
		g_free(name);
		g_free(settings.shape);
		settings.shape = shape;
	}
	for (guint it = 0; it < settings.items->len; it++) fill(settings.items->pdata[it]);
	settings.is_filling = false;
	if (wanted) turn_to(wanted);
	g_free(wanted);
	return G_SOURCE_REMOVE;
}

static void settings_changed(void) {
	if (settings.window && !settings.idle) settings.idle = g_idle_add(refresh_settings, NULL);
}

// ---- Searching ----

static gboolean unlight(gpointer row) {
	remove_class(row, "ot-found");
	return G_SOURCE_REMOVE;
}

static void go_to(struct item *item) {
	gtk_toggle_button_set_active(settings.tools->pdata[item->page], TRUE);
	if (settings.tabs->pdata[item->page]) {
		char name[8];
		g_snprintf(name, sizeof name, "%d", item->tab);
		gtk_stack_set_visible_child_name(settings.tabs->pdata[item->page], name);
	}
	gtk_popover_popdown(GTK_POPOVER(settings.found));
	if (!item->row) return;
	add_class(item->row, "ot-found");
	g_timeout_add_full(G_PRIORITY_DEFAULT, 1600, unlight, g_object_ref(item->row), g_object_unref);
	gtk_widget_grab_focus(item->widget);
}

static void on_result(GtkListBox *list, GtkListBoxRow *row, gpointer data) {
	guint at = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(row), "at"));
	if (at < settings.items->len) go_to(settings.items->pdata[at]);
}

static void on_search(GtkWidget *entry, gpointer data) {
	char *wanted = g_utf8_casefold(text_in(entry), -1);
	empty(settings.results);
	const char *page = "", *tab = "";
	int count = 0;
	gsize length = strlen(wanted);
	// First what is called just that, then what has the words in its label, and then what is about them.
	for (guint step = 0; step < 3 * settings.items->len && *wanted && count < 10; step++) {
		guint at = step % settings.items->len, round = step / settings.items->len;
		struct item *item = settings.items->pdata[at];
		if (is_kind(item, "page")) page = item->fields[LABEL], tab = "";
		if (is_kind(item, "tab")) tab = item->fields[LABEL];
		if (!item->widget || is_kind(item, "title") || is_kind(item, "note") || is_kind(item, "raw")) continue;
		// Radio buttons and menus are found by what is in them.
		bool has_words = is_kind(item, "radio") || is_kind(item, "choice");
		char *words = g_strjoin(" ", item->fields[LABEL], tab, item->fields[ABOUT], has_words ? item->fields[MORE] : "", NULL);
		char *folded = g_utf8_casefold(words, -1), *name = g_utf8_casefold(item->fields[LABEL], -1);
		bool is_exact = g_str_has_prefix(name, wanted) && (!name[length] || g_strcmp0(name + length, ":") == 0 || g_strcmp0(name + length, "…") == 0);
		guint rank = is_exact ? 0 : strstr(name, wanted) ? 1 : 2;
		if (rank == round && strstr(folded, wanted)) {
			GtkWidget *row = gtk_list_box_row_new(), *box = new_box(GTK_ORIENTATION_VERTICAL, 0);
			char *place = *tab ? g_strdup_printf("%s › %s", page, tab) : g_strdup(page);
			add(box, new_label(*item->fields[LABEL] ? item->fields[LABEL] : tab, NULL));
			GtkWidget *where = new_label(place, "dim-label");
			add_class(where, "ot-small");
			add(box, where);
			put_in(row, box);
			g_object_set_data(G_OBJECT(row), "at", GUINT_TO_POINTER(at));
			gtk_list_box_insert(GTK_LIST_BOX(settings.results), row, -1);
			g_free(place);
			count++;
		}
		g_free(words), g_free(folded), g_free(name);
	}
	show_all(settings.results);
	if (count) gtk_popover_popup(GTK_POPOVER(settings.found));
	else gtk_popover_popdown(GTK_POPOVER(settings.found));
	g_free(wanted);
}

static void on_search_stopped(GtkWidget *entry, gpointer data) {
	if (*text_in(entry)) set_text(entry, "");
	else gtk_window_close(GTK_WINDOW(settings.window));
}

static void on_search_done(GtkWidget *entry, gpointer data) {
	// The results come a moment after the typing, and Return may be faster.
	on_search(entry, NULL);
	GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(settings.results), 0);
	if (first) on_result(NULL, first, NULL);
}

// ---- The window ----

// The colours are those of the theme, whose names are other ones without libadwaita. A theme of the user's own has rules
// for every button, so these come after it.
static const char STYLE[] =
	".ot-tool { padding: 6px 10px; min-width: 62px; font-weight: normal; }"
	".ot-tool:checked { color: ACCENT; background-color: alpha(ACCENT, 0.12); box-shadow: inset 0 0 0 1px alpha(ACCENT, 0.35); }"
	".ot-toolbar { padding: 4px 14px 10px 14px; }"
	".ot-page { padding: 14px 16px 16px 16px; }"
	".ot-frame { border: 1px solid alpha(TEXT, 0.15); border-radius: 8px; background-color: alpha(TEXT, 0.035); }"
	".ot-frame.has-tabs { margin-top: 16px; }"
	".ot-form { padding: 22px 26px; }"
	".has-tabs > stack { margin-top: 17px; }"
	".has-tabs .ot-form { padding-top: 14px; }"
	".ot-tabs { background-color: mix(GROUND, TEXT, 0.13); border-radius: 8px; }"
	".ot-tabs > button { min-width: 0; min-height: 22px; padding: 4px 16px; background: none; color: TEXT; border-width: 0; border-radius: 8px; box-shadow: none; margin: 0; }"
	".ot-tabs > button:hover { background-color: alpha(TEXT, 0.08); }"
	".ot-tabs > button:checked { background-color: ACCENT_BACK; color: ACCENT_TEXT; }"
	".ot-side { margin-top: 16px; }"
	".ot-side grid { margin: 0; }"
	".ot-list { border: 1px solid alpha(TEXT, 0.15); border-radius: 6px; background-color: alpha(TEXT, 0.03); }"
	".ot-list list { background: none; }"
	".ot-list row { padding: 5px 10px; border-radius: 0; margin: 0; }"
	".ot-list row:selected { background-color: ACCENT_BACK; color: ACCENT_TEXT; }"
	".ot-head { font-size: smaller; font-weight: bold; padding: 5px 10px; opacity: 0.75; }"
	".ot-key { font-weight: normal; padding: 2px 10px; min-height: 22px; }"
	".ot-key.ot-recording { box-shadow: inset 0 0 0 2px ACCENT; }"
	".ot-sign { min-width: 20px; padding-left: 8px; padding-right: 8px; }"
	".ot-well { padding: 0; }"
	".ot-well > button { padding: 3px; min-height: 18px; min-width: 50px; }"
	".ot-well colorswatch { min-height: 18px; min-width: 50px; border-radius: 4px; }"
	".ot-found { background-color: alpha(ACCENT, 0.3); border-radius: 6px; transition: background-color 300ms; }"
	".ot-title { font-weight: bold; }"
	".ot-small { font-size: smaller; }"
	".ot-results row { padding: 5px 10px; border-radius: 6px; }";

static void add_style(void) {
	static bool has_style;
	if (has_style) return;
	has_style = true;
	static const char *const names[][3] = {
		// The longer names first, since they start like the others.
		{"ACCENT_BACK", "@accent_bg_color", "@theme_selected_bg_color"}, {"ACCENT_TEXT", "@accent_fg_color", "@theme_selected_fg_color"},
		{"ACCENT", "@accent_color", "@theme_selected_bg_color"}, {"GROUND", "@window_bg_color", "@theme_bg_color"}, {"TEXT", "@window_fg_color", "@theme_fg_color"},
	};
	GString *text = g_string_new(STYLE);
#ifdef PANELS
	g_string_append(text, PANEL_STYLE);
#endif
	for (gsize it = 0; it < G_N_ELEMENTS(names); it++) g_string_replace(text, names[it][0], names[it][HAS_NEW_NAMES ? 1 : 2], 0);
	use_style(text->str);
	g_string_free(text, TRUE);
}

static gboolean settings_closing(GtkWindow *window) {
	// A field that is still being typed in counts.
	gtk_window_set_focus(window, NULL);
	return FALSE;
}

static void settings_gone(gpointer data) {
	g_clear_handle_id(&settings.idle, g_source_remove);
	g_clear_pointer(&settings.items, g_ptr_array_unref);
	g_clear_pointer(&settings.tools, g_ptr_array_unref);
	g_clear_pointer(&settings.tabs, g_ptr_array_unref);
	g_clear_pointer(&settings.shape, g_free);
	memset(&settings, 0, sizeof settings);
}

static void show_settings(void) {
	if (settings.window) {
		gtk_window_present(GTK_WINDOW(settings.window));
		return;
	}
		add_style();
	settings.tools = g_ptr_array_new(), settings.tabs = g_ptr_array_new();
	settings.toolbar = new_box(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_widget_set_hexpand(settings.toolbar, TRUE);
	settings.search = gtk_search_entry_new();
	g_object_set(settings.search, "placeholder-text", "Search", NULL);
	gtk_widget_set_valign(settings.search, GTK_ALIGN_CENTER);
	gtk_widget_set_size_request(settings.search, 210, -1);
	settings.found = new_popover(settings.search);
	settings.results = gtk_list_box_new();
	add_class(settings.results, "ot-results");
	gtk_widget_set_size_request(settings.results, 330, -1);
	put_in(settings.found, settings.results);
	g_signal_connect(settings.search, "search-changed", G_CALLBACK(on_search), NULL);
	g_signal_connect(settings.search, "stop-search", G_CALLBACK(on_search_stopped), NULL);
	g_signal_connect(settings.search, "activate", G_CALLBACK(on_search_done), NULL);
	g_signal_connect(settings.results, "row-activated", G_CALLBACK(on_result), NULL);
	GtkWidget *bar = new_box(GTK_ORIENTATION_HORIZONTAL, 12);
	add_class(bar, "ot-toolbar");
	add(bar, settings.toolbar);
	add(bar, settings.search);
	settings.pages = gtk_stack_new();
	gtk_widget_set_vexpand(settings.pages, TRUE);

	GtkWidget *window = settings.window = new_settings_window(bar, settings.pages);
	gtk_window_set_title(GTK_WINDOW(window), "Settings");
	gtk_window_set_icon_name(GTK_WINDOW(window), "openterm2");
	gtk_window_set_default_size(GTK_WINDOW(window), 1010, 730);
	GSimpleActionGroup *group = g_simple_action_group_new();
	GSimpleAction *action = g_simple_action_new("menu", G_VARIANT_TYPE_STRING);
	g_signal_connect(action, "activate", G_CALLBACK(on_menu), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	gtk_widget_insert_action_group(window, "set", G_ACTION_GROUP(group));
	g_object_unref(action);
	g_object_unref(group);
	take_keys(window);
	g_signal_connect(window, GTK_MAJOR_VERSION == 4 ? "close-request" : "delete-event", G_CALLBACK(settings_closing), NULL);
	g_object_weak_ref(G_OBJECT(window), (GWeakNotify)(void (*)(void))settings_gone, NULL);
	refresh_settings(NULL);
	gtk_window_present(GTK_WINDOW(window));
}
