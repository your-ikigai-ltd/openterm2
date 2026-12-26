// Pages of the web in a pane, with WebKitGTK. The library is loaded when the first page opens, so that openTerm2 also runs
// without it, and starts as quickly as before. The core says where each page is and what to do; this shows it.
//
// The host has view_of(id), take_focus(view), and an OtView with an overlay, `over`.
#include <dlfcn.h>

#if GTK_MAJOR_VERSION == 4
#define WEB_LIBRARY "libwebkitgtk-6.0.so.4"
#else
#define WEB_LIBRARY "libwebkit2gtk-4.1.so.0"
#endif

// The functions that this needs: what they return, their names without webkit_, and what they take.
#define WEB(X) \
	X(GType, web_view_get_type, (void)) \
	X(void, web_view_load_uri, (GtkWidget *, const char *)) \
	X(void, web_view_load_html, (GtkWidget *, const char *, const char *)) \
	X(const char *, web_view_get_uri, (GtkWidget *)) \
	X(const char *, web_view_get_title, (GtkWidget *)) \
	X(void, web_view_go_back, (GtkWidget *)) \
	X(void, web_view_go_forward, (GtkWidget *)) \
	X(gboolean, web_view_can_go_back, (GtkWidget *)) \
	X(gboolean, web_view_can_go_forward, (GtkWidget *)) \
	X(void, web_view_reload, (GtkWidget *)) \
	X(void, web_view_stop_loading, (GtkWidget *)) \
	X(gboolean, web_view_is_loading, (GtkWidget *)) \
	X(void, web_view_set_zoom_level, (GtkWidget *, double)) \
	X(double, web_view_get_zoom_level, (GtkWidget *)) \
	X(void, web_view_execute_editing_command, (GtkWidget *, const char *)) \
	X(gpointer, web_view_get_find_controller, (GtkWidget *)) \
	X(void, find_controller_search, (gpointer, const char *, guint32, guint)) \
	X(void, find_controller_search_next, (gpointer)) \
	X(void, find_controller_search_previous, (gpointer)) \
	X(void, find_controller_search_finish, (gpointer)) \
	X(void, web_view_call_async_javascript_function, (GtkWidget *, const char *, gssize, GVariant *, const char *, const char *, GCancellable *, GAsyncReadyCallback, gpointer)) \
	X(gpointer, web_view_call_async_javascript_function_finish, (GtkWidget *, GAsyncResult *, GError **)) \
	X(gpointer, navigation_policy_decision_get_navigation_action, (gpointer)) \
	X(guint, navigation_action_get_modifiers, (gpointer)) \
	X(guint, navigation_action_get_mouse_button, (gpointer)) \
	X(gpointer, navigation_action_get_request, (gpointer)) \
	X(gboolean, navigation_action_is_user_gesture, (gpointer)) \
	X(const char *, uri_request_get_uri, (gpointer)) \
	X(void, policy_decision_ignore, (gpointer)) \
	X(void, policy_decision_download, (gpointer)) \
	X(gboolean, response_policy_decision_is_mime_type_supported, (gpointer)) \
	X(gpointer, user_content_filter_store_new, (const char *)) \
	X(void, user_content_filter_store_save, (gpointer, const char *, GBytes *, GCancellable *, GAsyncReadyCallback, gpointer)) \
	X(gpointer, user_content_filter_store_save_finish, (gpointer, GAsyncResult *, GError **)) \
	X(gpointer, web_view_get_user_content_manager, (GtkWidget *)) \
	X(void, user_content_manager_add_filter, (gpointer, gpointer)) \
	X(void, user_content_manager_remove_all_filters, (gpointer)) \
	X(gpointer, print_operation_new, (GtkWidget *)) \
	X(int, print_operation_run_dialog, (gpointer, GtkWindow *))
#define WEB_FIELD(type, name, arguments) type (*name) arguments;
static struct { WEB(WEB_FIELD) } web;
static char *(*value_to_json)(gpointer value, guint indent);
static gpointer (*new_private)(void);
enum { FIND_IGNORE_CASE = 1, FIND_WRAP = 16, POLICY_NAVIGATE = 0, POLICY_WINDOW = 1, POLICY_RESPONSE = 2 }; // As in its headers.

