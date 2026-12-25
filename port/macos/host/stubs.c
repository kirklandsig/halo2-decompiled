/* port/macos/host/stubs.c: what the port's C files ask of files that do not build for the Mac yet (player.c's messages
   to a player, the fault reports' stacks). Messages go to the terminal. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int port_host_fault_stack(void) { return 0; }
void port_host_player_say(const char *prefix, const char *text) { fprintf(stderr, "%s%s\n", prefix, text); }
void port_host_player_note(const char *prefix, const char *text) { fprintf(stderr, "%s%s\n", prefix, text); }
void port_player_say_end(const char *prefix, const char *text) { fprintf(stderr, "%s%s\n", prefix, text); }
void port_player_settings(void) {}
void port_player_keep(void) {}
const char *port_settings_place(void) { return 0; }
/* msvc_runtime.c writes through glibc's other name */
long port_mac_write(int file, const void *bytes, unsigned long size) __asm__("__write");
long port_mac_write(int file, const void *bytes, unsigned long size) { return write(file, bytes, size); }

/* port/runtime/memory.c's part for the drawing code. The second view is there from the start (window.c), and nothing
   watches writes to memory yet. */
int port_host_map_twin(void *first, void *second, unsigned long length)
{
    (void)first, (void)second, (void)length;
    return 0;
}
int port_host_unmap_twin(void *first, void *second, unsigned long length)
{
    (void)first, (void)second, (void)length;
    return 0;
}
/* the window's close button (and whatever else ends the game from outside) */
void port_host_interrupt(void)
{
    fflush(NULL);
    _exit(0);
}
/* HALO2_PORT_WINDOW_NEEDED=1 (the application bundle): a game that nobody can see ends here, with status 4 */
void port_host_player_no_window(const char *why)
{
    const char *needed = getenv("HALO2_PORT_WINDOW_NEEDED");
    fprintf(stderr, "no window: %s\n", why);
    if (needed && !strcmp(needed, "1")) {
        fflush(NULL);
        _exit(4);
    }
}
/* the image's page allocator needs one lock */
static pthread_mutex_t pages = PTHREAD_MUTEX_INITIALIZER;
void port_pages_lock(void) { pthread_mutex_lock(&pages); }
void port_pages_unlock(void) { pthread_mutex_unlock(&pages); }
unsigned port_net_milliseconds(void) { return (unsigned)(clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000); }

/* The game's compressor is not written yet (src/stubs/compression.cpp): the same answer as there, an error, which its
   callers take (a co-op player joining, an upload). Without these a call stops the run. */
long port_no_deflate_initialize(void) __asm__("?zlib_deflate_stream_initialize@@YAJPAUs_deflate_stream@@JJJJJPBDJ@Z");
long port_no_deflate_initialize(void) { return -2; }
long port_no_deflate_compress(void) __asm__("?zlib_deflate_stream_compress@@YAJPAUs_deflate_stream@@J@Z");
long port_no_deflate_compress(void) { return -2; }

/* player.c (not built here) says whether the log is the port's own file, which log_limit.c may then cut: on the Mac
   it is the shell's redirection, left whole */
int port_log_own(void) { return 0; }
