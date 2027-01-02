/* Pass Bridge.java's calls through the Java Native Interface (JNI) to app.h.
   pad passes the sticks and any direct drag. launch starts a run and last joins the log with its picture statistics.
   Before a run, prepare_memory borrows the game's fixed addresses where the Java heap's main space can lend them
   (heap_loan.h).
   image says whether a file is an image of the player's disc. */
#include <jni.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include <fcntl.h>
#include <stdlib.h>
#include "app.h"
#include "../host/screen.h"
#include "heap_loan.h"
#include "../../link/disc_copy.h"
#include "../../runtime/host_waits.h"
#ifdef __ANDROID__
#include <android/native_window_jni.h>
#endif

/* METHOD begins the function that Java calls as Bridge.name. CLASS stands for the two parameters that the JNI passes
   first: its environment and the class. */
#define METHOD(type, name) JNIEXPORT type JNICALL Java_io_github_kirklandsig_halo2port_Bridge_##name
#define CLASS JNIEnv *env __attribute__((unused)), jclass cls __attribute__((unused))

/* What lay below 4 GB before the last start: a line for each fixed place of the game, and one with all ranges.
   Either is NULL if there was no memory for it. launch replaces them while nobody reads the log of a run. */
static struct { char *places, *ranges; } low_memory;

/* Notes what lies below 4 GB. Only try to borrow addresses if the report can record the outcome. */
static void prepare_memory(void)
{
	struct low_map map = low_map_read();
	size_t size;
	free(low_memory.places);
	free(low_memory.ranges);
	low_memory.places = NULL;
	low_memory.ranges = low_map_line(&map);
	FILE *report = open_memstream(&low_memory.places, &size);
	if (report)
	{
		heap_loan_take(&map, report);
		fclose(report);
	}
	low_map_free(&map);
}

static struct port_surface_times at_launch;

enum { MOST_SETTINGS = 32 };

/* Ask the game to start with up to MOST_SETTINGS name and value pairs.
   Each name and each value ends with a zero byte. Return zero if the game
   accepts the request, or -1 if the array cannot be read, contains an
   incomplete pair, exceeds the limit or the game refuses the request. */
METHOD(jint, launch)(CLASS, jbyteArray settings)
{
	jsize size = (*env)->GetArrayLength(env, settings);
	jbyte *text = (*env)->GetByteArrayElements(env, settings, NULL);
	if (!text)
		return -1;
	struct port_setting_pair pairs[MOST_SETTINGS];
	size_t count = 0;
	const char *at = (const char *)text, *end = at + size;
	while (at < end && count < MOST_SETTINGS)
	{
		const char *next = memchr(at, 0, (size_t)(end - at));
		if (!next || next + 1 >= end)
			break;
		pairs[count].name = at;
		at = next + 1;
		next = memchr(at, 0, (size_t)(end - at));
		if (!next)
			break;
		pairs[count++].value = at;
		at = next + 1;
	}
	int result = -1;
	if (at == end)
	{
		prepare_memory();
		at_launch = port_surface_times();
		result = port_start(pairs, count);
		if (result)
			heap_loan_return();
	}
	(*env)->ReleaseByteArrayElements(env, settings, text, JNI_ABORT);
	return result;
}

METHOD(jboolean, film)(CLASS, jboolean tap) { return port_film(tap); }
METHOD(jint, pause)(CLASS) { return port_pause(); }
METHOD(jint, resume)(CLASS) { return port_resume(); }
METHOD(jint, close)(CLASS) { return port_close(); }
METHOD(jint, stop)(CLASS)
{
	int error = port_stop();
	/* After a failure threads of the game may still use its memory. */
	if (!error)
		heap_loan_return();
	return error;
}
METHOD(jboolean, heapTooNear)(CLASS) { return heap_loan_too_near(); }
METHOD(jboolean, stoppingOrEnded)(CLASS)
{
	enum port_app_state state = port_status().state;
	return state == PORT_STOPPING || state == PORT_ENDED;
}

enum { PREPARATION_DELAY_NS = 2000000000 };

METHOD(jboolean, preparing)(CLASS)
{
	struct port_progress status = port_status();
	uint64_t since = status.pictures.waiting_since;
	return status.state == PORT_RUNNING && since && status.nanoseconds >= since + PREPARATION_DELAY_NS && !port_film(0);
}

