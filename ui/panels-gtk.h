// Panels with GTK 4 and 3: everything beside the terminals that isn't the settings window. The core describes each in lines, like
// the settings, and this makes real widgets of them. shim/openterm2.h has the kinds. It needs what settings-gtk.h has, and
// a view's `over`, `side` and `window`.
#pragma once

struct panel {
	uint64_t id, window;
	char *kind, *shape;
	GtkWidget *holder, *body;  // A window, a dialog, or the frame over or beside the terminal. The body is in it.
	GPtrArray *items;
	bool is_filling, is_dialog, is_closing;
	guint idle;
	double x, y, width, height;
};

struct part {
	struct panel *panel;
	char **fields;
	GtkWidget *widget, *other;
	GPtrArray *rows; // Of a list: the fields of each.
};

static GHashTable *panels;
static GtkWidget *new_page_part(const char *content, bool is_html); // In web-gtk.h, or nothing if there is no browser.

// A widget may tell something while it goes away, and that can be after its panel has. So what its callbacks get is counted, and
// each of them keeps it until the widget is really gone.
static void free_part(gpointer data);
static void drop_part(gpointer data, GClosure *closure) { free_part(data); }
static void link_part(gpointer widget, const char *signal, GCallback told, struct part *part, GConnectFlags flags) {
	g_signal_connect_data(widget, signal, told, g_rc_box_acquire(part), drop_part, flags);
}
static gboolean panel_key(guint sym, uint32_t bits, gpointer data);
static void tell(struct part *part, const char *more, const char *value) {
	if (part->panel->is_filling) return;
	char *name = g_strconcat(part->fields[NAME], more, NULL);
	ot_panel_set(ot, part->panel->id, name, value);
	g_free(name);
}

static bool has_word(const char *words, const char *word) {
	char **all = g_strsplit(words, " ", -1);
	bool is_there = g_strv_contains((const char *const *)all, word);
	g_strfreev(all);
	return is_there;
}

// Ends of lines come as a letter that no text has, since they are between things here.
static char *with_lines(const char *text) {
	char *copy = g_strdup(text);
	for (char *it = copy; *it; it++) if (*it == '\x1e') *it = '\n';
	return copy;
}

// ---- What the user does ----

static void part_check(struct part *part) { tell(part, "", is_checked(part->widget) ? "yes" : "no"); }
static void part_button(struct part *part) { tell(part, "", part->fields[VALUE]); }
static void part_tool(struct part *part) { tell(part, "", gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(part->widget)) ? "yes" : "no"); }
static void part_typed(struct part *part) { tell(part, "", text_in(part->widget)); }
static void part_entered(struct part *part) { tell(part, "!", text_in(part->widget)); }

static void part_choice(struct part *part) {
	char **values = g_object_get_data(G_OBJECT(part->widget), "values");
	int at = chosen_in(part->widget);
	if (at >= 0) tell(part, "", values[at]);
}

static void part_number(GtkAdjustment *number, struct part *part) {
	char *text = spell_number(gtk_adjustment_get_value(number));
	tell(part, "", text);
	g_free(text);
}

static void part_area(GtkTextBuffer *buffer, struct part *part) {
	GtkTextIter from, to;
	gtk_text_buffer_get_bounds(buffer, &from, &to);
	char *text = gtk_text_buffer_get_text(buffer, &from, &to, FALSE);
	tell(part, "", text);
	g_free(text);
}

static void part_color(struct part *part) {
	GdkRGBA color = color_in(part->widget);
	char text[8];
	g_snprintf(text, sizeof text, "#%02x%02x%02x", (int)(color.red * 255 + 0.5), (int)(color.green * 255 + 0.5), (int)(color.blue * 255 + 0.5));
	if (!part->other || is_checked(part->other)) tell(part, "", text);
}
static void part_maybe(struct part *part) {
	if (is_checked(part->other)) part_color(part);
	else tell(part, "", "");
}

static void part_file(char sign, const char *path, char *name) {
	// The panel may be gone by the time that a file is chosen, so this has only its number.
	char **parts = g_strsplit(name, "\n", 2);
	ot_panel_set(ot, g_ascii_strtoull(parts[0], NULL, 10), parts[1], path);
	g_strfreev(parts);
}
static void part_browse(struct part *part) {
	char *name = g_strdup_printf("%" G_GUINT64_FORMAT "\n%s", part->panel->id, part->fields[NAME]);
	ask_path(GTK_WINDOW(window_of_widget(part->widget)), '<', part->fields[LABEL], part->fields[MORE], part_file, name);
}

// In a chat, Return sends the text, and with Shift it is only a line. Elsewhere it is the other way around.
static gboolean area_key(guint sym, uint32_t bits, gpointer data) {
	struct part *part = data;
	bool is_return = sym == GDK_KEY_Return || sym == GDK_KEY_KP_Enter;
	bool is_chat = g_str_has_prefix(part->fields[MORE], "Write to"), is_held = (bits & (OT_SHIFT | OT_CONTROL)) != 0;
	bool sends = is_chat ? !(bits & OT_SHIFT) : is_held;
	if (!is_return || !sends) return FALSE;
	GtkTextIter from, to;
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(part->widget));
	gtk_text_buffer_get_bounds(buffer, &from, &to);
	char *text = gtk_text_buffer_get_text(buffer, &from, &to, FALSE);
	tell(part, "!", text);
	g_free(text);
	return TRUE;
}

// ---- Lists ----

static const char *mark_of(const char *marks, const char *name, char *to, size_t room) {
	char **all = g_strsplit(marks, "|", -1);
	const char *found = NULL;
	for (char **it = all; *it && !found; it++) {
		size_t length = strlen(name);
		if (strncmp(*it, name, length) == 0 && (*it)[length] == '=') g_strlcpy(to, *it + length + 1, room), found = to;
	}
	g_strfreev(all);
	return found;
}

static struct part *list_in(struct panel *panel) {
	for (guint it = 0; it < panel->items->len; it++) {
		struct part *part = panel->items->pdata[it];
		if (part->rows && part->widget) return part;
	}
	return NULL;
}

