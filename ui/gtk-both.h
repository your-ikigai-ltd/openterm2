// What GTK 3 and GTK 4 call by different names, for the settings window that both have. Signals of controls here are
// connected so that their handlers get the item first.
#pragma once
#include <gtk/gtk.h>
#include <math.h>
#include <string.h>

#define TOGGLED "toggled"
#if GTK_MAJOR_VERSION == 4
#define CHOSEN "notify::selected"
#define COLORED "notify::rgba"

static void add(GtkWidget *box, GtkWidget *child) { gtk_box_append(GTK_BOX(box), child); }
static void add_class(GtkWidget *widget, const char *name) { gtk_widget_add_css_class(widget, name); }
static void remove_class(GtkWidget *widget, const char *name) { gtk_widget_remove_css_class(widget, name); }
static const char *text_in(GtkWidget *entry) { return gtk_editable_get_text(GTK_EDITABLE(entry)); }
static void set_text(GtkWidget *entry, const char *text) { gtk_editable_set_text(GTK_EDITABLE(entry), text); }
static bool has_keyboard(GtkWidget *widget) { return gtk_widget_get_state_flags(widget) & GTK_STATE_FLAG_FOCUS_WITHIN; }
static void call_it(GtkWidget *widget, const char *name) { gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1); }

static GList *children_of(GtkWidget *widget) {
	GList *all = NULL;
	for (GtkWidget *it = gtk_widget_get_last_child(widget); it; it = gtk_widget_get_prev_sibling(it)) all = g_list_prepend(all, it);
	return all;
}

static void put_in(GtkWidget *holder, GtkWidget *child) {
	if (GTK_IS_SCROLLED_WINDOW(holder)) gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(holder), child);
	else if (GTK_IS_LIST_BOX_ROW(holder)) gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(holder), child);
	else if (GTK_IS_OVERLAY(holder)) gtk_overlay_set_child(GTK_OVERLAY(holder), child);
	else if (GTK_IS_POPOVER(holder)) gtk_popover_set_child(GTK_POPOVER(holder), child);
	else gtk_button_set_child(GTK_BUTTON(holder), child);
}

static void take_out(GtkWidget *holder, GtkWidget *child) {
	if (GTK_IS_STACK(holder)) gtk_stack_remove(GTK_STACK(holder), child);
	else if (GTK_IS_LIST_BOX(holder)) gtk_list_box_remove(GTK_LIST_BOX(holder), child);
	else gtk_box_remove(GTK_BOX(holder), child);
}

static GtkWidget *new_scroller(bool has_frame) {
	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroller), has_frame);
	return scroller;
}

static bool is_checked(GtkWidget *check) { return gtk_check_button_get_active(GTK_CHECK_BUTTON(check)); }
static void set_checked(GtkWidget *check, bool on) { gtk_check_button_set_active(GTK_CHECK_BUTTON(check), on); }
static GtkWidget *new_radio(GtkWidget *first, const char *label) {
	GtkWidget *radio = gtk_check_button_new_with_label(label);
	if (first) gtk_check_button_set_group(GTK_CHECK_BUTTON(radio), GTK_CHECK_BUTTON(first));
	return radio;
}
// One of some buttons, of which one is always down.
static GtkWidget *new_tool_button(GtkWidget *first) {
	GtkWidget *tool = gtk_toggle_button_new();
	if (first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(tool), GTK_TOGGLE_BUTTON(first));
	return tool;
}

static GtkWidget *new_choice(char **labels) {
	GtkWidget *choice = gtk_drop_down_new_from_strings((const char *const *)labels);
	if (g_strv_length(labels) > 12) {
		GtkExpression *expression = gtk_property_expression_new(GTK_TYPE_STRING_OBJECT, NULL, "string");
		gtk_drop_down_set_expression(GTK_DROP_DOWN(choice), expression);
		gtk_drop_down_set_enable_search(GTK_DROP_DOWN(choice), TRUE);
		gtk_expression_unref(expression);
	}
	return choice;
}
static int chosen_in(GtkWidget *choice) {
	guint at = gtk_drop_down_get_selected(GTK_DROP_DOWN(choice));
	return at == GTK_INVALID_LIST_POSITION ? -1 : (int)at;
}
static void choose_in(GtkWidget *choice, int at) { gtk_drop_down_set_selected(GTK_DROP_DOWN(choice), at); }

