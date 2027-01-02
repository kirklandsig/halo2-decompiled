/* port/graphics/levels_test.cpp: test which Vulkan pipelines the backend
   builds before a level's first frame, keeps for later or releases.

   levels_test.h supplies the game's tag pointers and builds a different set
   of materials for each level. While a level loads, the pointers are null.
   While its bitmaps load, a small bitmap stands in for each mipmapped one.
   An open pipeline can draw either version while the backend builds a
   pipeline specific to the draw (vulkan/pipelines.h).

   The first argument selects a test. shape_tests.py and watch_tests.py
   set the limits and check the counts and picture hashes.

     levels  Draw successive levels, then revisit the first. Report shapes,
             pipelines, memory in MB and picture hashes for each visit.
             "whole" after the level count skips the small bitmaps.
     quiet   Twice, present without drawing until at most one used pipeline
             remains, with at least 80 and at most 3,000 presents each time.
     few     Load a level without drawing. Check which pipelines go first.
     late    Keep drawing while slow pipeline builds finish just before
             the backend checks for unused pipelines. Count the lookups of
             one frame's draws and the table entries that they skip.
     left    Leave each level immediately. Count pipelines given back undrawn.
     order   Count what a slow driver has ready when a level's wait ends:
             the level's shapes, and the game's own passes beside them.
     refused Retry the same level after the driver refuses some pipelines.
     place   After a refusal, let another level reuse the shader slots.
     ends    Lose the device permanently during pipeline builds.
     stood   Count the fewest draws in a frame and the pipelines the driver
             refuses.
     asked   Request more shapes than fit on the list, first with small
             bitmaps and then with full ones.
     part    Draw the first N materials or all of them. Count attempts to
             build pipelines at draws in the first frame. A run can save its list.
     layers  Draw equal-depth layers on a card that needs a correction.
     back    Revisit a level after drawing some of its materials elsewhere.
             Compare the lists and count builds for each group of materials.
             The level kind is 0 for campaign, 1 for multiplayer or 2 for menus.
     menus   Revisit the menus between levels and track the size of their list.
     kept    Revisit a level with limited room for pipelines. Count how many
             remain and how many the same draws have to rebuild.
     away    Exit on another thread while drawing and building pipelines.
     trails  Draw trails with small and full bitmaps. Report both picture
             hashes and how many pipelines the draws need to build.
     damage  Change one to three words per trial. Check that the table walk
             ends and preserves the device's render and texture states.

   Some parts take arguments. The value in brackets applies without one.

     levels  levels to visit (12), "whole" or any other word, the first level (0)
     late    milliseconds to pause (0)
     left    levels to leave (2)
     part    materials to draw (all)
     back    the level kind (0), materials to draw (all)
     menus   levels after the first visit to the menus (2), materials to draw (all)
     kept    materials to draw (10), pipelines that may remain (20), frames in the other level (1)
     away    milliseconds until the exit (300)
     damage  trials (3000)

   docs/words.md says what a shape is. */
#include "levels_test.h"
#include "graphics_pixel.h"

extern "C" int __cdecl pthread_create(unsigned long *thread, const void *kind, void *(__cdecl *main)(void *), void *word);
typedef struct port_level_pass level_pass;

/* the program's resident memory in pages */
static long memory_pages(void)
{
	long all = 0, own = 0;
	void *file = fopen("/proc/self/statm", "r");
	if (!file)
		return 0;
	fscanf(file, "%ld %ld", &all, &own);
	fclose(file);
	return own;
}

/* Present the loading frames with the previous level's tables detached. */
static void draw_loading_frames(void)
{
	enum { LOADING_FRAMES = 40 };
	level_there(0);
	for (int i = 0; i < LOADING_FRAMES; i++)
	{
		clear_all(0xff000000 | i * 0x020202);
		D3DDevice_Swap(0);
	}
}

/* Clear, draw and present a level without reading the pixels back for a hash. */
static inline __attribute__((always_inline)) void present_level(int level, int small)
{
	clear_all(0xff203040);
	level_draw(level, small);
	D3DDevice_Swap(0);
}

/* Draws successive levels and revisits the first, checking picture hashes and reporting pipeline counts.
   The starting level, from, lets the caller choose shapes beyond the part of the saved list that fits at startup. */
