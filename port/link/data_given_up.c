/* port/link/data_given_up.c: says what is wrong with a map file that the game
   gave up. Start at port_link_map_given_up. start.cpp calls it for each map still
   on its list to check. The thread that port_link_maps_watch starts waits a
   second before each look. The program looks again as it ends.

   The look at the start (data_folder.c) reads little of a map. If the header and
   end pass here, the checksum test tries to read the whole file.

   The game stops trying the map while its failure record stays at the limit. On a PC
   the drive may have been unplugged for a moment, or it fails now and then. That is
   no fault of the map's: the watcher waits until the file can be read, and asks the
   game to try again. A system can go on answering for the names of a drive that is
   gone, so only a read tells whether it is there. */

#ifdef _WIN32
#include "../runtime/host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <time.h>
#endif

#include "../runtime/disc_files.h"
#include "../runtime/host_paths.h"
#include "data_looks.h"
#include "map_file.h"

enum
{
	/* The time limit in seconds for the checksum of one whole map. The
	   checksum reader looks at it before each block, so a read already in
	   progress can take longer. Shutdown may have to wait for the check.
	   The usual Windows shutdown limit is 15 seconds (PORT_EXIT_SECONDS,
	   port/runtime/windows/start_exit.h). When a timed run reaches its
	   limit, the fallback allows 5 seconds for shutdown after the thread
	   report finishes (PORT_TIME_FALLBACK_SECONDS,
	   port/runtime/windows/start_watch.h). It can end the process during
	   this check. */
	SUM_SECONDS = 8,
	/* the maps the game gave up that are kept in mind, each said once: its
	   own table has 8 (include/maps/cache_file_table.h) */
	GIVEN_UP = 8,
	GIVEN_UP_PATH = 256, /* the bytes of a map's path, as in the game's table (include/maps/map_file_path.h) */
	/* how often a place in a file is read in vain, a second apart, before the player hears that it is bad. An unplugged
	   drive can look the same: the system has the rest of the file in memory. The runtime has told of that by then. */
	BAD_PLACE_LOOKS = 10,
	/* how often the game may try a map again that can be read whole, since something else may be wrong */
	TRIES_MOST = 10,
	/* the stack of the thread that watches, with room for some names of 4 KB */
	MAP_WATCH_STACK_BYTES = 256 * 1024
};

/* the runtime's, of a drive by its letter (port/runtime/runtime.h): it may tell the player that the drive is back;
   whether errno's number e says that the drive is away or fails; whether a read of it has failed so in this run */
void port_drive_back(char drive);
int port_drive_lost(char drive, int e);
int port_drive_read_failed(char drive);

#define DISC_WORDS "The game's own words for it are a dirty or damaged disc. "

/* PACK_PLACE begins the game's path of every map of a map pack
   (port/runtime/map_packs.c). PACK_MAP is what every line calls such a map, and
   no file is named. A report for a helper leaves out the names of files. The
   Android app's report accepts lines that have PACK_MAP right after PREFIX
   (Report.java). The slow-read line begins with other words. */
#define PACK_PLACE "t:\\content\\"
#define PACK_MAP "the map of a map pack"

/* whether the game's name for a map file is one of a map pack */
static int is_of_pack(const char *path)
{
	return strncmp(path, PACK_PLACE, sizeof(PACK_PLACE) - 1) == 0;
}

/* a map file that the game gave up */
struct given_up
{
	char folder[4096];
	const char *name;  /* the file's in the folder */
	const char *shown; /* what the lines call it */
	char *whole;       /* folder and name in one, to be freed */
	int pack;          /* it is a map pack's */
	char drive;        /* the letter of the game's drive it is on */
};

/* what a look at such a file comes to */
enum map_look
{
	LOOK_SETTLED,   /* nothing more to do: a line says what is wrong, or the runtime has said it */
	LOOK_TRY_AGAIN, /* the file can be read now, and a read of its drive had failed */
	LOOK_WAITS      /* its drive is away or fails */
};

/* Builds the host path and the name to show the player from the game's
   path. Returns 1 if both are ready, or 0 on failure. The file can
   still be missing. On success the caller frees map->whole. */
