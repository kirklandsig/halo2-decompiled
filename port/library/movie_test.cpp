/* Tests the game's movie setup and cleanup when a film fails to open.
   Checks that playback calls accept a null handle.
   movie_film_test.c covers playback with an open film. */
#include "base_definitions.h"
#include "globals.h"
#include "checks.h"
#include "../runtime/host_waits.h"
#include "../sound/output.h"

typedef void *(__stdcall *movie_allocate)(unsigned long);
typedef void (__stdcall *movie_release)(void *);
int __stdcall BinkSetMemory(movie_allocate, movie_release);
void __stdcall bink_register_sound_opener(void *, void *);
void *__stdcall bink_on_direct_sound_open(void *);
void *__stdcall bink_open_movie(const char *, unsigned long);
int __stdcall bink_is_frame_pending(void *);
int __stdcall bink_decode_current_frame(void *);
void __stdcall bink_advance_movie_frame(void *);
void __stdcall bink_close_decoder(void *);
int __stdcall bink_track_set_mix_bins(void *, unsigned long, unsigned long *, unsigned long);
int __stdcall bink_track_set_bin_volumes(void *, unsigned long, unsigned long *, long *, unsigned long);
int __stdcall bink_copy_decoded_frame(void *, void *, long, long, long, long, unsigned long);
void bink_playback_register_memory_callbacks();
bool bink_playback_has_open_movie();
void bink_close_movie();
void __stdcall movie_stop_before_load(dword);

s_bink_globals g_movie_player_state;
extern byte g_main_time_vblank_sync_overridden;
static long freed; /* the block the game gave back last */
void texture_cache_take_back_block(long block)
{
	freed = block;
}
static int callbacks;
static void *__stdcall get_memory(unsigned long)
{
	++callbacks;
	return 0;
}
static void __stdcall put_memory(void *)
{
	++callbacks;
}

#ifndef MOVIE_TEST_WITH_RUNTIME // the ARM test links the port's runtime, which has the real one
// The runtime's answer after a file could not be read: no disk is away.
extern "C" enum port_disk_answer __cdecl port_host_disc_wait(struct port_disk_wait *, int)
{
	return PORT_DISK_FAILS;
}
extern "C" void __cdecl port_host_disc_wait_left(struct port_disk_wait *)
{
}

// Stands in for the runtime's port_host_path. Copies the name unchanged, and no file has that name.
// Returns 0, or -1 if the name does not fit.
extern "C" int __cdecl port_host_path(const char *console_path, char *host_path, size_t size)
{
	size_t length = 0;
	while (console_path[length])
		length++;
	if (length >= size)
		return -1;
	do
		host_path[length] = console_path[length];
	while (length--);
	return 0;
}
#endif

// The flags the game passes in movie_player.cpp.
static const unsigned long open_during_map_copy = 0x08002000;
static const unsigned long copy_32bit_high_bit = 0x80000000ul | 3;

int main()
{
	/* Try the same missing film first with the default flags and then with the map-copy flags.
	   The third open gives no name. */
	bink_playback_register_memory_callbacks();
	CHECK("initialized without a movie", g_movie_player_state.initialized && !bink_playback_has_open_movie());
	CHECK("callbacks taken", BinkSetMemory(get_memory, put_memory) == 0);
	long device = 23;
	bink_register_sound_opener((void *)bink_on_direct_sound_open, &device);
	CHECK("no sound handle", !bink_on_direct_sound_open(&device) && device == 23);
	g_movie_player_state.movie = bink_open_movie("test.movie", 0);
	CHECK("ordinary open fails", !g_movie_player_state.movie && !bink_playback_has_open_movie());
	CHECK("large open fails", !bink_open_movie("test.movie", open_during_map_copy));
	CHECK("no name fails", !bink_open_movie(0, 0));

	/* the calls on no film */
	CHECK("wait ends immediately", bink_is_frame_pending(0) == 0);
	CHECK("no frame is skipped", bink_decode_current_frame(0) == 0);
	bink_advance_movie_frame(0);
	byte pixels[] = { 15, 31, 47 };
	CHECK("no frame copy", bink_copy_decoded_frame(0, pixels + 1, 1, 1, 0, 0, copy_32bit_high_bit) == 0);
	CHECK("destination intact", pixels[0] == 15 && pixels[1] == 31 && pixels[2] == 47);
	unsigned long bins[] = { speaker_front_left, speaker_front_right, speaker_rear_left, speaker_rear_right };
	long volumes[] = { 12, 13, 14, 15 };
	for (unsigned n = 2; n <= 4; n += 2) {
		CHECK("select bins", bink_track_set_mix_bins(0, 0, bins, n) == 0);
		CHECK("set levels", bink_track_set_bin_volumes(0, 0, bins, volumes, n) == 0);
	}
	CHECK("routing arrays intact", bins[0] == speaker_front_left && bins[1] == speaker_front_right &&
		bins[2] == speaker_rear_left && bins[3] == speaker_rear_right &&
		volumes[0] == 12 && volumes[1] == 13 && volumes[2] == 14 && volumes[3] == 15);
	bink_close_decoder(0);

	/* the game's clean-up after a film that did not open */
	g_movie_player_state.permanent_memory = pixels;
	g_movie_player_state.has_vblank_override = true;
	g_main_time_vblank_sync_overridden = 1;
	bink_close_movie();
	CHECK("game releases its reservation", freed == (long)pixels && !g_movie_player_state.permanent_memory);
	CHECK("game clears playback flags",
		!g_movie_player_state.has_vblank_override && !g_main_time_vblank_sync_overridden);

	/* The game's clean-up before a load. Give its callback a non-null handle that the player has never opened. */
	g_movie_player_state.movie = pixels;
	movie_stop_before_load(0);
	CHECK("lifecycle close clears handle", !g_movie_player_state.movie);
	CHECK("no callbacks invoked", callbacks == 0);
	CHECK("clear callbacks", BinkSetMemory(0, 0) == 0);
	return finish();
}
