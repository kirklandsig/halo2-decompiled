/* Pass Bridge.java's calls through the Java Native Interface (JNI) to app.h.
   launch starts a run and last joins the log with its picture statistics. */
#include <jni.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>
#include "app.h"
#include "../../runtime/host_waits.h"
#ifdef __ANDROID__
#include <android/native_window_jni.h>
#endif

#define METHOD(type, name) JNIEXPORT type JNICALL Java_io_github_kirklandsig_halo2port_Bridge_##name
#define CLASS JNIEnv *env __attribute__((unused)), jclass cls __attribute__((unused))

enum { MOST_SETTINGS = 16 };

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
	int result = at == end ? port_start(pairs, count) : -1;
	(*env)->ReleaseByteArrayElements(env, settings, text, JNI_ABORT);
	return result;
}

METHOD(jboolean, film)(CLASS, jboolean tap) { return port_film(tap); }
METHOD(jint, pause)(CLASS) { return port_pause(); }
METHOD(jint, resume)(CLASS) { return port_resume(); }
METHOD(jint, stop)(CLASS) { return port_stop(); }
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

METHOD(jbyteArray, last)(CLASS)
{
	char text[PORT_LAST_BYTES + 1024], first[32];
	struct port_progress status = port_status();
	struct port_pictures p = status.pictures;
	if (p.first_ns)
		snprintf(first, sizeof(first), "%" PRIu64 " ms", ms(p.first_ns));
	else
		strcpy(first, "pending");
	/* The game's circular log can wrap in the middle of a frame. Keep
	   the four complete lines separate until the reader asks for them. */
	port_last(text, PORT_LAST_BYTES);
	size_t used = strlen(text);
	snprintf(text + used, sizeof(text) - used,
		"\nPictures %" PRIu64 ", menus %" PRIu64 " mean %" PRIu64 " ms, levels %" PRIu64 " mean %" PRIu64 " ms\n"
		"Time in ms, game %" PRIu64 ", vertex %" PRIu64 ", drawing %" PRIu64 ", driver %" PRIu64
		", chip wait %" PRIu64 ", showing %" PRIu64 ", pacing %" PRIu64 "\n"
		"Waiting in ms, checkpoint %" PRIu64 ", level data %" PRIu64 ", map copy %" PRIu64 ", saves %" PRIu64
		", files %" PRIu64 ", memory %" PRIu64 ", processor %" PRIu64 ", pictures held %" PRIu64 "\n"
		"First picture %s, programs %" PRIu64 "\n",
		status.frames, p.menus.count, mean(p.menus), p.levels.count, mean(p.levels),
		ms(p.game), ms(p.vertex), ms(p.draw), ms(p.driver), ms(p.wait), ms(p.show), ms(p.pace),
		ms(p.files[PORT_WORK_CHECKPOINT]), ms(p.files[PORT_WORK_LEVEL]), ms(p.files[PORT_WORK_COPY]), ms(p.files[PORT_WORK_SAVE]),
		ms(p.files[PORT_WORK_FILE]), ms(p.files[PORT_WORK_NONE]), ms(p.still), p.held, first, p.programs);
	return utf8(env, text);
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

/* Word offsets in Pad.snapshot(), including the final touch flag. */
enum
{
	PAD_BUTTONS = 0, PAD_PRESSURES = 1, PAD_PRESSURE_COUNT = 8,
	PAD_LEFT_X = PAD_PRESSURES + PAD_PRESSURE_COUNT, PAD_LEFT_Y, PAD_RIGHT_X, PAD_RIGHT_Y, PAD_TOUCH,
	PAD_WORDS
};

METHOD(void, pad)(CLASS, jint slot, jintArray state)
{
	if (!state)
	{
		port_pad(slot, NULL);
		return;
	}
	jint words[PAD_WORDS];
	(*env)->GetIntArrayRegion(env, state, 0, PAD_WORDS, words);
	if ((*env)->ExceptionCheck(env))
		return;
	struct port_pad_state pad = {.buttons = words[PAD_BUTTONS],
		.left_x = words[PAD_LEFT_X], .left_y = words[PAD_LEFT_Y],
		.right_x = words[PAD_RIGHT_X], .right_y = words[PAD_RIGHT_Y], .touch = words[PAD_TOUCH]};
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