METHOD(jboolean, mayLook)(CLASS) { return port_status().may_look != 0; }
/* The first player's gamepad reports 2 when both hands have a weapon and the view is free. */
METHOD(jboolean, twoWeapons)(CLASS) { return port_status().may_look == 2; }

METHOD(jint, result)(CLASS) { return port_status().result; }

static jbyteArray utf8(JNIEnv *env, const char *text)
{
	jsize size = strlen(text);
	jbyteArray bytes = (*env)->NewByteArray(env, size);
	if (bytes)
		(*env)->SetByteArrayRegion(env, bytes, 0, size, (const jbyte *)text);
	return bytes;
}

static uint64_t ms(uint64_t ns) { return (ns + 500000) / 1000000; }

static uint64_t mean(struct port_picture_times group)
{
	return group.count ? ms(group.ns / group.count) : 0;
}

static void core_share(FILE *out, const char *thread, struct port_core_count count)
{
	if (count.total)
		fprintf(out, ", %s %" PRIu64 " of %" PRIu64 " pictures (%" PRIu64 "%%)", thread,
			count.fast, count.total, (100 * count.fast + count.total / 2) / count.total);
}

static void report_cores(FILE *out, struct port_core_report const *cores)
{
	fprintf(out, "Fast cores %s", cores->names[0] ? cores->names : "pace unknown");
	core_share(out, "game", cores->game);
	core_share(out, "second thread", cores->second);
	fputc('\n', out);
}

/* The report's words on the last run. A program that a player sends them with may cut them, so what lay on the game's
   fixed places comes first and the long list of all ranges last. */
METHOD(jbyteArray, last)(CLASS)
{
	char log[PORT_LAST_BYTES], first[32], *text = NULL;
	size_t size;
	struct port_progress status = port_status();
	struct port_pictures p = status.pictures;
	struct port_surface_times window = port_surface_times();
	if (p.first_ns)
		snprintf(first, sizeof(first), "%" PRIu64 " ms", ms(p.first_ns));
	else
		strcpy(first, "pending");
	/* The lines of counts are written here at each call and are not
	   kept in the game's log. That log drops its oldest bytes
	   as it fills and could cut a line in two.
	   The report calls PORT_WORK_NONE "memory". It counts wait time that
	   the game does not assign to file work, including waits for another thread (host_waits.h). */
	port_last(log, sizeof(log));
	FILE *out = open_memstream(&text, &size);
	if (!out)
		return utf8(env, log);
	fprintf(out, "%s%s"
		"\nPictures %" PRIu64 ", menus %" PRIu64 " mean %" PRIu64 " ms, levels %" PRIu64 " mean %" PRIu64 " ms\n"
		"Time in ms, game %" PRIu64 ", vertex %" PRIu64 ", drawing %" PRIu64 ", driver %" PRIu64
		", chip wait %" PRIu64 ", showing %" PRIu64 ", pacing %" PRIu64 "\n"
		"Of showing in ms, window fence %" PRIu64 ", acquire %" PRIu64 ", submit %" PRIu64 ", present %" PRIu64 "\n"
		"Waiting in ms, checkpoint %" PRIu64 ", level data %" PRIu64 ", map copy %" PRIu64 ", saves %" PRIu64
		", files %" PRIu64 ", memory %" PRIu64 ", processor %" PRIu64 ", pictures held %" PRIu64 "\n"
		"First picture %s, programs %" PRIu64 "\n",
		low_memory.places ? low_memory.places : "", log,
		status.frames, p.menus.count, mean(p.menus), p.levels.count, mean(p.levels),
		ms(p.game), ms(p.vertex), ms(p.draw), ms(p.driver), ms(p.wait), ms(p.show), ms(p.pace),
		ms(window.fence - at_launch.fence), ms(window.acquire - at_launch.acquire),
		ms(window.submit - at_launch.submit), ms(window.present - at_launch.present),
		ms(p.files[PORT_WORK_CHECKPOINT]), ms(p.files[PORT_WORK_LEVEL]), ms(p.files[PORT_WORK_COPY]), ms(p.files[PORT_WORK_SAVE]),
		ms(p.files[PORT_WORK_FILE]), ms(p.files[PORT_WORK_NONE]), ms(p.still), p.held, first, p.programs);
	if (status.frames)
		report_cores(out, &window.cores);
	if (low_memory.ranges)
		fputs(low_memory.ranges, out);
	fclose(out);
	jbyteArray bytes = utf8(env, text ? text : log);
	free(text);
	return bytes;
}

