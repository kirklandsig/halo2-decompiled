/* port/graphics/levels_test.cpp: the shapes of a level made before its first frame, and the
   pipelines given back (graphics_level.c, graphics_vulkan.c). test.py runs it on both paths
   and with each part turned off.

   The program stands for the game: it has the game's pointers to its
   loaded tags (graphics_level.c names them weakly, so the ones here take
   their place), sets them to null while a level "loads", and lays a
   level's materials in the device's memory as the game's own tables lie
   there. Every level has materials of its own; a frame draws them with the
   states the game's drawing would set for them, and with a small stand-in
   for the bitmaps with levels at first, as the game has while it reads
   them from the disk.

     levels  so many levels, one after another, each drawn for some frames,
             and the first one again at the end. For each a line "level" with
             what was made and found, one "hash" of the picture and one
             "memory" with the program's own in megabytes. With "whole"
             after the number no material is drawn with a small bitmap
     quiet   a level drawn, and then presents alone until every pipeline has
             gone
     few     a level come and nothing drawn, with room for fewer pipelines
             than were made for it: which ones go
     late    a level whose shapes come long after its draws asked for them,
             each just before the pipelines not used for long are given back
             (the stand-in loader makes the pipelines slow, or
             refuses some, in this part and the four after it)
     left    so many levels, each left as soon as it has come
     refused a level some of whose pipelines the host device refuses, and the
             same level come again
     place   the same, and then every pipeline given back and another level
             drawn, whose shaders take the places of the first one's
     ends    a device lost for good while a level's shapes are being made
     stood   the host device refuses the draws' own pipelines and has made
             the open ones: how many of a frame's draws it draws
     asked   a level whose draws ask for more shapes than the list has places
             for, those of the first bitmaps before those of the whole ones
     part    a level's first so many materials drawn (what an earlier run
             leaves on the list), or all of them: the pipelines that the
             first frame's draws had to make
     back    a level's first so many materials drawn, another level that
             draws its last three, every pipeline gone, and the first level
             once more, of the kind its word says (0 the campaign's, 1 a
             shared one, 2 the menus): what is put on its list, and the
             pipelines its draws make, of the same materials, of the last
             three and of the rest
     kept    a level's first so many materials drawn, another level for so
             many frames, and the first once more: how many pipelines there are when all but so
             many (the room there is for them) were given back, and those
             that the draws of the same materials make then
     away    the program ends on one thread, as when a window is closed,
             while another draws and pipelines are being made
     trails  a level with a trail of every kind (what a rocket or a spark
             leaves behind it, which no material names), each drawn as the
             game draws it: the shapes made at the draws, and a line "hash"
     damage  a level's tables with one word after another changed: the walk
             through them ends every time, with the device's states as they
             were */
#include "levels_test.h"

extern "C" int __cdecl pthread_create(unsigned long *thread, const void *kind, void *(__cdecl *main)(void *), void *word);
typedef struct port_level_pass level_pass;

/* the program's own memory in pages of 4 KB */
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

