/* port/graphics/graphics_frame_file.c: save presented frames as BMP files
   with notes beside them.
   Start at port_frame_due to see when the backend needs to copy a frame.
   Then follow port_frame_file to see who collects the pixels and writes
   the files.

   A separate capture, port_window_frame_file, saves the picture handed
   to the window after gamma processing. HALO2_PORT_WINDOW_FRAME_FILE
   names that BMP. It saves only the frame selected by HALO2_PORT_FRAME_NUMBER.

   HALO2_PORT_FRAME_FILE names the picture. HALO2_PORT_FRAME_NUMBER selects
   a single frame, counting presents from 1. Otherwise save the first frame
   and then at most one a second. HALO2_PORT_FRAME_FILE_SECONDS sets the
   interval in seconds, or 0 for every frame the writer can take.

   The BMP has a 54-byte header followed by rows from the bottom up. Each
   pixel holds blue, green and red through the frame's gamma ramp, then
   its original fourth byte. The same name with ".txt" appended gives the
   backend, frame number, dimensions and device counts at that present.
   Each file is written under a temporary name and renamed when complete.

   The presenting thread writes the first or numbered frame so the file
   is ready when the present returns. For later frames it can prepare the
   picture and notes in memory and hand them to a single writer thread.
   While a copy is pending or the writer is busy, no new frame is taken.

   The software queue or Vulkan can copy the pixels for a later present
   to collect. The notes come from the original present. If neither can
   make the copy, the presenting thread waits and reads the pixels itself.

   HALO2_PORT_FRAME_FILE_THREAD=0 keeps all writes on the presenting thread.
   HALO2_PORT_FRAME_NOTES=1 uses the same selection rules but writes only
   the notes, with no picture copy or writer thread. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_present.h"
#include "graphics_frames.h"
#include "graphics_settings.h"
#include "graphics_vulkan.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

/* a frame on its way to the two files: the picture file's bytes, whole,
   and the notes' text */
struct port_frame_job
{
	unsigned char *picture;
	size_t picture_bytes, picture_room;
	struct port_notes notes;
};

static void port_put32(unsigned char *at, DWORD value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

enum { PORT_BMP_HEADER = 54, PORT_BMP_INFO_HEADER = 40 };

/* Build the BMP from top-down rows spaced pitch bytes apart, applying the frame's ramp.
   Return 0 if the picture buffer cannot grow. */
static int port_frame_picture(struct port_frame_job *job, unsigned char const *pixels, DWORD width, DWORD height,
	size_t pitch, unsigned long frame)
{
	D3DGAMMARAMP const *const ramp = port_gamma_of(frame);
	size_t const row_byte_count = (size_t)width * 4, bytes = row_byte_count * height;
	size_t row;
	unsigned char *header;
	if (!port_grow_pixels(&job->picture, &job->picture_room, PORT_BMP_HEADER + bytes))
		return 0;
	header = job->picture;
	memset(header, 0, PORT_BMP_HEADER);
	header[0] = 'B';
	header[1] = 'M';
	port_put32(header + 2, (DWORD)(PORT_BMP_HEADER + bytes));   /* the file's size */
	port_put32(header + 10, PORT_BMP_HEADER);                   /* where the pixels start */
	port_put32(header + 14, PORT_BMP_INFO_HEADER);              /* the size of the picture's own header */
	port_put32(header + 18, width);
	port_put32(header + 22, height);                            /* positive: the bottom row first */
	header[26] = 1;                        /* one plane */
	header[28] = 32;                       /* bits a pixel; no compression */
	port_put32(header + 34, (DWORD)bytes);
	for (row = 0; row < height; row++)
	{
		unsigned char *to = job->picture + PORT_BMP_HEADER + (height - 1 - row) * row_byte_count;
		unsigned char const *from = pixels + row * pitch;
		if (ramp)
			port_gamma_row(ramp, to, from, width);
		else
			memcpy(to, from, row_byte_count);
	}
	job->picture_bytes = PORT_BMP_HEADER + bytes;
	return 1;
}

/* Write the entire file in one call under a temporary name. Return 1
   only if the write, close and rename all succeed. After opening the
   temporary file, try to remove it on any failure and return 0. */
static int port_file_put(char const *path, void const *bytes, size_t count, char const *mode)
{
	char temporary[1040];
	FILE *file;
	int whole;
	if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int)sizeof(temporary))
		return 0;
	file = fopen(temporary, mode);
	if (!file)
		return 0;
	whole = fwrite(bytes, 1, count, file) == count;
	if (fclose(file) == 0 && whole)
		return port_file_replace(temporary, path);
	remove(temporary);
	return 0;
}

