/* port/graphics/room_test.cpp: the backend when time passes and when the
   card's memory runs short (round 379). The parts are lane 15's, from its
   reading of the backend (its round 254), one for each fault it found;
   test.py runs them under host/vulkan_watch.c with a clock the program can
   move on (host/watch_ask.c). The made-up level, its materials and its
   drawing are levels_test.cpp's.

     ahead   half of a level's materials drawn, ten minutes of play, then the
             other half: the shapes made ahead of the level are still there
     twice   a shape given back and wanted again while its open one stands in:
             a thread makes it, not the drawing
     small   a few more textures in each frame than the device's own memory
             holds: the frame does not make every one of them again
     off     the backend turned off for good: its threads stop, and what it
             had of the device goes
     exit    the same and the program ends at once: no thread is inside the
             driver then
     second  the first card cannot be opened: the next one is
     submit  one submission refused for want of memory: the backend is on
             again a little later, with every picture right
     image   the same for a new target's image
     again   a pipeline refused once for want of memory is asked for later */
#define main levels_main
#include "levels_test.cpp"
#undef main

extern "C" void __cdecl test_later(long seconds);
extern "C" long __cdecl test_ask(char const *what);
extern "C" void __cdecl test_fail(char const *name, long count, int result);
extern "C" int __cdecl port_vulkan_on(void);
extern "C" void __cdecl port_vulkan_texture_four_counts(unsigned long long counts[2]);
extern "C" void __cdecl port_vulkan_loss_counts(unsigned long counts[3]);
extern "C" int __cdecl fflush(void *file);
extern "C" void __cdecl _exit(int status);

static void load_level(int level)
{
	level_there(0);
	for (int i = 0; i < 40; i++)
	{
		clear_all(0xff000000 | i * 0x020202);
		D3DDevice_Swap(0);
	}
	level_there(build(level));
}

/* COUNT frames of materials FROM to TO, each in its own cell */
static void some_frames(int level, int from, int to, int small, int count)
{
	for (int n = 0; n < count; n++)
	{
		clear_all(0xff203040);
		for (int m = from; m < to; m++)
			material_draw(level, m, 0, m, small);
		D3DDevice_Swap(0);
	}
}

/* until no draw stands on an open shape any more */
static void settle(int level, int from, int to, int small)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	for (int i = 0; i < 4000 && counts.standing; i++)
	{
		some_frames(level, from, to, small, 1);
		usleep(5000);
		port_vulkan_level_counts(&counts);
	}
	if (counts.standing)
		printf("note %lu shapes still stand on an open one\n", counts.standing);
}

static unsigned long own_made(void)
{
	level_counts counts;
	port_vulkan_level_counts(&counts);
	return counts.own;
}

static void ahead_part(void)
{
	unsigned long before[5], after[5], own;
	enum { HALF = 12, WHOLE = 20 };          /* (the materials from parts have two ways: left out) */
	load_level(0);
	some_frames(0, 0, HALF, 0, 40);
	settle(0, 0, HALF, 0);
	port_vulkan_pipeline_counts(before);
	own = own_made();
	/* ten minutes in the same rooms */
	for (int i = 0; i < 11; i++)
	{
		test_later(60);
		some_frames(0, 0, HALF, 0, 40);
	}
	port_vulkan_pipeline_counts(after);
	printf("note made ahead and not drawn yet: %lu before the ten minutes, %lu after, %lu given back undrawn\n", before[4],
		after[4], after[1] - before[1]);
	/* and into the next */
	some_frames(0, HALF, WHOLE, 0, 1);
	own = own_made() - own;
	printf("note %lu of %d materials first seen then were compiled by the drawing thread\n", own, WHOLE - HALF);
	TEST_CHECK("ahead", "a material first seen after ten minutes of a level finds the shape made ahead of it", own == 0);
}