static void part_selected(struct part *part) {
	GString *keys = g_string_new("");
	GList *all = gtk_list_box_get_selected_rows(GTK_LIST_BOX(part->widget));
	for (GList *it = all; it; it = it->next) g_string_append_printf(keys, "%s%s", keys->len ? "\x1f" : "", (const char *)g_object_get_data(it->data, "key"));
	g_list_free(all);
	// Without a choice nothing is told: a list that is filled again has none for a moment.
	if (keys->len) tell(part, "", keys->str);
	g_string_free(keys, TRUE);
}
static void part_activated(GtkListBox *list, GtkListBoxRow *row, struct part *part) { tell(part, "!", g_object_get_data(G_OBJECT(row), "key")); }

static void row_checked(GtkWidget *check, struct part *part) {
	tell(part, ":check", g_object_get_data(G_OBJECT(check), "key"));
}

static void row_option(GtkButton *button, struct part *part) {
	GtkWidget *popover = gtk_widget_get_ancestor(GTK_WIDGET(button), GTK_TYPE_POPOVER);
	if (!g_object_get_data(G_OBJECT(popover), "key")) {
		// The menu of a button, which sets its name to what was chosen.
		char *option = g_strdup(g_object_get_data(G_OBJECT(button), "option"));
		gtk_popover_popdown(GTK_POPOVER(popover));
		tell(part, "", option);
		g_free(option);
		return;
	}
	char *more = g_strconcat(":", g_object_get_data(G_OBJECT(button), "option"), NULL);
	tell(part, more, g_object_get_data(G_OBJECT(popover), "key"));
	g_free(more);
	gtk_popover_popdown(GTK_POPOVER(popover));
}
static void show_options(struct part *part, GtkWidget *over, const char *key, const char *options, double x, double y) {
	char **labels, **values = split_options(options, &labels);
	GtkWidget *box = new_box(GTK_ORIENTATION_VERTICAL, 0);
	for (int it = 0; values[it]; it++) {
		if (strcmp(values[it], "-") == 0) {
			add(box, gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
			continue;
		}
		GtkWidget *button = gtk_button_new(), *label = new_label(labels[it], NULL);
		put_in(button, label);
		add_class(button, "flat");
		add_class(button, "ot-option");
		g_object_set_data_full(G_OBJECT(button), "option", g_strdup(values[it]), g_free);
		link_part(button, "clicked", G_CALLBACK(row_option), part, 0);
		add(box, button);
	}
	GtkWidget *popover = new_menu_at(over, box, x, y);
	g_object_set_data_full(G_OBJECT(popover), "key", g_strdup(key), g_free);
	gtk_popover_popup(GTK_POPOVER(popover));
	g_strfreev(values), g_strfreev(labels);
}

static void part_menu(struct part *part) { show_options(part, part->widget, NULL, part->fields[MORE], 0, height_of(part->widget)); }

static void list_pressed(GtkWidget *widget, double x, double y, gpointer data) {
	struct part *part = data;
	GtkListBoxRow *row = gtk_list_box_get_row_at_y(GTK_LIST_BOX(part->widget), y);
	if (!row || !*part->fields[MORE]) return;
	gtk_list_box_select_row(GTK_LIST_BOX(part->widget), row);
	show_options(part, part->widget, g_object_get_data(G_OBJECT(row), "key"), part->fields[MORE], x, y);
}

static GtkWidget *make_row(struct part *part, char **fields) {
	const char *marks = fields[ABOUT];
	char room[256];
	bool is_head = mark_of(marks, "head", room, sizeof room);
	GtkWidget *row = gtk_list_box_row_new(), *line = new_box(GTK_ORIENTATION_HORIZONTAL, 8), *texts = new_box(GTK_ORIENTATION_VERTICAL, 0);
	add_class(line, "ot-row");
	if (mark_of(marks, "depth", room, sizeof room)) gtk_widget_set_margin_start(line, atoi(room) * 16);
	if (mark_of(marks, "check", room, sizeof room)) {
		GtkWidget *check = gtk_check_button_new();
		set_checked(check, *room == '1');
		call_it(check, fields[LABEL]);
		g_object_set_data_full(G_OBJECT(check), "key", g_strdup(fields[NAME]), g_free);
		link_part(check, TOGGLED, G_CALLBACK(row_checked), part, 0);
		add(line, check);
	}
	if (mark_of(marks, "dot", room, sizeof room)) {
		char *markup = g_strdup_printf("<span foreground=\"%s\">●</span>", room);
		GtkWidget *dot = gtk_label_new(NULL);
		gtk_label_set_markup(GTK_LABEL(dot), markup);
		add(line, dot);
		g_free(markup);
	}
	if (mark_of(marks, "icon", room, sizeof room)) add(line, new_icon_image(room));
	GtkWidget *name = new_label(fields[LABEL], NULL);
	gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
	if (is_head || mark_of(marks, "bold", room, sizeof room)) add_class(name, "heading");
	if (mark_of(marks, "mono", room, sizeof room)) add_class(name, "monospace");
	if (mark_of(marks, "dim", room, sizeof room)) add_class(name, "dim-label");
	add(texts, name);
	if (*fields[MORE]) {
		GtkWidget *below = new_label(fields[MORE], "dim-label");
		add_class(below, "caption");
		gtk_label_set_ellipsize(GTK_LABEL(below), PANGO_ELLIPSIZE_END);
		add(texts, below);
	}
	gtk_widget_set_hexpand(texts, TRUE);
	gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
	add(line, texts);
	if (mark_of(marks, "right", room, sizeof room)) add(line, new_label(room, "dim-label"));
	if (mark_of(marks, "key", room, sizeof room)) {
		GtkWidget *key = new_label(room, "ot-keycap");
		add(line, key);
	}
	gtk_widget_set_tooltip_text(line, fields[LABEL]);
	put_in(row, line);
	g_object_set_data_full(G_OBJECT(row), "key", g_strdup(fields[NAME]), g_free);
	if (is_head) gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE), gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
	return row;
}

static void fill_rows(struct part *part) {
	char **keys = g_strsplit(part->fields[VALUE], "\x1f", -1);
	empty(part->widget);
	for (guint it = 0; it < part->rows->len; it++) {
		char **fields = part->rows->pdata[it];
		GtkWidget *row = make_row(part, fields);
		gtk_list_box_insert(GTK_LIST_BOX(part->widget), row, -1);
		if (g_strv_contains((const char *const *)keys, fields[NAME])) gtk_list_box_select_row(GTK_LIST_BOX(part->widget), GTK_LIST_BOX_ROW(row));
	}
	g_strfreev(keys);
	show_all(part->widget);
}

// ---- Widgets ----