static int find_given_up(const char *path, struct given_up *map)
{
	char *at, *name = NULL;
	if (port_host_path(path, map->folder, sizeof(map->folder)) != 0)
		return 0;
	for (at = map->folder; *at; at++)
		if (*at == '/' || *at == '\\')
			name = at;
	if (!name)
		return 0;
	*name++ = 0;
	map->name = name;
	map->pack = is_of_pack(path);
	map->drive = map->pack ? 't' : 'd';
	map->shown = map->pack ? PACK_MAP : name;
	map->whole = port_data_joined(map->folder, name);
	return map->whole != NULL;
}

/* Whether the map's place has gone, by its name: the player's copy of the game, a folder or an image, or the pack's folder.
   A player in a system link match may never have had the pack. No read of it has failed then. */
static int is_away(const struct given_up *map)
{
	char copy[4096];
	struct port_disc_status status;
	if (map->pack)
		return port_drive_read_failed(map->drive) && port_disc_look(map->folder, &status) != 0;
	return port_host_path("d:\\", copy, sizeof(copy)) != 0 || port_disc_look(copy, &status) != 0;
}

/* the line for a file that is not there */
static void say_no_map(const struct given_up *map)
{
	if (map->pack)
		SAY(PACK_MAP " is missing, and the game wanted to play it. " DISC_WORDS "Everybody in a system link match needs "
			"the same pack, in the folder content beside the maps folder.\n");
	else
		SAY("there is no %s in %s, and the game wanted to play it. " DISC_WORDS "%s\n", map->name, map->folder,
			port_disc_in_image(map->whole) ? port_data_copy_again(map->whole) : "Copy the file there.");
}

/* the line for a file of another build of the game */
static void say_other_build(const struct given_up *map, const char *build)
{
	if (map->pack)
		SAY(PACK_MAP " is of another build of the game, and this program loads only the maps of build %s.\n", port_map_game_build);
	else
		SAY("%s is of build %s of the game, and this program loads %s alone. " DISC_WORDS "Copy the file of that build there.\n",
			map->name, build, port_map_game_build);
}

/* the line for a file with a place that cannot be read, for the reason errno gives; 0: the file ends before its time */
static void say_unread(const struct given_up *map)
{
	SAY("%s cannot be read to its end: %s. " DISC_WORDS "%s\n", map->shown, errno ? strerror(errno) : "it ends early",
		port_data_copy_again(map->whole));
}

/* Looks at the contents of a file whose header and end are as they should be, and at the files beside it, and says what is
   wrong. If its drive fails on the way, *unread is the place, and there is a line only as the program ends. may_retry: the
   game can still be asked to try the map again. */
static enum map_look look_at_contents(const struct given_up *map, int ends, int may_retry, long long *unread)
{
	char maps[4096];
	const char *other;
	const enum map_look if_right = may_retry && port_drive_read_failed(map->drive) ? LOOK_TRY_AGAIN : LOOK_SETTLED;
	const int agrees = port_map_file_agrees(map->whole, SUM_SECONDS, unread);
	if (agrees == 0)
		SAY("%s is damaged: its contents do not agree with the checksum in it, so the game could not play it. " DISC_WORDS "%s\n",
			map->shown, port_data_copy_again(map->whole));
	else if (agrees < 0)
	{
		if (!ends && port_drive_lost(map->drive, errno))
			return LOOK_WAITS;
		say_unread(map);
	}
	else if (agrees == PORT_MAP_TOO_SLOW)
	{
		if (if_right == LOOK_TRY_AGAIN)
			return LOOK_TRY_AGAIN;
		SAY("the game could not use %s, and the file is read too slowly to say why. " DISC_WORDS "Copy %s to a disk of this PC.\n",
			map->shown, port_disc_in_image(map->whole) ? "the image of your disc" : "the file again,");
	}
	else if (port_host_path("d:\\maps", maps, sizeof(maps)) != 0 || !port_data_shared_map_mismatch(map->folder, map->name, maps, &other))
		return if_right;
	else if (map->pack)
		SAY(PACK_MAP " was made for other shared map files than the ones in your maps folder. " DISC_WORDS "This "
			"program plays only packs that go with your disc.\n");
	else
		SAY("%s and %s are of two different discs and do not go together. " DISC_WORDS "Copy the whole maps folder "
			"from one disc.\n", map->name, other);
	return LOOK_SETTLED;
}