static void levels_part(int levels, int whole, int from)
{
	enum { FRAMES = 40, SMALL = 12, PAGES_PER_MB = 256 };  /* assumes 4 KiB pages */
	DWORD first[2] = {};
	int hash_mismatches = 0;
	for (int n = 0; n <= levels; n++)
	{
		int const level = from + (n == levels ? 0 : n);
		level_counts counts;
		unsigned long pipelines[PIPELINE_COUNTS], standing_before_wait;
		DWORD hashes[2];
		draw_loading_frames();
		if (n == 0)
		{
			unsigned long list[5];
			port_vulkan_shapes_counts(list);
			printf("list %lu %lu\n", list[0], list[1]);
		}
		DWORD const tags = build(level);
		level_there(tags);
		/* Save a picture hash at the start and when the full bitmaps arrive.
		   With whole set, both pictures use the full bitmaps. */
		for (int i = 0; i < FRAMES; i++)
		{
			if (i == 0 || i == SMALL)
				hashes[i != 0] = frame(level, i == 0 && !whole);
			else
				present_level(level, i < SMALL && !whole);
		}
		port_vulkan_level_counts(&counts);
		standing_before_wait = counts.standing;

		/* Keep drawing while open pipelines stand in for the draws' own.
		   Read each frame back and pause to give the build thread time.
		   On an otherwise idle machine, pipeline builds take about 50 frames
		   with readback and 190 to over 2000 without it. */
		for (int i = 0; i < 2000 && counts.standing; i++)
		{
			frame(level, i & 1 && !whole);
			usleep(5000);
			port_vulkan_level_counts(&counts);
		}
		hash_mismatches += frame(level, !whole) != hashes[0];
		hash_mismatches += frame(level, 0) != hashes[1];
		if (n == 0)
			memcpy(first, hashes, sizeof(first));
		port_vulkan_level_counts(&counts);
		port_vulkan_pipeline_counts(pipelines);
		printf("level %d %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n",
			n, counts.levels, counts.shapes, counts.had, counts.told, counts.made, counts.in_time,
			counts.taken, counts.own, counts.waited / 1000, counts.stood, counts.standing, standing_before_wait);
		printf("kept %d %lu %lu %lu %lu %lu\n", n,
			pipelines[RELEASED_USED], pipelines[RELEASED_UNUSED], pipelines[REBUILT],
			pipelines[HELD_USED], pipelines[HELD_UNUSED]);
		printf("memory %d %ld\n", n, memory_pages() / PAGES_PER_MB);
		printf("hash %d %08lx %08lx\n", n, (unsigned long)hashes[0], (unsigned long)hashes[1]);
		if (n == levels)
			TEST_CHECK("levels", "the first level come again has the pictures it had",
				hashes[0] == first[0] && hashes[1] == first[1]);
	}
	TEST_CHECK("levels", "a shape's own pipeline draws what the open one drew before it", hash_mismatches == 0);
}

/* ---- quiet ---- */

/* Present without drawing until at most one used pipeline remains.
   Each turn lasts at least 80 presents and stops after 3,000 at most.
   The cached draw state must never refer to a released pipeline. */
static void quiet_part(void)
{
	enum { QUIET = 80 };
	unsigned long before[PIPELINE_COUNTS], after[PIPELINE_COUNTS];
	DWORD hash;
	int stale = 0;
	level_there(0);
	clear_all(0xff000000);
	D3DDevice_Swap(0);
	level_there(build(0));
	hash = frame(0, 0);
	for (int i = 0; i < 4; i++)
		stale += frame(0, 0) != hash;
	TEST_CHECK("quiet", "a level's frame is the same each time", stale == 0);
	/* Skip readback because it clears the cached draw state. Repeat so
	   the one pipeline that survives can differ from the last one used. */
	for (int turn = 0; turn < 2; turn++)
	{
		present_level(0, 0);
		port_vulkan_pipeline_counts(before);
		/* The host device may still be drawing when the presents begin. */
		after[HELD_USED] = before[HELD_USED];
		for (int i = 0; i < 3000 && (i < QUIET || after[HELD_USED] > 1); i++)
		{
			D3DDevice_Swap(0);
			usleep(4000);
			stale += port_vulkan_state_stale();
			port_vulkan_pipeline_counts(after);
		}
		printf("quiet %lu %lu %lu %d\n", before[HELD_USED], after[HELD_USED],
			after[RELEASED_USED] - before[RELEASED_USED], stale);
	}
	TEST_CHECK("quiet", "the state sent last names no pipeline that is gone", stale == 0);
	TEST_CHECK("quiet", "the level drawn again with pipelines made again has the picture it had", frame(0, 0) == hash);
}

