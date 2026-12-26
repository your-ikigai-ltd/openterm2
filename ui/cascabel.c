// openTerm2 on Cascabel, straight on Wayland. The desktop draws the title bar, and shows the menus in its menu bar.
// It works on other desktops that draw title bars for apps too.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

#include "appmenu-client.h"
#include "cursor-shape-client.h"
#include "blur.h"
#include "fractional-scale-client.h"
#include "openterm2.h"
#include "primary-selection-client.h"
#include "viewporter-client.h"
#include "xdg-decoration-client.h"
#include "xdg-shell-client.h"

// One step of a wheel, in points. It is about three lines.
#define WHEEL_STEP 48.0

struct buffer {
	struct wl_buffer *buffer;
	uint32_t *pixels;
	size_t size;
	int width, height;
	bool busy;
	int top, bottom; // The rows that are older here than in the core's picture.
	int room; // For a shadow around the picture, in pixels.
};

struct window {
	struct window *next;
	uint64_t id;
	struct wl_surface *surface;
	struct xdg_surface *xdg;
	struct xdg_toplevel *toplevel;
	struct zxdg_toplevel_decoration_v1 *decoration;
	struct org_kde_kwin_appmenu *menu;
	struct wp_viewport *viewport;
	struct wp_fractional_scale_v1 *fractional;
	struct wl_callback *frame;
	int width, height; // In points.
	int ground; // As OT_GROUND says it.
	struct blurred blurred;
	double scale;
	bool is_configured, is_wanted, is_full, is_hidden;
	bool is_framed, is_maximized; // Framed is without the desktop's title bar, and so with a shadow of our own.
	int shadow; // The room for that around the window, in points.
	bool is_bare; // The user wants no title bar at all.
	char *title;
	struct buffer buffers[3];
};

// Text that is coming through a pipe.
struct paste {
	struct paste *next;
	int fd;
	uint64_t window;
	char *text;
	size_t length, room;
	bool is_files, is_drop; // Paths of files, and something that was dragged here.
	double x, y;
};

// What another app, or this one, offers to paste. Both kinds of selection have the same types.
struct offer {
	void *offer;
	bool has_utf8, has_plain, has_files;
};

static struct {
	struct ot *ot;
	struct wl_display *display;
	struct wl_compositor *compositor;
	struct wl_shm *shm;
	struct wl_seat *seat;
	struct xdg_wm_base *shell;
	struct zxdg_decoration_manager_v1 *decorations;
	struct org_kde_kwin_appmenu_manager *menus;
	struct wp_viewporter *viewporter;
	struct wp_fractional_scale_manager_v1 *scales;
	struct wp_cursor_shape_manager_v1 *shapes;
	struct wl_data_device_manager *data_manager;
	struct zwp_primary_selection_device_manager_v1 *primary_manager;
	struct wl_data_device *data;
	struct zwp_primary_selection_device_v1 *primary;
	struct wl_data_source *own;
	struct zwp_primary_selection_source_v1 *own_primary;
	char *copied[2];
	char *copied_html; // The same as copied[0] with its looks, if it has any.
	void *dropped; // What is being dragged over a window: its offer, and where.
	struct window *drop_window;
	bool has_files;
	double drop_x, drop_y;
	struct offer offers[2], coming[2];
	struct paste *pastes;

	struct wl_keyboard *keyboard;
	struct xkb_context *xkb;
	struct xkb_keymap *keymap;
	struct xkb_state *keys;
	struct xkb_compose_state *compose;
	struct window *focus;
	int repeat_fd, repeat_rate, repeat_delay;
	uint32_t repeat_key;

	struct wl_pointer *pointer;
	struct wp_cursor_shape_device_v1 *cursor;
	struct window *under;
	double x, y, wheel_x, wheel_y;
	bool has_steps;
	uint32_t enter_serial, serial;
	int shape, clicks, last_button;
	uint32_t last_time;
	double last_x, last_y;

	struct window *windows;
	int timer_fd;
	int *watched;
	int watched_count;
	char *bus_name, *bus_path;
	bool has_opened, is_over;
} app;

static void *need(void *it) {
	if (!it) abort();
	return it;
}

static struct window *by_id(uint64_t id) {
	for (struct window *it = app.windows; it; it = it->next)
		if (it->id == id) return it;
	return NULL;
}

static struct window *by_surface(struct wl_surface *surface) {
	for (struct window *it = app.windows; it; it = it->next)
		if (it->surface == surface) return it;
	return NULL;
}

static void set_timer(int fd, long delay, long interval) {
	struct itimerspec time = {
		.it_value = {delay / 1000, delay % 1000 * 1000000},
		.it_interval = {interval / 1000, interval % 1000 * 1000000},
	};
	timerfd_settime(fd, 0, &time, NULL);
}

// ---- Drawing ----

static void buffer_released(void *data, struct wl_buffer *buffer) {
	((struct buffer *)data)->busy = false;
}

static const struct wl_buffer_listener buffer_listener = {buffer_released};

static void drop_buffer(struct buffer *it) {
	if (it->buffer) wl_buffer_destroy(it->buffer);
	if (it->pixels) munmap(it->pixels, it->size);
	*it = (struct buffer){0};
}

static bool make_buffer(struct buffer *it, int width, int height) {
	drop_buffer(it);
	size_t size = (size_t)width * height * 4;
	int fd = memfd_create("openterm2", MFD_CLOEXEC);
	if (fd < 0) return false;
	if (ftruncate(fd, size) != 0) {
		close(fd);
		return false;
	}
	void *pixels = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (pixels == MAP_FAILED) {
		close(fd);
		return false;
	}
	struct wl_shm_pool *pool = wl_shm_create_pool(app.shm, fd, size);
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	*it = (struct buffer){.buffer = buffer, .pixels = pixels, .size = size, .width = width, .height = height, .bottom = height};
	wl_buffer_add_listener(buffer, &buffer_listener, it);
	return true;
}

static void frame_done(void *data, struct wl_callback *callback, uint32_t time) {
	struct window *window = data;
	wl_callback_destroy(callback);
	window->frame = NULL;
}

static const struct wl_callback_listener frame_listener = {frame_done};

// ---- The shadow ----

#define SHADOW 40
#define RADIUS 16.0f
#define EDGE 6 // How far outside of the window its edges can be taken.

