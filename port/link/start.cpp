/* port/link/start.cpp: the port's start-up for a run on the host.

   The image's entry point is the host's own start-up code: it prepares the
   C library and runs every game file's static constructors, then calls
   main. main calls the game's own main function, retail 0x12190, the one
   the console's start-up code enters (src/unknown_01cf50.cpp). That
   function never returns on the console: it ends by handing the memory
   back and rebooting. A run under the host stops at the first name the
   image still lacks: port/link.py gives every missing function a stand-in
   that says which name was called and from where, then ends the process.

   Built as a game file is (port/link.py builds port/link/*.cpp with the
   game's own command), so the declaration below takes the game's calling
   convention and object name on every compiler and target. main itself is
   a C call under its plain name, which is what the host's start-up code
   calls. */

void function_12190();

extern "C" int __cdecl port_link_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl port_link_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	function_12190();
	return 0;
}