/* Load a level so that the backend sees it as new. The first clear has no materials, so the previous level is gone.
   The second has the new tables in place. The backend prepares the level's pipelines there
   if level preparation is enabled.
   The frame that the second clear begins is not presented yet. */
static void arrive(int level)
{
	level_there(0);
	clear_all(0xff000000);
	D3DDevice_Swap(0);
	level_there(build(level));
	clear_all(0xff000000);
}

/* Load a level without drawing it and check that the least likely pipelines go first. */
static void few_part(void)
{
	unsigned long before[PIPELINE_COUNTS], after[PIPELINE_COUNTS];
	arrive(0);
	port_vulkan_pipeline_counts(before);
	for (int i = 0; i < 64; i++)
		D3DDevice_Swap(0);
	port_vulkan_pipeline_counts(after);
	printf("few %lu %lu %d\n", before[HELD_UNUSED], after[HELD_UNUSED], port_vulkan_out_of_turn());
}

/* ---- late, left, order, refused, place and ends ---- */

/* the program's threads */
static long threads_now(void)
{
	char word[64];
	long n = 0;
	void *file = fopen("/proc/self/status", "r");
	while (file && fscanf(file, "%63s", word) == 1)
		if (!strcmp(word, "Threads:"))
		{
			fscanf(file, "%ld", &n);
			break;
		}
	if (file)
		fclose(file);
	return n;
}

/* the draws of a level's frame that the card drew */
static unsigned long frame_drawn(int level)
{
	static unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
	port_vulkan_pixel_counts(before);
	present_level(level, 0);
	port_vulkan_pixel_counts(after);
	return after[PORT_VKP_DRAWN] - before[PORT_VKP_DRAWN];
}

/* Check whether the backend releases newly built pipelines for shapes
   that the level still uses. Draw with both bitmap sizes in each waiting
   frame. Pause before every sixteenth present, when the backend looks
   for unused pipelines. This gives workers time to finish builds
   just before the search.
   Also print how often one frame's draws look into the tables and how many
   entries they skip there. watch_tests.py judges both numbers. */
static void late_part(int pause)
{
	enum { LOOK = 16 };
	level_counts counts;
	unsigned long pipelines[PIPELINE_COUNTS];
	unsigned long long before[3], after[3];   /* lookups, entries of another hash, entries of the same */
	DWORD hashes[2];
	int frames = 0;
	arrive(0);
	frame(0, 0);                         /* (the first draws of the level: its shapes asked for) */
	hashes[0] = frame(0, 0);
	/* The same draws again. Each pipeline has been found before, so few entries of the tables should be looked at.
	   With slow builds many draws can still use their open shape's pipeline. */
	port_vulkan_lookup_counts(before);
	frame(0, 0);
	port_vulkan_lookup_counts(after);
	for (port_vulkan_level_counts(&counts); frames < 2000 && counts.standing; frames++)
	{
		port_frames_counts present;
		clear_all(0xff203040);
		level_draw(0, 1);
		level_draw(0, 0);
		/* drawn already includes the frame about to be presented. */
		port_frames_counts_of(&present);
		if (present.drawn % LOOK == 0)
		{
			printf("pause %lu\n", present.drawn);
			usleep(pause * 1000);
		}
		D3DDevice_Swap(0);
		port_vulkan_level_counts(&counts);
	}
	hashes[1] = frame(0, 0);
	port_vulkan_pipeline_counts(pipelines);
	printf("late %d %lu %lu %lu %lu\n", frames, counts.stood, counts.standing, counts.own, pipelines[RELEASED_UNUSED]);
	printf("searches %llu %llu\n", after[0] - before[0], after[1] - before[1]);
	TEST_CHECK("late", "a shape's own pipeline draws what the open one drew before it", hashes[0] == hashes[1]);
}

/* Leave each level as soon as it arrives, then load one more.
   Report the last level's list size, the total pipelines ready in time for
   the earlier levels, and the pipelines released without a draw.
   Workers may finish builds they already have in hand when a level ends. */
static void left_part(int levels)
{
	level_counts counts;
	unsigned long in_time = 0;
	for (int n = 0; n <= levels; n++)
	{
		arrive(n);
		port_vulkan_level_counts(&counts);
		if (n < levels)
			in_time += counts.in_time;
	}
	printf("left %lu %lu %lu\n", counts.told, in_time, counts.unused);
}

