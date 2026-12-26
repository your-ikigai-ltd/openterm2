// Asks the desktop to blur what is behind a window, with the Wayland protocol ext-background-effect. GTK 4 does this by
// itself, and the others need it. It has a queue of its own, so the toolkit doesn't notice.
#include <stdbool.h>
#include <string.h>
#include <wayland-client.h>

#include "background-effect-client.h"

static struct {
	struct wl_compositor *compositor;
	struct ext_background_effect_manager_v1 *manager;
	bool can;
} blur;

// What one window has asked for.
struct blurred {
	struct wl_surface *surface;
	struct ext_background_effect_surface_v1 *effect;
	int x, y, width, height, radius;
};

static void blur_abilities(void *data, struct ext_background_effect_manager_v1 *manager, uint32_t flags) {
	blur.can = flags & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR;
}

static void blur_added(void *data, struct wl_registry *registry, uint32_t name, const char *kind, uint32_t version) {
	static const struct ext_background_effect_manager_v1_listener listener = {blur_abilities};
	if (strcmp(kind, wl_compositor_interface.name) == 0) {
		blur.compositor = (struct wl_compositor *)wl_registry_bind(registry, name, &wl_compositor_interface, 1);
	} else if (strcmp(kind, ext_background_effect_manager_v1_interface.name) == 0) {
		blur.manager = (struct ext_background_effect_manager_v1 *)wl_registry_bind(registry, name, &ext_background_effect_manager_v1_interface, 1);
		ext_background_effect_manager_v1_add_listener(blur.manager, &listener, NULL);
	}
}

static void blur_removed(void *data, struct wl_registry *registry, uint32_t name) {}

// Whether the desktop can blur. Call it once, before the others.
static bool blur_start(struct wl_display *display) {
	static const struct wl_registry_listener listener = {blur_added, blur_removed};
	struct wl_event_queue *queue = wl_display_create_queue(display);
	struct wl_display *own = (struct wl_display *)wl_proxy_create_wrapper(display);
	if (!queue || !own) return false;
	wl_proxy_set_queue((struct wl_proxy *)own, queue);
	struct wl_registry *registry = wl_display_get_registry(own);
	wl_proxy_wrapper_destroy(own);
	wl_registry_add_listener(registry, &listener, NULL);
	// First what there is, and then what it can do.
	wl_display_roundtrip_queue(display, queue);
	wl_display_roundtrip_queue(display, queue);
	return blur.can && blur.compositor;
}

// Has to come before the surface is gone, or right after: a new one starts without blur.
static void blur_end(struct blurred *it) {
	if (it->effect) ext_background_effect_surface_v1_destroy(it->effect);
	memset(it, 0, sizeof(*it));
}

// Blurs behind this part of a surface, in points, from its next commit on. radius is that of its corners.
static void blur_place(struct blurred *it, struct wl_surface *surface, int x, int y, int width, int height, int radius) {
	if (!blur.can || !blur.compositor || !surface) return;
	if (it->surface != surface) blur_end(it);
	if (it->effect && it->x == x && it->y == y && it->width == width && it->height == height && it->radius == radius) return;
	if (!it->effect) it->effect = ext_background_effect_manager_v1_get_background_effect(blur.manager, surface);
	it->surface = surface, it->x = x, it->y = y, it->width = width, it->height = height, it->radius = radius;
	struct wl_region *region = wl_compositor_create_region(blur.compositor);
	wl_region_add(region, x, y + radius, width, height - 2 * radius);
	for (int row = 0; row < radius; row++) {
		// How far in the round corner is there: the first point of the row that is in the circle.
		int in = 0;
		double up = radius - row - 0.5;
		while (in < radius && (radius - in - 0.5) * (radius - in - 0.5) + up * up > (double)radius * radius) in++;
		wl_region_add(region, x + in, y + row, width - 2 * in, 1);
		wl_region_add(region, x + in, y + height - 1 - row, width - 2 * in, 1);
	}
	ext_background_effect_surface_v1_set_blur_region(it->effect, region);
	wl_region_destroy(region);
}