// Markdown as much as a small panel needs: code, bold text, and headings.
static char *markup_of(const char *text) {
	GString *out = g_string_new("");
	char *all = with_lines(text), **lines = g_strsplit(all, "\n", -1);
	bool in_code = false;
	for (char **it = lines; *it; it++) {
		const char *start = *it;
		while (*start == ' ') start++;
		if (g_str_has_prefix(start, "```")) {
			in_code = !in_code;
			continue;
		}
		const char *line = *it;
		int level = 0;
		while (!in_code && line[level] == '#') level++;
		bool is_head = level > 0 && level < 7 && line[level] == ' ';
		if (is_head) line += level + 1;
		if (out->len) g_string_append_c(out, '\n');
		if (in_code) g_string_append(out, "<tt>");
		if (is_head) g_string_append(out, "<b>");
		bool is_bold = false, is_code = false;
		for (const char *letter = line; *letter;) {
			if (!in_code && *letter == '`') {
				g_string_append(out, is_code ? "</tt>" : "<tt>");
				is_code = !is_code, letter++;
			} else if (!in_code && !is_code && strncmp(letter, "**", 2) == 0) {
				g_string_append(out, is_bold ? "</b>" : "<b>");
				is_bold = !is_bold, letter += 2;
			} else {
				const char *next = g_utf8_next_char(letter);
				char *safe = g_markup_escape_text(letter, next - letter);
				g_string_append(out, safe);
				g_free(safe);
				letter = next;
			}
		}
		if (is_code) g_string_append(out, "</tt>");
		if (is_bold) g_string_append(out, "</b>");
		if (is_head) g_string_append(out, "</b>");
		if (in_code) g_string_append(out, "</tt>");
	}
	g_free(all);
	g_strfreev(lines);
	return g_string_free(out, FALSE);
}

static void set_say(struct part *part) {
	char *markup = markup_of(part->fields[VALUE]);
	// Marks that cross each other would show nothing at all.
	if (pango_parse_markup(markup, -1, 0, NULL, NULL, NULL, NULL)) gtk_label_set_markup(GTK_LABEL(part->widget), markup);
	else {
		char *plain = with_lines(part->fields[VALUE]);
		gtk_label_set_text(GTK_LABEL(part->widget), plain);
		g_free(plain);
	}
	g_free(markup);
}

static void say_pressed(GtkWidget *widget, double x, double y, gpointer data) {
	struct part *part = data;
	if (*part->fields[MORE]) show_options(part, part->widget, part->fields[NAME], part->fields[MORE], x, y);
}

static void set_area(struct part *part) {
	GtkTextBuffer *buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(part->widget));
	GtkTextIter from, to;
	gtk_text_buffer_get_bounds(buffer, &from, &to);
	char *old = gtk_text_buffer_get_text(buffer, &from, &to, FALSE), *text = with_lines(part->fields[VALUE]);
	if (strcmp(old, text) != 0) gtk_text_buffer_set_text(buffer, text, -1);
	g_free(old), g_free(text);
}

