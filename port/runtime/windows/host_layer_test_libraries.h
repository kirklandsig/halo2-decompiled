/* port/runtime/windows/host_layer_test_libraries.h: part of the host layer's test
   (host_layer_test.c): libraries loaded at run time. */

/* a library loaded at run time: the C library's own cos */
static void test_library(void)
{
#ifdef _WIN32
	const char *name = "msvcrt.dll";
#else
	const char *name = "libm.so.6";
#endif
	void *library = dlopen(name, RTLD_NOW | RTLD_LOCAL);
	double (*cosine)(double) = library ? (double (*)(double))dlsym(library, "cos") : NULL;
	TEST_CHECK("dlopen", "loads a library", library != NULL);
	TEST_CHECK("dlsym", "finds a call by name", cosine != NULL && cosine(g_zero) == 1.0);
	TEST_CHECK("dlsym", "NULL for a name the library lacks", library && dlsym(library, "port_no_such_call") == NULL);
	TEST_CHECK("dlclose", "returns 0", library && dlclose(library) == 0);
	TEST_CHECK("dlopen", "NULL for a library that is not there", dlopen("port_no_such_library.so", RTLD_NOW) == NULL);

	/* loaded twice: it stays until its second close */
	{
		void *once = dlopen(name, RTLD_NOW | RTLD_LOCAL), *twice = dlopen(name, RTLD_NOW | RTLD_LOCAL);
		int closed = once && dlclose(once) == 0;
		cosine = twice ? (double (*)(double))dlsym(twice, "cos") : NULL;
		TEST_CHECK("dlclose", "a library loaded twice stays until its second close",
			closed && cosine != NULL && cosine(g_zero) == 1.0 && dlclose(twice) == 0);
	}
}

/* Writes to PATH, of SIZE bytes, where a file below ROOT would be taken for a library by its name. */
static void not_a_library_path(char *path, size_t size, const char *root)
{
#ifdef _WIN32
	char *at;
	snprintf(path, size, "%s/host_layer_not_a_library.dll", root);
	/* Windows's loader wants a path's own separators */
	for (at = path; *at; at++)
		if (*at == '/')
			*at = '\\';
#else
	snprintf(path, size, "%s/host_layer_not_a_library.so", root);
#endif
}

/* a file that is there and is not a library */
static void test_no_library(const char *root)
{
	char path[1024];
	int written;
	FILE *file;
	not_a_library_path(path, sizeof(path), root);
	/* Overwrite any file left by an earlier run. make_file requires a new name. */
	file = fopen(path, "wb");
	written = file && fputs("this file is not a library\n", file) >= 0;
	if (file)
		fclose(file);
	TEST_CHECK("dlopen", "NULL for a file that is not a library", written && dlopen(path, RTLD_NOW | RTLD_LOCAL) == NULL);
	remove(path);
}

#ifdef _WIN32

/* the calling thread's error mode, for the checks of dlopen */
__declspec(dllimport) unsigned long __stdcall GetThreadErrorMode(void);
__declspec(dllimport) int __stdcall SetThreadErrorMode(unsigned long mode, unsigned long *before);
#include "../host_wave.h"

/* Check the test's own library, which lies beside the program. Its __stdcall function is found by its plain name
   (port_library_sum, not _port_library_sum@8), and port_library_mode holds the thread's error mode while it loaded. */
static void test_own_library(void)
{
	enum { SEM_FAILCRITICALERRORS = 0x0001, SEM_NOOPENFILEERRORBOX = 0x8000 };
	const unsigned long no_error_windows = SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX;
	unsigned long original = 0, after;
	void *library;
	int (__stdcall *sum)(int, int);
	unsigned long *mode;
	SetThreadErrorMode(0, &original);
	library = dlopen("port_host_layer_library.dll", RTLD_NOW | RTLD_LOCAL);
	after = GetThreadErrorMode();
	SetThreadErrorMode(original, NULL);
	sum = library ? (int (__stdcall *)(int, int))dlsym(library, "port_library_sum") : NULL;
	mode = library ? (unsigned long *)dlsym(library, "port_library_mode") : NULL;
	TEST_CHECK("dlopen", "loads a library beside the program by its file name", library != NULL);
	TEST_CHECK("dlsym", "finds a standard call by its plain name, and the call works",
		sum != NULL && sum(19, 23) == 42);
	TEST_CHECK("dlopen", "the loader's error windows are off while a library loads",
		mode != NULL && (*mode & no_error_windows) == no_error_windows);
	TEST_CHECK("dlopen", "and the thread's error mode is as before afterwards", after == 0);
	if (library)
		dlclose(library);
}

/* Check the wave loader (host_wave.h) with the system's library, of which no device is opened, with one that is not there,
   and with the test's own, which has one wave call. That stand-in (port_library_wave_open in host_layer_test.c)
   gives the device 0x1234 and the result 7. */
static void test_wave_calls(void)
{
	const struct port_wave_calls *system = port_host_wave_calls(NULL);
	const struct port_wave_calls *named = port_host_wave_calls("winmm.dll");
	const struct port_wave_calls *own = port_host_wave_calls("port_host_layer_library.dll");
	void *device = NULL;
	TEST_CHECK("port_host_wave_calls", "loads the system's library and finds its seven input and six output calls",
		system != NULL && system->input && system->output && system->in_open && system->in_add &&
		system->out_open && system->out_write && system->out_close);
	TEST_CHECK("port_host_wave_calls", "and the output's pause and restart",
		system != NULL && system->out_pause && system->out_restart);
	TEST_CHECK("port_host_wave_calls", "loads a library once: the same table for the system's name and NULL",
		system != NULL && named == system && port_host_wave_calls("") == system);
	TEST_CHECK("port_host_wave_calls", "NULL for a library that is not there",
		port_host_wave_calls("port_no_such_wave.dll") == NULL);
	TEST_CHECK("port_host_wave_calls", "a stand-in with one call: that call, the rest NULL, neither set whole",
		own != NULL && own != system && own->out_open && !own->out_write && !own->in_open && !own->input &&
		!own->output && !own->out_pause && !own->out_restart);
	TEST_CHECK("port_host_wave_calls", "and the call is the stand-in's",
		own != NULL && own->out_open && own->out_open(&device, PORT_WAVE_DEFAULT_DEVICE, NULL, 0, 0, 0) == 7 &&
		device == (void *)0x1234);
}

#endif