/* Looks at the file's header and end. *lost is 1 if its drive fails there. A fault has a line only if say is set. */
static enum port_data_map look_at_both_ends(const struct given_up *map, int say, char *build, int *lost)
{
	const enum port_data_map state = port_data_look_at_map(map->folder, map->name, map->shown, say, build);
	*lost = state == PORT_DATA_MAP_FAULTY && errno && port_drive_lost(map->drive, errno);
	return state;
}

/* Looks at a file the game gave up and says in a line what is wrong with it. An unplugged drive is the runtime's to report
   (port/runtime/drives.c). *unread is the place where a read failed, if one did past the header. */
static enum map_look look_at_given_up(const struct given_up *map, int ends, int may_retry, long long *unread)
{
	struct port_disc_status status;
	char build[PORT_MAP_BUILD];
	int lost;
	if (is_away(map))
		return LOOK_WAITS;
	if (port_disc_look(map->whole, &status) != 0 && errno == ENOENT)
	{
		say_no_map(map);
		return LOOK_SETTLED;
	}
	switch (look_at_both_ends(map, ends, build, &lost))
	{
	case PORT_DATA_MAP_OTHER_BUILD:
		say_other_build(map, build);
		break;
	case PORT_DATA_MAP_WHOLE:
		return look_at_contents(map, ends, may_retry, unread);
	case PORT_DATA_MAP_FAULTY:
		if (ends)
			break; /* the look has said it: a second one may find the drive well again */
		if (lost)
			return LOOK_WAITS;
		look_at_both_ends(map, 1, build, &lost);
	}
	return LOOK_SETTLED;
}

/* Whether a block of the file can be read from PLACE on. errno says why not. */
static int is_block_readable(const char *path, long long place)
{
	char *block = malloc(PORT_MAP_BLOCK);
	const int readable = block && port_data_read(path, place, block, PORT_MAP_BLOCK) > 0;
	const int error = errno;
	free(block);
	errno = error;
	return readable;
}

/* a map that the game gave up, as it is kept in mind */
struct known_map
{
	char path[GIVEN_UP_PATH]; /* on the game's drive */
	enum
	{
		MAP_TO_LOOK_AT, /* new, or the game has tried it again since */
		MAP_SETTLED,
		MAP_WAITS
	} state;
	int tries;        /* how often the game was asked to try it again though it could be read whole */
	long long unread; /* where a read failed, 0 for the header */
	int looks;        /* how often that place was read in vain since */
};

/* Whether a map that waits for its drive can be read now, also where a read had failed. Where the rest can be read
   and that place cannot for a while, the player hears of it once. */
static int can_be_read(struct known_map *known, const struct given_up *map)
{
	char build[PORT_MAP_BUILD];
	int lost;
	if (is_away(map))
		return 0;
	look_at_both_ends(map, 0, build, &lost);
	if (lost)
		return 0;
	if (!known->unread || is_block_readable(map->whole, known->unread))
		return 1;
	if (++known->looks == BAD_PLACE_LOOKS)
	{
		const int error = errno;
		port_data_begin_late_report(0);
		errno = error;
		say_unread(map);
	}
	return 0;
}

/* Looks at a map that is given up now. Returns 1 if the game is to try it again. */
static int look_again(struct known_map *known, int ends)
{
	struct given_up map;
	int again = 0;
	if (!find_given_up(known->path, &map))
		return 0;
	if (known->state == MAP_WAITS)
		again = !ends && can_be_read(known, &map);
	else if (known->state == MAP_TO_LOOK_AT)
	{
		enum map_look look;
		known->unread = 0;
		known->looks = 0;
		port_data_begin_late_report(ends);
		look = look_at_given_up(&map, ends, !ends && known->tries < TRIES_MOST, &known->unread);
		again = look == LOOK_TRY_AGAIN;
		known->tries += again;
		known->state = look == LOOK_WAITS ? MAP_WAITS : MAP_SETTLED;
	}
	if (again)
	{
		known->state = MAP_TO_LOOK_AT;
		port_drive_back(map.drive);
	}
	free(map.whole);
	return again;
}