static GtkWidget *new_color_button(void) {
	static GtkColorDialog *dialog;
	if (!dialog) {
		dialog = gtk_color_dialog_new();
		gtk_color_dialog_set_with_alpha(dialog, FALSE);
	}
	return gtk_color_dialog_button_new(g_object_ref(dialog));
}
static GdkRGBA color_in(GtkWidget *well) { return *gtk_color_dialog_button_get_rgba(GTK_COLOR_DIALOG_BUTTON(well)); }
static void set_color(GtkWidget *well, const GdkRGBA *color) { gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(well), color); }

static GtkWidget *new_menu_button(const char *label) {
	GtkWidget *button = gtk_menu_button_new();
	gtk_menu_button_set_label(GTK_MENU_BUTTON(button), label);
	return button;
}

static void on_left(GtkEventController *focus, void (*tell)(GtkWidget *)) { tell(gtk_event_controller_get_widget(focus)); }
static void when_left(GtkWidget *entry, void (*tell)(GtkWidget *)) {
	GtkEventController *focus = gtk_event_controller_focus_new();
	g_signal_connect(focus, "leave", G_CALLBACK(on_left), tell);
	gtk_widget_add_controller(entry, focus);
}

// Asks for a file to read (<) or write (>), or for a folder, and tells its path. `data` is the callback's own.
typedef void (*file_told)(char sign, const char *path, char *data);
struct file_wish { char sign; file_told tell; char *data; };
static void file_done(GObject *dialog, GAsyncResult *result, gpointer it) {
	struct file_wish *wish = it;
	GtkFileDialog *from = GTK_FILE_DIALOG(dialog);
	GFile *file = wish->sign == '<' ? gtk_file_dialog_open_finish(from, result, NULL) :
		wish->sign == '>' ? gtk_file_dialog_save_finish(from, result, NULL) : gtk_file_dialog_select_folder_finish(from, result, NULL);
	char *path = file ? g_file_get_path(file) : NULL;
	if (path) wish->tell(wish->sign, path, wish->data);
	g_free(path);
	g_clear_object(&file);
	g_free(wish->data);
	g_free(wish);
}
static void ask_path(GtkWindow *window, char sign, const char *title, const char *name, file_told tell, char *data) {
	struct file_wish *wish = g_new(struct file_wish, 1);
	*wish = (struct file_wish){sign, tell, data};
	GtkFileDialog *dialog = gtk_file_dialog_new();
	gtk_file_dialog_set_title(dialog, title);
	if (name) gtk_file_dialog_set_initial_name(dialog, name);
	if (sign == '<') gtk_file_dialog_open(dialog, window, NULL, file_done, wish);
	else if (sign == '>') gtk_file_dialog_save(dialog, window, NULL, file_done, wish);
	else gtk_file_dialog_select_folder(dialog, window, NULL, file_done, wish);
	g_object_unref(dialog);
}

static GtkWidget *new_popover(GtkWidget *parent) {
	GtkWidget *popover = gtk_popover_new();
	gtk_popover_set_autohide(GTK_POPOVER(popover), FALSE);
	gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
	gtk_widget_set_halign(popover, GTK_ALIGN_END);
	gtk_widget_set_parent(popover, parent);
	// The parent doesn't know its popover, so this takes it along.
	g_signal_connect_swapped(parent, "destroy", G_CALLBACK(gtk_widget_unparent), popover);
	return popover;
}

