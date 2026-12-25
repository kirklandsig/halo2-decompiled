/* port/graphics/graphics_frame_file.c: the frame file. HALO2_PORT_FRAME_FILE names it. With
   HALO2_PORT_FRAME_NUMBER (1 for the first frame presented since the
   program started) that frame alone is written; without it the first
   frame is written and then the newest one at most once a second
   (HALO2_PORT_FRAME_FILE_SECONDS gives another interval, in seconds). The
   file is a 32-bit bitmap picture (the common BMP form: a 54-byte header,
   then the rows from the bottom one up, four bytes a pixel: blue, green,
   red and the pixel's fourth byte), so it holds every byte of the frame
   in the order the frame buffer has them. It is written under a
   temporary name and renamed, so a reader never sees half a file. Beside
   it, under the same name with ".txt" added, go the backend's name, the
   frame's number and size and the target layer's counts at that frame's
   present (what a run's frames did: clears by where they were done,
   copies, frames checked).

   The file is off the frame's path. The numbered frame and a
   run's first frame are written by the presenting thread (a
   test reads the numbered file right after, and a run has a picture from
   its first frame on). Every later frame is written by a thread of its
   own: the presenting thread copies the frame's pixels into the picture
   file's bytes and builds the notes' text in memory, and the writer makes
   the two files, each with one write. While the writer still has a frame
   no other is taken; the next present tries again. On the Vulkan backend
   the pixels are not read back with a wait either: the present's own
   commands copy the image into host memory, as for the window
   (port_vulkan_present), and the copy is taken at the next present, when
   the host device has had a frame's time for it; the notes built at the
   frame's own present go with it, so the picture and its notes are one
   frame's. When the program ends through exit, a frame the writer has is
   finished first. HALO2_PORT_FRAME_FILE_THREAD=0 keeps every frame on the
   presenting thread, read back with a wait.

   HALO2_PORT_FRAME_NOTES=1 writes the notes
   alone, at the frames the pictures would be written at (the numbered
   frame, or the first and then one an interval), with no picture: no
   pixels are copied, read back or written, and no writer thread is
   started. The notes are built and written by the presenting thread
   (a few kilobytes, under a temporary name and renamed, as always). */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "graphics_present.h"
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

/* the picture file's bytes from a frame's rows (the top row first, pitch
   bytes apart, width * 4 bytes of each), through the frame's ramp */
static int port_frame_picture(struct port_frame_job *job, unsigned char const *pixels, DWORD width, DWORD height,
	size_t pitch, unsigned long frame)
{
	D3DGAMMARAMP const *const ramp = port_gamma_of(frame);
	size_t bytes = (size_t)width * height * 4, row;
	unsigned char *header;
	if (job->picture_room < 54 + bytes)
	{
		unsigned char *more = realloc(job->picture, 54 + bytes);
		if (!more)
			return 0;
		job->picture = more;
		job->picture_room = 54 + bytes;
	}
	header = job->picture;
	memset(header, 0, 54);
	header[0] = 'B';
	header[1] = 'M';
	port_put32(header + 2, (DWORD)(54 + bytes));   /* the file's size */
	port_put32(header + 10, 54);           /* where the pixels start */
	port_put32(header + 14, 40);           /* the size of the picture's own header */
	port_put32(header + 18, width);
	port_put32(header + 22, height);       /* positive: the bottom row first */
	header[26] = 1;                        /* one plane */
	header[28] = 32;                       /* bits a pixel; no compression */
	port_put32(header + 34, (DWORD)bytes);
	for (row = 0; row < height; row++)
		if (ramp)
			port_gamma_row(ramp, job->picture + 54 + (size_t)(height - 1 - row) * width * 4, pixels + row * pitch, width);
		else
			memcpy(job->picture + 54 + (size_t)(height - 1 - row) * width * 4, pixels + row * pitch, (size_t)width * 4);
	job->picture_bytes = 54 + bytes;
	return 1;
}

/* a whole file with one write, under a temporary name and renamed */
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

/* a picture file from rows of width * 4 bytes (the window's frame file) */
static int port_frame_write(char const *path, unsigned char const *pixels, DWORD width, DWORD height)
{
	struct port_frame_job job;
	int ok;
	memset(&job, 0, sizeof(job));
	ok = port_frame_picture(&job, pixels, width, height, (size_t)width * 4, 0) &&
		port_file_put(path, job.picture, job.picture_bytes, "wb");
	free(job.picture);
	return ok;
}