/* Count the level's shapes ready when the wait ends. Subtract the game's own
   passes included in that count. Report all its own passes ready at the
   same instant, including menu passes. watch_tests.py tries both a slow
   driver and a wait long enough for all the builds. */
static void order_part(void)
{
	level_counts counts;
	arrive(0);
	port_vulkan_level_counts(&counts);
	printf("order %lu %lu\n", counts.in_time - counts.own_for_level, counts.own_ready);
}

/* Count how many draws the card handles in one frame before and after a level change
   when the driver refuses some pipelines in level 0.
   With again set, "refused" reloads level 0 and compares the pictures.
   With again clear, "place" loads level 1, so there is no picture to compare. */
static void refused_part(int again)
{
	unsigned long before, after;
	DWORD hash[2];
	arrive(0);
	frame(0, 0);
	hash[0] = frame(0, 0);
	before = frame_drawn(0);
	/* (presents alone: with room for one pipeline all but one go) */
	for (int i = 0; !again && i < 80; i++)
	{
		D3DDevice_Swap(0);
		usleep(4000);
	}
	int const next_level = again ? 0 : 1;
	arrive(next_level);
	frame(next_level, 0);
	hash[1] = frame(next_level, 0);
	after = frame_drawn(next_level);
	printf("refused %lu %lu\n", before, after);
	TEST_CHECK("refused", "the level come again has the picture it had", !again || hash[0] == hash[1]);
}

/* Tests whether pipeline building stops when the device is lost for good.
   Reports the thread counts before the presents, then the level's pipeline counts at two times
   after the presents stop or the backend turns off. */
static void ends_part(void)
{
	level_counts counts;
	unsigned long made;
	long threads;
	arrive(0);
	threads = threads_now();
	usleep(600000);
	printf("threads %ld %ld\n", threads, threads_now());
	for (int i = 0; i < 200 && port_vulkan_on(); i++)
	{
		clear_all(0xff000000 | i);
		D3DDevice_Swap(0);
	}
	usleep(600000);
	port_vulkan_level_counts(&counts);
	made = counts.made;
	usleep(900000);
	port_vulkan_level_counts(&counts);
	printf("ends %d %lu %lu %lu\n", port_vulkan_on(), counts.told, made, counts.made);
}

/* ---- stood, asked, part, back, kept and away ---- */

/* Draw level 0 for at least 40 frames. Keep drawing while an open pipeline
   stands in for a shape's own pipeline. Stop after 1,000 frames even if
   some builds still have no answer. */
static void until_settled(int small)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	for (int i = 0; i < 1000 && (i < 40 || counts.standing); i++)
	{
		present_level(0, small);
		usleep(4000);
		port_vulkan_level_counts(&counts);
	}
}

static void stood_part(void)
{
	static unsigned long counts[PORT_VULKAN_PIXEL_COUNTS];
	unsigned long least = ~0ul;
	level_counts level;
	DWORD hash;
	arrive(0);
	hash = frame(0, 0);
	/* Count the draws in each frame of the loop, even when a build is refused. */
	port_vulkan_level_counts(&level);
	for (int i = 0; i < 1000 && (i < 60 || level.standing); i++)
	{
		unsigned long const drawn = frame_drawn(0);
		least = drawn < least ? drawn : least;
		usleep(4000);
		port_vulkan_level_counts(&level);
	}
	port_vulkan_pixel_counts(counts);
	printf("stood %lu %lu\n", least, counts[PORT_VKP_PIPELINES_REFUSED]);
	TEST_CHECK("stood", "the draws of refused shapes have the picture they had", frame(0, 0) == hash);
}

static void asked_part(void)
{
	level_counts counts;
	arrive(0);
	until_settled(1);
	until_settled(0);
	port_vulkan_level_counts(&counts);
	printf("asked %lu %lu %lu\n", counts.told, counts.stood, counts.own);
}

/* Draw level 0's materials from first up to but excluding end, even when
   another level is loaded. This lets two levels use the same shapes. */
static void some_draw(int first, int end)
{
	clear_all(0xff203040);
	for (int m = first; m < end; m++)
		material_draw(0, m, 0, m, 0);
	D3DDevice_Swap(0);
}

