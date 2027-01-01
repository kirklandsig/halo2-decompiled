/* port/runtime/host_paths.h: console paths as the host has them, and the
   time since a save was written, as plain C calls for the port's host code.
   The game opens some files through the C library (fopen of "d:\launch.txt"
   in game_loop.cpp, the streams of physlib_stdio_reader.cpp and
   physlib_stdio_writer.cpp). The compiler layer's fopen maps the name with
   port_host_path first, so those files are where CreateFileA finds them.

   C calling convention on both sides, since a game object has another one by
   default, and no platform type, so host code and a game object can include
   it alike. The other host_*.h headers have PORT_HOST_CALL from here. */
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
   host_path, which has size bytes. By default each drive has a folder
   under the root. HALO2_PORT_DRIVE_X can name another folder for drive X.
   A recognized map pack can supply its own path instead.
   A ".." component cannot go above the starting folder. The runtime
   changes backslashes to slashes and looks for a name in another case
   when the exact name is missing. See "Console paths" in docs/files.md.
   The runtime tries to create the drive's folder and any missing parents.
   It skips this during the data check, for the player's copy named by
   HALO2_PORT_DRIVE_D, and for the last folder found for that drive.
   The last rule keeps it from recreating the folder after the disk is
   removed. A successful path lookup does not guarantee that the folder
   exists. A missing file stays missing.

   Return 0 on success or -1 with errno and the console's last error set.
   EINVAL means either pointer is NULL or size is zero. ENOENT means the
   path is empty. ENAMETOOLONG means a component exceeds 255 bytes or the
   host path does not fit. If the host cannot list a folder to look for
   another spelling of the name, the runtime ignores ENOENT and ENOTDIR.
   Other listing errors apply.
   Any thread may call this function. */
int PORT_HOST_CALL port_host_path(const char *console_path, char *host_path, size_t size);

/* Returns the milliseconds since the last file or folder operation
   counted as a save. The result is 0 during one and -1 before the first.
   Write-only opens outside z:, n: and the disc image count through close.
   A failed open counts too if the runtime allocated a handle.
   Attempts to create a save folder count even on failure. Deletion counts
   once the runtime has a name and finds the save root.
   The count stops at 0x7fffffff milliseconds (files.c).
   A save is several files, one soon after the other, so the phone app
   waits for a quarter second of quiet before it pauses the game.
   The wait ends early if the deadline shared with drawing passes or
   the host requests a stop (port/compat/not_x86/app_clock.h). The game's map copies, its lists on
   z: and n: and the settings beside them are no saves. Any thread may call
   it, but not a signal handler. */
int PORT_HOST_CALL port_host_saves_rest(void);

#ifdef __cplusplus
}
#endif

#endif
