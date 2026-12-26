/* port/runtime/save_files.h: the open file and the save operations that use
   it. Include after the host file and thread declarations and runtime.h. */
#ifndef PORT_RUNTIME_SAVE_FILES_H
#define PORT_RUNTIME_SAVE_FILES_H

#define PORT_PATH_SIZE 1024
#define PORT_SAVE_PATH_SIZE (PORT_PATH_SIZE + 32)

/* what a save's folder holds beside the game's files: its display name, and
   while a file is written its new form (this and a number behind the file's
   name), then the same one, whole (saves.c) */
#define PORT_SAVE_NAME_FILE "savename.port"
#define PORT_SAVE_SIDE ".port-new-"
#define PORT_SAVE_WHOLE ".port-whole"
/* the game's file for the campaign in a profile's folder */
#define PORT_SAVE_CAMPAIGN_FILE "auxilary.bin"

/* whether the 8 hex digits of a save's folder stand here */
static inline int port_save_folder_digits(const char *name)
{
	int i;
	for (i = 0; i < 8; i++)
		if (!((name[i] >= '0' && name[i] <= '9') || (name[i] >= 'A' && name[i] <= 'F')))
			return 0;
	return 1;
}

/* whether a folder has a name the runtime gives a save's */
static inline int port_save_folder_named(const char *name)
{
	return port_save_folder_digits(name) && !name[8];
}

struct port_file
{
	int write_counted; /* shutdown waits for this handle to close */
	int descriptor; /* -1 until CreateFileA has the host's file */
	char drive; /* the console drive it is on, a small letter */
	char *delete_path; /* FILE_FLAG_DELETE_ON_CLOSE: removed at close */
	int is_save_write; /* flush this file before closing it */
	int failed;      /* a write did not work */
	int unbuffered;  /* FILE_FLAG_NO_BUFFERING: never far ahead of the disk (map_copies.c) */
	int work;        /* what it holds, while the game waits for it (enum port_file_work) */
	off_t copy_length; /* a map's copy: the length the game gives its file; else 0 */
	off_t promised;  /* that length, where the file itself is shorter (port_length_costs) */
	int beside;      /* such a file's descriptor for the flushes beside the game, or -1 */
	DWORD behind;    /* under port_flusher_lock: its bytes written since its last flush began, */
	int owed;        /* the errno of a flush that failed, for the next write to give, */
	int no_wait;     /* and how many flushes skip the initial wait (PORT_FLUSH_NO_WAIT) */
	char *side_target; /* set only while a side file claims this name */
	char *save_target; /* final path, also for a save written in place */
	enum { PORT_WAS_WHOLE, PORT_WAS_WAITING, PORT_WAS_INCOMPLETE, PORT_WAS_ABSENT } before; /* what was there before one written in place */
	int may_have_room; /* the room kept for a full disk is for this file */
	char *gathered;  /* what one written in place is to hold, until written out; NULL without */
	off_t gathered_size; /* stays positive until close if the lock was made */
	pthread_mutex_t gathered_lock;
	struct port_file *next_save; /* the open files with a side file */
};

static inline void port_writing_pause(int milliseconds)
{
	struct timespec time = {milliseconds / 1000, milliseconds % 1000 * 1000000L};
	nanosleep(&time, NULL);
}

/* Flushes a file to disk and returns zero or the error number.
   It ignores EINVAL because some file systems lack the call, and EBADF
   because the Windows C library uses it for failures it has no word for. */
static inline int port_file_flush(int descriptor)
{
	return fsync(descriptor) != 0 && errno != EINVAL && errno != EBADF ? errno : 0;
}

/* open, for a file of z: or n: that is to be written. It may have a mark
   against writing, as from a backup. The game wrote it itself, and if it may
   not go on it forgets its settings at each start and copies every map again,
   so the mark is taken off (files.c) */
int port_open_own(const char *host_path, int open_flags);

/* ---- what files.c asks saves.c ---- */

int port_file_of_save(const char *host_path);
int port_save_open(struct port_file *file, const char *host_path, int open_flags, int write_only, char *newest);
void port_save_gather(struct port_file *file, const char *host_path);
int port_save_gathered_write(struct port_file *file, const void *buffer, DWORD size);
int port_save_gathered_out(struct port_file *file);
int port_save_release_room(struct port_file *file);
int port_side_finish(struct port_file *file, int error);
void port_side_forget(struct port_file *file);
void port_save_file_end(struct port_file *file, int error);
void port_save_remove_waiting(const char *host_path);

/* ---- what the files about the saves ask each other ---- */

/* a save's folder on the host: the whole files a program that ended has left
   beside the save's own put in their places (saves.c) */
void port_save_settle(const char *folder);
/* room for one more campaign on the disk of the saves, kept for the day the
   disk is full (saves.c) */
void port_save_room_keep(const char *host_root);
/* whether a file of a save ends in the signature of the rest of it,
   with either value of the non-roamable flag (save_signatures.c) */
int port_save_file_whole(const char *host_path);
/* a file of a save is on the disk: the old save goes once the main file
   is whole. Takes port_save_lock itself (save_renames.c) */
void port_save_file_done(const char *host_path);

#endif
