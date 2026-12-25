#include <jni.h>
#include <string.h>
#include "app.h"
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
METHOD(jboolean, ended)(CLASS) { return port_status().state == PORT_ENDED; }
METHOD(jint, result)(CLASS) { return port_status().result; }

static jbyteArray utf8(JNIEnv *env, const char *text)
{
	jsize size = strlen(text);
	jbyteArray bytes = (*env)->NewByteArray(env, size);
	if (bytes)
		(*env)->SetByteArrayRegion(env, bytes, 0, size, (const jbyte *)text);
	return bytes;
}

METHOD(jbyteArray, last)(CLASS)
{
	char text[4096];
	port_last(text, sizeof(text));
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
	jint words[13];
	(*env)->GetIntArrayRegion(env, state, 0, 13, words);
	if ((*env)->ExceptionCheck(env))
		return;
	struct port_pad_state pad = {.buttons = words[0], .left_x = words[9], .left_y = words[10],
		.right_x = words[11], .right_y = words[12]};
	for (int i = 0; i < 8; i++)
		pad.analog[i] = words[i + 1];
	port_pad(slot, &pad);
}

METHOD(jint, rumble)(CLASS, jint slot)
{
	struct port_motors motors = port_rumble(slot);
	return motors.left > motors.right ? motors.left : motors.right;
}
