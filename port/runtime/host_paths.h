/* port/runtime/host_paths.h: the runtime's console-path mapping as a plain
   C call, for the port's host code outside the runtime. The game also
   opens files through the C library (fopen in game_loop.cpp reads
   "d:\launch.txt", the stream reader in havok_stdio_reader.cpp opens with "rb",
   havok_stdio_writer.cpp writes with "wb"). The compiler layer's fopen maps the
   name with this call first, so those files land where CreateFileA puts
   the same console path.

   It is C with the C calling convention on both sides: host code (the
   compiler layer, the runtime) and a game object (Microsoft ABI, whose
   default convention is fast call) both call it as port_host_path. No
   platform type appears, so host code can include it without the platform
   headers. */
#ifndef PORT_HOST_PATHS_H
#define PORT_HOST_PATHS_H

#include <stddef.h>

#if defined(__GNUC__) || defined(__clang__)
#define PORT_HOST_CALL __attribute__((cdecl))
#else
#define PORT_HOST_CALL __cdecl
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Writes the host path for a console path ("d:\launch.txt",
   "z:\preferences.dat", or a name without a drive, which is on d:) into
   host_path, which has size bytes. The mapping is the runtime's (the
   README's table): a drive's folder under the root, backslashes to
   slashes, each component matched without regard to case when the exact
   name is missing, never above the drive's folder. The drive's folder is
   made if it is missing; nothing else is created, so a missing file stays
   missing. 0 on success; -1 when the path is NULL (errno EINVAL) or the
   host path does not fit (errno ENAMETOOLONG), with the console's last
   error set as well. Safe to call from any thread. */
int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size);

/* The milliseconds since the last file or folder of a save was done; 0
   while one is being written or made, and -1 where this program has made
   none. A save is several files, one soon after the other, so one second
   without any means that it is whole. The game's map copies, its lists on
   z: and n: and the settings beside them are no saves. Any thread may call
   it, but not a signal handler. */
int PORT_HOST_CALL port_host_saves_rest(void);

#ifdef __cplusplus
}
#endif

#endif