static bool start_web(void) {
	static int state; // 1 if it is there, and -1 if it isn't.
	if (state) return state > 0;
	state = -1;
	void *library = dlopen(WEB_LIBRARY, RTLD_NOW);
	if (!library) return false;
	bool has_all = true;
#define WEB_FIND(type, name, arguments) has_all = (web.name = (type (*) arguments)dlsym(library, "webkit_" #name)) && has_all;
	WEB(WEB_FIND)
	value_to_json = (char *(*)(gpointer, guint))dlsym(library, "jsc_value_to_json");
	if (!value_to_json) value_to_json = (char *(*)(gpointer, guint))dlsym(RTLD_DEFAULT, "jsc_value_to_json");
#if GTK_MAJOR_VERSION == 4
	new_private = (gpointer (*)(void))dlsym(library, "webkit_network_session_new_ephemeral");
#else
	new_private = (gpointer (*)(void))dlsym(library, "webkit_web_context_new_ephemeral");
#endif
	if (has_all && new_private) state = 1;
	return state > 0;
}

struct page {
	uint64_t id;
	GtkWidget *box, *bar, *entry, *back, *forward, *reload, *view;
	OtView *in;
};
static GHashTable *pages; // By session.
static gpointer blocked; // The rules for what pages don't load.

static void use_rules(struct page *page) {
	gpointer manager = web.web_view_get_user_content_manager(page->view);
	web.user_content_manager_remove_all_filters(manager);
	if (blocked) web.user_content_manager_add_filter(manager, blocked);
}
static void rules_ready(GObject *store, GAsyncResult *result, gpointer data) {
	blocked = web.user_content_filter_store_save_finish(store, result, NULL); // It is kept as long as the app runs.
	GHashTableIter each;
	gpointer page;
	g_hash_table_iter_init(&each, pages);
	while (g_hash_table_iter_next(&each, NULL, &page)) use_rules(page);
	g_object_unref(store);
}
static void block_sites(const char *rules) {
	char *folder = g_build_filename(g_get_user_cache_dir(), "openterm2", "rules", NULL);
	GBytes *bytes = g_bytes_new(rules, strlen(rules));
	web.user_content_filter_store_save(web.user_content_filter_store_new(folder), "blocked", bytes, NULL, rules_ready, NULL);
	g_bytes_unref(bytes);
	g_free(folder);
}

static void say_web(struct page *page, const char *name, const char *value) { ot_web(ot, page->id, name, value ? value : ""); }

static void free_page(gpointer data) {
	struct page *page = data;
	GtkWidget *all[] = {page->view, page->entry, page->back, page->forward, page->reload};
	for (int it = 0; it < 5; it++) g_signal_handlers_disconnect_by_data(all[it], page);
	if (page->in) {
#if GTK_MAJOR_VERSION == 4
		gtk_overlay_remove_overlay(GTK_OVERLAY(page->in->over), page->box);
#else
		gtk_container_remove(GTK_CONTAINER(page->in->over), page->box);
#endif
	}
	g_object_unref(page->box);
	g_free(page);
}

static void page_changed(GObject *view, GParamSpec *what, struct page *page) {
	const char *address = web.web_view_get_uri(page->view);
	if (strcmp(what->name, "uri") == 0) {
		say_web(page, "address", address);
		// What the user is typing there stays.
		if (!holds_keyboard(page->entry)) set_text(page->entry, address && strcmp(address, "about:blank") != 0 ? address : "");
	}
	if (strcmp(what->name, "title") == 0) say_web(page, "title", web.web_view_get_title(page->view));
	if (strcmp(what->name, "is-loading") == 0) {
		bool loads = web.web_view_is_loading(page->view);
		set_icon(page->reload, loads ? "process-stop-symbolic" : "view-refresh-symbolic");
		call_it(page->reload, loads ? "Stop" : "Reload");
		if (!loads) say_web(page, "title", web.web_view_get_title(page->view));
	}
	gtk_widget_set_sensitive(page->back, web.web_view_can_go_back(page->view));
	gtk_widget_set_sensitive(page->forward, web.web_view_can_go_forward(page->view));
}