static int __cdecl layer_misses(int steps, int *equal, int *less_equal)
{
	*equal = *less_equal = steps == 0;
	return *equal + *less_equal;
}

static void layers_part(void)
{
	level_counts counts;
	if (!port_vulkan_on())
		return;
	equal_layers = true;
	port_pixel_layers_device(port_vulkan_on, layer_misses);
	port_pixel_layers_least(0);
	arrive(0);
	some_draw(2, 3);
	port_vulkan_level_counts(&counts);
	TEST_CHECK("layers", "the first corrected layer uses its prepared pipeline", counts.taken == 1 && !counts.own);
}

static void draw_partial_level(int many)
{
	level_counts counts;
	arrive(0);
	some_draw(0, many);
	port_vulkan_level_counts(&counts);
	printf("part %lu %lu %lu\n", counts.told, counts.over, counts.own);
	/* (draw on while the draws wait for their own pipelines) */
	for (int i = 0; i < 400 && (i < 20 || counts.standing); i++)
	{
		some_draw(0, many);
		usleep(4000);
		port_vulkan_level_counts(&counts);
	}
}

/* Present at least 82 frames, then return the number of used and unused pipelines
   still held when the total falls to the limit or the wait runs out. */
static unsigned long wait_for_pipelines(unsigned long limit)
{
	enum { MIN_PRESENTS = 82, MAX_PRESENTS = 3000 };
	unsigned long pipelines[PIPELINE_COUNTS], remaining;
	for (int presents = 1; presents <= MAX_PRESENTS; presents++)
	{
		D3DDevice_Swap(0);
		usleep(4000);
		port_vulkan_pipeline_counts(pipelines);
		remaining = pipelines[HELD_USED] + pipelines[HELD_UNUSED];
		if (presents >= MIN_PRESENTS && remaining <= limit)
			break;
	}
	return remaining;
}

static void back_part(int kind, int many)
{
	level_counts counts;
	enum { LAST = 3 };
	unsigned long told, same, elsewhere;
	level_kind = kind;
	arrive(0);
	port_vulkan_level_counts(&counts);
	told = counts.told;
	for (int i = 0; i < 40; i++)
	{
		some_draw(0, many);
		usleep(40000);
	}
	arrive(1);
	some_draw(MATERIALS - LAST, MATERIALS);
	wait_for_pipelines(1);
	arrive(0);
	some_draw(0, many);
	port_vulkan_level_counts(&counts);
	same = counts.own;
	some_draw(MATERIALS - LAST, MATERIALS);
	port_vulkan_level_counts(&counts);
	elsewhere = counts.own - same;
	some_draw(many, MATERIALS);
	port_vulkan_level_counts(&counts);
	printf("back %lu %lu %lu %lu %lu\n", told, counts.told, same, elsewhere, counts.own - same - elsewhere);
}

/* Reports the size of the menus' shape list on each visit as new levels come and go. */
static void menus_part(int levels, int many)
{
	level_counts counts;
	int next = 1;
	printf("menus");
	for (int turn = 0; turn < 5; turn++)
	{
		level_kind = 2;
		arrive(0);
		port_vulkan_level_counts(&counts);
		printf(" %lu", counts.told);
		for (int i = 0; i < (turn ? 1 : 60); i++)
		{
			some_draw(0, many);
			usleep(40000);
		}
		level_kind = 0;
		for (int i = 0; i < (turn ? 1 : levels); i++)
		{
			arrive(next++);
			some_draw(MATERIALS - 1, MATERIALS);
		}
	}
	printf("\n");
}

/* Draw the first materials of level 0, as many as many says. Spend stay frames in level 1 and come back.
   Wait until at most room pipelines remain or the wait runs out. Then draw the same materials again.
   Report how many pipelines remain and how many the draws have to build. */
static void kept_part(int many, int room, int stay)
{
	level_counts counts;
	unsigned long own;
	arrive(0);
	for (int i = 0; i < 40; i++)
	{
		some_draw(0, many);
		usleep(4000);
	}
	arrive(1);
	for (int i = 0; i < stay; i++)
	{
		some_draw(0, 0);
		usleep(40000);
	}
	arrive(0);
	unsigned long const remaining = wait_for_pipelines((unsigned long)room);
	port_vulkan_level_counts(&counts);
	own = counts.own;
	some_draw(0, many);
	port_vulkan_level_counts(&counts);
	printf("kept %lu %lu\n", remaining, counts.own - own);
}

