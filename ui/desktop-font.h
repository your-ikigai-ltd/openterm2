// The desktop's font for terminals, from GNOME's settings, which other desktops with GTK have as well. It needs `ot`.
#pragma once
#include <gio/gio.h>
#include <pango/pango.h>

static void tell_font(GSettings *settings) {
	char *name = g_settings_get_string(settings, "monospace-font-name");
	PangoFontDescription *font = pango_font_description_from_string(name);
	const char *family = pango_font_description_get_family(font);
	double size = pango_font_description_get_size(font) / (double)PANGO_SCALE;
	// There are 96 of our points in an inch, and 72 of a font's.
	if (!pango_font_description_get_size_is_absolute(font)) size *= 96.0 / 72;
	ot_font(ot, family ? family : "", size * g_settings_get_double(settings, "text-scaling-factor"));
	pango_font_description_free(font);
	g_free(name);
}

static void follow_font(void) {
	GSettingsSchemaSource *source = g_settings_schema_source_get_default();
	GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, "org.gnome.desktop.interface", TRUE) : NULL;
	if (!schema) return;
	if (g_settings_schema_has_key(schema, "monospace-font-name") && g_settings_schema_has_key(schema, "text-scaling-factor")) {
		// It lives as long as the app.
		GSettings *settings = g_settings_new("org.gnome.desktop.interface");
		g_signal_connect(settings, "changed::monospace-font-name", G_CALLBACK(tell_font), NULL);
		g_signal_connect(settings, "changed::text-scaling-factor", G_CALLBACK(tell_font), NULL);
		tell_font(settings);
	}
	g_settings_schema_unref(schema);
}