static void use_style(const char *text) {
	GtkCssProvider *style = gtk_css_provider_new();
	gtk_css_provider_load_from_string(style, text);
	gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
	g_object_unref(style);
}
static void show_all(GtkWidget *widget) {}
static bool has_icon(const char *name) { return gtk_icon_theme_has_icon(gtk_icon_theme_get_for_display(gdk_display_get_default()), name); }
static void add_icon_folder(const char *path) { gtk_icon_theme_add_search_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), path); }
static const char *own_icon(const char *name);
static void set_icon(GtkWidget *button, const char *name) { gtk_button_set_icon_name(GTK_BUTTON(button), own_icon(name)); }

static void wrap_label(GtkWidget *label, bool on) { gtk_label_set_wrap(GTK_LABEL(label), on), gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR); }
static GtkWidget *new_icon_image(const char *name) { return gtk_image_new_from_icon_name(own_icon(name)); }
static GtkWidget *new_password(void) {
	GtkWidget *entry = gtk_password_entry_new();
	gtk_password_entry_set_show_peek_icon(GTK_PASSWORD_ENTRY(entry), TRUE);
	return entry;
}
static GtkWidget *window_of_widget(GtkWidget *widget) { return GTK_WIDGET(gtk_widget_get_root(widget)); }
static int height_of(GtkWidget *widget) { return gtk_widget_get_height(widget); }
static void show_window(GtkWidget *window) { gtk_window_present(GTK_WINDOW(window)); }
static void end_window(GtkWidget *window) { gtk_window_destroy(GTK_WINDOW(window)); }

// Keys of a widget and of what is in it, before that gets them.
typedef gboolean (*key_told)(guint sym, uint32_t bits, gpointer data);
struct key_wish { key_told tell; gpointer data; };
static gboolean key_came(GtkEventControllerKey *keys, guint sym, guint code, GdkModifierType state, struct key_wish *wish) { return wish->tell(sym, held(state), wish->data); }
static void free_wish(gpointer wish, GClosure *closure) { g_free(wish); }
static void first_keys(GtkWidget *widget, key_told tell, gpointer data) {
	struct key_wish *wish = g_new(struct key_wish, 1);
	*wish = (struct key_wish){tell, data};
	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_data(keys, "key-pressed", G_CALLBACK(key_came), wish, free_wish, 0);
	gtk_widget_add_controller(widget, keys);
}

// A press of the right button, at a place in the widget.
typedef void (*press_told)(GtkWidget *widget, double x, double y, gpointer data);
struct press_wish { press_told tell; gpointer data; };
static void press_came(GtkGesture *gesture, int count, double x, double y, struct press_wish *wish) { wish->tell(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture)), x, y, wish->data); }
static void when_right_pressed(GtkWidget *widget, press_told tell, gpointer data) {
	struct press_wish *wish = g_new(struct press_wish, 1);
	*wish = (struct press_wish){tell, data};
	GtkGesture *click = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_SECONDARY);
	g_signal_connect_data(click, "pressed", G_CALLBACK(press_came), wish, free_wish, 0);
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(click));
}

static GtkGesture *new_drag(GtkWidget *widget) {
	GtkGesture *drag = gtk_gesture_drag_new();
	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(drag));
	return drag;
}

static gboolean drop_widget(gpointer widget) {
	gtk_widget_unparent(widget);
	return G_SOURCE_REMOVE;
}
static void popover_gone(GtkWidget *popover) { g_idle_add(drop_widget, popover); }
// A small menu at a place of a widget, which goes once it is closed.
static GtkWidget *new_menu_at(GtkWidget *over, GtkWidget *content, double x, double y) {
	GtkWidget *popover = gtk_popover_new();
	gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
	add_class(popover, "menu");
	gtk_popover_set_child(GTK_POPOVER(popover), content);
	gtk_widget_set_parent(popover, over);
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &(GdkRectangle){x, y, 1, 1});
	g_signal_connect(popover, "closed", G_CALLBACK(popover_gone), NULL);
	return popover;
}
static void take_over(GtkWidget *overlay, GtkWidget *child) { gtk_overlay_remove_overlay(GTK_OVERLAY(overlay), child); }