// Makes a widget for a line. What stands before it, if anything, is in `label`.
static GtkWidget *make_part(struct part *part, GtkWidget **label) {
	char **fields = part->fields;
	const char *kind = fields[KIND], *text = fields[LABEL];
	GtkWidget *whole = NULL;
	if (strcmp(kind, "title") == 0 || strcmp(kind, "section") == 0) return part->widget = new_label(text, "heading");
	if (strcmp(kind, "note") == 0 || strcmp(kind, "label") == 0) {
		char *lines = with_lines(text);
		whole = part->widget = new_label(lines, *kind == 'n' ? "dim-label" : NULL);
		wrap_label(whole, true);
		gtk_label_set_max_width_chars(GTK_LABEL(whole), 60);
		g_free(lines);
		return whole;
	}
	if (strcmp(kind, "fact") == 0) {
		*label = new_label(text, "dim-label");
		whole = part->widget = new_label(fields[VALUE], NULL);
		gtk_label_set_selectable(GTK_LABEL(whole), TRUE);
		wrap_label(whole, true);
		return whole;
	}
	if (strcmp(kind, "say") == 0) {
		const char *look = fields[ABOUT];
		whole = new_box(GTK_ORIENTATION_VERTICAL, 2);
		if (*text) add(whole, new_label(text, "caption-heading"));
		part->widget = new_label("", strcmp(look, "dim") == 0 ? "dim-label" : NULL);
		if (strcmp(look, "error") == 0) add_class(part->widget, "error");
		wrap_label(part->widget, true);
		gtk_label_set_selectable(GTK_LABEL(part->widget), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(part->widget), 80);
		add(whole, part->widget);
		add_class(whole, "ot-say");
		if (*look) add_class(whole, look);
		if (*fields[MORE]) when_right_pressed(part->widget, say_pressed, part);
		return whole;
	}
	if (strcmp(kind, "code") == 0 || strcmp(kind, "area") == 0) {
		bool is_code = *kind == 'c';
		part->widget = gtk_text_view_new();
		gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(part->widget), GTK_WRAP_WORD_CHAR);
		gtk_text_view_set_left_margin(GTK_TEXT_VIEW(part->widget), 8), gtk_text_view_set_right_margin(GTK_TEXT_VIEW(part->widget), 8);
		gtk_text_view_set_top_margin(GTK_TEXT_VIEW(part->widget), 6), gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(part->widget), 6);
		gtk_text_view_set_accepts_tab(GTK_TEXT_VIEW(part->widget), FALSE);
		if (is_code) gtk_text_view_set_editable(GTK_TEXT_VIEW(part->widget), FALSE);
		if (is_code || strcmp(part->panel->kind, "over") == 0) gtk_text_view_set_monospace(GTK_TEXT_VIEW(part->widget), TRUE);
		whole = new_scroller(true);
		put_in(whole, part->widget);
		gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(whole), is_code ? 120 : 64);
		gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(whole), 600);
		gtk_widget_set_vexpand(whole, is_code || strcmp(part->panel->kind, "over") == 0 || strcmp(part->panel->kind, "side") == 0);
		gtk_widget_set_hexpand(whole, TRUE);
		if (*text) *label = new_label(text, NULL);
		call_it(part->widget, *text ? text : fields[MORE]);
		if (!is_code) {
			link_part(gtk_text_view_get_buffer(GTK_TEXT_VIEW(part->widget)), "changed", G_CALLBACK(part_area), part, 0);
			first_keys(part->widget, area_key, part);
		}
		return whole;
	}
	if (strcmp(kind, "check") == 0) {
		whole = part->widget = gtk_check_button_new_with_label(text);
		link_part(whole, TOGGLED, G_CALLBACK(part_check), part, G_CONNECT_SWAPPED);
		return whole;
	}
	if (strcmp(kind, "button") == 0) {
		whole = part->widget = gtk_button_new_with_label(text);
		if (strcmp(fields[ABOUT], "default") == 0) add_class(whole, "suggested-action");
		link_part(whole, "clicked", G_CALLBACK(part_button), part, G_CONNECT_SWAPPED);
		return whole;
	}
	if (strcmp(kind, "tool") == 0) {
		bool is_switch = *fields[VALUE] != 0;
		whole = part->widget = is_switch ? gtk_toggle_button_new() : gtk_button_new();
		// Icons have their names from the desktop's theme. Not every theme has all of them.
		bool is_ours = g_str_has_prefix(fields[MORE], "ot-");
		GtkWidget *icon = is_ours ? new_icon(g_intern_string(fields[MORE] + 3)) : has_icon(fields[MORE]) ? new_icon_image(fields[MORE]) : gtk_label_new(text);
		if (is_ours) size_icon(icon, 16);
		put_in(whole, icon);
		if (!GTK_IS_LABEL(icon)) add_class(whole, "image-button");
		gtk_widget_set_tooltip_text(whole, text);
		add_class(whole, "flat");
		call_it(whole, text);
		link_part(whole, is_switch ? "toggled" : "clicked", is_switch ? G_CALLBACK(part_tool) : G_CALLBACK(part_button), part, G_CONNECT_SWAPPED);
		return whole;
	}
	if (strcmp(kind, "menu") == 0) {
		whole = part->widget = gtk_button_new_with_label(text);
		link_part(whole, "clicked", G_CALLBACK(part_menu), part, G_CONNECT_SWAPPED);
		return whole;
	}
	if (strcmp(kind, "web") == 0) {
		char *content = with_lines(fields[VALUE]);
		GtkWidget *page = new_page_part(content, strcmp(fields[MORE], "html") == 0);
		if (!page) page = new_label("Pages need WebKitGTK.", NULL);
		g_free(content);
		gtk_widget_set_size_request(page, -1, 120);
		gtk_widget_set_vexpand(page, TRUE), gtk_widget_set_hexpand(page, TRUE);
		if (!*text) return page;
		whole = new_box(GTK_ORIENTATION_VERTICAL, 4);
		add(whole, new_label(text, "heading")), add(whole, page);
		return whole;
	}
	if (strcmp(kind, "rows") == 0) {
		part->widget = gtk_list_box_new();
		gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(part->widget), FALSE);
		link_part(part->widget, "selected-rows-changed", G_CALLBACK(part_selected), part, G_CONNECT_SWAPPED);
		link_part(part->widget, "row-activated", G_CALLBACK(part_activated), part, 0);
		when_right_pressed(part->widget, list_pressed, part);
		call_it(part->widget, *text ? text : fields[NAME]);
		GtkWidget *scroller = new_scroller(true);
		put_in(scroller, part->widget);
		gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
		gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroller), 96);
		gtk_widget_set_vexpand(scroller, TRUE);
		gtk_widget_set_hexpand(scroller, TRUE);
		if (!*text) return scroller;
		whole = new_box(GTK_ORIENTATION_VERTICAL, 4);
		add(whole, new_label(text, "heading"));
		add(whole, scroller);
		return whole;
	}
	if (*text) *label = new_label(text, NULL);
	if (strcmp(kind, "choice") == 0 || strcmp(kind, "radio") == 0) {
		char **labels, **values = split_options(fields[MORE], &labels);
		whole = part->widget = new_choice(labels);
		g_object_set_data_full(G_OBJECT(whole), "values", values, (GDestroyNotify)g_strfreev);
		gtk_widget_set_halign(whole, GTK_ALIGN_START);
		link_part(whole, CHOSEN, G_CALLBACK(part_choice), part, G_CONNECT_SWAPPED);
		g_strfreev(labels);
	} else if (strcmp(kind, "number") == 0 || strcmp(kind, "slider") == 0) {
		char **parts = g_strsplit(fields[MORE], "|", 4);
		double least = g_ascii_strtod(parts[0], NULL), most = g_ascii_strtod(parts[1] ? parts[1] : "100", NULL);
		GtkAdjustment *number = gtk_adjustment_new(least, least, most, 1, 10, 0);
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 8);
		add(whole, part->widget = gtk_spin_button_new(number, 1, 0));
		if (parts[1] && parts[2] && *parts[2]) add(whole, new_label(parts[2], NULL));
		link_part(number, "value-changed", G_CALLBACK(part_number), part, 0);
		g_strfreev(parts);
	} else if (strcmp(kind, "color") == 0 || strcmp(kind, "maybe") == 0) {
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 6);
		add(whole, part->widget = new_color_button());
		link_part(part->widget, COLORED, G_CALLBACK(part_color), part, G_CONNECT_SWAPPED);
		if (*kind == 'm') {
			add(whole, part->other = gtk_check_button_new());
			call_it(part->other, text);
			g_object_bind_property(part->other, "active", part->widget, "sensitive", G_BINDING_SYNC_CREATE);
			link_part(part->other, TOGGLED, G_CALLBACK(part_maybe), part, G_CONNECT_SWAPPED);
		}
	} else if (strcmp(kind, "file") == 0 || strcmp(kind, "folder") == 0) {
		whole = new_box(GTK_ORIENTATION_HORIZONTAL, 6);
		part->widget = gtk_entry_new();
		gtk_widget_set_hexpand(part->widget, TRUE);
		GtkWidget *button = gtk_button_new_with_label("Choose…");
		link_part(part->widget, "changed", G_CALLBACK(part_typed), part, G_CONNECT_SWAPPED);
		link_part(button, "clicked", G_CALLBACK(part_browse), part, G_CONNECT_SWAPPED);
		add(whole, part->widget), add(whole, button);
	} else {
		// text, search and password
		whole = part->widget = *kind == 's' ? gtk_search_entry_new() : *kind == 'p' ? new_password() : gtk_entry_new();
		if (*kind != 'p') g_object_set(whole, "placeholder-text", fields[MORE], NULL);
		gtk_widget_set_hexpand(whole, TRUE);
		call_it(whole, *text ? text : *fields[MORE] ? fields[MORE] : fields[NAME]);
		link_part(whole, "changed", G_CALLBACK(part_typed), part, G_CONNECT_SWAPPED);
		if (*kind != 's') link_part(whole, "activate", G_CALLBACK(part_entered), part, G_CONNECT_SWAPPED);
#if GTK_MAJOR_VERSION == 3
		first_keys(whole, panel_key, part->panel);
#endif
	}
	return whole;
}