// How far a point is outside of a rectangle with round corners, or less than 0 in it.
static float outside(float x, float y, float left, float top, float wide, float tall, float radius) {
	float dx = fabsf(x - left - wide / 2) - wide / 2 + radius, dy = fabsf(y - top - tall / 2) - tall / 2 + radius;
	return hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - radius;
}

static uint32_t shadow_at(int x, int y, int room, int wide, int tall, float scale) {
	float blur = room * 0.8f;
	float along = (outside(x + 0.5f, y + 0.5f, room, room + 8 * scale, wide, tall, RADIUS * scale) + blur * 0.5f) / (blur * 1.5f);
	float left = 1 - fminf(fmaxf(along, 0), 1);
	float line = outside(x + 0.5f, y + 0.5f, room, room, wide, tall, RADIUS * scale) < scale ? 0.2f : 0;
	return (uint32_t)(fminf(left * left * (3 - 2 * left) * left * 0.5f + line, 1) * 255 + 0.5f) << 24;
}

static void draw_shadow(uint32_t *pixels, int wide, int tall, int room, float scale) {
	int row = wide + 2 * room;
	for (int y = 0; y < tall + 2 * room; y++)
		for (int x = 0; x < row; x++) {
			// The window itself is drawn later.
			if (x == room && y >= room && y < room + tall) x = room + wide;
			pixels[(size_t)y * row + x] = shadow_at(x, y, room, wide, tall, scale);
		}
}

// Lets the shadow through at the round corners.
static void round_corners(uint32_t *pixels, int from, int to, int wide, int tall, int room, float scale) {
	int row = wide + 2 * room, size = ceilf(RADIUS * scale);
	for (int y = from; y < to; y++) {
		if (y >= size && y < tall - size) {
			y = tall - size - 1;
			continue;
		}
		for (int it = 0; it < 2 * size; it++) {
			int x = it < size ? it : wide - 2 * size + it;
			if (x < 0 || x >= wide) continue;
			float share = fminf(fmaxf(0.5f - outside(x + 0.5f, y + 0.5f, 0, 0, wide, tall, RADIUS * scale), 0), 1);
			if (share >= 1) continue;
			uint32_t *pixel = &pixels[(size_t)(y + room) * row + room + x], below = shadow_at(x + room, y + room, room, wide, tall, scale), mixed = 0;
			for (int shift = 0; shift < 32; shift += 8)
				mixed |= (uint32_t)((*pixel >> shift & 255) * share + (below >> shift & 255) * (1 - share) + 0.5f) << shift;
			*pixel = mixed;
		}
	}
}

// Where the window is in its surface, and where the pointer counts.
static void place_window(struct window *window) {
	int room = window->shadow, edge = room ? EDGE : 0;
	xdg_surface_set_window_geometry(window->xdg, room, room, window->width, window->height);
	struct wl_region *region = wl_compositor_create_region(app.compositor);
	wl_region_add(region, room - edge, room - edge, window->width + 2 * edge, window->height + 2 * edge);
	wl_surface_set_input_region(window->surface, region);
	wl_region_destroy(region);
}

static void draw(struct window *window) {
	struct buffer *free_one = NULL;
	for (int it = 0; it < 3 && !free_one; it++)
		if (!window->buffers[it].busy) free_one = &window->buffers[it];
	if (!free_one) return; // One comes back soon.
	window->is_wanted = false;
	struct ot_picture picture;
	if (!ot_draw(app.ot, window->id, &picture)) return;
	for (int it = 0; it < 3; it++) {
		struct buffer *buffer = &window->buffers[it];
		if (picture.top >= picture.bottom) break;
		if (buffer->top >= buffer->bottom) buffer->top = picture.top, buffer->bottom = picture.bottom;
		if (picture.top < buffer->top) buffer->top = picture.top;
		if (picture.bottom > buffer->bottom) buffer->bottom = picture.bottom;
	}
	int room = lround(window->shadow * window->scale), wide = picture.width + 2 * room, tall = picture.height + 2 * room;
	bool is_new = free_one->width != wide || free_one->height != tall || free_one->room != room;
	if (!is_new && picture.top >= picture.bottom) return;
	if (is_new) {
		if (!make_buffer(free_one, wide, tall)) return;
		free_one->room = room, free_one->bottom = picture.height;
		if (room) draw_shadow(free_one->pixels, picture.width, picture.height, room, window->scale);
	}
	for (int it = free_one->top; it < free_one->bottom; it++)
		memcpy(free_one->pixels + (size_t)(it + room) * wide + room, picture.pixels + (size_t)it * picture.width, (size_t)picture.width * 4);
	if (room) round_corners(free_one->pixels, free_one->top, free_one->bottom, picture.width, picture.height, room, window->scale);
	free_one->top = free_one->bottom = 0;
	free_one->busy = true;
	wl_surface_attach(window->surface, free_one->buffer, 0, 0);
	if (is_new) wl_surface_damage_buffer(window->surface, 0, 0, INT32_MAX, INT32_MAX);
	else wl_surface_damage_buffer(window->surface, room, room + picture.top, picture.width, picture.bottom - picture.top);
	if (window->viewport) wp_viewport_set_destination(window->viewport, window->width + 2 * window->shadow, window->height + 2 * window->shadow);
	if (window->is_framed) place_window(window);
	if (window->ground < 2) blur_end(&window->blurred);
	else blur_place(&window->blurred, window->surface, window->shadow, window->shadow, window->width, window->height, window->shadow ? RADIUS : 0);
	window->frame = wl_surface_frame(window->surface);
	wl_callback_add_listener(window->frame, &frame_listener, window);
	wl_surface_commit(window->surface);
}

// ---- Windows ----

static void surface_configured(void *data, struct xdg_surface *xdg, uint32_t serial) {
	struct window *window = data;
	xdg_surface_ack_configure(xdg, serial);
	window->is_configured = window->is_wanted = true;
	ot_resize(app.ot, window->id, window->width, window->height, window->scale);
}

static const struct xdg_surface_listener surface_listener = {surface_configured};