#else
#define CHOSEN "changed"
#define COLORED "color-set"

static void add(GtkWidget *box, GtkWidget *child) { gtk_box_pack_start(GTK_BOX(box), child, FALSE, TRUE, 0); }
static void add_class(GtkWidget *widget, const char *name) { gtk_style_context_add_class(gtk_widget_get_style_context(widget), name); }
static void remove_class(GtkWidget *widget, const char *name) { gtk_style_context_remove_class(gtk_widget_get_style_context(widget), name); }
static const char *text_in(GtkWidget *entry) { return gtk_entry_get_text(GTK_ENTRY(entry)); }
static void set_text(GtkWidget *entry, const char *text) { gtk_entry_set_text(GTK_ENTRY(entry), text); }
static bool has_keyboard(GtkWidget *widget) { return gtk_widget_has_focus(widget); }
static void call_it(GtkWidget *widget, const char *name) { atk_object_set_name(gtk_widget_get_accessible(widget), name); }
static GList *children_of(GtkWidget *widget) { return gtk_container_get_children(GTK_CONTAINER(widget)); }
static void put_in(GtkWidget *holder, GtkWidget *child) { gtk_container_add(GTK_CONTAINER(holder), child); }
static void take_out(GtkWidget *holder, GtkWidget *child) { gtk_container_remove(GTK_CONTAINER(holder), child); }

static GtkWidget *new_scroller(bool has_frame) {
	GtkWidget *scroller = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroller), has_frame ? GTK_SHADOW_IN : GTK_SHADOW_NONE);
	return scroller;
}

static bool is_checked(GtkWidget *check) { return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check)); }
static void set_checked(GtkWidget *check, bool on) { gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check), on); }
static GtkWidget *new_radio(GtkWidget *first, const char *label) {
	return gtk_radio_button_new_with_label_from_widget(first ? GTK_RADIO_BUTTON(first) : NULL, label);
}
static GtkWidget *new_tool_button(GtkWidget *first) {
	GtkWidget *tool = gtk_radio_button_new_from_widget(first ? GTK_RADIO_BUTTON(first) : NULL);
	gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(tool), FALSE);
	return tool;
}

static GtkWidget *new_choice(char **labels) {
	GtkWidget *choice = gtk_combo_box_text_new();
	for (; *labels; labels++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(choice), *labels);
	return choice;
}
static int chosen_in(GtkWidget *choice) { return gtk_combo_box_get_active(GTK_COMBO_BOX(choice)); }
static void choose_in(GtkWidget *choice, int at) { gtk_combo_box_set_active(GTK_COMBO_BOX(choice), at); }

static GtkWidget *new_color_button(void) { return gtk_color_button_new(); }
static GdkRGBA color_in(GtkWidget *well) {
	GdkRGBA color;
	gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(well), &color);
	return color;
}
static void set_color(GtkWidget *well, const GdkRGBA *color) { gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(well), color); }

static GtkWidget *new_menu_button(const char *label) {
	GtkWidget *button = gtk_menu_button_new(), *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	add(box, gtk_label_new(label));
	add(box, gtk_image_new_from_icon_name("pan-down-symbolic", GTK_ICON_SIZE_BUTTON));
	put_in(button, box);
	return button;
}

static gboolean on_left(GtkWidget *entry, GdkEvent *event, void (*tell)(GtkWidget *)) {
	tell(entry);
	return FALSE;
}
static void when_left(GtkWidget *entry, void (*tell)(GtkWidget *)) { g_signal_connect(entry, "focus-out-event", G_CALLBACK(on_left), tell); }

typedef void (*file_told)(char sign, const char *path, char *data);
static void ask_path(GtkWindow *window, char sign, const char *title, const char *name, file_told tell, char *data) {
	GtkFileChooserAction kind = sign == '<' ? GTK_FILE_CHOOSER_ACTION_OPEN : sign == '>' ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER;
	GtkFileChooserNative *dialog = gtk_file_chooser_native_new(title, window, kind, NULL, NULL);
	if (name) gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), name);
	gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
	if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
		char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
		if (path) tell(sign, path, data);
		g_free(path);
	}
	g_object_unref(dialog);
	g_free(data);
}