/* Writes the window's rows to a BMP file and returns 1 on success. The window's gamma processing
   comes first, so it passes frame 0 to port_frame_picture to leave their colors alone. */
static int port_frame_write(char const *path, unsigned char const *pixels, DWORD width, DWORD height, size_t pitch)
{
	struct port_frame_job job;
	int ok;
	memset(&job, 0, sizeof(job));
	ok = port_frame_picture(&job, pixels, width, height, pitch, 0) &&
		port_file_put(path, job.picture, job.picture_bytes, "wb");
	free(job.picture);
	return ok;
}

/* a job's notes beside its picture */
static int port_frame_notes_write(char const *path, struct port_frame_job const *job)
{
	static int said;
	char name[1024];
	if (job->notes.text && (size_t)snprintf(name, sizeof(name), "%s.txt", path) < sizeof(name) &&
		port_file_put(name, job->notes.text, job->notes.used, "w"))
		return 1;
	if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
		fprintf(stderr, "graphics: the frame notes could not be written\n");
	return 0;
}

/* ---- the frame file's writer ----

   One job at a time: the presenting thread fills port_frame_job only while
   the writer has none (port_frame_handed 0), hands it over, and does not
   touch it again until the writer has given it back. */
static pthread_mutex_t port_frame_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_frame_turn = PTHREAD_COND_INITIALIZER;   /* a job handed over, or one given back */
static struct port_frame_job port_frame_job;
static int port_frame_handed;           /* the job is the writer's: waiting for it, or being written */
static int port_frame_writer;           /* 0 not started, 1 running, -1 none: no thread could be made */

/* what HALO2_PORT_FRAME_FILE and its companions ask for, read once */
static int port_frame_asked = -1;
static char const *port_frame_path;
static unsigned long port_frame_number;  /* HALO2_PORT_FRAME_NUMBER: that frame alone */
static long long port_frame_interval;    /* nanoseconds between taking frames */
static int port_frame_threaded;          /* later frames by the writer */
static int port_frame_notes_only;        /* HALO2_PORT_FRAME_NOTES=1: the notes with no picture */
static int port_frame_any;               /* the first capture has been tried */
/* when the last frame was taken: the interval starts there, before the writer finishes */
static struct timespec port_frame_file_at;
/* Number of the Vulkan frame whose pixels are still due, or 0 for none.
   port_frame_job already holds its notes. */
static unsigned long port_frame_awaited;
#define PORT_FRAME_COPY_MAX_AGE 4   /* presents */

/* what port_host_fault_stack reports for the frame file's writer
   thread (1 an alternate signal stack or Windows startup code, 0 neither),
   -1 before it first runs; for the tests (port_frame_writer_fault_stack) */
static volatile int port_frame_writer_stack = -1;

int port_frame_writer_fault_stack(void)
{
	return port_frame_writer_stack;
}

static void *port_frame_writer_run(void *unused)
{
	(void)unused;
	/* this thread's stack for crash reports first (port/runtime/host_faults.h) */
	port_frame_writer_stack = port_host_fault_stack();
	pthread_mutex_lock(&port_frame_lock);
	for (;;)
	{
		int written;
		while (!port_frame_handed)
			pthread_cond_wait(&port_frame_turn, &port_frame_lock);
		pthread_mutex_unlock(&port_frame_lock);
		written = port_file_put(port_frame_path, port_frame_job.picture, port_frame_job.picture_bytes, "wb");
		if (written)
			port_frame_notes_write(port_frame_path, &port_frame_job);
		else
		{
			/* Report the writer's first failure independently of the
			   presenting thread's reports of the same error. */
			static int said;
			if (!said)
				fprintf(stderr, "graphics: the frame file could not be written\n");
			said = 1;
		}
		pthread_mutex_lock(&port_frame_lock);
		port_frame_handed = 0;
		pthread_cond_broadcast(&port_frame_turn);
	}
	return NULL;
}