static void fill_part(struct part *part) {
	const char *kind = part->fields[KIND], *value = part->fields[VALUE];
	GtkWidget *widget = part->widget;
	if (!widget) return;
	gtk_widget_set_sensitive(widget, *part->fields[ON] == '1');
	const char *about = part->fields[ABOUT];
	bool is_word = strcmp(about, "default") == 0 || strcmp(about, "focus") == 0 || strcmp(kind, "say") == 0 || strcmp(kind, "code") == 0;
	gtk_widget_set_tooltip_text(widget, *about && !is_word ? about : NULL);
	if (part->rows) fill_rows(part);
	else if (strcmp(kind, "check") == 0) set_checked(widget, strcmp(value, "yes") == 0);
	else if (strcmp(kind, "choice") == 0 || strcmp(kind, "radio") == 0) {
		char **values = g_object_get_data(G_OBJECT(widget), "values");
		for (int it = 0; values[it]; it++) if (strcmp(values[it], value) == 0 && chosen_in(widget) != it) choose_in(widget, it);
	} else if (strcmp(kind, "number") == 0 || strcmp(kind, "slider") == 0) gtk_spin_button_set_value(GTK_SPIN_BUTTON(widget), g_ascii_strtod(value, NULL));
	else if (strcmp(kind, "color") == 0 || strcmp(kind, "maybe") == 0) {
		set_well(widget, value);
		if (part->other) set_checked(part->other, *part->fields[MORE] == '1');
	} else if (strcmp(kind, "tool") == 0 && *value) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), strcmp(value, "yes") == 0);
	else if (strcmp(kind, "say") == 0) set_say(part);
	else if (strcmp(kind, "code") == 0 || strcmp(kind, "area") == 0) set_area(part);
	else if (strcmp(kind, "fact") == 0) gtk_label_set_text(GTK_LABEL(widget), value);
	else if (GTK_IS_EDITABLE(widget) && strcmp(text_in(widget), value) != 0) {
		set_text(widget, value);
		gtk_editable_set_position(GTK_EDITABLE(widget), -1);
	}
}

// ---- Building ----

static void clear_panel(gpointer data) {
	struct panel *panel = data;
	g_ptr_array_unref(panel->items);
	g_free(panel->kind), g_free(panel->shape);
}
static void clear_part(gpointer data) {
	struct part *part = data;
	g_strfreev(part->fields);
	if (part->rows) g_ptr_array_unref(part->rows);
	g_rc_box_release_full(part->panel, clear_panel);
}
static void free_part(gpointer data) { g_rc_box_release_full(data, clear_part); }

static void build_panel(struct panel *panel) {
	GtkWidget *body = panel->body, *to = body, *columns = NULL, *bar = NULL, *grid = NULL;
	int row = 0;
	empty(body);
	for (guint it = 0; it < panel->items->len; it++) {
		struct part *part = panel->items->pdata[it];
		const char *kind = part->fields[KIND];
		if (strcmp(kind, "column") == 0) {
			if (!columns) {
				add(body, columns = new_box(GTK_ORIENTATION_HORIZONTAL, 14));
				gtk_widget_set_vexpand(columns, TRUE);
			}
			add(columns, to = new_box(GTK_ORIENTATION_VERTICAL, 8));
			gtk_widget_set_hexpand(to, TRUE);
			grid = NULL;
			continue;
		}
		if (strcmp(kind, "end") == 0) {
			columns = grid = NULL, to = body;
			continue;
		}
		if (strcmp(kind, "bar") == 0) {
			add(to, bar = new_box(GTK_ORIENTATION_HORIZONTAL, 6));
			grid = NULL;
			continue;
		}
		if (strcmp(kind, "endbar") == 0) {
			bar = NULL;
			continue;
		}
		if (strcmp(kind, "fill") == 0) {
			GtkWidget *room = new_box(GTK_ORIENTATION_HORIZONTAL, 0);
			gtk_widget_set_hexpand(room, TRUE);
			add(bar ? bar : to, room);
			continue;
		}
		GtkWidget *label = NULL, *whole = make_part(part, &label);
		if (!whole) continue;
		if (bar) {
			if (label) add(bar, label);
			// In a row of things, text stays on its line.
			if (GTK_IS_LABEL(whole)) wrap_label(whole, false);
			add(bar, whole);
		} else if (label) {
			// Labels stand below each other, and so do what they are for.
			if (!grid) add(to, grid = new_grid()), row = 0;
			gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
			gtk_grid_attach(GTK_GRID(grid), whole, 1, row++, 1, 1);
			gtk_widget_set_hexpand(whole, TRUE);
		} else {
			grid = NULL;
			add(to, whole);
		}
	}
}

// Reads the lines of a panel. Rows belong to the list before them.
static GPtrArray *read_panel(struct panel *panel, char **lines) {
	GPtrArray *items = g_ptr_array_new_with_free_func(free_part);
	struct part *list = NULL;
	for (char **line = lines; *line && **line; line++) {
		char **fields = g_strsplit(*line, "\t", FIELDS);
		if (g_strv_length(fields) < FIELDS) {
			g_strfreev(fields);
			continue;
		}
		if (strcmp(fields[KIND], "row") == 0 && list) {
			g_ptr_array_add(list->rows, fields);
			continue;
		}
		struct part *part = g_rc_box_new0(struct part);
		part->panel = g_rc_box_acquire(panel), part->fields = fields;
		if (strcmp(fields[KIND], "rows") == 0) list = part, part->rows = g_ptr_array_new_with_free_func((GDestroyNotify)g_strfreev);
		g_ptr_array_add(items, part);
	}
	return items;
}