static int away_after;
static void *__cdecl away_main(void *)
{
	usleep(away_after * 1000);
	printf("done %d\n", test_failures);
	exit(test_end());
	return 0;
}

static void away_part(int milliseconds)
{
	unsigned long thread;
	away_after = milliseconds;
	arrive(0);
	if (pthread_create(&thread, 0, away_main, 0) != 0)
	{
		TEST_CHECK("away", "a thread for the program to end on", 0);      /* (nothing else ends the loop below) */
		return;
	}
	for (int i = 0;; i++)
	{
		present_level(i / 40 % 7, i % 24 < 12);
		if (i % 40 == 39)
			arrive((i + 1) / 40 % 7);
	}
}

/* ---- damage ---- */

static unsigned told, previous_chance, out_of_order, previous_far;
/* Count passes with layer below 512 in told. Count late passes in out_of_order. Return 1 to continue. */
static int __cdecl count_pass(level_pass const *pass, void *)
{
	/* (the likeliest first; and after all of them the ways that
	   are four steps and more from the likeliest, in the same order) */
	unsigned const far = pass->rank >= 4;
	out_of_order += told && (far < previous_far || (far == previous_far && pass->chance > previous_chance));
	previous_chance = pass->chance;
	previous_far = far;
	told += pass->layer < 512;
	return 1;
}

static void damage_part(int tries)
{
	static BYTE whole[ROOM];
	static DWORD render[sizeof(D3D__RenderState) / 4], stages[4][32];
	DWORD const tags = build(3), used = next_free - base;
	unsigned sound, most = 0, least = ~0u;
	int changed = 0;
	seed = 377;
	memcpy(whole, place(base), ROOM);
	D3DDevice_SetTexture(0, pictures[0]);
	level_there(tags);
	told = 0;
	port_level_passes(count_pass, NULL);
	sound = told;
	/* 17 materials have one program and 4 have two. Count each program
	   with and without stipple. The other 3, the sprite particle among
	   them, have four variants each: stencil on and off, with and
	   without stipple. */
	TEST_CHECK("damage", "every way of every material is told of", sound == (17 + 4 * 2) * 2 + 3 * 4);
	TEST_CHECK("damage", "the passes come in the order of how likely a draw is", out_of_order == 0 && previous_far);
	DWORD const sprite = *(DWORD *)place(tags + TAG_MATERIALS * TAG_ENTRY_BYTES + 8);
	DWORD const counts[] = {0, 0xffffffffu};
	for (unsigned i = 0; i < sizeof(counts) / sizeof(counts[0]); i++)
	{
		dword_at(sprite + 0x8c, counts[i]);
		told = 0;
		port_level_passes(count_pass, NULL);
		TEST_CHECK("damage", "an empty shader table drops just the sprite's four passes", told + 4 == sound);
	}
	dword_at(sprite + 0x8c, 1);
	memcpy(render, D3D__RenderState, sizeof(render));
	memcpy(stages, D3D__TextureState, sizeof(stages));
	for (int i = 0; i < tries; i++)
	{
		int const words = 1 + (int)(next() % 3);
		for (int k = 0; k < words; k++)
		{
			DWORD const where = base + (next() % (used / 2)) * 2;
			DWORD value;
			switch (next() % 6)
			{
			case 0: value = next(); break;                                   /* anything */
			case 1: value = 0x84000000u - (next() & 63); break;              /* the end of cached graphics memory */
			case 2: value = 0x83145000u + (next() & 63) - 32; break;         /* its beginning */
			case 3: value = base + next() % ROOM; break;                     /* somewhere in the room for the tables */
			case 4: value = 0xffffffffu; break;
			default: value = *(DWORD *)place(where) + (next() & 1 ? 1 : -1); break;
			}
			dword_at(where, value);
		}
		told = 0;
		port_level_passes(count_pass, NULL);
		most = told > most ? told : most;
		least = told < least ? told : least;
		changed += told != sound;
		memcpy(place(base), whole, ROOM);
	}
	/* and the table itself at the boundaries of cached graphics memory and at invalid addresses */
	DWORD const ends[] = { 0x84000000u, 0x83fffff0u, 0x83145000u, 0x80000000u, 1u, 0xffffffffu };
	for (int i = 0; i < (int)(sizeof(ends) / sizeof(ends[0])); i++)
	{
		level_there(ends[i]);
		port_level_passes(count_pass, NULL);
	}
	level_there(tags);
	told = 0;
	port_level_passes(count_pass, NULL);
	printf("note damage: %d changed tables, %u to %u passes told of, %d other than %u\n", tries, least, most, changed, sound);
	TEST_CHECK("damage", "changed tables end the walk and no more", changed > tries / 8 && told == sound);
	TEST_CHECK("damage", "the device's states are as they were", !memcmp(render, D3D__RenderState, sizeof(render))
		&& !memcmp(stages, D3D__TextureState, sizeof(stages)));
}

