/* Exercise movie registration and cleanup across the game calling conventions. */
#include "base_definitions.h"
#include "globals.h"
#include "checks.h"

typedef void *(__stdcall *movie_allocate)(unsigned long);
typedef void (__stdcall *movie_release)(void *);
int __stdcall BinkSetMemory(movie_allocate, movie_release);
void __stdcall function_3e0450(void *, void *);
void *__stdcall function_3e3c90(void *);
void *__stdcall function_3e0af0(const char *, unsigned long);
int __stdcall function_3e2330(void *);
int __stdcall function_3e2870(void *);
void __stdcall function_3e2e50(void *);
void __stdcall function_3e2ff0(void *);
int __stdcall function_3e2630(void *, unsigned long, unsigned long *, unsigned long);
int __stdcall function_3e2680(void *, unsigned long, unsigned long *, long *, unsigned long);
int __stdcall function_3e2830(void *, void *, long, long, long, long, unsigned long);
void bink_playback_register_memory_callbacks();
bool bink_playback_has_open_movie();
void bink_close_movie();
void __stdcall movie_stop_before_load(dword);

s_bink_globals g_movie_player_state;
extern byte g_main_time_vblank_sync_overridden;
static long freed;
void texture_cache_take_back_block(long block) { freed = block; }
static int callbacks;
static void *__stdcall get_memory(unsigned long) { ++callbacks; return 0; }
static void __stdcall put_memory(void *) { ++callbacks; }

int main()
{
    bink_playback_register_memory_callbacks();
    CHECK("initialized without a movie", g_movie_player_state.initialized && !bink_playback_has_open_movie());
    CHECK("callbacks taken", BinkSetMemory(get_memory, put_memory) == 0);
    long device = 23;
    function_3e0450((void *)function_3e3c90, &device);
    CHECK("no sound handle", !function_3e3c90(&device) && device == 23);
    g_movie_player_state.movie = function_3e0af0("test.movie", 0);
    CHECK("ordinary open fails", !g_movie_player_state.movie && !bink_playback_has_open_movie());
    CHECK("large open fails", !function_3e0af0("test.movie", 0x8002000));
    CHECK("empty name fails", !function_3e0af0(0, 0));
    CHECK("wait ends immediately", function_3e2330(0) == 0);
    CHECK("frame has no output", function_3e2870(0) == 0);
    function_3e2e50(0);
    byte pixels[] = { 15, 31, 47 };
    CHECK("no frame copy", function_3e2830(0, pixels + 1, 1, 1, 0, 0, 0x80000003) == 0);
    CHECK("destination intact", pixels[0] == 15 && pixels[1] == 31 && pixels[2] == 47);
    unsigned long bins[] = { 0, 1, 4, 5 };
    long volumes[] = { 12, 13, 14, 15 };
    for (unsigned n = 2; n <= 4; n += 2) {
        CHECK("select bins", function_3e2630(0, 0, bins, n) == 0);
        CHECK("set levels", function_3e2680(0, 0, bins, volumes, n) == 0);
    }
    CHECK("routing arrays intact", bins[0] == 0 && bins[3] == 5 && volumes[0] == 12 && volumes[3] == 15);
    function_3e2ff0(0);
    g_movie_player_state.permanent_memory = pixels;
    g_movie_player_state.has_vblank_override = true;
    g_main_time_vblank_sync_overridden = 1;
    bink_close_movie();
    CHECK("game releases its reservation", freed == (long)pixels && !g_movie_player_state.permanent_memory);
    CHECK("game clears playback flags", !g_movie_player_state.has_vblank_override && !g_main_time_vblank_sync_overridden);
    g_movie_player_state.movie = pixels;
    movie_stop_before_load(0);
    CHECK("lifecycle close clears handle", !g_movie_player_state.movie);
    CHECK("no callbacks invoked", callbacks == 0);
    CHECK("clear callbacks", BinkSetMemory(0, 0) == 0);
    return finish();
}