static char *shape_of_panel(GPtrArray *items) {
	GString *shape = g_string_new("");
	for (guint it = 0; it < items->len; it++) {
		char **fields = ((struct part *)items->pdata[it])->fields;
		bool is_said = strcmp(fields[KIND], "say") == 0;
		bool is_marked = strcmp(fields[KIND], "maybe") == 0;
		g_string_append_printf(shape, "%s\t%s\t%s\t%s\t%d\n", fields[KIND], fields[NAME], fields[LABEL], is_marked ? "" : fields[MORE], is_said ? (int)*fields[ABOUT] : *fields[VALUE] != 0 && strcmp(fields[KIND], "tool") == 0);
	}
	return g_string_free(shape, FALSE);
}

static bool same_rows(GPtrArray *one, GPtrArray *two) {
	if (one->len != two->len) return false;
	for (guint it = 0; it < one->len; it++) if (!g_strv_equal((const char *const *)one->pdata[it], (const char *const *)two->pdata[it])) return false;
	return true;
}

static void panel_closing(struct panel *panel) {
	if (!panel->is_closing) ot_panel_set(ot, panel->id, "!close", "");
}
#if GTK_MAJOR_VERSION == 4
#define CLOSING "close-request"
static gboolean panel_window_closing(GtkWindow *window, struct panel *panel) {
#else
#define CLOSING "delete-event"
static gboolean panel_window_closing(GtkWidget *window, GdkEvent *event, struct panel *panel) {
#endif
	panel_closing(panel);
	return TRUE;
}

// Keys that work wherever the keyboard is in a panel.
static gboolean panel_key(guint sym, uint32_t bits, gpointer data) {
	struct panel *panel = data;
	struct part *list = list_in(panel), *search = NULL, *button = NULL;
	for (guint it = 0; it < panel->items->len; it++) {
		struct part *part = panel->items->pdata[it];
		if (!part->widget) continue;
		if (strcmp(part->fields[KIND], "search") == 0 && !search && has_keyboard(part->widget)) search = part;
		if (strcmp(part->fields[ABOUT], "default") == 0) button = part;
	}
	if (sym == GDK_KEY_Escape) {
		panel_closing(panel);
		return TRUE;
	}
	if (search && (sym == GDK_KEY_Return || sym == GDK_KEY_KP_Enter)) {
		tell(search, "!", bits & OT_SHIFT ? "shift" : "");
		return TRUE;
	}
	if (search && list && (sym == GDK_KEY_Down || sym == GDK_KEY_Up)) {
		GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(list->widget));
		int at = row ? gtk_list_box_row_get_index(row) : -1;
		GtkListBoxRow *next;
		// Headings can't be chosen, so it goes over them.
		do {
			at += sym == GDK_KEY_Down ? 1 : -1;
			next = at < 0 ? NULL : gtk_list_box_get_row_at_index(GTK_LIST_BOX(list->widget), at);
		} while (next && !gtk_list_box_row_get_selectable(next));
		if (next) {
			gtk_list_box_select_row(GTK_LIST_BOX(list->widget), next);
			GtkWidget *scroller = gtk_widget_get_ancestor(list->widget, GTK_TYPE_SCROLLED_WINDOW);
			// All rows are about as high as each other, so its place is easy to tell.
			int height = height_of(GTK_WIDGET(next));
			if (scroller) gtk_adjustment_clamp_page(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller)), at * height, (at + 1) * height);
		}
		return TRUE;
	}
	if (search && sym == GDK_KEY_Tab) {
		ot_panel_set(ot, panel->id, "tab", "");
		return TRUE;
	}
	GtkWidget *window = window_of_widget(panel->body), *focus = window ? gtk_window_get_focus(GTK_WINDOW(window)) : NULL;
	bool is_field = focus && (GTK_IS_TEXT_VIEW(focus) || GTK_IS_BUTTON(focus) || GTK_IS_LIST_BOX_ROW(focus));
	if (button && !is_field && !(focus && GTK_IS_EDITABLE(focus)) && (sym == GDK_KEY_Return || sym == GDK_KEY_KP_Enter)) {
		part_button(button);
		return TRUE;
	}
	return FALSE;
}

// ---- Placing ----

// A panel over the terminal is held by its upper edge, and moves with it.
static void drag_begins(GtkGestureDrag *drag, double x, double y, struct panel *panel) {
	g_object_set_data(G_OBJECT(drag), "x", GINT_TO_POINTER((int)panel->x)), g_object_set_data(G_OBJECT(drag), "y", GINT_TO_POINTER((int)panel->y));
}
static void drag_goes(GtkGestureDrag *drag, double x, double y, struct panel *panel) {
	panel->x = MAX(0, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(drag), "x")) + x);
	panel->y = MAX(0, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(drag), "y")) + y);
	gtk_widget_set_margin_start(panel->holder, panel->x), gtk_widget_set_margin_top(panel->holder, panel->y);
}
static void drag_ends(GtkGestureDrag *drag, double x, double y, struct panel *panel) {
	char *place = g_strdup_printf("%d,%d,%d,%d", (int)panel->x, (int)panel->y, (int)panel->width, (int)panel->height);
	if (x != 0 || y != 0) ot_panel_set(ot, panel->id, "!place", place);
	g_free(place);
}

// A sheet hangs in its window until it is done, where the desktop has something for that.
static bool open_sheet(struct panel *panel, OtView *view, const char *title) {
#if GTK_MAJOR_VERSION == 4
	if (!has_adw || !view) return false;
	panel->is_dialog = true;
	GtkWidget *frame = adw.toolbar_view_new();
	panel->holder = adw.dialog_new();
	adw.toolbar_view_add_top_bar(frame, adw.header_bar_new());
	adw.toolbar_view_set_content(frame, panel->body);
	adw.dialog_set_title(panel->holder, title);
	adw.dialog_set_child(panel->holder, frame);
	if (panel->width > 0) adw.dialog_set_content_width(panel->holder, panel->width);
	if (panel->height > 0) adw.dialog_set_content_height(panel->holder, panel->height);
	g_signal_connect_swapped(panel->holder, "closed", G_CALLBACK(panel_closing), panel);
	first_keys(panel->holder, panel_key, panel);
	adw.dialog_present(panel->holder, GTK_WIDGET(view->window));
	return true;
#else
	return false;
#endif
}