/* ---- trails ---- */

/* trail T: its blend mode, whether it has a bright core, and how its
   bitmap is read (1 the nearest texel, 2 clamped across, 4 down) */
enum { TRAILS = 20 };
static int trail_blend(int t) { return t % 10; }
static bool trail_has_bright_core(int t) { return t >= 10; }
static int trail_reads(int t) { return t * 3 % 8; }

/* Build level 0 with the trails' tags after its other tags. Returns the address of the new tag table.
   The first enum in graphics_level_trails.c names the offsets in a trail's definition. */
static DWORD trails_build(void)
{
	DWORD const old = build(0), tags = take((TAG_MATERIALS + 3 * MATERIALS + TRAILS + 1) * 16);
	int const first = TAG_MATERIALS + 3 * MATERIALS;
	memcpy(place(tags), place(old), first * 16);
	for (int t = 0; t < TRAILS; t++)
	{
		DWORD const one = take(0xf0);
		dword_at(one + 0x34, handle_of(TAG_BITMAP + t % 2));
		word_at(one + 0x60, 1);
		word_at(one + 0x64, trail_has_bright_core(t) ? 2 : 0);
		word_at(one + 0x66, trail_blend(t));
		word_at(one + 0x6a, trail_reads(t));
		tag_at(tags, first + t, 0x636f6e74, one);
	}
	return tags;
}

/* the pixel shader program that contrail_set_shader makes for a trail */
static D3DPIXELSHADERDEF trail_program(int t)
{
	int const mode = trail_blend(t);
	D3DPIXELSHADERDEF p;
	int n = 1;
	memset(&p, 0, sizeof(p));
	p.PSTextureModes = 1;
	p.PSAlphaInputs[0] = 0x18202015;
	p.PSAlphaOutputs[0] = 0xc4;
	p.PSRGBOutputs[0] = 0xc0;
	p.PSRGBInputs[0] = 0x08050000;
	if (trail_has_bright_core(t))
	{
		p.PSRGBInputs[0] = 0x08080000;
		p.PSRGBInputs[1] = 0x0c0c0000;
		p.PSRGBOutputs[1] = 0xc0;
		p.PSRGBInputs[2] = 0x250c0508;
		p.PSRGBOutputs[2] = 0xc00;
		n = 3;
	}
	if (mode == 0 || mode == 7)
		p.PSAlphaInputs[n] = 0x1c140000, p.PSAlphaOutputs[n] = 0xc00;
	if (mode == 1 || mode == 5)
		p.PSRGBInputs[n] = 0x0c142034, p.PSRGBOutputs[n] = 0xc00;
	if (mode == 2)
		p.PSRGBInputs[n] = 0x0c14a034, p.PSRGBOutputs[n] = 0xc00;
	if (mode == 3 || mode == 4 || mode == 6 || mode == 7)
		p.PSRGBInputs[n] = 0x0c140000, p.PSRGBOutputs[n] = 0xc00;
	p.PSCombinerCount = n + 1;
	p.PSFinalCombinerInputsABCD = 0xc;
	p.PSFinalCombinerInputsEFG = 0x1c00;
	return p;
}

/* Trail states based on contrail_set_shader, with a test blend color and a choice of bitmap size. */
static void trail_states(int t, int small)
{
	static DWORD const blends[10][3] = {
		{ D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD },
		{ PORT_BLEND_DEST_COLOR, PORT_BLEND_ZERO, D3DBLENDOP_ADD },
		{ PORT_BLEND_DEST_COLOR, PORT_BLEND_SRC_COLOR, D3DBLENDOP_ADD },
		{ D3DBLEND_ONE, D3DBLEND_ONE, D3DBLENDOP_ADD },
		{ D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_REVERSE_SUBTRACT },
		{ D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MIN },
		{ D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MAX },
		{ D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD },
		{ D3DBLEND_CONSTANTCOLOR, PORT_BLEND_INV_CONSTANT_COLOR, D3DBLENDOP_ADD },
		{ PORT_BLEND_INV_CONSTANT_COLOR, D3DBLEND_CONSTANTCOLOR, D3DBLENDOP_ADD }
	};
	int const mode = trail_blend(t), reads = trail_reads(t);
	DWORD const filter = reads & 1 ? D3DTEXF_POINT : D3DTEXF_LINEAR;
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, blends[mode][0]);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, blends[mode][1]);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, blends[mode][2]);
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, 0x80604020);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetTexture(0, pictures[t % 2 ? (small ? 2 : 1) : 0]);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, reads & 2 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, reads & 4 ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
}