static GtkWidget *new_popover(GtkWidget *parent) {
	GtkWidget *popover = gtk_popover_new(parent);
	gtk_popover_set_modal(GTK_POPOVER(popover), FALSE);
	return popover;
}

static void use_style(const char *text) {
	GtkCssProvider *style = gtk_css_provider_new();
	gtk_css_provider_load_from_data(style, text, -1, NULL);
	gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
	g_object_unref(style);
}
static void show_all(GtkWidget *widget) { gtk_widget_show_all(widget); }
static bool has_icon(const char *name) { return gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), name); }
static void add_icon_folder(const char *path) { gtk_icon_theme_append_search_path(gtk_icon_theme_get_default(), path); }
static const char *own_icon(const char *name);
static void set_icon(GtkWidget *button, const char *name) { gtk_button_set_image(GTK_BUTTON(button), gtk_image_new_from_icon_name(own_icon(name), GTK_ICON_SIZE_BUTTON)); }

static void wrap_label(GtkWidget *label, bool on) { gtk_label_set_line_wrap(GTK_LABEL(label), on), gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR); }
static GtkWidget *new_icon_image(const char *name) { return gtk_image_new_from_icon_name(own_icon(name), GTK_ICON_SIZE_BUTTON); }
static GtkWidget *new_password(void) {
	GtkWidget *entry = gtk_entry_new();
	gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
	gtk_entry_set_input_purpose(GTK_ENTRY(entry), GTK_INPUT_PURPOSE_PASSWORD);
	return entry;
}
static GtkWidget *window_of_widget(GtkWidget *widget) {
	GtkWidget *top = gtk_widget_get_toplevel(widget);
	return GTK_IS_WINDOW(top) ? top : NULL;
}
static int height_of(GtkWidget *widget) { return gtk_widget_get_allocated_height(widget); }
static void show_window(GtkWidget *window) { gtk_widget_show_all(window), gtk_window_present(GTK_WINDOW(window)); }
static void end_window(GtkWidget *window) { gtk_widget_destroy(window); }

typedef gboolean (*key_told)(guint sym, uint32_t bits, gpointer data);
struct key_wish { key_told tell; gpointer data; };
static gboolean key_came(GtkWidget *widget, GdkEventKey *event, struct key_wish *wish) { return wish->tell(event->keyval, held(event->state), wish->data); }
static void free_wish(gpointer wish, GClosure *closure) { g_free(wish); }
static void first_keys(GtkWidget *widget, key_told tell, gpointer data) {
	struct key_wish *wish = g_new(struct key_wish, 1);
	*wish = (struct key_wish){tell, data};
	g_signal_connect_data(widget, "key-press-event", G_CALLBACK(key_came), wish, free_wish, 0);
}

typedef void (*press_told)(GtkWidget *widget, double x, double y, gpointer data);
struct press_wish { press_told tell; gpointer data; };
static gboolean press_came(GtkWidget *widget, GdkEventButton *event, struct press_wish *wish) {
	if (event->button != GDK_BUTTON_SECONDARY || event->type != GDK_BUTTON_PRESS) return FALSE;
	wish->tell(widget, event->x, event->y, wish->data);
	return TRUE;
}
static void when_right_pressed(GtkWidget *widget, press_told tell, gpointer data) {
	struct press_wish *wish = g_new(struct press_wish, 1);
	*wish = (struct press_wish){tell, data};
	gtk_widget_add_events(widget, GDK_BUTTON_PRESS_MASK);
	g_signal_connect_data(widget, "button-press-event", G_CALLBACK(press_came), wish, free_wish, 0);
}

