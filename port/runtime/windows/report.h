/* port/runtime/windows/report.h: the calls that make report.txt (report.c) for
   check-pc.exe (pc_check.c), and the texts that pc_check_test.py compares
   with those of the Linux report (linux/check-pc.sh). Change both together. */
#ifndef PORT_WINDOWS_REPORT_H
#define PORT_WINDOWS_REPORT_H

/* the file's first lines */
#define REPORT_HEAD \
	"A report on Halo 2 (native port), for whoever helps you (text form 1)\n" \
	"\n" \
	"It holds which build this is, the settings you changed, the last two games' logs and what\n" \
	"the check of this PC found. You can read all of it before you send it. Your name, this PC's\n" \
	"name, your folders, network addresses and serial numbers were taken out: words in brackets,\n" \
	"such as (user), (home) and (address 1), stand where they were. Nothing in it comes out of\n" \
	"the game's files, but for a few numbers of your map packs: sizes, versions and the maps' own\n" \
	"numbers. Should you see a name in it that you don't want to send, delete it.\n"

/* names of users and PCs that are left as they are: words of the port's own
   lines, and names that many PCs have */
#define REPORT_PLAIN_WORDS \
	"port runtime link game games gamer halo player user users admin administrator owner guest test tester " \
	"home root default public local localhost pc computer desktop laptop steam deck steamdeck linux ubuntu debian " \
	"fedora arch windows wine program window sound music picture graphics online name report saves copy folder address " \
	"this the and of for file files log line lines settings on in is it no not workgroup"

/* Records the names to hide in the report and the player's settings.
   Call once before the PC check changes settings for the individual tests.
   OWN is the program's folder. SAVES is the folder for saved games. */
void port_report_begin(const char *own, const char *saves);

/* Reads the build name from the file at PATH and puts it in NAME.
   Pass the game's executable or play.cmd. A named build contains the
   build line from its log. play.cmd contains the setting the launcher checks
   (port/runtime/launch_windows.c). NAME must have room for PORT_BUILD_NAME_SIZE
   bytes. It receives an empty string if the file cannot be read or no build
   name is found. */
#define PORT_BUILD_NAME_SIZE 48
void port_build_named(const char *path, char *name);

/* Writes the full report to PATH. Call port_report_begin first: it records
   the names to hide and the settings that the report lists.
   OWN is the program's folder, IMAGE is the path to the game's program (""
   for none), and CHECK is the text of the PC check. Returns 0 on success or
   -1 on failure, which may leave a partial file. */
int port_report_write(const char *path, const char *own, const char *image, const char *check);

#endif
