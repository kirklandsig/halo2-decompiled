/* port/graphics/host/watch_bridge.c: let tests query the Vulkan watch and make
   the next count calls to a named function fail with result. Zero cancels the failures. Look up the watch
   in the loaded Vulkan library. Without it, test_ask returns -1 and test_fail does nothing. */
#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
#include <stddef.h>
#include <stdlib.h>

static void *watch_call(char const *name)
{
	void *library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD);
	return library ? dlsym(library, name) : NULL;
}

/* Returns the watch's answer to a named request, or -1 if the watch is absent or the
   request is unknown. watch_ask in vulkan_watch.c lists the requests. "rest" waits
   for the host's device to finish its work. */
long test_ask(char const *what)
{
	long (*ask)(char const *) = (long (*)(char const *))watch_call("watch_ask");
	return ask ? ask(what) : -1;
}

void test_fail(char const *name, long count, int result)
{
	void (*fail)(char const *, long, int) = (void (*)(char const *, long, int))watch_call("watch_fail");
	if (fail)
		fail(name, count, result);
}

/* WATCH_SLOW from now on: a call and how much longer it takes, "vkAllocateMemory:400" */
void test_slow(char const *call_and_milliseconds)
{
	setenv("WATCH_SLOW", call_and_milliseconds, 1);
}