/* Waits up to five seconds for the current job at shutdown or an app pause.
   The timeout uses the monotonic clock so changes to the calendar do not move it. */
static void port_frame_writer_finish(void)
{
	struct timespec until;
	clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += 5;
	pthread_mutex_lock(&port_frame_lock);
	while (port_frame_handed && pthread_cond_clockwait(&port_frame_turn, &port_frame_lock, CLOCK_MONOTONIC, &until) == 0)
	{
	}
	pthread_mutex_unlock(&port_frame_lock);
}

/* the writer, started when first needed; 0 when there is none */
static int port_frame_writer_ready(void)
{
	if (port_frame_writer == 0)
	{
		pthread_t thread;
		port_frame_writer = -1;
		if (pthread_create(&thread, NULL, port_frame_writer_run, NULL) == 0)
		{
			pthread_detach(thread);
			atexit(port_frame_writer_finish);
			port_frame_writer = 1;
		}
		else
			port_graphics_note("graphics: no thread for the frame file: the presenting thread writes it");
	}
	return port_frame_writer > 0;
}

static int port_frame_writer_idle(void)
{
	int idle;
	pthread_mutex_lock(&port_frame_lock);
	idle = !port_frame_handed;
	pthread_mutex_unlock(&port_frame_lock);
	return idle;
}

/* the job, filled, goes to the writer */
static void port_frame_hand(void)
{
	pthread_mutex_lock(&port_frame_lock);
	port_frame_handed = 1;
	pthread_cond_broadcast(&port_frame_turn);
	pthread_mutex_unlock(&port_frame_lock);
}

static int port_frame_file_asked(void)
{
	if (port_frame_asked < 0)
	{
		unsigned long const number = port_frame_requested_number();
		char const *seconds = getenv("HALO2_PORT_FRAME_FILE_SECONDS");
		char const *thread = getenv("HALO2_PORT_FRAME_FILE_THREAD");
		char const *notes = getenv("HALO2_PORT_FRAME_NOTES");
		port_frame_path = getenv("HALO2_PORT_FRAME_FILE");
		port_frame_number = number;
		port_frame_interval = 1000000000LL;
		if (seconds && *seconds)
		{
			double asked = strtod(seconds, NULL);
			if (asked >= 0.0 && asked <= 86400.0)
				port_frame_interval = (long long)(asked * 1e9);
		}
		port_frame_threaded = !(thread && thread[0] == '0' && !thread[1]);
		port_frame_notes_only = notes && notes[0] == '1' && !notes[1];
		port_frame_asked = port_frame_path && *port_frame_path;
	}
	return port_frame_asked;
}

/* The software queue copies the frame between its last draw and the next
   frame's first draw. The presenting thread can collect the pixels later
   by waiting for the copy's ticket alone (port_raster_copy_wait).
   If the queue refuses the copy, the presenting thread waits for all
   queued draws and reads the target directly. */
static struct
{
	unsigned char *pixels;    /* the copy: height rows of width * 4 bytes */
	size_t room;
	unsigned long ticket;
	DWORD width, height;
	int queued;               /* a copy is out: its notes are in port_frame_job */
	unsigned long frame;      /* the frame it is of */
} port_frame_queued;

enum { PORT_FRAME_QUEUE_OFF, PORT_FRAME_QUEUE_ON, PORT_FRAME_QUEUE_CHECK };

/* Choose how the software path copies a frame for the writer.
   With HALO2_PORT_FRAME_FILE_QUEUE unset or set to 1, try to queue
   the copy. With 0, the presenting thread waits for all queued draws
   and reads the target's memory directly.
   With check, if the copy is queued, the presenting thread then
   waits for all queued draws and compares the copy with the target's
   memory before the next draw changes it. The notes count comparisons
   and differences. */
static int port_frame_queue_mode(void)
{
	static int mode = -1;
	if (mode < 0)
		mode = port_graphics_check_mode(getenv("HALO2_PORT_FRAME_FILE_QUEUE"));
	return mode;
}

/* the check: every queued draw drawn (the copy with them), then the
   copy's rows against the target's */
