/* port/runtime/windows/report.h: the call that makes report.txt (report.c) for
   check-pc.exe (pc_check.c), and the texts that linux/check-pc.sh has too: the
   test of both holds the two against each other (report_cases.py). */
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

/* before the check changes a setting for its parts: notes the names that must
   not come through, and the player's settings. OWN is the program's folder,
   SAVES the one of the saves */
void port_report_begin(const char *own, const char *saves);

/* the name of the build a file is of, "" where it has none: the game's program
   has it in the first line of its log (port/link/data_folder.c), and play.cmd
   in the line that looks for that one (port/window/demo.py). NAME has room
   for PORT_BUILD_NAME_SIZE */
#define PORT_BUILD_NAME_SIZE 48
void port_build_named(const char *path, char *name);

/* makes PATH: IMAGE is the game's program ("" for none), CHECK the check's
   text. 0, or -1 */
int port_report_write(const char *path, const char *own, const char *image, const char *check);

#endif