/* (from: the first level's number, for a start whose list has it at its end) */
static void levels_part(int levels, int whole, int from)
{
	enum { LOADING = 40, FRAMES = 40, SMALL = 12 };
	DWORD first = 0;
	int others = 0;
	for (int n = 0; n <= levels; n++)
	{
		int const level = from + (n == levels ? 0 : n);
		level_counts counts;
		unsigned long pipelines[5], at_once;
		DWORD hashes[2];
		/* the level before goes, and this one loads */
		level_there(0);
		for (int i = 0; i < LOADING; i++)
		{
			clear_all(0xff000000 | i * 0x020202);
			D3DDevice_Swap(0);
		}
		if (n == 0)
		{
			unsigned long list[5];
			port_vulkan_shapes_counts(list);
			printf("list %lu %lu\n", list[0], list[1]);
		}
		DWORD const tags = build(level);
		level_there(tags);
		/* the first frames with the small pictures, the later ones with the
		   whole: the first frame of each is drawn as the pipelines made
		   ahead have it */
		for (int i = 0; i < FRAMES; i++)
		{
			if (i == 0 || i == SMALL)
				hashes[i != 0] = frame(level, i == 0 && !whole);
			else
			{
				clear_all(0xff203040);
				level_draw(level, i < SMALL && !whole);
				D3DDevice_Swap(0);
			}
		}
		port_vulkan_level_counts(&counts);
		at_once = counts.standing;
		/* until each shape has a pipeline of its own, and both frames again.
		   Each of these frames is read back before the next one is drawn, so
		   the host device has finished it. The driver that draws on the
		   processor makes a pipeline under the lock it draws under, and frames
		   handed over one behind the other, faster than it draws them, left
		   the thread that makes the shapes that lock by chance alone: a
		   level's shapes then took from 190 to more than 2000 of these frames,
		   alone on a quiet computer, and the level's row said that some still
		   stood. Read back, they take about 50 */
		for (int i = 0; i < 2000 && counts.standing; i++)
		{
			frame(level, i & 1 && !whole);
			usleep(5000);
			port_vulkan_level_counts(&counts);
		}
		others += frame(level, !whole) != hashes[0];
		others += frame(level, 0) != hashes[1];
		if (n == 0)
			first = hashes[0] ^ hashes[1];
		port_vulkan_level_counts(&counts);
		port_vulkan_pipeline_counts(pipelines);
		printf("level %d %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n", n, counts.levels, counts.shapes, counts.had, counts.told,
			counts.made, counts.in_time, counts.taken, counts.own, counts.waited / 1000, counts.stood, counts.standing, at_once);
		printf("kept %d %lu %lu %lu %lu %lu\n", n, pipelines[0], pipelines[1], pipelines[2], pipelines[3], pipelines[4]);
		printf("memory %d %ld\n", n, memory_pages() / 256);
		printf("hash %d %08lx %08lx\n", n, hashes[0], hashes[1]);
		if (n == levels)
			TEST_CHECK("levels", "the first level come again has the pictures it had", (hashes[0] ^ hashes[1]) == first);
	}
	TEST_CHECK("levels", "a shape's own pipeline draws what the open one drew before it", others == 0);
}

/* ---- quiet ---- */

/* presents with nothing drawn between them, long enough for every pipeline
   to go, the one the last draw was sent with too: the state kept as sent
   must not name it afterwards */
static void quiet_part(void)
{
	enum { QUIET = 80 };
	unsigned long before[5], after[5];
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
	/* (a frame nobody reads: a read of the picture makes the backend forget
	   what it sent. Twice: one pipeline stays, and what it is the second
	   time is not the one drawn with last) */
	for (int turn = 0; turn < 2; turn++)
	{
		clear_all(0xff203040);
		level_draw(0, 0);
		D3DDevice_Swap(0);
		port_vulkan_pipeline_counts(before);
		/* (the host device draws the frame meanwhile; on a busy computer that
		   takes longer than the presents) */
		after[3] = before[3];
		for (int i = 0; i < 3000 && (i < QUIET || after[3] > 1); i++)
		{
			D3DDevice_Swap(0);
			usleep(4000);
			stale += port_vulkan_state_stale();
			port_vulkan_pipeline_counts(after);
		}
		printf("quiet %lu %lu %lu %d\n", before[3], after[3], after[0] - before[0], stale);
	}
	TEST_CHECK("quiet", "the state sent last names no pipeline that is gone", stale == 0);
	TEST_CHECK("quiet", "the level drawn again with pipelines made again has the picture it had", frame(0, 0) == hash);
}

/* a level nothing of which is drawn, and more made for it than there is
   room for: the least likely go */
static void few_part(void)
{
	unsigned long before[5], after[5];
	level_there(0);
	clear_all(0xff000000);
	D3DDevice_Swap(0);
	level_there(build(0));
	clear_all(0xff000000);
	port_vulkan_pipeline_counts(before);
	for (int i = 0; i < 64; i++)
		D3DDevice_Swap(0);
	port_vulkan_pipeline_counts(after);
	printf("few %lu %lu %d\n", before[4], after[4], port_vulkan_out_of_turn());
}