/* A trail as a quad in its cell, with the test states and the pixel program from trail_program. */
static void trail_draw(int t, int small)
{
	cell_corners const corners = corners_of_cell(t);
	D3DPIXELSHADERDEF const program = trail_program(t);
	trail_states(t, small);
	D3DDevice_SetPixelShaderProgram(&program);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? 1.5f : -0.5f, i >= 2 ? 1.5f : -0.5f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, i & 1 ? 0xffc08050 : 0x8040a0f0);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (corners.x[i] - 320.0f) / 320.0f, (240.0f - corners.y[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void trails_part(void)
{
	level_counts counts;
	draw_loading_frames();
	level_there(trails_build());
	for (int small = 1; small >= 0; small--)
	{
		for (int i = 0; i < 4; i++)
		{
			clear_all(0xff203040);
			for (int t = 0; t < TRAILS; t++)
				trail_draw(t, small);
			if (i == 3)
				port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
			D3DDevice_Swap(0);
		}
		printf("hash trails %08lx\n", (unsigned long)hash_level_pixels());
	}
	port_vulkan_level_counts(&counts);
	printf("trails %lu made at a draw, %lu drawn with one made ahead\n", counts.own, counts.taken + counts.stood);
	level_there(0);
}

/* Read the number of materials to draw from the program's argument at index. Without that argument, return all of them.
   Cap only the upper end of the requested count. */
static int material_count_at(int count, char **words, int index)
{
	int const requested = index < count ? atoi(words[index]) : MATERIALS;
	return requested < MATERIALS ? requested : MATERIALS;
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	base = (DWORD)port_video_alloc(ROOM + 64, PORT_VIDEO_PAGE);
	if (!strcmp(part, "levels"))
		levels_part(count > 2 ? atoi(words[2]) : 12, count > 3 && !strcmp(words[3], "whole"), count > 4 ? atoi(words[4]) : 0);
	else if (!strcmp(part, "quiet"))
		quiet_part();
	else if (!strcmp(part, "few"))
		few_part();
	else if (!strcmp(part, "late"))
		late_part(count > 2 ? atoi(words[2]) : 0);
	else if (!strcmp(part, "left"))
		left_part(count > 2 ? atoi(words[2]) : 2);
	else if (!strcmp(part, "order"))
		order_part();
	else if (!strcmp(part, "refused") || !strcmp(part, "place"))
		refused_part(!strcmp(part, "refused"));
	else if (!strcmp(part, "ends"))
		ends_part();
	else if (!strcmp(part, "stood"))
		stood_part();
	else if (!strcmp(part, "asked"))
		asked_part();
	else if (!strcmp(part, "part"))
		draw_partial_level(material_count_at(count, words, 2));
	else if (!strcmp(part, "layers"))
		layers_part();
	else if (!strcmp(part, "back"))
		back_part(count > 2 ? atoi(words[2]) : 0, material_count_at(count, words, 3));
	else if (!strcmp(part, "menus"))
		menus_part(count > 2 ? atoi(words[2]) : 2, material_count_at(count, words, 3));
	else if (!strcmp(part, "kept"))
		kept_part(count > 2 ? atoi(words[2]) : 10, count > 3 ? atoi(words[3]) : 20, count > 4 ? atoi(words[4]) : 1);
	else if (!strcmp(part, "away"))
		away_part(count > 2 ? atoi(words[2]) : 300);
	else if (!strcmp(part, "trails"))
		trails_part();
	else if (!strcmp(part, "damage"))
		damage_part(count > 2 ? atoi(words[2]) : 3000);
	else
		TEST_CHECK("levels", "the program's word names a part", 0);
	level_there(0);
	printf("done %d\n", test_failures);
	return test_end();
}