static void open_holder(struct panel *panel, OtView *view, const char *title, const char *flags) {
	GtkWidget *body = panel->body;
	bool is_window = strcmp(panel->kind, "window") == 0, is_sheet = strcmp(panel->kind, "sheet") == 0;
	if (is_sheet && open_sheet(panel, view, title)) return;
	if (is_window || is_sheet) {
		GtkWidget *window = panel->holder = new_panel_window(body);
		gtk_window_set_title(GTK_WINDOW(window), title);
		gtk_window_set_icon_name(GTK_WINDOW(window), "openterm2");
		if (view) gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(view->window));
		if (is_sheet) gtk_window_set_modal(GTK_WINDOW(window), TRUE);
		if (panel->width > 0) gtk_window_set_default_size(GTK_WINDOW(window), panel->width, panel->height > 0 ? panel->height : -1);
		g_signal_connect(window, CLOSING, G_CALLBACK(panel_window_closing), panel);
		// The whole window listens, since nothing in it may have the keyboard.
		first_keys(window, panel_key, panel);
		show_window(window);
	} else if (view && strcmp(panel->kind, "side") == 0) {
		panel->holder = body;
		first_keys(body, panel_key, panel);
		add_class(body, "ot-toolbelt");
		gtk_widget_set_size_request(body, panel->width > 0 ? panel->width : 260, -1);
		gtk_widget_set_hexpand(body, FALSE);
		add(view->side, body);
	} else if (view) {
		GtkWidget *frame = panel->holder = new_box(GTK_ORIENTATION_VERTICAL, 0);
		first_keys(frame, panel_key, panel);
		add_class(frame, "ot-over");
#if GTK_MAJOR_VERSION == 4
		gtk_widget_set_overflow(frame, GTK_OVERFLOW_HIDDEN);
#endif
		if (*title) {
			GtkWidget *head = new_box(GTK_ORIENTATION_HORIZONTAL, 6), *name = new_label(title, "heading"), *close = gtk_button_new(), *handle = head;
			put_in(close, new_icon_image("window-close-symbolic"));
			gtk_widget_set_hexpand(name, TRUE);
			add_class(close, "flat"), add_class(close, "circular");
			call_it(close, "Close");
			g_signal_connect_swapped(close, "clicked", G_CALLBACK(panel_closing), panel);
			add(head, name), add(head, close);
			add_class(head, "ot-over-head");
#if GTK_MAJOR_VERSION == 3
			// Boxes have no events of their own there.
			handle = gtk_event_box_new();
			put_in(handle, head);
#endif
			if (has_word(flags, "movable")) {
				GtkGesture *drag = new_drag(handle);
				g_signal_connect(drag, "drag-begin", G_CALLBACK(drag_begins), panel);
				g_signal_connect(drag, "drag-update", G_CALLBACK(drag_goes), panel);
				g_signal_connect(drag, "drag-end", G_CALLBACK(drag_ends), panel);
			}
			add(frame, handle);
		}
		add(frame, body);
		gtk_widget_set_vexpand(body, TRUE);
		gtk_widget_set_halign(frame, GTK_ALIGN_START), gtk_widget_set_valign(frame, GTK_ALIGN_START);
		gtk_overlay_add_overlay(GTK_OVERLAY(view->over), frame);
	}
}

static void place_panel(struct panel *panel) {
	if (strcmp(panel->kind, "over") != 0 || !panel->holder) return;
	gtk_widget_set_margin_start(panel->holder, MAX(0, panel->x)), gtk_widget_set_margin_top(panel->holder, MAX(0, panel->y));
	gtk_widget_set_size_request(panel->holder, panel->width > 0 ? panel->width : -1, panel->height > 0 ? panel->height : -1);
}

// Whether the keyboard is in a widget, or in something inside of it.
static bool holds_keyboard(GtkWidget *widget) {
	GtkWidget *window = window_of_widget(widget), *focus = window ? gtk_window_get_focus(GTK_WINDOW(window)) : NULL;
	return focus && (focus == widget || gtk_widget_is_ancestor(focus, widget));
}

static void free_panel(gpointer data) {
	struct panel *panel = data;
	panel->is_closing = panel->is_filling = true;
	g_clear_handle_id(&panel->idle, g_source_remove);
	OtView *view = view_of(panel->window);
	bool had_keyboard = panel->holder && holds_keyboard(panel->holder);
	if (panel->holder) {
		g_signal_handlers_disconnect_by_data(panel->holder, panel);
#if GTK_MAJOR_VERSION == 4
		if (panel->is_dialog) adw.dialog_force_close(panel->holder);
		else
#endif
		if (GTK_IS_WINDOW(panel->holder)) end_window(panel->holder);
		else if (view && strcmp(panel->kind, "side") == 0) take_out(view->side, panel->holder);
		else if (view) take_over(view->over, panel->holder);
	}
	if (view && (had_keyboard || panel->is_dialog)) take_focus(view);
	// Its parts hold it, so they go first.
	g_ptr_array_set_size(panel->items, 0);
	g_object_unref(panel->body);
	g_rc_box_release_full(panel, clear_panel);
}

