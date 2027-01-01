/* Track the first visible menu or level picture and accumulate frame times
   for the Android app. The game sets the first eligible frame before it
   publishes a queued swap. The drawing thread can then read and clear that number.
   The game waits for the swap before starting the next picture.
   The app reads elapsed times and counts from the session.
   Part of port/graphics/graphics_time.c. */
#include "../../compat/not_x86/app_internal.h"

/* port_map_state is how far the game has loaded its map (e_main_map_state
   in include/maps/main_map_resources.h). main_map_activate_caches sets it to 2:
   the map's caches are active. The old map can still
   be active while map_copy_request_by_mode draws copy progress. Only test
   whether the request is present, never read its name. */
extern volatile int port_map_state __asm__("?g_main_map_state@@3JA");
extern volatile uint32_t port_map_request __asm__("?g_loading_awaited_map_name@@3PBDB");

enum { map_caches_active = 2 };
enum picture_kind { LOADING, MENU, LEVEL };
static enum picture_kind current_picture;
static unsigned long first_eligible_frame; /* Earliest frame that can end the wait, or zero when idle. */

static int playing_film(void)
{
	pthread_mutex_lock(&session->input);
	int film = session->film;
	pthread_mutex_unlock(&session->input);
	return film;
}

/* Starts the wait for the first visible menu or level frame and cancels it when loading resumes.
   Checks at clear and swap so timing starts before the first clear can wait for the driver.
   The game's clock excludes pauses. */
void port_android_begin_picture(void)
{
	enum picture_kind kind = port_map_state != map_caches_active || port_map_request || playing_film() ? LOADING :
		port_level_menus() ? MENU : LEVEL;
	if (kind == current_picture)
		return;
	current_picture = kind;
	first_eligible_frame = kind == LOADING ? 0 : port_graphics.swaps + 1;
	uint64_t now = port_monotonic_ns();
	pthread_mutex_lock(&session->lock);
	session->progress.pictures.waiting_since = first_eligible_frame ? now - session->began : 0;
	pthread_mutex_unlock(&session->lock);
}

/* Until the first visible picture we inspect the corrected pixels here.
   Later frames can apply the curve directly in the window's upload. */
int port_android_waiting_for_picture(void)
{
	return first_eligible_frame != 0;
}

/* A visible menu or level means the ordinary window is already open.
   Loading, films and the first-picture check still receive real rows. */
int port_android_direct_picture(void)
{
	return current_picture != LOADING && !first_eligible_frame && !playing_film();
}

/* Return 1 if any pixel has a nonzero red, green or blue component.
   Ignore alpha because a black frame during the fade can be opaque. */
static int has_color(const void *pixels, unsigned width, unsigned height, unsigned pitch)
{
	enum { BYTES_PER_PIXEL = 4 };
	for (unsigned y = 0; y < height; y++)
	{
		const unsigned char *row = (const unsigned char *)pixels + y * pitch;
		for (unsigned x = 0; x < width; x++, row += BYTES_PER_PIXEL)
			if (row[0] | row[1] | row[2])
				return 1;
	}
	return 0;
}

/* End the wait when a nonblack menu or level frame appears outside a film.
   Record the elapsed time for the first such frame of the run.
   The surface can be a frame behind the game, so a queued copy from
   the loading screen cannot end the wait for a menu or level. */
void port_android_shown(unsigned long frame, const void *pixels, unsigned width, unsigned height, unsigned pitch)
{
	if (!first_eligible_frame || frame < first_eligible_frame || playing_film() || !has_color(pixels, width, height, pitch))
		return;
	first_eligible_frame = 0;
	uint64_t now = port_monotonic_ns();
	pthread_mutex_lock(&session->lock);
	struct port_pictures *p = &session->progress.pictures;
	if (!p->first_ns)
		p->first_ns = now - session->began;
	p->waiting_since = 0;
	pthread_mutex_unlock(&session->lock);
}

/* Return 1 while the game waits for a visible picture, prepares to pause
   or stays paused. The cache writer checks this at the start of each batch. */
int port_android_preparing(void)
{
	pthread_mutex_lock(&session->lock);
	int preparing = session->progress.pictures.waiting_since || session->pause;
	pthread_mutex_unlock(&session->lock);
	return preparing;
}

/* Count graphics pipelines made before the first visible picture, including
   those made by workers or without a driver cache. */
void port_android_program_made(void)
{
	pthread_mutex_lock(&session->lock);
	if (!session->progress.pictures.first_ns)
		session->progress.pictures.programs++;
	pthread_mutex_unlock(&session->lock);
}

_Static_assert(PORT_WORKS == sizeof(((struct port_pictures *)0)->files) / sizeof(uint64_t),
	"one time for each kind of file work");

/* Add this frame's times and counts to the run's totals. Keep separate
   frame counts and elapsed times for menus and levels.
   Loading frames contribute to the totals but neither of the two frame averages. */
static void measure_picture(const struct port_slow_frame *picture)
{
	static uint64_t last_pause;
	const uint64_t *ns = picture->ns;
	pthread_mutex_lock(&session->lock);
	struct port_pictures *p = &session->progress.pictures;
	if (current_picture != LOADING)
	{
		struct port_picture_times *group = current_picture == MENU ? &p->menus : &p->levels;
		group->count++;
		group->ns += picture->frame_ns;
	}
	/* These parts are exclusive within each thread. The window handoff is timed with the
	   frame file. Pacing is a separate wait imposed by the game. */
	p->game += ns[PORT_TIME_GAME];
	p->vertex += ns[PORT_TIME_VERTEX];
	p->draw += ns[PORT_TIME_PUSH] + ns[PORT_TIME_DRAW] + ns[PORT_TIME_RECORD] +
		ns[PORT_TIME_COMPARE] + ns[PORT_TIME_TEXTURE] + ns[PORT_TIME_MEMORY] +
		ns[PORT_TIME_RASTER] + ns[PORT_TIME_CLEAR];
	p->driver += ns[PORT_TIME_PIPELINE];
	p->wait += ns[PORT_TIME_WAIT];
	p->show += ns[PORT_TIME_PRESENT] + ns[PORT_TIME_FILE];
	p->pace += ns[PORT_TIME_PACE];
	for (int i = 0; i < PORT_WORKS; i++)
		p->files[i] += picture->waits.ns[i];
	p->still += port_slow_rest(picture).still;
	p->held += picture->held;
	uint64_t paused = session->paused_duration;
	pthread_mutex_unlock(&session->lock);
	if (paused != last_pause)
	{
		last_pause = paused;
		port_cores_resumed();
	}
	/* The swap is back from the reader. Neither count can change while
	   we pass the pair to the host that keeps the window timings. */
	struct port_frame report = {.cores = &port_core_report};
	session->show(&report);
}
