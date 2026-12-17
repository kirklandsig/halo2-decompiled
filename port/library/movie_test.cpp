/* Exercise movie registration and cleanup across the game calling conventions. */
#include "unknown_11c920.h"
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
void function_155ea0();
bool function_155f60();
void function_156560();
void __stdcall function_155f10(dword);
void *__stdcall function_156710(unsigned long);
void __stdcall function_156810(void *);

// These two local symbols of the host object are made visible in the test link.
extern "C" movie_allocate volatile allocation_hook;
extern "C" movie_release volatile release_hook;
s_bink_globals g_4e9188;
extern byte g_4e6388;
static long freed;
void function_12d520(long block) { freed = block; }
static int callbacks;
static void *__stdcall get_memory(unsigned long) { ++callbacks; return 0; }
static void __stdcall put_memory(void *) { ++callbacks; }

int main()
{
    function_155ea0();
    CHECK("initialized without a movie", g_4e9188.initialized && !function_155f60());
    CHECK("lifecycle installed both callbacks", allocation_hook == function_156710 && release_hook == function_156810);
    CHECK("replace callbacks", BinkSetMemory(get_memory, put_memory) == 0);
    CHECK("both replacements stored", allocation_hook == get_memory && release_hook == put_memory);
    long device = 23;
    function_3e0450((void *)function_3e3c90, &device);
    CHECK("no sound handle", !function_3e3c90(&device) && device == 23);
    g_4e9188.movie = function_3e0af0("test.movie", 0);
    CHECK("ordinary open fails", !g_4e9188.movie && !function_155f60());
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
    g_4e9188.permanent_memory = pixels;
    g_4e9188.flag1 = true;
    g_4e6388 = 1;
    function_156560();
    CHECK("game releases its reservation", freed == (long)pixels && !g_4e9188.permanent_memory);
    CHECK("game clears playback flags", !g_4e9188.flag1 && !g_4e6388);
    g_4e9188.movie = pixels;
    function_155f10(0);
    CHECK("lifecycle close clears handle", !g_4e9188.movie);
    CHECK("no callbacks invoked", callbacks == 0);
    CHECK("clear callbacks", BinkSetMemory(0, 0) == 0 && !allocation_hook && !release_hook);
    return finish();
}