static GtkGesture *new_drag(GtkWidget *widget) {
	gtk_widget_add_events(widget, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
	GtkGesture *drag = gtk_gesture_drag_new(widget);
	g_object_set_data_full(G_OBJECT(widget), "drag", drag, g_object_unref);
	return drag;
}

static gboolean drop_widget(gpointer widget) {
	gtk_widget_destroy(widget);
	return G_SOURCE_REMOVE;
}
static void popover_gone(GtkWidget *popover) { g_idle_add(drop_widget, popover); }
static GtkWidget *new_menu_at(GtkWidget *over, GtkWidget *content, double x, double y) {
	GtkWidget *popover = gtk_popover_new(over);
	gtk_container_add(GTK_CONTAINER(popover), content);
	gtk_widget_show_all(content);
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &(GdkRectangle){x, y, 1, 1});
	g_signal_connect(popover, "closed", G_CALLBACK(popover_gone), NULL);
	return popover;
}
static void take_over(GtkWidget *overlay, GtkWidget *child) { gtk_container_remove(GTK_CONTAINER(overlay), child); }
#endif

// A row of a list that is only there for what is in it.
static GtkWidget *new_plain_row(GtkWidget *child) {
	GtkWidget *row = gtk_list_box_row_new();
	put_in(row, child);
	gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
#if GTK_MAJOR_VERSION == 4
	gtk_widget_set_focusable(row, FALSE);
#else
	gtk_widget_set_can_focus(row, FALSE);
#endif
	return row;
}

static void empty(GtkWidget *holder) {
	GList *all = children_of(holder);
	for (GList *it = all; it; it = it->next) take_out(holder, it->data);
	g_list_free(all);
}

// ---- Our own icons ----

// They look the same with every theme. The core has the usual names for all toolkits, and what isn't here comes from the theme.
static const char *const OWN_ICONS[][2] = {
	{"window-close-symbolic", "close"}, {"process-stop-symbolic", "close"}, {"view-refresh-symbolic", "repeat"}, {"utilities-terminal-symbolic", "terminal"},
	{"tab-new-symbolic", "tab"}, {"preferences-system-notifications-symbolic", "bell"}, {"open-menu-symbolic", "menu"}, {"list-add-symbolic", "add"},
	{"list-remove-symbolic", "remove"}, {"go-up-symbolic", "up"}, {"go-down-symbolic", "down"}, {"pan-down-symbolic", "down"}, {"go-previous-symbolic", "left"},
	{"go-next-symbolic", "right"}, {"folder-symbolic", "folder"}, {"web-browser-symbolic", "globe"}, {"weather-clear-night-symbolic", "moon"},
	{"view-grid-symbolic", "grid"}, {"view-dual-symbolic", "split"}, {"utilities-system-monitor-symbolic", "activity"}, {"user-trash-symbolic", "trash"},
	{"user-bookmarks-symbolic", "bookmark"}, {"text-x-generic-symbolic", "draft"}, {"system-run-symbolic", "run"}, {"starred-symbolic", "sparkle"},
	{"preferences-desktop-symbolic", "people"}, {"network-server-symbolic", "server"}, {"edit-paste-symbolic", "paste"},
	{"document-open-recent-symbolic", "clock"}, {"changes-prevent-symbolic", "lock"}, {"accessories-text-editor-symbolic", "edit"},
};

static const char *own_icon(const char *name) {
	for (size_t it = 0; it < G_N_ELEMENTS(OWN_ICONS); it++) {
		if (strcmp(OWN_ICONS[it][0], name) != 0) continue;
		char *own = g_strdup_printf("openterm2-%s-symbolic", OWN_ICONS[it][1]);
		const char *known = has_icon(own) ? g_intern_string(own) : name;
		g_free(own);
		return known;
	}
	return name;
}

// Before the first window.
static void add_icons(void) {
	const char *data = g_getenv("OPENTERM2_DATA");
	char *folder = g_build_filename(data && *data ? data : "/usr/share/openterm2", "data", "icons", NULL);
	add_icon_folder(folder);
	g_free(folder);
}
