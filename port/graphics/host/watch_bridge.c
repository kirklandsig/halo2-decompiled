/* port/graphics/host/watch_bridge.c: what a test program asks the stand-in for the Vulkan loader
   (vulkan_watch.c) and tells it while it runs. */
#include <dlfcn.h>
#include <stddef.h>

static void *watch_call(char const *name)
{
	void *library = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD);
	return library ? dlsym(library, name) : NULL;
}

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