static void page_progress(GObject *view, GParamSpec *what, struct page *page) {
	double share;
	g_object_get(view, "estimated-load-progress", &share, NULL);
	gtk_entry_set_progress_fraction(GTK_ENTRY(page->entry), share < 1 ? share : 0);
}

// Where a link goes: Control or the middle button open a tab, with Shift a pane beside this one, and with Alt too below it.
static gboolean page_decides(GtkWidget *view, gpointer decision, int kind, struct page *page) {
	if (kind == POLICY_RESPONSE) {
		// What can't be shown is saved to Downloads.
		if (web.response_policy_decision_is_mime_type_supported(decision)) return FALSE;
		web.policy_decision_download(decision);
		return TRUE;
	}
	gpointer action = web.navigation_policy_decision_get_navigation_action(decision);
	uint32_t bits = held(web.navigation_action_get_modifiers(action));
	guint button = web.navigation_action_get_mouse_button(action);
	bool is_new = button == 2 || (button == 1 && bits & (OT_CONTROL | OT_LOGO));
	// A window that a page opens by itself is one that nobody asked for.
	if (kind == POLICY_WINDOW && !web.navigation_action_is_user_gesture(action)) {
		web.policy_decision_ignore(decision);
		return TRUE;
	}
	if (kind != POLICY_WINDOW && !is_new) return FALSE;
	char *address = g_strdup(web.uri_request_get_uri(web.navigation_action_get_request(action)));
	const char *place = !(is_new && bits & OT_SHIFT) ? "tab" : bits & OT_ALT ? "below" : "beside";
	web.policy_decision_ignore(decision);
	say_web(page, place, address);
	g_free(address);
	return TRUE;
}

static gboolean page_key(guint sym, uint32_t bits, gpointer data) {
	struct page *page = data;
	if (sym == GDK_KEY_Escape && holds_keyboard(page->entry)) {
		const char *address = web.web_view_get_uri(page->view);
		set_text(page->entry, address ? address : "");
		gtk_widget_grab_focus(page->view);
		return TRUE;
	}
	return ot_web_key(ot, page->id, sym, bits);
}

static void page_typed(GtkEntry *entry, struct page *page) {
	char *text = g_strdup(text_in(page->entry));
	gtk_widget_grab_focus(page->view);
	say_web(page, "typed", text);
	g_free(text);
}

static void page_button(GtkButton *button, struct page *page) {
	if ((GtkWidget *)button == page->back) web.web_view_go_back(page->view);
	else if ((GtkWidget *)button == page->forward) web.web_view_go_forward(page->view);
	else if (web.web_view_is_loading(page->view)) web.web_view_stop_loading(page->view);
	else web.web_view_reload(page->view);
}

static GtkWidget *new_page_button(struct page *page, const char *icon, const char *name) {
	GtkWidget *button = gtk_button_new();
	set_icon(button, icon);
	call_it(button, name);
	gtk_widget_set_tooltip_text(button, name);
	add_class(button, "flat");
	g_signal_connect(button, "clicked", G_CALLBACK(page_button), page);
	return button;
}

#if GTK_MAJOR_VERSION == 4
static void page_entered(GtkEventControllerFocus *focus, struct page *page) { say_web(page, "focus", ""); }
#else
static gboolean page_entered(GtkWidget *view, GdkEventFocus *event, struct page *page) {
	say_web(page, "focus", "");
	return FALSE;
}
#endif