static void port_frame_queued_compare(struct port_target const *target)
{
	size_t const row = (size_t)target->width * 4;
	DWORD y;
	int different = 0;
	port_raster_wait(PORT_STEP_CHECK);
	for (y = 0; y < target->height && !different; y++)
		different = memcmp(port_frame_queued.pixels + y * row, (BYTE const *)target->bits + (size_t)y * target->pitch,
			row) != 0;
	port_target_counts.frames_queue_checked++;
	if (different && !port_target_counts.frames_queue_different++)
		port_graphics_note("graphics: a frame for the file copied in the queue differs from the memory after a wait");
}

/* Hand the picture to the writer or undo the count taken when its notes were prepared. */
static void port_frame_hand_picture(int ready)
{
	if (ready)
		port_frame_hand();
	else
	{
		port_target_counts.frames_written--;
		port_graphics_note("graphics: the frame file could not be written");
	}
}

/* Waits for the queued frame copy and hands the picture to the writer.
   graphics_present.c also calls it after a run of skipped presents. */
void port_frame_queued_hand(void)
{
	int ready;
	if (!port_frame_queued.queued)
		return;
	port_raster_copy_wait(port_frame_queued.ticket);
	port_frame_queued.queued = 0;
	ready = port_frame_picture(&port_frame_job, port_frame_queued.pixels, port_frame_queued.width, port_frame_queued.height,
		(size_t)port_frame_queued.width * 4, port_frame_queued.frame);
	port_frame_hand_picture(ready);
}

/* Decide whether to request a copy for a periodic capture before the
   backend presents. The first and numbered frames return PORT_FRAME_NOT_DUE
   here because port_frame_file handles them separately. */
enum port_frame_due port_frame_due(void)
{
	struct timespec now;
	if (!port_frame_file_asked() || port_frame_number || !port_frame_any || port_frame_awaited ||
		port_frame_queued.queued)
		return PORT_FRAME_NOT_DUE;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if ((now.tv_sec - port_frame_file_at.tv_sec) * 1000000000LL + (now.tv_nsec - port_frame_file_at.tv_nsec) <
		port_frame_interval)
		return PORT_FRAME_NOT_DUE;
	if (port_frame_notes_only || !port_frame_threaded || !port_frame_writer_ready())
		return PORT_FRAME_AT_ONCE;
	return port_frame_writer_idle() ? PORT_FRAME_FOR_WRITER : PORT_FRAME_NOT_DUE;
}

/* Queue a copy of a software-rendered frame for the writer.
   Return 1 if the copy is queued and 0 otherwise. Only the check waits
   for the copy here. The notes are taken now, so counts updated by the
   drawing threads may leave out draws still in the queue. */
static int port_frame_file_queued(struct port_target const *target, size_t bytes)
{
	if (port_vulkan_on() || port_frame_queue_mode() == PORT_FRAME_QUEUE_OFF)
		return 0;
	if (!port_grow_pixels(&port_frame_queued.pixels, &port_frame_queued.room, bytes))
		return 0;
	if (!port_raster_copy(target, port_frame_queued.pixels, &port_frame_queued.ticket))
		return 0;
	clock_gettime(CLOCK_MONOTONIC, &port_frame_file_at);
	port_frame_queued.queued = 1;
	port_frame_queued.frame = port_graphics.swaps + 1;
	port_frame_queued.width = target->width;
	port_frame_queued.height = target->height;
	port_target_counts.frames_written++;
	port_target_counts.frames_queued++;
	if (port_frame_queue_mode() == PORT_FRAME_QUEUE_CHECK)
		port_frame_queued_compare(target);
	port_frame_notes(&port_frame_job.notes, target);
	return 1;
}

/* Read the back buffer from the backend and build the job's BMP in
   memory. Return 1 if the complete picture is ready to write. */
static int port_frame_file_picture(struct port_target const *target, size_t bytes)
{
	unsigned char *pixels = malloc(bytes);
	int const taken = pixels && port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
		!port_present_lost() && port_frame_picture(&port_frame_job, pixels, target->width, target->height,
			(size_t)target->width * 4, port_graphics.swaps + 1);
	free(pixels);
	return taken;
}

/* Return 1 when the writer's BMP is ready, reading software rows directly from the target. */
static int port_frame_prepare_picture(struct port_target const *target, size_t bytes)
{
	if (port_vulkan_on())
		return port_frame_file_picture(target, bytes);
	return port_frame_picture(&port_frame_job, target->bits, target->width, target->height, target->pitch,
		port_graphics.swaps + 1);
}