/* ---- late, left, refused, place and ends ---- */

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

/* a level comes: its materials there, and the first clear */
static void arrive(int level)
{
	level_there(0);
	clear_all(0xff000000);
	D3DDevice_Swap(0);
	level_there(build(level));
	clear_all(0xff000000);
}

/* the draws of a level's frame that the card drew */
static unsigned long frame_drawn(int level)
{
	static unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
	port_vulkan_pixel_counts(before);
	clear_all(0xff203040);
	level_draw(level, 0);
	D3DDevice_Swap(0);
	port_vulkan_pixel_counts(after);
	return after[PORT_VKP_DRAWN] - before[PORT_VKP_DRAWN];
}

/* every frame has all the level's draws, so none of their shapes is long
   unused; before every sixteenth present, when the backend looks for those
   that are, the thread has the time to make one or two */
static void late_part(int pause)
{
	enum { LOOK = 16 };
	level_counts counts;
	unsigned long pipelines[5];
	DWORD hashes[2];
	int frames = 0;
	arrive(0);
	frame(0, 0);                         /* (the first draws of the level: its shapes asked for) */
	hashes[0] = frame(0, 0);
	for (port_vulkan_level_counts(&counts); frames < 2000 && counts.standing; frames++)
	{
		clear_all(0xff203040);
		level_draw(0, 1);
		level_draw(0, 0);
		if (frames % LOOK == LOOK - 4)       /* (this present is the fourth when frames is 0) */
			usleep(pause * 1000);
		D3DDevice_Swap(0);
		port_vulkan_level_counts(&counts);
	}
	hashes[1] = frame(0, 0);
	port_vulkan_pipeline_counts(pipelines);
	printf("late %d %lu %lu %lu %lu\n", frames, counts.stood, counts.standing, counts.own, pipelines[1]);
	TEST_CHECK("late", "a shape's own pipeline draws what the open one drew before it", hashes[0] == hashes[1]);
}

/* what is made of a level that is left is what was in time, and what the
   threads had in hand then */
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
	arrive(again ? 0 : 1);
	frame(again ? 0 : 1, 0);
	hash[1] = frame(again ? 0 : 1, 0);
	after = frame_drawn(again ? 0 : 1);
	printf("refused %lu %lu\n", before, after);
	TEST_CHECK("refused", "the level come again has the picture it had", !again || hash[0] == hash[1]);
}

/* the threads beside the first end with the wait for a level, and the first
   when the device is lost for good */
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

/* every shape of the level's draws has a pipeline of its own, or was
   refused one */
