/* The game's copies of the player's maps (map_copies.c), for the files that
   open, fill and count them. Include after the host's declarations and
   runtime.h. */
#ifndef PORT_RUNTIME_MAP_COPIES_H
#define PORT_RUNTIME_MAP_COPIES_H

struct port_file; /* save_files.h */

/* the copies, and the length the game gives each file
   (g_cache_file_limits_table and cache_file_path_from_slot,
   src/cache_file_slots.cpp) */
#define PORT_MAP_COPIES 6
struct port_map_copy
{
	char drive;
	const char *name;
	unsigned long length;
};
extern const struct port_map_copy port_map_copies[PORT_MAP_COPIES];

/* the length of a copy by its console path; 0 for any other file */
unsigned long port_copy_length(const char *path);

/* At startup, invalidate the menu copy unless requested otherwise, then
   check the remaining copies against their source maps. */
void port_copies_start(void);

#ifdef _WIN32
/* Retry an open that failed with EACCES. All copies share a ten-second
   deadline. Return the descriptor or -1. */
int port_copy_open_held(const char *host_path, int open_flags);
#endif

/* ---- its length ---- */

/* On reopening a short copy, restore the length the game sees. Leave the
   actual length visible if the header shows that the map itself is incomplete. */
void port_copy_promise(struct port_file *file);
/* Called by SetEndOfFile. Return 1 if the runtime records the requested
   length without extending the file, 0 if the caller must resize it. */
int port_copy_length_promised(struct port_file *file, off_t length);
/* At the physical end of the file, supply zeros up to the promised length.
   Advance the file position and return the number of bytes supplied. */
DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size);

/* ---- its way to the disk ---- */

/* SIZE more bytes were written to an unbuffered file, which its caller holds
   by HANDLE. May wait for a flush or flush the file itself. */
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size);
/* Wait for both the game's flush and any background flush of this file.
   Return the game's flush error or 0. Either flush can fail the next write. */
int port_behind_flush(struct port_file *file);
/* After a failed write, discard pending flush errors for this copy.
   A flush still running must not fail the next copy in the same file. */
void port_behind_abandon(struct port_file *file);
/* the errno of a flush that failed since the last write, once; 0 for none */
int port_behind_owed(struct port_file *file);

#endif
