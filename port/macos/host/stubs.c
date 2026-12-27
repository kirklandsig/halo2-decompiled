/* port/macos/host/stubs.c supplies the calls the Mac build needs from the runtime files it leaves out
   (player.c, memory.c, sse_fixup.c). Messages for the player go to the terminal or the application's log.
   This file also supplies the network clock, the write call for msvc_runtime.c and error returns for the
   game's missing compression calls. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ---- words to the player, and the log (player.c) ---- */

void port_host_player_say(const char *prefix, const char *text) { fprintf(stderr, "%s%s\n", prefix, text); }
void port_host_player_note(const char *prefix, const char *text) { port_host_player_say(prefix, text); }
void port_player_say_end(const char *prefix, const char *text) { port_host_player_say(prefix, text); }
void port_player_settings(void) {}
void port_player_keep(void) {}
const char *port_settings_place(void) { return 0; }
/* whether the log is the port's own file, which log_limit.c may then cut: here it is the shell's, and stays whole */
int port_log_own(void) { return 0; }

/* Report why the window failed to open. If HALO2_PORT_WINDOW_NEEDED=1, as in the application bundle,
   flush the output and exit with status 4 so the game does not run out of sight. */
void port_host_player_no_window(const char *why)
{
    const char *needed = getenv("HALO2_PORT_WINDOW_NEEDED");
    fprintf(stderr, "no window: %s\n", why);
    if (needed && !strcmp(needed, "1")) {
        fflush(NULL);
        _exit(4);
    }
}

/* ---- the end, and faults (sse_fixup.c) ---- */

void port_files_finish(void); /* port/runtime/files.c: waits until a save being written is whole, three seconds at most */

/* Waits for pending saves and ends the program when the player closes the window. */
void port_host_interrupt(void)
{
    port_files_finish(); /* _exit runs no exit-time function */
    fflush(NULL);
    _exit(0);
}

/* a thread's own stack for the report of a fault: 0, it has none */
int port_host_fault_stack(void) { return 0; }

/* ---- memory (memory.c) ---- */

/* Reports success without mapping anything. window.c sets up the drawing code's second view of the console's
   memory at startup and leaves it mapped. */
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

/* the image's page allocator needs one lock */
static pthread_mutex_t pages = PTHREAD_MUTEX_INITIALIZER;
void port_pages_lock(void) { pthread_mutex_lock(&pages); }
void port_pages_unlock(void) { pthread_mutex_unlock(&pages); }

/* ---- the rest ---- */

/* online_host.h's clock */
unsigned port_net_milliseconds(void) { return (unsigned)(clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000); }

/* Supply the _write call that msvc_runtime.c uses by calling the Mac's write. */
long port_mac_write(int file, const void *bytes, unsigned long size) __asm__("__write");
long port_mac_write(int file, const void *bytes, unsigned long size) { return write(file, bytes, size); }

/* The game's block writer (src/zlib_deflate_block.cpp) asks for these two missing calls. Both return an error.
   The port's own block writer (port/library/encode.c) takes its place. */
enum { DEFLATE_STREAM_ERROR = -2 }; /* _zlib_stream_error in include/zlib_inflate_streams.h */
long port_no_deflate_initialize(void) __asm__("?zlib_deflate_stream_initialize@@YAJPAUs_deflate_stream@@JJJJJPBDJ@Z");
long port_no_deflate_initialize(void) { return DEFLATE_STREAM_ERROR; }
long port_no_deflate_compress(void) __asm__("?zlib_deflate_stream_compress@@YAJPAUs_deflate_stream@@J@Z");
long port_no_deflate_compress(void) { return DEFLATE_STREAM_ERROR; }