static struct page *open_page(uint64_t id, bool is_private) {
	struct page *page = g_new0(struct page, 1);
	page->id = id;
	gpointer store = is_private ? new_private() : NULL;
	const char *what = GTK_MAJOR_VERSION == 4 ? "network-session" : "web-context";
	page->view = store ? g_object_new(web.web_view_get_type(), what, store, NULL) : g_object_new(web.web_view_get_type(), NULL);
	if (store) g_object_unref(store);
	page->back = new_page_button(page, "go-previous-symbolic", "Back");
	page->forward = new_page_button(page, "go-next-symbolic", "Forward");
	page->reload = new_page_button(page, "view-refresh-symbolic", "Reload");
	page->entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(page->entry), is_private ? "Address or search. Nothing is kept" : "Address or search");
	call_it(page->entry, "Address");
	gtk_widget_set_hexpand(page->entry, TRUE);
	g_signal_connect(page->entry, "activate", G_CALLBACK(page_typed), page);

	page->bar = new_box(GTK_ORIENTATION_HORIZONTAL, 4);
	add_class(page->bar, "ot-web-bar");
	add(page->bar, page->back), add(page->bar, page->forward), add(page->bar, page->reload), add(page->bar, page->entry);
	page->box = new_box(GTK_ORIENTATION_VERTICAL, 0);
	add_class(page->box, "ot-web");
	add(page->box, page->bar), add(page->box, page->view);
	gtk_widget_set_vexpand(page->view, TRUE), gtk_widget_set_hexpand(page->view, TRUE);
	gtk_widget_set_halign(page->box, GTK_ALIGN_START), gtk_widget_set_valign(page->box, GTK_ALIGN_START);
	g_object_ref_sink(page->box); // It moves between windows with its session.

	for (const char *const *it = (const char *const[]){"notify::uri", "notify::title", "notify::is-loading", NULL}; *it; it++)
		g_signal_connect(page->view, *it, G_CALLBACK(page_changed), page);
	g_signal_connect(page->view, "notify::estimated-load-progress", G_CALLBACK(page_progress), page);
	g_signal_connect(page->view, "decide-policy", G_CALLBACK(page_decides), page);
#if GTK_MAJOR_VERSION == 4
	GtkEventController *focus = gtk_event_controller_focus_new();
	g_signal_connect(focus, "enter", G_CALLBACK(page_entered), page);
	gtk_widget_add_controller(page->box, focus);
#else
	g_signal_connect(page->view, "focus-in-event", G_CALLBACK(page_entered), page);
	first_keys(page->entry, page_key, page);
	first_keys(page->view, page_key, page);
	show_all(page->box);
#endif
#if GTK_MAJOR_VERSION == 4
	first_keys(page->box, page_key, page);
#endif
	g_hash_table_insert(pages, GSIZE_TO_POINTER(id), page);
	use_rules(page);
	return page;
}

static void place_page(struct page *page, OtView *view, const char *place) {
	int x, y, width, height;
	if (sscanf(place, "%d %d %d %d", &x, &y, &width, &height) != 4) return;
	if (page->in != view) {
		if (page->in) {
#if GTK_MAJOR_VERSION == 4
			gtk_overlay_remove_overlay(GTK_OVERLAY(page->in->over), page->box);
#else
			gtk_container_remove(GTK_CONTAINER(page->in->over), page->box);
#endif
		}
		page->in = view;
		gtk_overlay_add_overlay(GTK_OVERLAY(view->over), page->box);
	}
	gtk_widget_set_margin_start(page->box, x), gtk_widget_set_margin_top(page->box, y);
	gtk_widget_set_size_request(page->box, width, height);
	gtk_widget_set_visible(page->box, TRUE);
}

// Pages of a window that goes away: the core closes them, or puts them into another window.
static void leave_window(OtView *view) {
	GHashTableIter each;
	gpointer it;
	if (!pages) return;
	g_hash_table_iter_init(&each, pages);
	while (g_hash_table_iter_next(&each, NULL, &it)) {
		struct page *page = it;
		if (page->in != view) continue;
#if GTK_MAJOR_VERSION == 4
		gtk_overlay_remove_overlay(GTK_OVERLAY(view->over), page->box);
#else
		gtk_container_remove(GTK_CONTAINER(view->over), page->box);
#endif
		page->in = NULL;
	}
}

// A page of a script's in a panel. It has no toolbar, and keeps nothing.
static GtkWidget *new_page_part(const char *content, bool is_html) {
	if (!start_web()) return NULL;
	gpointer store = new_private();
	GtkWidget *view = g_object_new(web.web_view_get_type(), GTK_MAJOR_VERSION == 4 ? "network-session" : "web-context", store, NULL);
	g_object_unref(store);
	if (is_html) web.web_view_load_html(view, content, NULL);
	else web.web_view_load_uri(view, content);
	return view;
}