/* The place where a map is kept in mind, or NULL when all are taken. One that the game tries again can lose its place, but
   the place with the fewest tries goes first, an empty one before all: a lost count would begin anew without end. */
static struct known_map *known_place(const char *path)
{
	static struct known_map known[GIVEN_UP];
	struct known_map *free_place = NULL;
	int i;
	for (i = GIVEN_UP - 1; i >= 0; i--)
	{
		if (strncmp(known[i].path, path, GIVEN_UP_PATH - 1) == 0)
			return &known[i];
		if (known[i].state == MAP_TO_LOOK_AT && (!free_place || !known[i].path[0] ||
			(free_place->path[0] && known[i].tries <= free_place->tries)))
			free_place = &known[i];
	}
	if (free_place)
	{
		memset(free_place, 0, sizeof(*free_place));
		snprintf(free_place->path, GIVEN_UP_PATH, "%s", path);
	}
	return free_place;
}

/* Says in a line what is wrong with a map that the game gave up. Returns 1 during play if the game is to try it
   again: its drive was away or failed, and the file can be read now. Returns 0 otherwise. If the game gives the map
   up again, that is looked at anew.

   path is the name that the file has on the game's drive. start.cpp calls this each second for a map that is
   given up, and as the program ends (ends: 1). New files go unchecked while all eight places are in use. If the
   check finds no fault, it prints no line. The runtime reports drive problems separately (port/runtime/drives.c).

   The game itself names no file. It plays a map from a copy that it makes on its
   own drive and holds the copy to the checksum in the map's header. After three
   failed copies it stops retrying. If a map load fails because of this, the game
   reports a disc problem and tries to open the menu. */
int port_link_map_given_up(const char *path, int ends);
int port_link_map_given_up(const char *path, int ends)
{
	static pthread_mutex_t one_at_a_time = PTHREAD_MUTEX_INITIALIZER;
	const int on_drive_d = (path[0] == 'd' || path[0] == 'D') && path[1] == ':';
	struct known_map *known;
	int again;
	if (!on_drive_d && !is_of_pack(path))
		return 0;
	/* (the program's end waits here for a look that goes on) */
	pthread_mutex_lock(&one_at_a_time);
	known = known_place(path);
	again = known && look_again(known, ends);
	pthread_mutex_unlock(&one_at_a_time);
	return again;
}

/* Waits while the phone has the game paused: it opens no map and draws no
   picture then. A PC's game is never paused so. */
static void wait_until_game_resumes(void)
{
#ifdef PORT_APP
	port_app_wait();
#endif
}

/* The thread that port_link_maps_watch starts. It sleeps for a second and calls look, again and again.
   In the phone app wait_until_game_resumes can end the thread once the game finishes. */
static void *watch_maps(void *look)
{
	const struct timespec second = {1, 0};
	for (;;)
	{
		nanosleep(&second, NULL);
		wait_until_game_resumes();
		((void (*)(void))look)();
	}
	return NULL;
}

/* Starts a detached thread that waits a second before each call to look.
   Before each picture the game's thread lists the maps it gave up copying.
   start.cpp's look_while_it_runs checks that list and gives standstill.c
   the picture count.
   On a phone it waits for a paused game to resume or receive a stop
   request. The thread can exit when the game session ends.
   If the thread cannot start, the check at shutdown still runs. */
void port_link_maps_watch(void (*look)(void));
void port_link_maps_watch(void (*look)(void))
{
	pthread_attr_t attributes;
	pthread_t thread;
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, MAP_WATCH_STACK_BYTES);
	pthread_create(&thread, &attributes, watch_maps, (void *)look); /* without it the end says it */
	pthread_attr_destroy(&attributes);
}