static void toplevel_configured(void *data, struct xdg_toplevel *toplevel, int32_t width, int32_t height, struct wl_array *states) {
	struct window *window = data;
	if (width > 0) window->width = width;
	if (height > 0) window->height = height;
	bool was_full = window->is_full, was_maximized = window->is_maximized;
	window->is_full = window->is_maximized = false;
	uint32_t *state;
	wl_array_for_each(state, states) {
		if (*state == XDG_TOPLEVEL_STATE_FULLSCREEN) window->is_full = true;
		if (*state == XDG_TOPLEVEL_STATE_MAXIMIZED) window->is_maximized = true;
	}
	window->shadow = window->is_framed && !window->is_full && !window->is_maximized ? SHADOW : 0;
	if (window->is_full != was_full) ot_state(app.ot, window->id, "full", window->is_full);
	if (window->is_maximized != was_maximized) ot_state(app.ot, window->id, "maximized", window->is_maximized);
}

static void toplevel_closed(void *data, struct xdg_toplevel *toplevel) {
	ot_close(app.ot, ((struct window *)data)->id);
}

static void toplevel_bounds(void *data, struct xdg_toplevel *toplevel, int32_t width, int32_t height) {}
static void toplevel_abilities(void *data, struct xdg_toplevel *toplevel, struct wl_array *abilities) {}

static const struct xdg_toplevel_listener toplevel_listener = {
	toplevel_configured, toplevel_closed, toplevel_bounds, toplevel_abilities,
};

static void scale_changed(void *data, struct wp_fractional_scale_v1 *fractional, uint32_t scale) {
	struct window *window = data;
	window->scale = scale / 120.0;
	if (window->is_configured) ot_resize(app.ot, window->id, window->width, window->height, window->scale);
}

static const struct wp_fractional_scale_v1_listener scale_listener = {scale_changed};

static bool wants_frame(struct window *window);
static void make_window(struct window *window);

static void open_window(uint64_t id, int width, int height) {
	struct window *window = need(calloc(1, sizeof(*window)));
	*window = (struct window){.next = app.windows, .id = id, .width = width, .height = height, .scale = 1};
	app.windows = window;
	app.has_opened = true;
	window->surface = wl_compositor_create_surface(app.compositor);
	if (app.viewporter && app.scales) {
		window->viewport = wp_viewporter_get_viewport(app.viewporter, window->surface);
		window->fractional = wp_fractional_scale_manager_v1_get_fractional_scale(app.scales, window->surface);
		wp_fractional_scale_v1_add_listener(window->fractional, &scale_listener, window);
	}
	window->is_framed = wants_frame(window);
	make_window(window);
}

// Whether a window is without the desktop's title bar. Cascabel gives one to every app that asks for it, and to those that
// have no shadow of their own.
static bool wants_frame(struct window *window) {
	char *frame = ot_frame(app.ot, window->id);
	bool is_framed = strncmp(frame, "regular", 7) != 0;
	ot_free(frame);
	return is_framed || window->is_bare;
}

