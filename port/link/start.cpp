/* port/link/start.cpp: the port's start-up for a run on the host.

   The image's entry point is the host's own start-up code: it prepares the
   C library and runs every game file's static constructors, then calls
   main. main calls the game's own main function, retail 0x12190, the one
   the console's start-up code enters (src/unknown_01cf50.cpp). That
   function never returns on the console: it ends by handing the memory
   back and rebooting. A run under the host stops at the first name the
   image still lacks: port/link.py gives every missing function a stand-in
   that says which name was called and from where, then ends the process.

   The end of a run. The console never runs the game's exit-time
   destructors: its game ends by rebooting. On the host the C library runs
   every exit-time function when the process exits (the port's dashboard
   launch ends the program that way, and so does a return from main), and
   the game's static objects register their destructors there while the
   static constructors run, before main (29 of them in 22 files, the
   network observer among them, whose destructor faults after a system link
   join). So main first registers port_link_end, which ends the process at
   once with the exit status. The C library calls exit-time functions in
   the reverse order of their registration: the port's own ones, registered
   later (the sound device's output, the push buffer recorder), still run
   first; the game's destructors, registered earlier, never run. Before it
   ends the process, port_link_end writes out the C library's streams and
   stops every gamepad motor (port_gamepad_stop_rumble, the runtime's
   host_input.h): a host may leave a gamepad's motors at the last speed
   the game set after the program that set them has ended.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so the declarations below take the game's calling
   convention and object name on every compiler and target, and the two
   host C library functions and the callback are C calls by their plain
   names. main itself is a C call under its plain name, which is what the
   host's start-up code calls. */

#include <stdio.h>
#include "../runtime/host_input.h" /* port_gamepad_stop_rumble, a C call */

void function_12190();

extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("main");

/* the host C library's exit-time registration that passes the exit status,
   and its immediate exit, which runs no exit-time function */
extern "C" int __cdecl on_exit(void (__cdecl *function)(int status, void *data), void *data);
extern "C" void __cdecl _exit(int status);

static void __cdecl port_link_end(int status, void *data)
{
	(void)data;
	fflush(0);
	port_gamepad_stop_rumble();
	_exit(status);
}

extern "C" int __cdecl port_link_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	on_exit(port_link_end, 0);
	function_12190();
	return 0;
}