static void until_settled(int small)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	for (int i = 0; i < 1000 && (i < 40 || counts.standing); i++)
	{
		clear_all(0xff203040);
		level_draw(0, small);
		D3DDevice_Swap(0);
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
	/* (every frame, also the one in which a draw hears that its own is
	   refused) */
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

static void part_part(int many)
{
	level_counts counts;
	arrive(0);
	clear_all(0xff203040);
	for (int m = 0; m < many; m++)
		material_draw(0, m, 0, m, 0);
	D3DDevice_Swap(0);
	port_vulkan_level_counts(&counts);
	printf("part %lu %lu %lu\n", counts.told, counts.over, counts.own);
	for (int i = 0; i < 400 && (i < 20 || counts.standing); i++)
	{
		clear_all(0xff203040);
		for (int m = 0; m < many; m++)
			material_draw(0, m, 0, m, 0);
		D3DDevice_Swap(0);
		usleep(4000);
		port_vulkan_level_counts(&counts);
	}
}

/* a frame with the materials from one to another */
static void some_draw(int first, int end)
{
	clear_all(0xff203040);
	for (int m = first; m < end; m++)
		material_draw(0, m, 0, m, 0);
	D3DDevice_Swap(0);
}

static void back_part(int kind, int many)
{
	level_counts counts;
	enum { LAST = 3 };
	unsigned long pipelines[5], told, same, elsewhere;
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
	for (int i = 0; i < 3000; i++)
	{
		D3DDevice_Swap(0);
		usleep(4000);
		port_vulkan_pipeline_counts(pipelines);
		if (i > 80 && pipelines[3] + pipelines[4] <= 1)
			break;
	}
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

/* The menus, so many levels one after another, and then the menus and one new
   level by turns: how many shapes the menus' list has each time they come. */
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

static void kept_part(int many, int room, int stay)
{
	level_counts counts;
	unsigned long pipelines[5], own;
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
	for (int i = 0; i < 3000; i++)
	{
		D3DDevice_Swap(0);
		usleep(4000);
		port_vulkan_pipeline_counts(pipelines);
		if (i > 80 && pipelines[3] + pipelines[4] <= (unsigned long)room)
			break;
	}
	port_vulkan_level_counts(&counts);
	own = counts.own;
	some_draw(0, many);
	port_vulkan_level_counts(&counts);
	printf("kept %lu %lu\n", pipelines[3] + pipelines[4], counts.own - own);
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
	pthread_create(&thread, 0, away_main, 0);
	for (int i = 0;; i++)
	{
		clear_all(0xff203040);
		level_draw(i / 40 % 7, i % 24 < 12);
		D3DDevice_Swap(0);
		if (i % 40 == 39)
			arrive((i + 1) / 40 % 7);
	}
}

/* ---- damage ---- */

static unsigned told, told_chance, told_early, told_far;
static int __cdecl count_pass(level_pass const *pass, void *)
{
	/* (the likeliest first; and after all of them the ways that
	   are four steps and more from the likeliest, in the same order) */
	unsigned const far = pass->rank >= 4;
	told_early += told && (far < told_far || (far == told_far && pass->chance > told_chance));
	told_chance = pass->chance;
	told_far = far;
	told += pass->layer < 512;
	return 1;
}

static void damage_part(int tries)
{
	static BYTE whole[ROOM];
	static DWORD render[sizeof(D3D__RenderState) / 4], stages[4][32];
	DWORD const tags = build(3), used = at - base;
	unsigned sound, most = 0, least = ~0u;
	int changed = 0;
	seed = 377;
	memcpy(whole, place(base), ROOM);
	D3DDevice_SetTexture(0, pictures[0]);
	level_there(tags);
	told = 0;
	port_level_passes(count_pass, NULL);
	sound = told;
	/* as many as the materials have ways: seventeen of one, four of the
	   stages' parts with two, and each of those with the stipple too (as an
	   object fades); three with the stencil on, off, and on with the
	   stipple */
	TEST_CHECK("damage", "every way of every material is told of", sound == (17 + 4 * 2) * 2 + 3 * 3);
	TEST_CHECK("damage", "the passes come in the order of how likely a draw is", told_early == 0 && told_far);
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
			case 1: value = 0x84000000u - (next() & 63); break;              /* the end of the game's memory */
			case 2: value = 0x83145000u + (next() & 63) - 32; break;         /* its beginning */
			case 3: value = base + next() % ROOM; break;                     /* somewhere among the tables */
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
	/* and the table itself at the very ends */
	DWORD const ends[] = { 0x84000000u, 0x83fffff0u, 0x83145000u, 0x80061000u, 0x80000000u, 1u, 0xffffffffu, 0x83144ff0u };
	for (int i = 0; i < (int)(sizeof(ends) / sizeof(ends[0])); i++)
	{
		if (ends[i] == 0x80061000u || ends[i] == 0x83144ff0u)
			continue;                       /* (the game's own block, which this program has not) */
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

/* trail T: its blend mode, whether its picture is doubled, and how its
   bitmap is read (1 the nearest texel, 2 clamped across, 4 down) */
enum { TRAILS = 20 };
static int trail_blend(int t) { return t % 10; }
static bool trail_twice(int t) { return t >= 10; }
static int trail_reads(int t) { return t * 3 % 8; }

/* the level's own trails after its other tags */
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
		word_at(one + 0x64, trail_twice(t) ? 2 : 0);
		word_at(one + 0x66, trail_blend(t));
		word_at(one + 0x6a, trail_reads(t));
		tag_at(tags, first + t, 0x636f6e74, one);
	}
	return tags;
}

/* contrail_set_shader's states and program, and a quad */
static void trail_draw(int t, int small)
{
	static DWORD const blends[10][3] = { { 0x302, 0x303, 0x8006 }, { 0x306, 0, 0x8006 }, { 0x306, 0x300, 0x8006 }, { 1, 1, 0x8006 },
		{ 1, 1, 0x800b }, { 1, 1, 0x8007 }, { 1, 1, 0x8008 }, { 1, 0x303, 0x8006 }, { 0x8001, 0x8002, 0x8006 },
		{ 0x8002, 0x8001, 0x8006 } };
	int const mode = trail_blend(t), reads = trail_reads(t);
	DWORD const filter = reads & 1 ? 1 : 2;
	float const x = (float)(t % 8 * 80), y = (float)(t / 8 * 120);
	float const xs[4] = { x, x + 72, x + 72, x }, ys[4] = { y, y, y + 112, y + 112 };
	D3DPIXELSHADERDEF p;
	int n = 1;
	memset(&p, 0, sizeof(p));
	p.PSTextureModes = 1;
	p.PSAlphaInputs[0] = 0x18202015;
	p.PSAlphaOutputs[0] = 0xc4;
	p.PSRGBOutputs[0] = 0xc0;
	p.PSRGBInputs[0] = 0x08050000;
	if (trail_twice(t))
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
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203);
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
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, reads & 2 ? 3 : 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, reads & 4 ? 3 : 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, filter);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetPixelShaderProgram(&p);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? 1.5f : -0.5f, i >= 2 ? 1.5f : -0.5f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, i & 1 ? 0xffc08050 : 0x8040a0f0);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.0f) / 320.0f, (240.0f - ys[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void trails_part(void)
{
	level_counts counts;
	level_there(0);
	for (int i = 0; i < 40; i++)
	{
		clear_all(0xff000000 | i * 0x020202);
		D3DDevice_Swap(0);
	}
	level_there(trails_build());
	for (int small = 1; small >= 0; small--)
	{
		DWORD hash = 2166136261u;
		for (int i = 0; i < 4; i++)
		{
			clear_all(0xff203040);
			for (int t = 0; t < TRAILS; t++)
				trail_draw(t, small);
			if (i == 3)
				port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
			D3DDevice_Swap(0);
		}
		for (DWORD i = 0; i < WIDTH * HEIGHT; i++)
			hash = (hash ^ (g_pixels[i] & 0xffffff)) * 16777619u;
		printf("hash trails %08lx\n", hash);
	}
	port_vulkan_level_counts(&counts);
	printf("trails %lu made at a draw, %lu drawn with one made ahead\n", counts.own, counts.taken + counts.stood);
	level_there(0);
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	base = (DWORD)port_video_alloc(ROOM + 64, 4096);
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
	else if (!strcmp(part, "refused") || !strcmp(part, "place"))
		refused_part(!strcmp(part, "refused"));
	else if (!strcmp(part, "ends"))
		ends_part();
	else if (!strcmp(part, "stood"))
		stood_part();
	else if (!strcmp(part, "asked"))
		asked_part();
	else if (!strcmp(part, "part"))
		part_part(count > 2 && atoi(words[2]) < MATERIALS ? atoi(words[2]) : MATERIALS);
	else if (!strcmp(part, "back"))
		back_part(count > 2 ? atoi(words[2]) : 0, count > 3 && atoi(words[3]) < MATERIALS ? atoi(words[3]) : MATERIALS);
	else if (!strcmp(part, "menus"))
		menus_part(count > 2 ? atoi(words[2]) : 2, count > 3 && atoi(words[3]) < MATERIALS ? atoi(words[3]) : MATERIALS);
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