/* Prepares this frame's picture and notes for the writer.
   If Vulkan recorded a copy, it saves the notes now and port_frame_copy
   supplies the pixels when ready. Otherwise it hands the writer both together. */
static void port_frame_file_writer(struct port_target const *target, int copied, size_t bytes)
{
	port_target_counts.frames_written++;
	port_frame_notes(&port_frame_job.notes, target);
	if (port_vulkan_on() && copied)
		port_frame_awaited = port_graphics.swaps + 1;
	else
		port_frame_hand_picture(port_frame_prepare_picture(target, bytes));
}

void port_frame_file(struct port_target const *target, enum port_frame_due due, int copied)
{
	size_t const bytes = (size_t)target->width * target->height * 4;
	if (!port_frame_file_asked())
		return;
	/* the copy queued at the last drawn frame's present goes to the writer
	   (no frame is due while one is out: port_frame_due) */
	port_frame_queued_hand();
	/* an awaited copy that never came (the backend went off, or the copy
	   was passed over) is let go, and the next frame due is taken */
	if (port_frame_awaited && (!port_vulkan_on() || port_graphics.swaps + 1 > port_frame_awaited + PORT_FRAME_COPY_MAX_AGE))
	{
		port_frame_awaited = 0;
		port_target_counts.frames_written--;
	}
	/* this frame's number: the frames presented before it, and itself */
	if (port_frame_number && port_graphics.swaps + 1 != port_frame_number)
		return;
	if (!port_frame_number && port_frame_any && due == PORT_FRAME_NOT_DUE)
		return;
	if (due == PORT_FRAME_FOR_WRITER && port_frame_file_queued(target, bytes))
		return;
	port_raster_wait(PORT_STEP_FRAME);
	if (!port_frame_number)
		clock_gettime(CLOCK_MONOTONIC, &port_frame_file_at);
	if (due == PORT_FRAME_FOR_WRITER)
	{
		port_frame_file_writer(target, copied, bytes);
		return;
	}
	/* the presenting thread's: the notes alone, the numbered frame, the first
	   frame, or every frame when there is no writer */
	port_frame_any = 1;
	if (!port_frame_notes_only && !(port_frame_file_picture(target, bytes) &&
		port_file_put(port_frame_path, port_frame_job.picture, port_frame_job.picture_bytes, "wb")))
	{
		port_graphics_note("graphics: the frame file could not be written");
		return;
	}
	port_target_counts.frames_written++;
	port_frame_notes(&port_frame_job.notes, target);
	if (!port_frame_notes_write(port_frame_path, &port_frame_job) && port_frame_notes_only)
		port_target_counts.frames_written--;
}

int port_frame_file_awaits(void)
{
	return port_frame_awaited != 0;
}

int port_frame_notes_alone(void)
{
	return port_frame_notes_only;
}

void port_frame_file_finish(void)
{
	if (port_frame_writer > 0)
		port_frame_writer_finish();
}

/* The awaited frame goes to the writer with its notes. A later frame cancels the awaited copy.
   A canceled or failed backend copy drops the count silently. */
void port_frame_copy(unsigned char const *pixels, DWORD width, DWORD height, unsigned long frame)
{
	if (!port_frame_awaited || frame < port_frame_awaited)
		return;
	if (frame == port_frame_awaited &&
		port_frame_picture(&port_frame_job, pixels, width, height, (size_t)width * 4, frame))
		port_frame_hand();
	else
		port_target_counts.frames_written--;
	port_frame_awaited = 0;
}

void port_window_frame_file(unsigned char const *pixels, DWORD width, DWORD height, DWORD pitch,
	unsigned long number)
{
	static int asked = -1;
	static char const *path;
	static unsigned long wanted;
	if (asked < 0)
	{
		wanted = port_frame_requested_number();
		path = getenv("HALO2_PORT_WINDOW_FRAME_FILE");
		asked = path && *path && wanted;
	}
	if (!asked || number != wanted)
		return;
	if (!port_frame_write(path, pixels, width, height, pitch))
		port_graphics_note("graphics: the window's frame file could not be written");
}