static void twice_part(void)
{
	enum { M = 2 };                          /* a bitmap of several levels: small at first, and whole */
	unsigned long own, before[5], after[5];
	level_counts counts;
	load_level(0);
	some_frames(0, M, M + 1, 1, 40);
	settle(0, M, M + 1, 1);
	/* five minutes on its bitmap is whole: another shape, on the same open one at first */
	test_later(300);
	some_frames(0, M, M + 1, 0, 40);
	settle(0, M, M + 1, 0);
	port_vulkan_pipeline_counts(before);
	/* the first shape is now unused for ten minutes, the open one for five */
	test_later(310);
	some_frames(0, M, M + 1, 0, 40);
	port_vulkan_pipeline_counts(after);
	own = own_made();
	/* and the bitmap was let go and is read again */
	port_vulkan_level_counts(&counts);
	unsigned long const stood = counts.stood;
	some_frames(0, M, M + 1, 1, 4);
	port_vulkan_level_counts(&counts);
	settle(0, M, M + 1, 1);
	usleep(300000);
	some_frames(0, M, M + 1, 1, 4);
	printf("note given back %lu; wanted again: stood on the open one %lu times\n", after[0] - before[0], counts.stood - stood);
	own = own_made() - own;
	unsigned long const ahead = after[4];
	port_vulkan_pipeline_counts(after);
	printf("note compiled by the drawing thread %lu; made by a thread for nobody %ld\n", own, (long)(after[4] - ahead));
	TEST_CHECK("twice", "a shape wanted again is made by a thread while its open one stands in", own == 0);
}

static void small_part(void)
{
	enum { TEXTURES = 32, SIDE = 256, FRAMES = 12, SETTLED = 4 };
	static D3DTexture *t[TEXTURES];
	unsigned long long first[2], last[2];
	DWORD hash = 2166136261u;
	for (int i = 0; i < TEXTURES; i++)
	{
		D3DLOCKED_RECT r;
		t[i] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, (D3DFORMAT)6, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(t[i], 0, &r, NULL, 0);
		for (int k = 0; k < SIDE * SIDE; k++)
			((DWORD *)r.pBits)[k] = 0xff000000 | (DWORD)(i * 0x070503 + 0x202020);
		D3DTexture_UnlockRect(t[i], 0);
	}
	for (int n = 0; n < FRAMES; n++)
	{
		if (n == SETTLED)
			port_vulkan_texture_four_counts(first);
		clear_all(0xff203040);
		for (int i = 0; i < TEXTURES; i++)
		{
			pictures[0] = t[i];
			material_draw(0, 12, 0, i, 0);
		}
		if (n == FRAMES - 1)
			port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
		D3DDevice_Swap(0);
	}
	port_vulkan_texture_four_counts(last);
	for (DWORD i = 0; i < WIDTH * HEIGHT; i++)
		hash = (hash ^ (g_pixels[i] & 0xffffff)) * 16777619u;
	double const made = (double)(long)(last[0] - first[0]) / (FRAMES - SETTLED);
	printf("note the backend is %s; %.1f of %d textures made again in every frame\n", port_vulkan_on() ? "on" : "off", made, TEXTURES);
	printf("hash small %08lx\n", hash);
	TEST_CHECK("small", "a few textures too many are not all of them made again in every frame", port_vulkan_on() && made <= 4);
}

/* a new target, whose image the device has no room for */
static void new_target(void)
{
	static D3DTexture surface;
	DWORD const data = port_video_physical(port_video_alloc(64 * 1024, 4096));
	memset(&surface, 0, sizeof(surface));
	surface.Common = 0x50001;
	surface.Data = data;
	surface.Format = 0x10029 | 0x12 << 8;
	surface.Size = (64 * 4 / 64 - 1) << 24 | 63 << 12 | 63;
	D3DDevice_SetRenderTarget((D3DSurface *)&surface, NULL);
	D3DVIEWPORT8 v = { 0, 0, 64, 64, 0.0f, 1.0f };
	D3DDevice_SetViewport(&v);
	D3DDevice_Clear(0, NULL, 0xf0, 0xff102030, 1.0f, 0);
	D3DDevice_SetRenderTarget(back, depth);
}

