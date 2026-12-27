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

METHOD(jint, launch)(CLASS, jbyteArray game, jbyteArray saves)
{
	jbyte *drive = (*env)->GetByteArrayElements(env, game, NULL);
	if (!drive)
		return -1;
	jbyte *root = (*env)->GetByteArrayElements(env, saves, NULL);
	int result = -1;
	if (root)
	{
		struct port_setting_pair files[] = {
			{"HALO2_PORT_DRIVE_D", (const char *)drive},
			{"HALO2_PORT_ROOT", (const char *)root},
			{"PORT_ONLINE_ADDRESS", "off"}
		};
		result = port_start(files, sizeof(files) / sizeof(files[0]));
		(*env)->ReleaseByteArrayElements(env, saves, root, JNI_ABORT);
	}
	(*env)->ReleaseByteArrayElements(env, game, drive, JNI_ABORT);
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
METHOD(jboolean, preparing)(CLASS)
{
	struct port_progress status = port_status();
	uint64_t since = status.pictures.waiting_since;
	return status.state == PORT_RUNNING && since && status.nanoseconds >= since + 2000000000 && !port_film(0);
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

METHOD(void, pad)(CLASS, jint slot, jintArray state)
{
	if (!state)
	{
		port_pad(slot, NULL);
		return;
	}
	jint words[14];
	(*env)->GetIntArrayRegion(env, state, 0, 14, words);
	if ((*env)->ExceptionCheck(env))
		return;
	struct port_pad_state pad = {.buttons = words[0], .left_x = words[9], .left_y = words[10],
		.right_x = words[11], .right_y = words[12], .touch = words[13]};
	for (int i = 0; i < 8; i++)
		pad.analog[i] = words[i + 1];
	port_pad(slot, &pad);
}

METHOD(jint, rumble)(CLASS, jint slot)
{
	struct port_motors motors = port_rumble(slot);
	return motors.left > motors.right ? motors.left : motors.right;
}