static gboolean refresh_panel(gpointer data) {
	struct panel *panel = data;
	panel->idle = 0;
	char *text = ot_panel(ot, panel->id);
	char **lines = g_strsplit(text, "\n", -1), **head = g_strsplit(lines[0] ? lines[0] : "", "\t", 6);
	ot_free(text);
	if (g_strv_length(head) < 6) {
		g_strfreev(lines), g_strfreev(head);
		return G_SOURCE_REMOVE;
	}
	// panel, its kind, its window, its place, its title and its flags
	char **place = g_strsplit(head[3], ",", 4);
	if (g_strv_length(place) == 4) panel->x = atof(place[0]), panel->y = atof(place[1]), panel->width = atof(place[2]), panel->height = atof(place[3]);
	g_strfreev(place);
	OtView *view = view_of(panel->window);
	bool is_first = !panel->holder;
	if (is_first) {
		g_free(panel->kind);
		panel->kind = g_strdup(head[1]);
		open_holder(panel, view, head[4], head[5]);
	} else if (GTK_IS_WINDOW(panel->holder)) {
		gtk_window_set_title(GTK_WINDOW(panel->holder), head[4]);
	}
	place_panel(panel);

	GPtrArray *items = read_panel(panel, lines + 1);
	char *shape = shape_of_panel(items);
	panel->is_filling = true;
	if (g_strcmp0(shape, panel->shape) == 0) {
		// The same widgets with other values.
		for (guint it = 0; it < items->len; it++) {
			struct part *old = panel->items->pdata[it], *new = items->pdata[it];
			bool is_same = g_strv_equal((const char *const *)old->fields, (const char *const *)new->fields) && (!old->rows || same_rows(old->rows, new->rows));
			char **fields = old->fields;
			GPtrArray *rows = old->rows;
			old->fields = new->fields, new->fields = fields;
			old->rows = new->rows, new->rows = rows;
			if (!is_same) fill_part(old);
		}
		g_ptr_array_unref(items);
	} else {
		// The keyboard stays where it was, if that is still there.
		char *name = NULL;
		int at = -1;
		for (guint it = 0; it < panel->items->len; it++) {
			struct part *part = panel->items->pdata[it];
			if (part->widget && holds_keyboard(part->widget)) {
				name = g_strdup(part->fields[NAME]);
				if (GTK_IS_EDITABLE(part->widget)) at = gtk_editable_get_position(GTK_EDITABLE(part->widget));
			}
		}
		empty(panel->body);
		g_ptr_array_unref(panel->items);
		panel->items = items;
		build_panel(panel);
		show_all(panel->holder ? panel->holder : panel->body);
		GtkWidget *wanted = NULL, *first = NULL;
		for (guint it = 0; it < items->len; it++) {
			struct part *part = items->pdata[it];
			fill_part(part);
			if (!part->widget) continue;
			if (name && strcmp(part->fields[NAME], name) == 0) wanted = part->widget;
			bool is_field = strcmp(part->fields[KIND], "search") == 0 || strcmp(part->fields[KIND], "area") == 0 || strcmp(part->fields[ABOUT], "focus") == 0;
			if (!first && is_field) first = part->widget;
		}
		bool takes = is_first && (strcmp(panel->kind, "side") != 0 && !has_word(head[5], "quiet"));
		if (!wanted && takes) wanted = first;
		if (wanted) gtk_widget_grab_focus(wanted);
		if (wanted && GTK_IS_EDITABLE(wanted)) gtk_editable_set_position(GTK_EDITABLE(wanted), at);
		g_free(name);
	}
	panel->is_filling = false;
	g_free(panel->shape);
	panel->shape = shape;
	// A long list or a chat shows its end.
	g_strfreev(lines), g_strfreev(head);
	return G_SOURCE_REMOVE;
}

static void panel_changed(uint64_t id, uint64_t window) {
	if (!panels) panels = g_hash_table_new_full(NULL, NULL, NULL, free_panel);
	struct panel *panel = g_hash_table_lookup(panels, GSIZE_TO_POINTER(id));
	if (!panel) {
		panel = g_rc_box_new0(struct panel);
		panel->id = id, panel->window = window;
		panel->kind = g_strdup("");
		panel->items = g_ptr_array_new_with_free_func(free_part);
		panel->body = g_object_ref_sink(new_box(GTK_ORIENTATION_VERTICAL, 8));
		add_class(panel->body, "ot-panel");
		g_hash_table_insert(panels, GSIZE_TO_POINTER(id), panel);
	}
	// Later, since this may come from a widget that would be made anew.
	if (!panel->idle) panel->idle = g_idle_add_full(G_PRIORITY_HIGH_IDLE, refresh_panel, panel, NULL);
}

static void panel_gone(uint64_t id) {
	if (panels) g_hash_table_remove(panels, GSIZE_TO_POINTER(id));
}

// What is behind a window can only be seen if the window draws no ground of its own. The bars keep theirs.
static void show_ground(GtkWidget *window, int kind) {
	add_style();
	(kind > 0 ? add_class : remove_class)(window, "ot-clear");
	(kind > 1 ? add_class : remove_class)(window, "ot-blurred");
}

static const char PANEL_STYLE[] =
	".ot-panel { padding: 12px; }\n"
#if GTK_MAJOR_VERSION == 4
	"window.ot-clear { background: none; }\n"
	"window.ot-blurred { backdrop-filter: blur(24px); }\n"
	"window.ot-clear.ot-minimal toolbarview > .top-bar, window.ot-clear.ot-minimal toolbarview > .bottom-bar { background: none; }\n"
	// The tabs in the title bar are as high as its buttons, and have no bar of their own around them.
	".ot-compact headerbar { min-height: 40px; }\n"
	".ot-compact headerbar > windowhandle > box { padding: 0 6px; min-height: 40px; border-spacing: 4px; }\n"
	".ot-compact headerbar label.heading { margin: 0 8px; }\n"
	".ot-compact headerbar tabbar, .ot-compact headerbar tabbar revealer { background: none; box-shadow: none; }\n"
	".ot-compact headerbar tabbar .box { background: none; box-shadow: none; border: none; min-height: 34px; padding: 3px 0; }\n"
	".ot-minimal headerbar { box-shadow: none; border: none; }\n"
	".ot-minimal headerbar tab, .ot-minimal headerbar button { color: inherit; }\n"
	".ot-minimal headerbar tab:selected { background: alpha(currentColor, 0.13); border-color: transparent; box-shadow: none; }\n"
#else
	"window.ot-clear, window.ot-clear > box, window.ot-clear overlay { background: none; }\n"
	"window.ot-clear menubar { background-color: GROUND; }\n"
	".ot-no-title { min-height: 0; padding: 0; margin: 0; border: none; box-shadow: none; background: none; }\n"
#endif
	".ot-web { background-color: GROUND; color: TEXT; }\n"
	".ot-web-bar { padding: 4px 6px; }\n"
	".ot-over { background: GROUND; color: TEXT; border-radius: 12px; border: 1px solid alpha(currentColor, 0.15); box-shadow: 0 2px 12px alpha(black, 0.25); }\n"
	".ot-over-head { padding: 6px 6px 0 12px; }\n"
	".ot-toolbelt { padding: 8px; border-left: 1px solid alpha(currentColor, 0.12); background: GROUND; color: TEXT; }\n"
	".ot-row { padding: 4px 6px; }\n"
	".ot-panel scrolledwindow, .ot-panel scrolledwindow textview { border-radius: 8px; }\n"
	".ot-keycap { padding: 1px 6px; border-radius: 6px; background: alpha(currentColor, 0.1); font-size: smaller; }\n"
	".ot-say { padding: 8px 10px; border-radius: 10px; }\n"
	".ot-say.user { background: alpha(ACCENT_BACK, 0.18); }\n"
	".ot-say.tool { background: alpha(currentColor, 0.07); }\n"
	".ot-option { padding: 4px 10px; min-height: 24px; border-radius: 6px; font-weight: normal; }\n";