/* Returns the text that Bridge.image gives about an open file: the places of
   the game's files in the image, or what is wrong with it. The caller frees
   it. NULL means that there was no memory for it. */
static char *image_answer(int descriptor, const char *name)
{
	struct port_disc_image image;
	char why[PORT_DISC_WHY];
	size_t room = PORT_DISC_WHY + PORT_DISC_NAME + 64, used;
	char *text;
	/* The image closes the descriptor it gets. Java's own stays open. */
	enum port_disc_kind kind = port_disc_image_read(&image, fcntl(descriptor, F_DUPFD_CLOEXEC, 0), name, why, sizeof(why));
	int whole = kind == PORT_DISC_IS && port_disc_image_check(&image, why, sizeof(why)) == 0;
	if (whole)
		room += image.count * (PORT_DISC_NAME + 48);
	text = malloc(room);
	if (text && whole)
	{
		used = (size_t)snprintf(text, room, "whole\n");
		for (size_t i = 0; i < image.count; i++)
			used += (size_t)snprintf(text + used, room - used, "%lld %lu %s\n",
				port_disc_image_place(&image, &image.files[i]), image.files[i].size, image.files[i].name);
	}
	else if (text)
		snprintf(text, room, kind == PORT_DISC_IS ? "unusable\n%.255s cannot be used: %s\n" : "unusable\n%.0s%s\n", name, why);
	if (kind == PORT_DISC_IS)
		port_disc_image_close(&image);
	return text;
}

METHOD(jbyteArray, image)(CLASS, jint descriptor, jbyteArray name)
{
	char known[256];
	jsize size = (*env)->GetArrayLength(env, name);
	if (size > (jsize)sizeof(known) - 1)
		size = sizeof(known) - 1;
	(*env)->GetByteArrayRegion(env, name, 0, size, (jbyte *)known);
	known[size] = 0;
	char *text = image_answer(descriptor, known);
	jbyteArray answer = utf8(env, text ? text : "unusable\nThe phone has no memory left.\n");
	free(text);
	return answer;
}

#ifdef __ANDROID__
void driver_report(char *text, size_t size);

METHOD(jbyteArray, driver)(CLASS)
{
	char text[32768];
	driver_report(text, sizeof(text));
	return utf8(env, text);
}

METHOD(void, window)(CLASS, jobject surface)
{
	ANativeWindow *window = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
	port_window(window);
	if (window)
		ANativeWindow_release(window);
}
#endif

/* Word offsets in Pad.snapshot(), with optional angles after the touch flag. */
enum
{
	PAD_BUTTONS = 0, PAD_PRESSURES = 1, PAD_PRESSURE_COUNT = 8,
	PAD_LEFT_X = PAD_PRESSURES + PAD_PRESSURE_COUNT, PAD_LEFT_Y, PAD_RIGHT_X, PAD_RIGHT_Y, PAD_TOUCH,
	PAD_DRAG_RIGHT, PAD_DRAG_DOWN, PAD_WORDS
};

METHOD(void, pad)(CLASS, jint slot, jintArray state)
{
	if (!state)
	{
		port_pad(slot, NULL);
		return;
	}
	jint words[PAD_WORDS] = {0};
	int count = (*env)->GetArrayLength(env, state) == PAD_WORDS ? PAD_WORDS : PAD_TOUCH + 1;
	(*env)->GetIntArrayRegion(env, state, 0, count, words);
	if ((*env)->ExceptionCheck(env))
		return;
	struct port_pad_state pad = {.buttons = words[PAD_BUTTONS],
		.left_x = words[PAD_LEFT_X], .left_y = words[PAD_LEFT_Y],
		.right_x = words[PAD_RIGHT_X], .right_y = words[PAD_RIGHT_Y], .touch = words[PAD_TOUCH]};
	memcpy(&pad.drag_right, &words[PAD_DRAG_RIGHT], sizeof(float));
	memcpy(&pad.drag_down, &words[PAD_DRAG_DOWN], sizeof(float));
	for (int i = 0; i < PAD_PRESSURE_COUNT; i++)
		pad.analog[i] = words[PAD_PRESSURES + i];
	port_pad(slot, &pad);
}

METHOD(jint, rumble)(CLASS, jint slot)
{
	struct port_motors motors = port_rumble(slot);
	return motors.left > motors.right ? motors.left : motors.right;
}

METHOD(jboolean, tilt)(CLASS, jfloat right, jfloat down) { return port_tilt(right, down); }