static void off_part(int exit_at_once)
{
	load_level(0);
	some_frames(0, 0, 1, 0, 1);
	test_fail("vkCreateImage", 100000, -2);
	new_target();
	long const at_once = test_ask("asked");
	printf("note the backend is %s, a level's shapes not all made: %ld asked for so far\n", port_vulkan_on() ? "on" : "off", at_once);
	if (exit_at_once)
	{
		usleep(30000);
		printf("done 0\n");
		fflush(NULL);
		return;
	}
	usleep(3000000);
	long const later = test_ask("asked");
	some_frames(0, 0, 1, 0, 4);
	printf("note %ld more asked for in the three seconds after it; %ld pieces of the device's memory still held\n", later - at_once,
		test_ask("live"));
	TEST_CHECK("off", "the backend is off", !port_vulkan_on());
	TEST_CHECK("off", "its threads make no more pipelines (but the one each has in hand)", later - at_once <= 8);
	TEST_CHECK("off", "and what it had of the device's memory is given back", test_ask("live") == 0);
}

/* WHAT fails once for want of memory, in one frame of many */
static void once_part(char const *part, char const *call, int target)
{
	enum { FRAMES = 40, FAILS = 10 };
	DWORD want = 0;
	int wrong = 0, by_backend = 0;
	unsigned long losses[3];
	level_there(0);
	for (int n = 0; n < FRAMES; n++)
	{
		if (n == FAILS)
		{
			test_fail(call, target ? 100000 : 1, -2);
			if (target)
			{
				new_target();
				test_fail(call, 0, -2);
			}
		}
		DWORD const hash = frame(0, 0);
		if (n == 0)
			want = hash;
		/* (the frame it fails in may be whole or not; no later one) */
		if (n != FAILS)
			wrong += hash != want;
		if (n > FAILS)
			by_backend += port_vulkan_on() != 0;
		if (n == FAILS || n == FAILS + 2)
			test_later(5);
	}
	port_vulkan_loss_counts(losses);
	printf("note %s refused once in frame %d of %d: %d frames after it drawn by the backend, %d pictures wrong; opened again %lu "
		"times\n", call, FAILS, FRAMES, by_backend, wrong, losses[1]);
	TEST_CHECK(part, "every later picture is right", wrong == 0);
	TEST_CHECK(part, "the backend draws again after one refusal for want of memory", port_vulkan_on() != 0);
}

static void again_part(void)
{
	unsigned long before[5], after[5];
	level_there(0);
	some_frames(0, 0, 4, 0, 4);
	port_vulkan_pipeline_counts(before);
	test_fail("vkCreateGraphicsPipelines", 1, -2);
	some_frames(0, 0, 5, 0, 4);
	test_later(60);
	some_frames(0, 0, 5, 0, 40);
	port_vulkan_pipeline_counts(after);
	printf("note pipelines there: %lu before, %lu a minute after one more was refused once\n", before[3], after[3]);
	TEST_CHECK("again", "a pipeline refused once for want of memory is there a minute later", after[3] == before[3] + 1);
}

int main(int count, char **words)
{
	char const *part = count > 1 ? words[1] : "";
	if (!start())
		return 1;
	printf("backend %s\n", port_backend_name());
	base = (DWORD)port_video_alloc(ROOM + 32, 4096);
	if (!strcmp(part, "ahead"))
		ahead_part();
	else if (!strcmp(part, "twice"))
		twice_part();
	else if (!strcmp(part, "small"))
		small_part();
	else if (!strcmp(part, "off"))
		off_part(0);
	else if (!strcmp(part, "exit"))
	{
		off_part(1);
		return 0;
	}
	else if (!strcmp(part, "second"))
		TEST_CHECK("second", "the next card is taken where the first cannot be opened", port_backend_name()[0] == 'v');
	else if (!strcmp(part, "submit"))
		once_part("submit", "vkQueueSubmit", 0);
	else if (!strcmp(part, "image"))
		once_part("image", "vkAllocateMemory", 1);
	else if (!strcmp(part, "again"))
		again_part();
	else
		TEST_CHECK("room", "the program's word names a part", 0);
	level_there(0);
	printf("done %d\n", test_failures);
	return test_failures != 0;
}