struct script { uint64_t session; long number; };
static void script_ended(GObject *view, GAsyncResult *result, gpointer data) {
	struct script *script = data;
	GError *problem = NULL;
	gpointer value = web.web_view_call_async_javascript_function_finish(GTK_WIDGET(view), result, &problem);
	char *json = value && value_to_json ? value_to_json(value, 0) : NULL;
	char *answer = problem ? g_strdup_printf("%ld !%s", script->number, problem->message) : g_strdup_printf("%ld %s", script->number, json ? json : "null");
	ot_web(ot, script->session, "result", answer);
	g_free(answer), g_free(json), g_free(script);
	if (value) g_object_unref(value);
	g_clear_error(&problem);
}

static void do_in_page(uint64_t session, OtView *view, const char *what) {
	if (g_str_has_prefix(what, "block ")) {
		if (!pages) pages = g_hash_table_new_full(NULL, NULL, NULL, free_page);
		if (start_web()) block_sites(what + 6);
		return;
	}
	if (g_str_has_prefix(what, "open")) {
		if (!pages) pages = g_hash_table_new_full(NULL, NULL, NULL, free_page);
		if (start_web()) open_page(session, strcmp(what, "open private") == 0);
		else ot_web(ot, session, "missing", "");
		return;
	}
	struct page *page = pages ? g_hash_table_lookup(pages, GSIZE_TO_POINTER(session)) : NULL;
	if (!page) return;
	gpointer finder = web.web_view_get_find_controller(page->view);
	if (g_str_has_prefix(what, "go ")) web.web_view_load_uri(page->view, what + 3);
	else if (g_str_has_prefix(what, "place ") && view) place_page(page, view, what + 6);
	else if (strcmp(what, "hide") == 0) gtk_widget_set_visible(page->box, FALSE);
	else if (strcmp(what, "close") == 0) g_hash_table_remove(pages, GSIZE_TO_POINTER(session));
	else if (strcmp(what, "back") == 0) web.web_view_go_back(page->view);
	else if (strcmp(what, "forward") == 0) web.web_view_go_forward(page->view);
	else if (strcmp(what, "reload") == 0) web.web_view_reload(page->view);
	else if (strcmp(what, "copy") == 0) web.web_view_execute_editing_command(page->view, "Copy");
	else if (strcmp(what, "paste") == 0) web.web_view_execute_editing_command(page->view, "Paste");
	else if (strcmp(what, "select") == 0) web.web_view_execute_editing_command(page->view, "SelectAll");
	else if (g_str_has_prefix(what, "zoom ")) {
		double zoom = web.web_view_get_zoom_level(page->view);
		web.web_view_set_zoom_level(page->view, what[5] == '0' ? 1 : CLAMP(what[5] == '+' ? zoom * 1.1 : zoom / 1.1, 0.25, 5));
	} else if (strcmp(what, "location") == 0) {
		gtk_widget_set_visible(page->bar, TRUE);
		gtk_widget_grab_focus(page->entry);
		gtk_editable_select_region(GTK_EDITABLE(page->entry), 0, -1);
	} else if (g_str_has_prefix(what, "toolbar ")) gtk_widget_set_visible(page->bar, strcmp(what + 8, "yes") == 0);
	else if (g_str_has_prefix(what, "find ")) web.find_controller_search(finder, what + 5, FIND_IGNORE_CASE | FIND_WRAP, G_MAXUINT);
	else if (strcmp(what, "find") == 0) web.find_controller_search_finish(finder);
	else if (strcmp(what, "find-next") == 0) web.find_controller_search_next(finder);
	else if (strcmp(what, "find-before") == 0) web.find_controller_search_previous(finder);
	else if (strcmp(what, "print") == 0) {
		gpointer print = web.print_operation_new(page->view);
		web.print_operation_run_dialog(print, page->in ? GTK_WINDOW(page->in->window) : NULL);
		g_object_unref(print);
	} else if (g_str_has_prefix(what, "script ")) {
		char *code;
		struct script *script = g_new(struct script, 1);
		*script = (struct script){session, strtol(what + 7, &code, 10)};
		web.web_view_call_async_javascript_function(page->view, *code ? code + 1 : code, -1, NULL, NULL, NULL, NULL, script_ended, script);
	}
}
