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

/* the copies as the game starts: those it is not to find have their headers
   taken away */
void port_copies_start(void);

#ifdef _WIN32
/* a copy that another program holds, opened as soon as that lets it go: its
   descriptor, or -1 */
int port_copy_open_held(const char *host_path, int open_flags);
#endif

/* ---- its length ---- */

/* a copy was opened that an earlier start left shorter than the game's
   length: it has that length again, to the game */
void port_copy_promise(struct port_file *file);
/* the game sets the file's length: 1 where that is a copy's whole one and is
   only promised, as its disk would spend the room at once */
int port_copy_length_promised(struct port_file *file, off_t length);
/* zeros for a read that goes on behind the file's end: how many */
DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size);

/* ---- its way to the disk ---- */

/* SIZE more bytes were written to an unbuffered file, which its caller holds
   by HANDLE */
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size);
/* the game's own flush of such a file: 0, or errno's number, which the next
   write gives too */
int port_behind_flush(struct port_file *file);
/* a write failed, so the game gives this copy up. Its flush may still run when
   the next copy begins in the same file, and is no failure of that one */
void port_behind_abandon(struct port_file *file);
/* the errno of a flush that failed since the last write, once; 0 for none */
int port_behind_owed(struct port_file *file);

#endif
