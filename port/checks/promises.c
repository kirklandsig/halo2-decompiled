/* port/checks/promises.c: the promises of the game's own source, looked at while the game runs.

   Microsoft's compiler takes __assume(e) as the programmer's word that e holds, and makes shorter code of it: a switch
   whose default is __assume(0) has no test for a value outside its cases. Where the word is not kept the console's code
   does something the source does not say, and the port's something else. port/compat/msvc.h gives __assume its meaning
   here; in a program built with PORT_CHECKS_PROMISES (port/checks/run.py, --undefined=promises) it asks each time and
   calls this file where the promise is broken.

   A place is reported once, in the form of the undefined-behaviour checker's reports and beside them: into the file
   that the checkers' setting log_path names, with ".promises" and the process's number behind it, or on the standard
   error without one. The functions' names come from the checker's library where the program has it; without it the
   report has the name the source gives. The program goes on with the statement after the promise, as the port always
   does. In any other program this file is empty. */

#ifndef PORT_CHECKS_PROMISES

typedef int port_checks_no_promises;

#else

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PORT_CHECKS_PLACES 512
#define PORT_CHECKS_FRAMES 6

/* the checkers' library gives the name of the function that an address lies in; null in a program without that library */
void __sanitizer_symbolize_pc(void *pc, const char *format, char *out, size_t size) __attribute__((weak));

static const char *port_checks_files[PORT_CHECKS_PLACES];
static int port_checks_lines[PORT_CHECKS_PLACES], port_checks_places;
static volatile int port_checks_busy;

/* Opens the report's file, named after log_path in the checkers' settings, and gives its descriptor: 2, the standard error,
   when there is none. (The 40 bytes are room for what is put behind log_path's name) */
static int port_checks_open(void)
{
	static const char *const settings[2] = {"UBSAN_OPTIONS", "ASAN_OPTIONS"};
	char path[1024];
	int i, fd;
	for (i = 0; i < 2; i++) {
		const char *text = getenv(settings[i]), *at = text ? strstr(text, "log_path=") : NULL;
		size_t length;
		if (!at)
			continue;
		at += strlen("log_path=");
		length = strcspn(at, ":");
		if (!length || length > sizeof(path) - 40)
			continue;
		snprintf(path, sizeof(path), "%.*s.promises.%d", (int)length, at, (int)getpid());
		fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
		if (fd >= 0)
			return fd;
	}
	return 2;
}

/* Reports a broken promise, the first time in each place: its file and line, its own text, and the functions the program
   came through. __assume calls it (port/compat/msvc.h). When PORT_CHECKS_PLACES places are noted, a new one is not
   reported. In a frame of the stack, frame[0] is the caller's frame and frame[1] the place that the function goes back to */
__attribute__((no_sanitize("address", "undefined"), noinline))
void port_checks_promise(const char *file, int line, const char *function, const char *text)
{
	char report[4096], name[400];
	uintptr_t *frame = (uintptr_t *)__builtin_frame_address(0);
	int i, used, fd;
	while (__sync_lock_test_and_set(&port_checks_busy, 1))
		__asm__ __volatile__("pause");
	for (i = 0; i < port_checks_places; i++)
		if (port_checks_lines[i] == line && !strcmp(port_checks_files[i], file))
			break;
	if (i < port_checks_places || i == PORT_CHECKS_PLACES) {
		__sync_lock_release(&port_checks_busy);
		return;
	}
	port_checks_files[i] = file;
	port_checks_lines[i] = line;
	port_checks_places++;
	__sync_lock_release(&port_checks_busy);

	used = snprintf(report, sizeof(report), "%.300s:%d:1: runtime error: the source's promise (%.300s) is not kept\n",
			file, line, text);
	for (i = 0; i < PORT_CHECKS_FRAMES; i++) {
		uintptr_t pc = frame[1], *up = (uintptr_t *)frame[0];
		name[0] = 0;
		if (__sanitizer_symbolize_pc)
			__sanitizer_symbolize_pc((void *)(pc - 1), "%f", name, sizeof(name));
		if (!name[0] || !strcmp(name, "<null>"))
			snprintf(name, sizeof(name), "%.300s", i ? "?" : function);
		used += snprintf(report + used, sizeof(report) - used, "    #%d 0x%lx in %s (image+0x%lx)\n", i,
				 (unsigned long)(pc - 1), name, (unsigned long)(pc - 1));
		/* the callers' frames lie further up, each near the one before; anything else is no frame */
		if (up <= frame || (uintptr_t)up - (uintptr_t)frame > 0x10000 || ((uintptr_t)up & 3))
			break;
		frame = up;
	}
	used += snprintf(report + used, sizeof(report) - used, "\n");
	fd = port_checks_open();
	if (write(fd, report, used) < 0) {
		/* nothing left to say it on */
	}
	if (fd != 2)
		close(fd);
}

#endif
