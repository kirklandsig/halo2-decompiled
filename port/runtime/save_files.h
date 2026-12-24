/* The open file and the save operations that use it. Include after the
   host file and thread declarations and runtime.h. */
#ifndef PORT_RUNTIME_SAVE_FILES_H
#define PORT_RUNTIME_SAVE_FILES_H

#define PORT_PATH_SIZE 1024
#define PORT_SAVE_PATH_SIZE (PORT_PATH_SIZE + 32)

struct port_file
{
	int write_counted; /* shutdown waits for this handle to close */
	int descriptor; /* -1 until CreateFileA has the host's file */
	char drive; /* the console drive it is on, a small letter */
	char *delete_path; /* FILE_FLAG_DELETE_ON_CLOSE: removed at close */
	int is_save_write; /* flush this file before closing it */
	int failed;      /* a write did not work */
	int unbuffered;  /* FILE_FLAG_NO_BUFFERING: never far ahead of the disk (port_WriteFile) */
	DWORD behind;    /* of such a file: the bytes written since its last flush, */
	DWORD behind_most; /* how many there may be, */
	int behind_rest; /* for how many flushes that is not tried with more, */
	int64_t behind_took; /* and the milliseconds a flush of half as many took */
	int owed;        /* and the errno of a flush that failed, for the next write to give */
	char *side_target; /* set only while a side file claims this name */
	char *save_target; /* final path, also for a save written in place */
	enum { PORT_WAS_WHOLE, PORT_WAS_NOTHING, PORT_WAS_ABSENT } before; /* what was there before one written in place */
	int may_have_room; /* the room kept for a full disk is for this file */
	char *gathered;  /* what one written in place is to hold, until its close; NULL without */
	off_t gathered_size; /* stays positive until close if the lock was made */
	pthread_mutex_t gathered_lock;
	struct port_file *next_save; /* the open files with a side file */
};

static inline void port_writing_pause(int milliseconds)
{
	struct timespec time = {milliseconds / 1000, milliseconds % 1000 * 1000000L};
	nanosleep(&time, NULL);
}

/* a file on the disk. Not every file system has the call (EINVAL), and
   EBADF is all the Windows C library says of a failure it has no word for
   (console.c) */
static inline int port_file_flush(int descriptor)
{
	return fsync(descriptor) != 0 && errno != EINVAL && errno != EBADF ? errno : 0;
}

int port_file_of_save(const char *host_path);
int port_save_open(struct port_file *file, const char *host_path, int open_flags, int write_only, char *newest);
void port_save_gather(struct port_file *file, const char *host_path);
int port_save_gathered_write(struct port_file *file, const void *buffer, DWORD size);
int port_save_gathered_out(struct port_file *file);
int port_save_release_room(struct port_file *file);
int port_side_finish(struct port_file *file, int error);
void port_side_forget(struct port_file *file);
void port_save_file_end(struct port_file *file, int error);
void port_save_remove_whole(const char *host_path);

#endif