static void make_window(struct window *window) {
	window->shadow = window->is_framed ? SHADOW : 0;
	window->xdg = xdg_wm_base_get_xdg_surface(app.shell, window->surface);
	xdg_surface_add_listener(window->xdg, &surface_listener, window);
	window->toplevel = xdg_surface_get_toplevel(window->xdg);
	xdg_toplevel_add_listener(window->toplevel, &toplevel_listener, window);
	xdg_toplevel_set_app_id(window->toplevel, "openterm2");
	xdg_toplevel_set_title(window->toplevel, "openTerm2");
	xdg_toplevel_set_min_size(window->toplevel, 160, 80);
	if (app.decorations && !window->is_framed) {
		window->decoration = zxdg_decoration_manager_v1_get_toplevel_decoration(app.decorations, window->toplevel);
		zxdg_toplevel_decoration_v1_set_mode(window->decoration, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	if (app.menus) {
		window->menu = org_kde_kwin_appmenu_manager_create(app.menus, window->surface);
		if (app.bus_name) org_kde_kwin_appmenu_set_address(window->menu, app.bus_name, app.bus_path);
	}
	wl_surface_commit(window->surface);
}

static void unmake_window(struct window *window) {
	if (window->frame) wl_callback_destroy(window->frame), window->frame = NULL;
	if (window->menu) org_kde_kwin_appmenu_release(window->menu), window->menu = NULL;
	if (window->decoration) zxdg_toplevel_decoration_v1_destroy(window->decoration), window->decoration = NULL;
	xdg_toplevel_destroy(window->toplevel);
	xdg_surface_destroy(window->xdg);
}

// A window can't lose its title bar while it is on the screen, so it comes back as a new one with the same surface.
static void apply_frame(struct window *window) {
	bool wanted = wants_frame(window);
	if (wanted == window->is_framed) return;
	window->is_framed = wanted;
	unmake_window(window);
	window->is_configured = window->is_full = window->is_maximized = false;
	wl_surface_attach(window->surface, NULL, 0, 0);
	if (!wanted) wl_surface_set_input_region(window->surface, NULL);
	wl_surface_commit(window->surface);
	make_window(window);
	if (window->title) xdg_toplevel_set_title(window->toplevel, window->title);
}

static void close_window(struct window *window) {
	for (struct window **it = &app.windows; *it; it = &(*it)->next) {
		if (*it != window) continue;
		*it = window->next;
		break;
	}
	if (app.focus == window) {
		app.focus = NULL;
		set_timer(app.repeat_fd, 0, 0);
	}
	if (app.under == window) app.under = NULL;
	unmake_window(window);
	if (window->fractional) wp_fractional_scale_v1_destroy(window->fractional);
	if (window->viewport) wp_viewport_destroy(window->viewport);
	free(window->title);
	blur_end(&window->blurred);
	wl_surface_destroy(window->surface);
	for (int it = 0; it < 3; it++) drop_buffer(&window->buffers[it]);
	free(window);
}

// Without a picture a window isn't on the screen. The first commit after that asks for a place again, as for a new one.
static void hide_window(struct window *window, bool hides) {
	if (window->is_hidden == hides) return;
	window->is_hidden = hides;
	if (hides) {
		window->is_configured = false;
		if (window->frame) wl_callback_destroy(window->frame), window->frame = NULL;
		wl_surface_attach(window->surface, NULL, 0, 0);
	}
	wl_surface_commit(window->surface);
}

static void shell_ping(void *data, struct xdg_wm_base *shell, uint32_t serial) {
	xdg_wm_base_pong(shell, serial);
}

static const struct xdg_wm_base_listener shell_listener = {shell_ping};

// ---- Copying and pasting ----

struct sending {
	int fd;
	char *text;
};

// The reader may be slow, or this app itself, so this doesn't run on the main thread.
static void *send_text(void *data) {
	struct sending *it = data;
	size_t length = strlen(it->text), sent = 0;
	while (sent < length) {
		ssize_t count = write(it->fd, it->text + sent, length - sent);
		if (count < 0 && errno == EINTR) continue;
		if (count <= 0) break;
		sent += count;
	}
	close(it->fd);
	free(it->text);
	free(it);
	return NULL;
}

static void send_copied(const char *text, int fd) {
	struct sending *it = need(malloc(sizeof(*it)));
	*it = (struct sending){fd, need(strdup(text ? text : ""))};
	pthread_t thread;
	if (pthread_create(&thread, NULL, send_text, it) == 0) {
		pthread_detach(thread);
		return;
	}
	close(fd);
	free(it->text);
	free(it);
}

static const char *const types[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "TEXT", "STRING"};

static void source_target(void *data, struct wl_data_source *source, const char *type) {}
static void source_send(void *data, struct wl_data_source *source, const char *type, int32_t fd) {
	send_copied(strcmp(type, "text/html") == 0 ? app.copied_html : app.copied[0], fd);
}
static void source_cancelled(void *data, struct wl_data_source *source) {
	wl_data_source_destroy(source);
	if (app.own == source) app.own = NULL;
}
static void source_dropped(void *data, struct wl_data_source *source) {}
static void source_finished(void *data, struct wl_data_source *source) {}
static void source_action(void *data, struct wl_data_source *source, uint32_t action) {}
static const struct wl_data_source_listener source_listener = {
	source_target, source_send, source_cancelled, source_dropped, source_finished, source_action,
};

static void primary_send(void *data, struct zwp_primary_selection_source_v1 *source, const char *type, int32_t fd) { send_copied(app.copied[1], fd); }
static void primary_cancelled(void *data, struct zwp_primary_selection_source_v1 *source) {
	zwp_primary_selection_source_v1_destroy(source);
	if (app.own_primary == source) app.own_primary = NULL;
}
static const struct zwp_primary_selection_source_v1_listener primary_source_listener = {primary_send, primary_cancelled};

static void copy(int which, const char *text, const char *html) {
	free(app.copied[which]);
	app.copied[which] = need(strdup(text));
	if (which == 0) {
		free(app.copied_html);
		app.copied_html = html ? need(strdup(html)) : NULL;
	}
	size_t count = sizeof(types) / sizeof(*types);
	if (which == 0 && app.data) {
		if (app.own) wl_data_source_destroy(app.own);
		app.own = wl_data_device_manager_create_data_source(app.data_manager);
		wl_data_source_add_listener(app.own, &source_listener, NULL);
		for (size_t it = 0; it < count; it++) wl_data_source_offer(app.own, types[it]);
		if (html) wl_data_source_offer(app.own, "text/html");
		wl_data_device_set_selection(app.data, app.own, app.serial);
	} else if (which == 1 && app.primary) {
		if (app.own_primary) zwp_primary_selection_source_v1_destroy(app.own_primary);
		app.own_primary = zwp_primary_selection_device_manager_v1_create_source(app.primary_manager);
		zwp_primary_selection_source_v1_add_listener(app.own_primary, &primary_source_listener, NULL);
		for (size_t it = 0; it < count; it++) zwp_primary_selection_source_v1_offer(app.own_primary, types[it]);
		zwp_primary_selection_device_v1_set_selection(app.primary, app.own_primary, app.serial);
	}
}

static void start_paste(uint64_t window, int which) {
	struct offer *offer = &app.offers[which];
	int ends[2];
	if (!offer->offer || (!offer->has_utf8 && !offer->has_plain) || pipe2(ends, O_CLOEXEC) != 0) return;
	const char *type = offer->has_utf8 ? types[0] : types[1];
	if (which == 0) wl_data_offer_receive(offer->offer, type, ends[1]);
	else zwp_primary_selection_offer_v1_receive(offer->offer, type, ends[1]);
	close(ends[1]);
	fcntl(ends[0], F_SETFL, O_NONBLOCK);
	struct paste *paste = need(calloc(1, sizeof(*paste)));
	*paste = (struct paste){.next = app.pastes, .fd = ends[0], .window = window};
	app.pastes = paste;
}

// Returns whether that was all.
static bool read_paste(struct paste *paste) {
	for (;;) {
		if (paste->length == paste->room) {
			// Nobody means to paste more than this into a terminal.
			if (paste->room >= 64 << 20) return true;
			paste->room = paste->room ? paste->room * 2 : 65536;
			paste->text = need(realloc(paste->text, paste->room));
		}
		ssize_t count = read(paste->fd, paste->text + paste->length, paste->room - paste->length);
		if (count < 0 && errno == EINTR) continue;
		if (count < 0 && errno == EAGAIN) return false;
		if (count <= 0) return true;
		paste->length += count;
	}
}

static void offer_type(struct offer *offer, const char *type) {
	if (strcmp(type, types[0]) == 0) offer->has_utf8 = true;
	if (strcmp(type, types[1]) == 0) offer->has_plain = true;
	if (strcmp(type, "text/uri-list") == 0) offer->has_files = true;
}

static void data_offer_type(void *data, struct wl_data_offer *offer, const char *type) { offer_type(&app.coming[0], type); }
static void data_offer_actions(void *data, struct wl_data_offer *offer, uint32_t actions) {}
static void data_offer_action(void *data, struct wl_data_offer *offer, uint32_t action) {}
static const struct wl_data_offer_listener data_offer_listener = {data_offer_type, data_offer_actions, data_offer_action};

static void data_offered(void *data, struct wl_data_device *device, struct wl_data_offer *offer) {
	app.coming[0] = (struct offer){.offer = offer};
	wl_data_offer_add_listener(offer, &data_offer_listener, NULL);
}
static void drop_offer(void) {
	if (app.dropped) wl_data_offer_destroy(app.dropped);
	app.dropped = NULL;
}
static void data_enter(void *data, struct wl_data_device *device, uint32_t serial, struct wl_surface *surface, wl_fixed_t x,
		wl_fixed_t y, struct wl_data_offer *offer) {
	drop_offer();
	app.drop_window = surface ? by_surface(surface) : NULL;
	int room = app.drop_window ? app.drop_window->shadow : 0;
	app.drop_x = wl_fixed_to_double(x) - room, app.drop_y = wl_fixed_to_double(y) - room;
	if (!offer) return;
	struct offer *own = &app.coming[0];
	app.dropped = offer, app.has_files = own->has_files;
	const char *type = own->has_files ? "text/uri-list" : own->has_utf8 ? types[0] : own->has_plain ? types[1] : NULL;
	wl_data_offer_accept(offer, serial, type);
	if (type && wl_data_offer_get_version(offer) >= 3)
		wl_data_offer_set_actions(offer, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
}
static void data_leave(void *data, struct wl_data_device *device) { drop_offer(); }
static void data_motion(void *data, struct wl_data_device *device, uint32_t time, wl_fixed_t x, wl_fixed_t y) {
	int room = app.drop_window ? app.drop_window->shadow : 0;
	app.drop_x = wl_fixed_to_double(x) - room, app.drop_y = wl_fixed_to_double(y) - room;
}
static void data_drop(void *data, struct wl_data_device *device) {
	int ends[2];
	if (!app.dropped || !app.drop_window || pipe2(ends, O_CLOEXEC) != 0) return;
	wl_data_offer_receive(app.dropped, app.has_files ? "text/uri-list" : app.coming[0].has_utf8 ? types[0] : types[1], ends[1]);
	close(ends[1]);
	fcntl(ends[0], F_SETFL, O_NONBLOCK);
	struct paste *paste = need(calloc(1, sizeof(*paste)));
	*paste = (struct paste){.next = app.pastes, .fd = ends[0], .window = app.drop_window->id, .is_files = app.has_files, .is_drop = true, .x = app.drop_x, .y = app.drop_y};
	app.pastes = paste;
}
// The other app says file:///a%20b, and we want /a b, each on a line of its own.
static char *paths_of(const char *text, size_t length) {
	char *paths = need(calloc(1, length + 2)), *to = paths;
	for (const char *at = text, *stop = text + length; at < stop;) {
		const char *line = at, *end = memchr(at, '\n', stop - at);
		if (!end) end = stop;
		at = end + 1;
		if (end > line && end[-1] == '\r') end--;
		if (end - line < 8 || strncmp(line, "file://", 7) != 0) continue;
		line = memchr(line + 7, '/', end - line - 7);
		if (!line) continue;
		for (; line < end; line++) {
			unsigned value;
			if (*line == '%' && end - line > 2 && sscanf(line + 1, "%2x", &value) == 1 && value) *to++ = value, line += 2;
			else *to++ = *line;
		}
		*to++ = '\n';
	}
	*to = 0;
	return paths;
}
static void data_selection(void *data, struct wl_data_device *device, struct wl_data_offer *offer) {
	if (app.offers[0].offer) wl_data_offer_destroy(app.offers[0].offer);
	app.offers[0] = offer ? app.coming[0] : (struct offer){0};
}
static const struct wl_data_device_listener data_listener = {
	data_offered, data_enter, data_leave, data_motion, data_drop, data_selection,
};

static void primary_offer_type(void *data, struct zwp_primary_selection_offer_v1 *offer, const char *type) { offer_type(&app.coming[1], type); }
static const struct zwp_primary_selection_offer_v1_listener primary_offer_listener = {primary_offer_type};
static void primary_offered(void *data, struct zwp_primary_selection_device_v1 *device, struct zwp_primary_selection_offer_v1 *offer) {
	app.coming[1] = (struct offer){.offer = offer};
	zwp_primary_selection_offer_v1_add_listener(offer, &primary_offer_listener, NULL);
}
static void primary_selection(void *data, struct zwp_primary_selection_device_v1 *device, struct zwp_primary_selection_offer_v1 *offer) {
	if (app.offers[1].offer) zwp_primary_selection_offer_v1_destroy(app.offers[1].offer);
	app.offers[1] = offer ? app.coming[1] : (struct offer){0};
}
static const struct zwp_primary_selection_device_v1_listener primary_listener = {primary_offered, primary_selection};

// ---- The keyboard ----

static uint32_t held(void) {
	if (!app.keys) return 0;
	static const struct { const char *name; uint32_t bit; } all[] = {
		{XKB_MOD_NAME_SHIFT, OT_SHIFT}, {XKB_MOD_NAME_CTRL, OT_CONTROL}, {XKB_MOD_NAME_ALT, OT_ALT}, {XKB_MOD_NAME_LOGO, OT_LOGO},
	};
	uint32_t bits = 0;
	for (int it = 0; it < 4; it++)
		if (xkb_state_mod_name_is_active(app.keys, all[it].name, XKB_STATE_MODS_EFFECTIVE) > 0) bits |= all[it].bit;
	return bits;
}

static void press(uint32_t key, bool is_first) {
	if (!app.focus || !app.keys) return;
	xkb_keysym_t sym = xkb_state_key_get_one_sym(app.keys, key);
	uint32_t bits = held();
	char text[64] = "";
	xkb_state_key_get_utf8(app.keys, key, text, sizeof(text));
	// Shortcuts have Latin letters, so with another alphabet, look for the layout that has one on this key.
	if (bits & (OT_CONTROL | OT_ALT | OT_LOGO) && sym > 0x7e && xkb_keysym_to_utf32(sym) > 0x7e) {
		for (xkb_layout_index_t it = 0; it < xkb_keymap_num_layouts_for_key(app.keymap, key); it++) {
			const xkb_keysym_t *syms;
			if (xkb_keymap_key_get_syms_by_level(app.keymap, key, it, 0, &syms) == 1 && syms[0] > 0x20 && syms[0] < 0x7f) {
				sym = syms[0];
				break;
			}
		}
	}
	if (app.compose && is_first && xkb_compose_state_feed(app.compose, sym) == XKB_COMPOSE_FEED_ACCEPTED) {
		switch (xkb_compose_state_get_status(app.compose)) {
		case XKB_COMPOSE_COMPOSING: return;
		case XKB_COMPOSE_CANCELLED: xkb_compose_state_reset(app.compose); return;
		case XKB_COMPOSE_COMPOSED:
			xkb_compose_state_get_utf8(app.compose, text, sizeof(text));
			sym = xkb_compose_state_get_one_sym(app.compose);
			xkb_compose_state_reset(app.compose);
			break;
		default: break;
		}
	}
	ot_key(app.ot, app.focus->id, sym, bits, text);
}

static void keyboard_keymap(void *data, struct wl_keyboard *keyboard, uint32_t format, int32_t fd, uint32_t size) {
	char *text = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (text == MAP_FAILED) return;
	struct xkb_keymap *keymap = xkb_keymap_new_from_string(app.xkb, text, XKB_KEYMAP_FORMAT_TEXT_V1, 0);
	munmap(text, size);
	if (!keymap) return;
	xkb_state_unref(app.keys);
	xkb_keymap_unref(app.keymap);
	app.keymap = keymap;
	app.keys = xkb_state_new(keymap);
}

static void keyboard_enter(void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface, struct wl_array *keys) {
	app.serial = serial;
	app.focus = surface ? by_surface(surface) : NULL;
	if (app.focus) ot_focus(app.ot, app.focus->id, true);
}

static void keyboard_leave(void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface) {
	set_timer(app.repeat_fd, 0, 0);
	struct window *window = app.focus;
	app.focus = NULL;
	if (window) ot_focus(app.ot, window->id, false);
}

static void keyboard_key(void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t time, uint32_t code, uint32_t state) {
	uint32_t key = code + 8;
	app.serial = serial;
	if (state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		if (app.keymap && xkb_keymap_key_repeats(app.keymap, key) && app.repeat_rate > 0) {
			app.repeat_key = key;
			set_timer(app.repeat_fd, app.repeat_delay, 1000 / app.repeat_rate > 0 ? 1000 / app.repeat_rate : 1);
		}
		press(key, true);
	} else {
		if (key == app.repeat_key) {
			app.repeat_key = 0;
			set_timer(app.repeat_fd, 0, 0);
		}
		if (app.focus && app.keys) ot_key_up(app.ot, app.focus->id, xkb_state_key_get_one_sym(app.keys, key), held());
	}
}

static void keyboard_modifiers(void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t depressed, uint32_t latched,
		uint32_t locked, uint32_t group) {
	if (app.keys) xkb_state_update_mask(app.keys, depressed, latched, locked, 0, 0, group);
	// A link shows itself as soon as ⌘ is down.
	if (app.under) ot_move(app.ot, app.under->id, app.x, app.y, held());
}

static void keyboard_repeat(void *data, struct wl_keyboard *keyboard, int32_t rate, int32_t delay) {
	app.repeat_rate = rate;
	app.repeat_delay = delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
	keyboard_keymap, keyboard_enter, keyboard_leave, keyboard_key, keyboard_modifiers, keyboard_repeat,
};

// ---- The pointer ----

static void show_cursor(void) {
	static const enum wp_cursor_shape_device_v1_shape shapes[] = {
		WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER,
		WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_COL_RESIZE, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ROW_RESIZE,
	};
	if (app.cursor) wp_cursor_shape_device_v1_set_shape(app.cursor, app.enter_serial, shapes[app.shape]);
}

// The pointer by its name in CSS, which a program chose.
static void show_named_cursor(const char *name) {
	static const char *const names[] = {
		"default", "context-menu", "help", "pointer", "progress", "wait", "cell", "crosshair", "text", "vertical-text", "alias", "copy", "move",
		"no-drop", "not-allowed", "grab", "grabbing", "e-resize", "n-resize", "ne-resize", "nw-resize", "s-resize", "se-resize", "sw-resize",
		"w-resize", "ew-resize", "ns-resize", "nesw-resize", "nwse-resize", "col-resize", "row-resize", "all-scroll", "zoom-in", "zoom-out",
	};
	// The shapes have the same order, and begin with 1.
	for (uint32_t it = 0; it < sizeof(names) / sizeof(*names); it++)
		if (app.cursor && strcmp(names[it], name) == 0) wp_cursor_shape_device_v1_set_shape(app.cursor, app.enter_serial, it + 1);
}

// The surface has room for a shadow around the window.
static void set_place(wl_fixed_t x, wl_fixed_t y) {
	int room = app.under ? app.under->shadow : 0;
	app.x = wl_fixed_to_double(x) - room, app.y = wl_fixed_to_double(y) - room;
}

static void pointer_enter(void *data, struct wl_pointer *pointer, uint32_t serial, struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y) {
	app.enter_serial = serial;
	app.under = surface ? by_surface(surface) : NULL;
	set_place(x, y);
	show_cursor();
	if (app.under) ot_move(app.ot, app.under->id, app.x, app.y, held());
}

static void pointer_leave(void *data, struct wl_pointer *pointer, uint32_t serial, struct wl_surface *surface) {
	struct window *window = app.under;
	app.under = NULL;
	if (window) ot_leave(app.ot, window->id);
}

static void pointer_motion(void *data, struct wl_pointer *pointer, uint32_t time, wl_fixed_t x, wl_fixed_t y) {
	set_place(x, y);
	if (app.under) ot_move(app.ot, app.under->id, app.x, app.y, held());
}

static void pointer_button(void *data, struct wl_pointer *pointer, uint32_t serial, uint32_t time, uint32_t code, uint32_t state) {
	app.serial = serial;
	int button = code == BTN_LEFT ? 0 : code == BTN_MIDDLE ? 1 : code == BTN_RIGHT ? 2 : -1;
	if (button < 0 || !app.under) return;
	bool pressed = state == WL_POINTER_BUTTON_STATE_PRESSED;
	if (pressed) {
		bool is_again = button == app.last_button && time - app.last_time < 400 && fabs(app.x - app.last_x) < 5 && fabs(app.y - app.last_y) < 5;
		app.clicks = is_again ? app.clicks % 4 + 1 : 1;
		app.last_button = button, app.last_time = time, app.last_x = app.x, app.last_y = app.y;
	}
	ot_button(app.ot, app.under->id, button, pressed, app.clicks, app.x, app.y, held());
}

static void pointer_axis(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis, wl_fixed_t value) {
	if (app.has_steps) return;
	if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) app.wheel_y += wl_fixed_to_double(value);
	else app.wheel_x += wl_fixed_to_double(value);
}

static void pointer_frame(void *data, struct wl_pointer *pointer) {
	double x = app.wheel_x, y = app.wheel_y;
	app.wheel_x = app.wheel_y = 0;
	app.has_steps = false;
	if ((x != 0 || y != 0) && app.under) ot_scroll(app.ot, app.under->id, x, y, held());
}

static void pointer_source(void *data, struct wl_pointer *pointer, uint32_t source) {}
static void pointer_stop(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis) {}
static void pointer_discrete(void *data, struct wl_pointer *pointer, uint32_t axis, int32_t steps) {}

static void pointer_value120(void *data, struct wl_pointer *pointer, uint32_t axis, int32_t value) {
	// These replace the distance, which may have come before.
	if (!app.has_steps) app.wheel_x = app.wheel_y = 0;
	app.has_steps = true;
	if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) app.wheel_y += value / 120.0 * WHEEL_STEP;
	else app.wheel_x += value / 120.0 * WHEEL_STEP;
}

static void pointer_direction(void *data, struct wl_pointer *pointer, uint32_t axis, uint32_t direction) {}

static const struct wl_pointer_listener pointer_listener = {
	pointer_enter, pointer_leave, pointer_motion, pointer_button, pointer_axis, pointer_frame, pointer_source, pointer_stop,
	pointer_discrete, pointer_value120, pointer_direction,
};

static void seat_abilities(void *data, struct wl_seat *seat, uint32_t abilities) {
	if (abilities & WL_SEAT_CAPABILITY_KEYBOARD && !app.keyboard) {
		app.keyboard = wl_seat_get_keyboard(seat);
		wl_keyboard_add_listener(app.keyboard, &keyboard_listener, NULL);
	}
	if (abilities & WL_SEAT_CAPABILITY_POINTER && !app.pointer) {
		app.pointer = wl_seat_get_pointer(seat);
		wl_pointer_add_listener(app.pointer, &pointer_listener, NULL);
		if (app.shapes) app.cursor = wp_cursor_shape_manager_v1_get_pointer(app.shapes, app.pointer);
	}
}

static void seat_name(void *data, struct wl_seat *seat, const char *name) {}
static const struct wl_seat_listener seat_listener = {seat_abilities, seat_name};

// ---- Starting ----

static void global_added(void *data, struct wl_registry *registry, uint32_t name, const char *kind, uint32_t version) {
#define BIND(place, type, most) \
	if (strcmp(kind, type.name) == 0) place = wl_registry_bind(registry, name, &type, version < most ? version : most)
	BIND(app.compositor, wl_compositor_interface, 5);
	BIND(app.shm, wl_shm_interface, 1);
	BIND(app.seat, wl_seat_interface, 8);
	BIND(app.shell, xdg_wm_base_interface, 5);
	BIND(app.decorations, zxdg_decoration_manager_v1_interface, 1);
	BIND(app.menus, org_kde_kwin_appmenu_manager_interface, 1);
	BIND(app.viewporter, wp_viewporter_interface, 1);
	BIND(app.scales, wp_fractional_scale_manager_v1_interface, 1);
	BIND(app.shapes, wp_cursor_shape_manager_v1_interface, 1);
	BIND(app.data_manager, wl_data_device_manager_interface, 3);
	BIND(app.primary_manager, zwp_primary_selection_device_manager_v1_interface, 1);
#undef BIND
}

static void global_removed(void *data, struct wl_registry *registry, uint32_t name) {}
static const struct wl_registry_listener registry_listener = {global_added, global_removed};

static void open_url(const char *address) {
	pid_t pid = fork();
	if (pid == 0) {
		setsid();
		execlp("xdg-open", "xdg-open", address, NULL);
		_exit(127);
	}
}

static void asked(void *data, int request, uint64_t id, int64_t a, int64_t b, const char *text, size_t length) {
	struct window *window = by_id(id);
	switch (request) {
	case OT_WATCH:
		for (int it = 0; it < app.watched_count; it++)
			if (app.watched[it] == a) app.watched[it--] = app.watched[--app.watched_count];
		if (b) {
			app.watched = need(realloc(app.watched, (app.watched_count + 1) * sizeof(int)));
			app.watched[app.watched_count++] = a;
		}
		break;
	case OT_TIMER: set_timer(app.timer_fd, a < 0 ? 0 : a, 0); break;
	case OT_REDRAW: if (window) window->is_wanted = true; break;
	case OT_OPEN: open_window(id, a, b); break;
	case OT_CLOSE: if (window) close_window(window); break;
	case OT_TITLE:
		if (!window) break;
		free(window->title), window->title = need(strdup(text));
		xdg_toplevel_set_title(window->toplevel, text);
		break;
	case OT_SETTINGS: for (struct window *it = app.windows; it; it = it->next) apply_frame(it); break;
	case OT_DRAG:
		if (!window) break;
		if (a) xdg_toplevel_resize(window->toplevel, app.seat, app.serial, a);
		else xdg_toplevel_move(window->toplevel, app.seat, app.serial);
		break;
	case OT_COPY: copy(a == 1, text, NULL); break;
	case OT_PASTE: start_paste(id, a == 1); break;
	case OT_POINTER: app.shape = a; show_cursor(); break;
	case OT_URL: open_url(text); break;
	case OT_FULL_SCREEN:
		if (!window) break;
		if (window->is_full) xdg_toplevel_unset_fullscreen(window->toplevel);
		else xdg_toplevel_set_fullscreen(window->toplevel, NULL);
		break;
	case OT_SHOW_SETTINGS: ot_open_settings(app.ot); break;
	case OT_GROUND: if (window) window->ground = a, window->is_wanted = true; break;
	case OT_COPY_STYLED: {
		char *plain = need(strndup(text, a));
		copy(0, plain, text + a);
		free(plain);
		break;
	}
	case OT_POINTER_NAME: show_named_cursor(text); break;
	case OT_RESIZE:
		if (!window || window->is_full) break;
		window->width = a, window->height = b;
		window->is_wanted = true;
		if (window->is_configured) ot_resize(app.ot, id, a, b, window->scale);
		break;
	case OT_STYLE:
		if (!window) break;
		if (strcmp(text, "hidden") == 0) hide_window(window, a);
		if (strcmp(text, "minimized") == 0 && a) xdg_toplevel_set_minimized(window->toplevel);
		if (strcmp(text, "maximized") == 0) {
			if (a) xdg_toplevel_set_maximized(window->toplevel);
			else xdg_toplevel_unset_maximized(window->toplevel);
		}
		if (strstr(text, "bare")) window->is_bare = a, apply_frame(window);
		break;
	case OT_HIDE:
		for (struct window *it = app.windows; it; it = it->next) hide_window(it, a);
		break;
	case OT_QUIT: app.is_over = true; break;
	case OT_BUS: {
		const char *line = strchr(text, '\n');
		if (!line) break;
		app.bus_name = need(strndup(text, line - text));
		app.bus_path = need(strdup(line + 1));
		for (struct window *it = app.windows; it; it = it->next)
			if (it->menu) org_kde_kwin_appmenu_set_address(it->menu, app.bus_name, app.bus_path);
		break;
	}
	}
}

static int run(void) {
	struct pollfd *all = NULL;
	while (!app.is_over && (app.windows || !app.has_opened)) {
		for (struct window *it = app.windows; it; it = it->next)
			if (it->is_wanted && it->is_configured && !it->frame) draw(it);
		while (wl_display_prepare_read(app.display) != 0) wl_display_dispatch_pending(app.display);
		wl_display_flush(app.display);

		int pastes = 0;
		for (struct paste *it = app.pastes; it; it = it->next) pastes++;
		int watched = app.watched_count, count = 3 + watched + pastes;
		all = need(realloc(all, count * sizeof(*all)));
		all[0] = (struct pollfd){.fd = wl_display_get_fd(app.display), .events = POLLIN};
		all[1] = (struct pollfd){.fd = app.timer_fd, .events = POLLIN};
		all[2] = (struct pollfd){.fd = app.repeat_fd, .events = POLLIN};
		for (int it = 0; it < watched; it++) all[3 + it] = (struct pollfd){.fd = app.watched[it], .events = POLLIN};
		int at = 3 + watched;
		for (struct paste *it = app.pastes; it; it = it->next) all[at++] = (struct pollfd){.fd = it->fd, .events = POLLIN};
		if (poll(all, count, -1) < 0 && errno != EINTR) {
			wl_display_cancel_read(app.display);
			return 1;
		}
		if (all[0].revents & POLLIN) wl_display_read_events(app.display);
		else wl_display_cancel_read(app.display);
		if (wl_display_dispatch_pending(app.display) < 0 || all[0].revents & (POLLERR | POLLHUP)) {
			fprintf(stderr, "openterm2: the desktop closed the connection\n");
			return 1;
		}
		uint64_t times;
		if (all[1].revents && read(app.timer_fd, &times, sizeof(times)) > 0) ot_tick(app.ot);
		if (all[2].revents && read(app.repeat_fd, &times, sizeof(times)) > 0 && app.repeat_key) press(app.repeat_key, false);
		for (int it = 0; it < watched; it++) {
			// One that was closed since isn't in the list any more.
			bool is_there = false;
			for (int own = 0; own < app.watched_count; own++) is_there |= app.watched[own] == all[3 + it].fd;
			if (all[3 + it].revents && is_there) ot_ready(app.ot, all[3 + it].fd);
		}
		for (struct paste **it = &app.pastes; *it;) {
			struct paste *paste = *it;
			if (!read_paste(paste)) {
				it = &paste->next;
				continue;
			}
			*it = paste->next;
			if (paste->is_files) {
				char *paths = paths_of(paste->text ? paste->text : "", paste->length);
				ot_drop(app.ot, paste->window, paste->x, paste->y, paths, held());
				free(paths);
			} else {
				ot_paste(app.ot, paste->window, paste->text, paste->length);
			}
			if (paste->is_drop && app.dropped) {
				if (wl_data_offer_get_version(app.dropped) >= 3) wl_data_offer_finish(app.dropped);
				drop_offer();
			}
			close(paste->fd);
			free(paste->text);
			free(paste);
		}
	}
	return 0;
}

int main(int count, char **arguments) {
	signal(SIGPIPE, SIG_IGN);
	app.display = wl_display_connect(NULL);
	if (!app.display) {
		fprintf(stderr, "openterm2: there is no Wayland desktop\n");
		return 1;
	}
	app.xkb = need(xkb_context_new(0));
	const char *locale = getenv("LC_ALL");
	if (!locale || !*locale) locale = getenv("LC_CTYPE");
	if (!locale || !*locale) locale = getenv("LANG");
	struct xkb_compose_table *table = xkb_compose_table_new_from_locale(app.xkb, locale && *locale ? locale : "C", 0);
	if (table) app.compose = xkb_compose_state_new(table, 0);
	app.timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
	app.repeat_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
	app.repeat_rate = 25, app.repeat_delay = 400, app.last_button = -1, app.shape = OT_TEXT;

	struct wl_registry *registry = wl_display_get_registry(app.display);
	wl_registry_add_listener(registry, &registry_listener, NULL);
	wl_display_roundtrip(app.display);
	if (!app.compositor || !app.shm || !app.shell || !app.seat) {
		fprintf(stderr, "openterm2: this desktop lacks something that windows need\n");
		return 1;
	}
	xdg_wm_base_add_listener(app.shell, &shell_listener, NULL);
	wl_seat_add_listener(app.seat, &seat_listener, NULL);
	if (app.data_manager) {
		app.data = wl_data_device_manager_get_data_device(app.data_manager, app.seat);
		wl_data_device_add_listener(app.data, &data_listener, NULL);
	}
	if (app.primary_manager) {
		app.primary = zwp_primary_selection_device_manager_v1_get_device(app.primary_manager, app.seat);
		zwp_primary_selection_device_v1_add_listener(app.primary, &primary_listener, NULL);
	}
	app.ot = ot_start(asked, NULL, count, arguments, true);
	ot_draw_panels(app.ot);
	ot_can_blur(app.ot, blur_start(app.display));
	ot_own_frame(app.ot, "close,minimize,maximize:", true);
	ot_connect(app.ot);
	ot_open(app.ot);
	int status = run();
	ot_end(app.ot);
	return status;
}
