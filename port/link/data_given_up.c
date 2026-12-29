/* port/link/data_given_up.c: says what is wrong with a map file that the game
   gave up. Start at port_link_map_given_up. start.cpp calls it for each such
   map: once a second while the game runs, on the thread that
   port_link_maps_watch starts, and once more as the program ends.

   The look at the start (data_folder.c) reads little of a map. This one takes
   the time to read the file whole, since only its contents can say that it is
   damaged.

   The game stops trying the map while its failure record stays at the limit. On the console
   that is right: a disc that cannot be read stays so. On a PC the copy's drive
   may have been unplugged for a moment. Once it is back the game is told to try
   again. */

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
	/* the stack of the thread that watches, with room for some names of 4 KB */
	MAP_WATCH_STACK_BYTES = 256 * 1024
};

/* the runtime's: the player hears that a drive is back (port/runtime/drives.c) */
void port_drive_back(char drive);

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
	map->shown = map->pack ? PACK_MAP : name;
	map->whole = port_data_joined(map->folder, name);
	return map->whole != NULL;
}

/* whether the player's copy of the game, a folder or an image, is there now */
static int is_copy_there(void)
{
	char copy[4096];
	struct port_disc_status status;
	return port_host_path("d:\\", copy, sizeof(copy)) == 0 && port_disc_look(copy, &status) == 0;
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

/* The line for a file whose header and end are as they should be: what is wrong with its contents, or with the files
   beside it. None where all of it is right. */
static void say_contents(const struct given_up *map)
{
	char maps[4096];
	const char *other;
	const int agrees = port_map_file_agrees(map->whole, SUM_SECONDS);
	if (agrees == 0)
		SAY("%s is damaged: its contents do not agree with the checksum in it, so the game could not play it. " DISC_WORDS "%s\n",
			map->shown, port_data_copy_again(map->whole));
	else if (agrees == PORT_MAP_TOO_SLOW)
		SAY("the game could not use %s, and the file is read too slowly to say why. " DISC_WORDS "Copy %s to a disk of this PC.\n",
			map->shown, port_disc_in_image(map->whole) ? "the image of your disc" : "the file again,");
	else if (agrees < 0)
		SAY("%s cannot be read to its end: %s. " DISC_WORDS "%s\n", map->shown, errno ? strerror(errno) : "it ends early",
			port_data_copy_again(map->whole));
	else if (port_host_path("d:\\maps", maps, sizeof(maps)) != 0 || !port_data_shared_map_mismatch(map->folder, map->name, maps, &other))
		return;
	else if (map->pack)
		SAY(PACK_MAP " was made for other shared map files than the ones in your maps folder. " DISC_WORDS "This "
			"program plays only packs that go with your disc.\n");
	else
		SAY("%s and %s are of two different discs and do not go together. " DISC_WORDS "Copy the whole maps folder "
			"from one disc.\n", map->name, other);
}

/* Says in a line what is wrong with a map file while the player's copy is there. */
static void diagnose_available_map(const struct given_up *map)
{
	struct port_disc_status status;
	char build[PORT_MAP_BUILD];
	if (port_disc_look(map->whole, &status) != 0 && errno == ENOENT)
	{
		say_no_map(map);
		return;
	}
	switch (port_data_look_at_map(map->folder, map->name, map->shown, 1, build))
	{
	case PORT_DATA_MAP_OTHER_BUILD:
		say_other_build(map, build);
		break;
	case PORT_DATA_MAP_WHOLE:
		say_contents(map);
		break;
	case PORT_DATA_MAP_FAULTY:
		break; /* cut short, or no map at all: the look has said it */
	}
}

/* Checks a map the game gives up and reports any fault it finds.
   Returns 1, without a report, if the player's copy of the game cannot
   be found now. This lets the caller retry when the copy is available
   again. The runtime reports an unplugged drive itself
   (port/runtime/drives.c). A map of a map pack is checked even when the
   copy is away. Returns 0 if the map was checked, or if its path cannot
   be built. */
static int look_at_given_up(const char *path)
{
	struct given_up map;
	int away;
	if (!find_given_up(path, &map))
		return 0;
	away = !map.pack && !is_copy_there();
	if (!away)
		diagnose_available_map(&map);
	free(map.whole);
	return away;
}

/* Says in a line what is wrong with a map that the game gave up. Returns 1 when
   the game is to try the map again: the drive of the player's copy was away and
   is back now. If the game gives the map up again, that is looked at anew.

   path is the name that the file has on the game's drive. start.cpp calls this
   when it finds the map given up, and as the program ends (ends: 1). Each file is
   checked once while its record is kept. New files go unchecked while all eight
   records are in use. If the check finds no fault, it prints no line. The runtime
   reports drive problems separately (port/runtime/drives.c).

   The game itself names no file. It plays a map from a copy that it makes on its
   own drive and holds the copy to the checksum in the map's header. After three
   failed copies it stops retrying. If a map load fails because of this, the game
   reports a disc problem and tries to open the menu. */
int port_link_map_given_up(const char *path, int ends);
int port_link_map_given_up(const char *path, int ends)
{
	static pthread_mutex_t one_at_a_time = PTHREAD_MUTEX_INITIALIZER;
	static struct
	{
		char path[GIVEN_UP_PATH];
		int away; /* the drive was, when the file was looked at */
	} known[GIVEN_UP];
	static int count;
	int i, again = 0;
	const int on_drive_d = (path[0] == 'd' || path[0] == 'D') && path[1] == ':';
	if (!on_drive_d && !is_of_pack(path))
		return 0;
	/* (the program's end waits here for a look that goes on) */
	pthread_mutex_lock(&one_at_a_time);
	for (i = 0; i < count && strncmp(known[i].path, path, GIVEN_UP_PATH - 1) != 0; i++)
		;
	if (i == count && count < GIVEN_UP)
	{
		snprintf(known[count++].path, GIVEN_UP_PATH, "%s", path);
		port_data_begin_late_report(ends);
		known[i].away = look_at_given_up(path);
	}
	else if (i < count && !ends && known[i].away && is_copy_there())
	{
		port_drive_back('d');
		known[i] = known[--count];
		again = 1;
	}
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

/* Starts a detached thread that calls look again and again. look is
   start.cpp's look_while_it_runs. It checks the game's map table and
   tells standstill.c how many pictures the game has finished.
   The thread sleeps for a second before each call.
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