/* a job's notes beside its picture */
static void port_frame_notes_write(char const *path, struct port_frame_job const *job)
{
	char name[1024];
	if (job->notes.text && snprintf(name, sizeof(name), "%s.txt", path) < (int)sizeof(name))
		port_file_put(name, job->notes.text, job->notes.used, "w");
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
static long long port_frame_interval;    /* nanoseconds between two files */
static int port_frame_threaded;          /* later frames by the writer */
static int port_frame_notes_only;        /* HALO2_PORT_FRAME_NOTES=1: the notes with no picture */
static int port_frame_any;               /* the first frame's file is written */
static struct timespec port_frame_written;
/* the frame whose pixels come with the next present's copy from the
   Vulkan backend (0: none): its notes are in port_frame_job already */
static unsigned long port_frame_awaited;

/* what port_host_fault_stack gave the frame file's writer
   thread (1 an alternate signal stack, 0 none), -1 before it first ran;
   for the tests (port_frame_writer_fault_stack) */
static volatile int port_frame_writer_stack = -1;

int port_frame_writer_fault_stack(void)
{
	return port_frame_writer_stack;
}

static void *port_frame_writer_run(void *unused)
{
	(void)unused;
	/* this thread's own
	   alternate signal stack first (port/runtime/host_faults.h) */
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
			/* once (not through port_graphics_note, whose table is the
			   presenting thread's) */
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

/* at exit: the frame the writer has is finished first (a few seconds at
   most, by the steady clock, which setting the calendar does not move), so
   no half-written temporary file is left behind */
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
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		char const *seconds = getenv("HALO2_PORT_FRAME_FILE_SECONDS");
		char const *thread = getenv("HALO2_PORT_FRAME_FILE_THREAD");
		char const *notes = getenv("HALO2_PORT_FRAME_NOTES");
		port_frame_path = getenv("HALO2_PORT_FRAME_FILE");
		port_frame_number = value ? strtoul(value, NULL, 10) : 0;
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

/* the headless device's frame for the writer, copied in the software path's queue between the draws
   queued before its present and after it (port_raster_copy, as the window's frame is), so the
   presenting thread does not wait for every queued draw when the file takes a frame. The copy is
   whole once its ticket is drawn: the next present waits for that alone and hands the picture to
   the writer, with the notes kept since the frame's own present. Where the queue does not take the
   copy, the frame comes from the memory after a wait */
static struct
{
	unsigned char *pixels;    /* the copy: height rows of width * 4 bytes */
	size_t room;
	unsigned long ticket;
	DWORD width, height;
	int queued;               /* a copy is out: its notes are in port_frame_job */
	unsigned long frame;      /* the frame it is of */
} port_frame_queued;

/* HALO2_PORT_FRAME_FILE_QUEUE: unset or 1, the copy in the queue; 0,
   the wait and the memory; check, the copy in the queue, and then the
   device waits for every queued draw and compares the copy with the
   target's memory, which is that frame until the next draw (compared and
   different counted for the notes) */
static int port_frame_queue_on(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *v = getenv("HALO2_PORT_FRAME_FILE_QUEUE");
		on = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return on;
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

/* (the presenting thread, at the present after the copy's own) */
void port_frame_queued_hand(void)
{
	if (!port_frame_queued.queued)
		return;
	port_raster_copy_wait(port_frame_queued.ticket);
	port_frame_queued.queued = 0;
	if (port_frame_picture(&port_frame_job, port_frame_queued.pixels, port_frame_queued.width, port_frame_queued.height,
		(size_t)port_frame_queued.width * 4, port_frame_queued.frame))
		port_frame_hand();
	else
	{
		port_target_counts.frames_written--;
		port_graphics_note("graphics: the frame file could not be written");
	}
}

enum port_frame_due port_frame_due(void)
{
	struct timespec now;
	if (!port_frame_file_asked() || port_frame_number || !port_frame_any || port_frame_awaited ||
		port_frame_queued.queued)
		return PORT_FRAME_NOT_DUE;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if ((now.tv_sec - port_frame_written.tv_sec) * 1000000000LL + (now.tv_nsec - port_frame_written.tv_nsec) <
		port_frame_interval)
		return PORT_FRAME_NOT_DUE;
	if (port_frame_notes_only || !port_frame_threaded || !port_frame_writer_ready())
		return PORT_FRAME_AT_ONCE;
	return port_frame_writer_idle() ? PORT_FRAME_FOR_WRITER : PORT_FRAME_NOT_DUE;
}

/* the writer's frame on the headless device, copied in the queue's order: no
   wait. Its notes are taken now, so the counts the drawing threads add when a
   draw is drawn (the pixels) may leave out draws still queued; every other
   count is this present's. 0 when it cannot be queued */
static int port_frame_file_queued(struct port_target const *target, size_t bytes)
{
	if (port_vulkan_on() || !port_frame_queue_on())
		return 0;
	if (port_frame_queued.room < bytes)
	{
		unsigned char *more = realloc(port_frame_queued.pixels, bytes);
		if (!more)
			return 0;
		port_frame_queued.pixels = more;
		port_frame_queued.room = bytes;
	}
	if (!port_raster_copy(target, port_frame_queued.pixels, &port_frame_queued.ticket))
		return 0;
	clock_gettime(CLOCK_MONOTONIC, &port_frame_written);
	port_frame_queued.queued = 1;
	port_frame_queued.frame = port_graphics.swaps + 1;
	port_frame_queued.width = target->width;
	port_frame_queued.height = target->height;
	port_target_counts.frames_written++;
	port_target_counts.frames_queued++;
	if (port_frame_queue_on() == 2)
		port_frame_queued_compare(target);
	port_frame_notes(&port_frame_job.notes, target);
	return 1;
}

/* the back buffer as the job's picture, read back where the backend has it */
static int port_frame_file_picture(struct port_target const *target, size_t bytes)
{
	unsigned char *pixels = malloc(bytes);
	int const taken = pixels && port_backend_read_back_buffer(pixels, (unsigned)bytes) == bytes &&
		port_frame_picture(&port_frame_job, pixels, target->width, target->height, (size_t)target->width * 4,
			port_graphics.swaps + 1);
	free(pixels);
	return taken;
}

/* the writer's frame, with the notes of this present. With a copy in the
   present's commands its pixels come with the next present (port_frame_copy) */
static void port_frame_file_writer(struct port_target const *target, int copied, size_t bytes)
{
	port_target_counts.frames_written++;
	port_frame_notes(&port_frame_job.notes, target);
	if (port_vulkan_on() && copied)
		port_frame_awaited = port_graphics.swaps + 1;
	else if (port_vulkan_on() ? port_frame_file_picture(target, bytes) :
		port_frame_picture(&port_frame_job, target->bits, target->width, target->height, target->pitch,
			port_graphics.swaps + 1))
		port_frame_hand();
	else
	{
		port_target_counts.frames_written--;
		port_graphics_note("graphics: the frame file could not be written");
	}
}

void port_frame_file(struct port_target const *target, enum port_frame_due due, int copied)
{
	size_t const bytes = (size_t)target->width * target->height * 4;
	if (!port_frame_file_asked())
		return;
	/* the copy queued at the present before goes to the writer
	   (no frame is due while one is out: port_frame_due) */
	port_frame_queued_hand();
	/* an awaited copy that never came (the backend went off, or the copy
	   was passed over) is let go, and the next frame due is taken */
	if (port_frame_awaited && (!port_vulkan_on() || port_graphics.swaps + 1 > port_frame_awaited + 4))
	{
		port_frame_awaited = 0;
		port_target_counts.frames_written--;
	}
	/* this frame's number: the frames presented before it, and itself */
	if (port_frame_number ? port_graphics.swaps + 1 != port_frame_number : port_frame_any && due == PORT_FRAME_NOT_DUE)
		return;
	if (due == PORT_FRAME_FOR_WRITER && port_frame_file_queued(target, bytes))
		return;
	/* the file's pixels with every queued draw in them */
	port_raster_wait(PORT_STEP_FRAME);
	if (!port_frame_number)
		clock_gettime(CLOCK_MONOTONIC, &port_frame_written);
	if (due == PORT_FRAME_FOR_WRITER)
	{
		port_frame_file_writer(target, copied, bytes);
		return;
	}
	/* the presenting thread's: the notes alone, the numbered frame, the first
	   frame, or every frame when there is no writer */
	if (!port_frame_notes_only && !(port_frame_file_picture(target, bytes) &&
		port_file_put(port_frame_path, port_frame_job.picture, port_frame_job.picture_bytes, "wb")))
	{
		port_graphics_note("graphics: the frame file could not be written");
		return;
	}
	port_frame_any = 1;
	port_target_counts.frames_written++;
	port_frame_notes(&port_frame_job.notes, target);
	port_frame_notes_write(port_frame_path, &port_frame_job);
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

/* when it is the frame the file awaits, it goes to the writer with the notes kept since that frame's present */
void port_frame_copy(unsigned char const *pixels, DWORD width, DWORD height, unsigned long frame)
{
	if (!port_frame_awaited || frame < port_frame_awaited)
		return;
	if (frame == port_frame_awaited && port_frame_picture(&port_frame_job, pixels, width, height, (size_t)width * 4, frame))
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
	unsigned char *rows;
	DWORD row;
	if (asked < 0)
	{
		char const *value = getenv("HALO2_PORT_FRAME_NUMBER");
		path = getenv("HALO2_PORT_WINDOW_FRAME_FILE");
		wanted = value ? strtoul(value, NULL, 10) : 0;
		asked = path && *path && wanted;
	}
	if (!asked || number != wanted)
		return;
	rows = malloc((size_t)width * height * 4);
	if (!rows)
		return;
	for (row = 0; row < height; row++)
		memcpy(rows + (size_t)row * width * 4, pixels + (size_t)row * pitch, (size_t)width * 4);
	if (!port_frame_write(path, rows, width, height))
		port_graphics_note("graphics: the window's frame file could not be written");
	free(rows);
}
