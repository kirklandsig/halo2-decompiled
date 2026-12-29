/* The game's copies of the player's maps (map_copies.c), for the files that
   open, fill and count them. Include after the host's declarations and
   runtime.h. */
#ifndef PORT_RUNTIME_MAP_COPIES_H
#define PORT_RUNTIME_MAP_COPIES_H

struct port_file; /* save_files.h */

/* the copies, and the length the game gives each file
   (g_cache_file_limits_table and cache_file_path_from_slot,
   src/maps/cache_file_slots.cpp) */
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

/* ---- its length ---- */

/* Restore the length the game sees when it reopens a short copy.
   Leave the actual length visible if the first three header words cannot
   be read or if the header shows that the map itself is incomplete. */
void port_copy_promise(struct port_file *file);
/* Returns 1 if the runtime records the requested length without extending
   the file. Returns 0 if the caller must resize it. SetEndOfFile calls this. */
int port_copy_length_promised(struct port_file *file, off_t length);
/* At the physical end of the file, supply zeros up to the promised length.
   Advance the file position and return the number of bytes supplied. */
DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size);

/* ---- its way to the disk ----

   While the game writes an unbuffered file, a thread of the runtime flushes it in batches, beside the game. "Behind" in
   these names are the bytes written since the last flush began. The disk may not have them yet. */

/* Returns the descriptor by which an unbuffered file that is open for writing is flushed beside the game. On Windows it is
   a second one, or -1 if there is none to be had, and the caller closes it with the file. Elsewhere it is DESCRIPTOR
   itself, which is closed once. */
int port_behind_open(const char *host_path, int descriptor);
/* puts a new opening of the file in the place of the one it has, whose disk was away (lost_files.c) */
void port_behind_move(struct port_file *file, int descriptor);
/* Count SIZE more bytes written to an unbuffered file and request a flush
   when enough bytes accumulate. The caller holds the file by HANDLE.
   This call may wait for a flush or flush the file itself. */
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size);
/* Flushes an unbuffered file when the game asks for it, and waits for any background flush of the file too.
   Returns 0 or the errno of its own flush. Either flush can make the next write fail. */
int port_behind_flush(struct port_file *file);
/* After a failed write, discard pending flush errors for this copy.
   A flush still running must not fail the next copy in the same file. */
void port_behind_abandon(struct port_file *file);
/* the errno of a flush that failed since the last write, once; 0 for none */
int port_behind_owed(struct port_file *file);

#endif
