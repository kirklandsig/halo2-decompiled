/* port/runtime/windows/pc_check.c: check-pc.exe, the first thing a player
   starts on a Windows PC. It looks at what the port needs from the PC and
   could not be seen under Wine (port/README.md, "What only a Windows PC
   can show"), says in plain words on the screen what passed and what did
   not, and leaves the same words in one short text file, pc-check.txt,
   beside itself, which the player can send. port/runtime/pc_check.py
   builds it and tests it.

       check-pc.exe             with a double click, or
       check-pc.exe C:\copy     with the folder that holds the game's own
                                maps folder (or drag it onto the file)
       check-pc.exe --report    the same check, and with its text the last
                                games' logs, the settings and the build in
                                one file to send, report.txt (report.c).
                                make-report.cmd, a double click, does this

   Without a word it looks at the copy of the game that the last start
   used, which the program has written down (port/link/first_start.c).

   What the text file may hold. No user name, computer name, address or
   folder, and nothing out of the game's files: every line is a text of
   these files with numbers in it. Only three kinds of word come from
   outside, a graphics card's name, a drive's kind of file system and the
   file name of what sits in the game's memory, and each goes
   through outside_words, which lets plain letters and digits through and
   leaves out a name with a user's or the computer's name, a folder or an
   address in it.

   How it runs. Each part runs in a process of its own: the program starts
   itself again with "--part NAME", and the part writes its results to a
   pipe. So a driver that crashes ends its own part only, and the text
   says so. A part that does not come back in its time ends itself, by a
   thread it started first; nothing is ended from outside. The parts use
   the port's own code where the question is about it: the runtime's hold
   on the fixed places of the game's memory, taken before main as in the
   game, with the same new start when something sits in one
   (port/runtime/places_windows.c), the two views of the graphics memory,
   the host layer's files, folder lock and clocks, the system's sound calls
   and the network's host part.

   What it does to the PC: the folder in which the game has its saves
   (saves_folder) gets some files for a moment, and goes again when it was
   not there before; half a second of silence is played; sockets are opened
   for this PC alone, so no firewall asks; a microphone is counted, never
   opened; the game's files are opened, and what is in them only the game's
   own program looks at (look_at_copy), whose words on it stay in the
   window. The two files of the films' decoder are loaded as the game loads
   them. The game's own program is
   started three times for its look at the folder of the game's files
   (HALO2_PORT_DATA_CHECK, port/link/data_folder.c), which ends before the
   game begins. Of Windows's settings three are read and none is changed:
   the microphone's switches, the protected folders' and the firewall's
   rules for the game's program. Of the last game's log.txt and window.txt
   lines are counted; no word of them is given.

   The list for a person (by-hand.txt) has items that not every PC needs,
   such as the one on two displays: a part that sees so names the item
   (needless), and the text ends with their numbers.

   Settings for the test (pc_check_test.py): HALO2_PORT_SOUND_WINDOWS_LIBRARY,
   HALO2_PORT_SOUND_MUSIC_LIBRARY and HALO2_PORT_GAMEPAD_LIBRARY name other
   libraries, as for the game;
   PORT_PC_CHECK_GRAPHICS names another graphics loader;
   PORT_PC_CHECK_NETWORK is "none" (no network), "refused" (no socket),
   "two" (two networks) or "tunnel" (the one that leads out is a tunnel);
   PORT_PC_CHECK_REGISTRY is a file read in place of Windows's settings,
   a line "HKCU|key|name|text" for each; PORT_PC_CHECK_PC has words for
   other things of a PC (stands_in); PORT_PC_CHECK_SECONDS sets every
   part's time; PORT_PC_CHECK_NAME is one more name of the user's
   (report.c). A text file made with one of them says so. The test's own
   libraries and programs are in pc_check_stand_ins.c.

   Its files. This one has the program, the list of the parts and the text;
   pc_check_base.c what every part needs; pc_check_pc.c, pc_check_devices.c,
   pc_check_network.c and pc_check_music.c the parts; pc_check.h what they
   share. */

#include "pc_check.h"
#include "../host_memory.h"
#include "new_process.h"
#include "report.h"

/* ---- the list of parts ---- */

struct part
{
	const char *name, *heading, *items;
	int seconds;
	void (*run)(void);
};

/* items: the numbers in port/README.md's list; a part without a heading
   goes on under the one before */
static const struct part parts[] = {
	{"system", "Windows", "1, 2", 30, part_system},
	{"memory", "The game's fixed memory", "1", 30, part_memory},
	{"program", "The game's program", "5", 30, part_program},
	{"start", NULL, "1", 90, part_start},
	{"last", "The last game", "1, 11, 15", 30, part_last},
	{"data", "Your copy of the game's files", "10", 120, part_data},
	{"drives", "The folder for saves and settings", "2, 3, 4, 5", 120, part_drives},
	{"lock", NULL, "23", 60, part_lock},
	{"clock", "Keeping time", "6", 60, part_clock},
	{"break", "The text window", "8", 40, part_break},
	{"graphics", "The graphics card", "", 60, part_graphics},
	{"sound", "Sound", "11, 12, 13", 40, part_sound},
	{"music", NULL, "", 30, part_music},
	{"microphone", NULL, "", 30, part_microphone},
	{"gamepads", "Gamepads and keyboards", "9, 22", 30, part_gamepads},
	{"keyboards", NULL, "", 30, part_keyboards},
	{"network", "Network", "14, 15, 16", 60, part_network},
	{"displays", "Displays", "17, 21", 30, part_displays},
	/* parts of a part */
	{"lock-holder", "", "", 10, part_lock_holder},
	{"break-self", "", "", 10, part_break_self},
};
#define PARTS (sizeof(parts) / sizeof(parts[0]))
#define SHOWN_PARTS (PARTS - 2)

static int part_seconds(const struct part *part)
{
	const char *set = port_setting("PORT_PC_CHECK_SECONDS");
	int seconds = set && *set ? atoi(set) : 0;
	return seconds > 0 ? seconds : part->seconds;
}

/* ends the part when its time is over */
static void *watch(void *argument)
{
	int seconds = (int)(intptr_t)argument;
	pause_ms(seconds * 1000L);
	TerminateProcess(GetCurrentProcess(), STATUS_TOO_LONG);
	return NULL;
}

static int do_part(const char *name)
{
	size_t i;
	for (i = 0; i < PARTS; i++)
		if (!strcmp(parts[i].name, name))
		{
			pthread_t thread;
			if (pthread_create(&thread, NULL, watch, (void *)(intptr_t)part_seconds(&parts[i])) == 0)
				pthread_detach(thread);
			parts[i].run();
			return 0;
		}
	return 2;
}

/* runs a part in a process of its own, with what it prints in text (its
   errors go nowhere: they may name folders): 0 with its status, 1 when it
   had not ended seconds after its own time, -1 when it could not be
   started. text grows while the part runs */
int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds)
{
	static const char option[] = "\" --part ";
	port_wide program[1024], line[1200];
	struct port_start_up start;
	struct port_process process;
	struct timespec began;
	unsigned long there;
	size_t length, used = 0, i, plain = 0;
	int ends[2], errors, answer = -1, last = 0;
	text[0] = 0;
	*status = 0;
	length = GetModuleFileNameW(NULL, program, 1024);
	if (!length || length >= 1024 || _pipe(ends, 0x10000, 0x8000 | O_CLOEXEC) != 0)
		return -1;
	errors = open("NUL", O_WRONLY);
	line[0] = '"';
	memcpy(line + 1, program, length * sizeof(port_wide));
	for (i = 0; option[i]; i++)
		line[1 + length + i] = (unsigned char)option[i];
	length += 1 + i;
	for (i = 0; name[i]; i++)
		line[length + i] = (unsigned char)name[i];
	line[length + i] = 0;
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	start.flags = START_USES_HANDLES;
	start.output = (void *)_get_osfhandle(ends[1]);
	start.errors = errors >= 0 ? (void *)_get_osfhandle(errors) : NULL;
	SetHandleInformation(start.output, HANDLE_INHERITED, HANDLE_INHERITED);
	if (start.errors)
		SetHandleInformation(start.errors, HANDLE_INHERITED, HANDLE_INHERITED);
	if (CreateProcessW(program, line, NULL, NULL, 1, strcmp(name, "break-self") ? 0 : NO_WINDOW, NULL, NULL, &start, &process))
	{
		answer = 1;
		clock_gettime(CLOCK_MONOTONIC, &began);
		while (milliseconds_since(&began) < (seconds + 10) * 1000L)
		{
			/* the status first, so what it printed last is still read */
			last = GetExitCodeProcess(process.process, status) && *status != STILL_RUNNING;
			for (there = 0; PeekNamedPipe((void *)_get_osfhandle(ends[0]), NULL, 0, NULL, &there, NULL) && there;)
			{
				char more[512];
				int got = _read(ends[0], more, there < sizeof(more) ? there : sizeof(more));
				if (got <= 0)
					break;
				if ((size_t)got > size - 1 - used)
					got = (int)(size - 1 - used);
				memcpy(text + used, more, (size_t)got);
				used += (size_t)got;
				text[used] = 0;
			}
			if (last)
			{
				answer = 0;
				break;
			}
			pause_ms(5);
		}
		NtClose(process.process);
		NtClose(process.thread);
	}
	close(ends[0]);
	close(ends[1]);
	if (errors >= 0)
		close(errors);
	/* the part's lines end in Windows's way; the report has its own */
	for (i = 0; i < used; i++)
		if (text[i] != '\r')
			text[plain++] = text[i];
	text[plain] = 0;
	return answer;
}

/* ---- the text ---- */

static char report[65536], wrong[32768], aloud[16384];
static size_t report_used, wrong_used, aloud_used;
static unsigned long counts[4]; /* passed, not passed, to know, not checked */
/* the items of the list for a person this PC does not need, a bit each */
static unsigned long spared;

static void add(char *to, size_t size, size_t *used, const char *text)
{
	size_t length = strlen(text);
	if (*used + length + 1 > size)
		length = size - 1 - *used;
	memcpy(to + *used, text, length);
	*used += length;
	to[*used] = 0;
}

/* words in lines of at most 96 letters, the ones after the first under the
   first's text */
static void add_wrapped(char *to, size_t size, size_t *used, const char *label, const char *text)
{
	const size_t indent = 17, width = 96;
	char line[128];
	size_t at;
	at = (size_t)snprintf(line, sizeof(line), "  %-15s", label);
	while (*text)
	{
		size_t word = 0;
		while (text[word] && text[word] != ' ')
			word++;
		if (word > width - indent)
			word = width - indent;
		if (at > indent && at + 1 + word > width)
		{
			line[at] = 0;
			add(to, size, used, line);
			add(to, size, used, "\n");
			memset(line, ' ', indent);
			at = indent;
		}
		if (at > indent)
			line[at++] = ' ';
		memcpy(line + at, text, word);
		at += word;
		text += word;
		while (*text == ' ')
			text++;
	}
	line[at] = 0;
	add(to, size, used, line);
	add(to, size, used, "\n");
}

/* the words for the window alone (ALOUD), in lines of 96 letters where the
   folders' names leave it: no name is cut in two */
static void add_aloud(const char *text)
{
	size_t at = 0, word;
	add(aloud, sizeof(aloud), &aloud_used, "\n");
	for (; *text; text += word)
	{
		char part[2400];
		while (*text == ' ')
			text++;
		word = up_to(text, " ");
		if (word >= sizeof(part))
			word = sizeof(part) - 1;
		snprintf(part, sizeof(part), "%s%.*s", !at ? "  " : at + 1 + word > 96 ? "\n  " : " ", (int)word, text);
		at = !at || at + 1 + word > 96 ? 2 + word : at + 1 + word;
		add(aloud, sizeof(aloud), &aloud_used, part);
	}
	add(aloud, sizeof(aloud), &aloud_used, "\n");
}

static void tell(char kind, const char *text)
{
	static const char *const labels[] = {"passed", "DID NOT PASS", "to know", "not checked"};
	const char *place = strchr("PFNS", kind);
	size_t before = report_used;
	int which = place ? (int)(place - "PFNS") : 2;
	counts[which]++;
	add_wrapped(report, sizeof(report), &report_used, labels[which], text);
	if (kind == FAILED)
		add_wrapped(wrong, sizeof(wrong), &wrong_used, "", text);
	fputs(report + before, stdout);
	fflush(stdout);
}

/* a part's lines, and how it ended when that was not by itself; the
   number of results it gave */
static void tell_part(const struct part *part, char *text, int answer, unsigned long status)
{
	char line[256], *at = text, *end;
	int own_status = strcmp(part->name, "memory") == 0 && status == 1;
	while (at && *at)
	{
		end = strchr(at, '\n');
		if (end)
			*end = 0;
		if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && strlen(at) > sizeof(RESULT_MARK) + 1 &&
			at[sizeof(RESULT_MARK) - 1] == NEEDLESS)
			spared |= 1ul << (atoi(at + sizeof(RESULT_MARK) + 1) & 31);
		else if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && at[sizeof(RESULT_MARK) - 1] == ALOUD)
			add_aloud(at + sizeof(RESULT_MARK) + 1);
		else if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1) && strlen(at) > sizeof(RESULT_MARK) + 1 &&
			at[sizeof(RESULT_MARK) - 1] != AGAIN)
			tell(at[sizeof(RESULT_MARK) - 1], at + sizeof(RESULT_MARK) + 1);
		at = end ? end + 1 : NULL;
	}
	if (answer < 0)
		tell(FAILED, "This part could not be started: a virus scanner may stop programs that start others.");
	else if (answer > 0 || status == STATUS_TOO_LONG)
	{
		snprintf(line, sizeof(line), "This part did not come back in %d s: what it asked of Windows or of a driver does not answer.",
			part_seconds(part));
		tell(FAILED, line);
	}
	else if (status && !own_status)
	{
		snprintf(line, sizeof(line), "This part ended at a fault (status %lx) in what it asked of Windows or of a driver.", status);
		tell(FAILED, line);
	}
}

/* the starts in which a place was taken at first (AGAIN): how many, the
   most new starts one of them made, and by what in the first of them */
static struct
{
	int starts, most;
	char who[120];
} taken_at_first;

static void note_again(const char *text)
{
	const char *at = strstr(text, RESULT_MARK), *who, *end;
	int times;
	for (; at; at = strstr(at + 1, RESULT_MARK))
	{
		const char *kind = at + sizeof(RESULT_MARK) - 1;
		if (kind[0] != AGAIN || kind[1] != ' ')
			continue;
		times = atoi(kind + 2);
		who = strchr(kind + 2, ' ');
		end = strchr(kind, '\n');
		if (!taken_at_first.starts++ && who && end > who)
			snprintf(taken_at_first.who, sizeof(taken_at_first.who), "%.*s", (int)(end - who - 1), who + 1);
		if (times > taken_at_first.most)
			taken_at_first.most = times;
	}
}

struct one_start
{
	char text[700];
	unsigned long status;
	int answer;
};

static void *start_once(void *argument)
{
	struct one_start *start = argument;
	start->answer = run_part("memory", start->text, sizeof(start->text), &start->status, 30);
	return NULL;
}

/* nine more starts, side by side: each process has a layout of its own.
   The first failure of all ten is told in full */
static void ten_starts(const struct part *part, int first)
{
	static struct one_start starts[9];
	char line[500];
	pthread_t threads[9];
	int good = first, told = !first, i;
	for (i = 0; i < 9; i++)
	{
		starts[i].answer = -1;
		if (pthread_create(&threads[i], NULL, start_once, &starts[i]) != 0)
			threads[i] = 0;
	}
	for (i = 0; i < 9; i++)
	{
		if (threads[i])
			pthread_join(threads[i], NULL);
		note_again(starts[i].text);
		if (starts[i].answer == 0 && starts[i].status == 0)
			good++;
		else if (!told)
		{
			told = 1;
			tell_part(part, starts[i].text, starts[i].answer, starts[i].status);
		}
	}
	snprintf(line, sizeof(line), good == 10 ? "%d of 10 starts got the game's memory and the graphics memory where they must be." :
		"Only %d of 10 starts got the game's memory and the graphics memory where they must be: the game may need several "
		"starts.", good);
	tell(good == 10 ? PASSED : FAILED, line);
	if (!taken_at_first.starts)
		return;
	snprintf(line, sizeof(line), "In %d of the 10 something was in one of these places first (%s), and the program started again "
		"by itself until it had them, %d time%s at most. The game does the same, so there is nothing to do.", taken_at_first.starts,
		taken_at_first.who, taken_at_first.most, taken_at_first.most == 1 ? "" : "s");
	tell(TO_KNOW, line);
}

/* the report with Windows's line ends, whole or not at all; 0, or -1 */
static int write_report(const char *path)
{
	FILE *file = fopen(path, "wb");
	const char *at = report, *end;
	int good = file != NULL;
	if (!file)
		return -1;
	while ((end = strchr(at, '\n')) != NULL)
	{
		good &= fwrite(at, 1, (size_t)(end - at), file) == (size_t)(end - at) && fwrite("\r\n", 1, 2, file) == 2;
		at = end + 1;
	}
	good &= fclose(file) == 0;
	return good ? 0 : -1;
}

/* the check's text alone, or with the logs and the rest (report.c) */
static int write_text_file(const char *path, int whole)
{
	char own[PATH_ROOM], image[PATH_ROOM + 300];
	if (!whole)
		return write_report(path);
	if (own_folder(own, sizeof(own)) != 0)
		*own = 0;
	find_image(image, sizeof(image));
	return port_report_write(path, own, image, report);
}

/* the console's window is this program's alone, as after a double click: it
   would close with the last line unread. (A program that has its places by
   a new start is two processes: the first one waits for this one.) */
static void wait_for_enter(void)
{
	unsigned long list[4], own = 1;
	char key;
	int count, i, held = 1;
	const struct port_host_place *places = port_host_places(&count);
	for (i = 0; i < count; i++)
		held &= places[i].held;
	if (held && port_host_places_again(NULL))
		own = 2;
	if (GetConsoleProcessList(list, 4) != own)
		return;
	printf("\nPress Enter to close this window.");
	fflush(stdout);
	_read(0, &key, 1);
}

/* a line of the text file that the screen shows too */
static void say(const char *text)
{
	add(report, sizeof(report), &report_used, text);
	fputs(text, stdout);
	fflush(stdout);
}

/* what this program knows and its parts, each a program of its own, are to know:
   where the settings file is, whose values are in the environment by now, and
   the folder that was dropped onto this program */
static void settings_for_the_parts(const char *copy)
{
	static char file[PATH_ROOM + 64], data[PATH_ROOM + 32];
	_putenv("HALO2_PORT_FILE_FIRST=");
	if (!port_setting("HALO2_PORT_SETTINGS_FILE") && *port_settings_file())
	{
		snprintf(file, sizeof(file), "HALO2_PORT_SETTINGS_FILE=%s", port_settings_file());
		_putenv(file);
	}
	if (copy)
	{
		snprintf(data, sizeof(data), "HALO2_PORT_DRIVE_D=%s", copy);
		_putenv(data);
	}
}

static void say_what_this_is(void)
{
	static const char *const stand_ins[] = {"HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_SOUND_MUSIC_LIBRARY", "HALO2_PORT_GAMEPAD_LIBRARY",
		"PORT_PC_CHECK_GRAPHICS", "PORT_PC_CHECK_NETWORK", "PORT_PC_CHECK_SECONDS", "PORT_PC_CHECK_REGISTRY",
		"PORT_PC_CHECK_PC"};
	size_t i;
	say("What check-pc.exe found on this PC, for the game's port (text form 1)\n\n"
		"This file holds no name of a user or of this PC, no network address, no folder's name and\n"
		"nothing out of the game's files, so it can be sent as it is. The numbers in brackets are\n"
		"those of the list in port/README.md.\n");
	for (i = 0; i < sizeof(stand_ins) / sizeof(stand_ins[0]); i++)
		if (port_setting(stand_ins[i]))
		{
			say("\nA test of the check itself: a part of this PC was replaced by a stand-in.\n");
			return;
		}
}

static void run_parts(void)
{
	static char text[16384];
	unsigned long status;
	char line[300];
	size_t i;
	for (i = 0; i < SHOWN_PARTS; i++)
	{
		int answer;
		if (parts[i].heading)
		{
			snprintf(line, sizeof(line), *parts[i].items ? "\n%s [%s]\n" : "\n%s\n", parts[i].heading, parts[i].items);
			say(line);
		}
		answer = run_part(parts[i].name, text, sizeof(text), &status, part_seconds(&parts[i]));
		note_again(text); /* (tell_part cuts the text up) */
		tell_part(&parts[i], text, answer, status);
		if (!strcmp(parts[i].name, "memory"))
			ten_starts(&parts[i], answer == 0 && status == 0);
	}
}

static void say_in_short(void)
{
	char line[300];
	snprintf(line, sizeof(line), "\nIn short: %lu passed, %lu did not pass, %lu to know, %lu not checked.\n", counts[0], counts[1],
		counts[2], counts[3]);
	say(line);
	if (counts[1])
	{
		say("What did not pass:\n");
		say(wrong);
	}
	if (spared)
	{
		int length = snprintf(line, sizeof(line), "Of the list for you, by-hand.txt, these have nothing to show on this PC now:"), n;
		const char *between = " ";
		for (n = 1; n < 32; n++)
			if (spared >> n & 1)
			{
				length += snprintf(line + length, sizeof(line) - length, "%s%d", between, n);
				between = ", ";
			}
		say(line);
		say(".\n");
	}
}

/* the text into its file, NAME, beside this program or else in the temporary
   folder, and where it is: 0 when it could be written to neither. WHOLE: with
   the logs, the settings and the build (make-report.cmd) */
static int write_and_say_where(const char *name, int whole)
{
	const char *temporary = getenv("TEMP");
	char folder[PATH_ROOM], path[PATH_ROOM + 32];
	int beside = 0, in_temporary = 0;
	if (own_folder(folder, sizeof(folder)) == 0)
	{
		snprintf(path, sizeof(path), "%s\\%s", folder, name);
		beside = write_text_file(path, whole) == 0;
	}
	if (!beside && temporary && *temporary && snprintf(path, sizeof(path), "%s\\%s", temporary, name) < (int)sizeof(path))
		in_temporary = write_text_file(path, whole) == 0;
	if (whole && (beside || in_temporary))
		printf("\nAll of this, the last two games' logs, your settings and the build are in the file report.txt,\n%s.\n"
			"Your name, your folders, network addresses and serial numbers were left out. Open it and read it, if\n"
			"you like, before you send it. That is the file to send.\n", beside ? "beside this program" :
			"in your temporary folder (this program's own folder cannot be written to): type %TEMP% in the\n"
			"Explorer's address line to get there");
	else
		printf(beside ? "\nAll of this is in the file %s, beside this program. That is the file to send.\n" :
			in_temporary ? "\nAll of this is in the file %s in your temporary folder (this program's own folder cannot be\n"
				"written to): type %%TEMP%% in the Explorer's address line to get there. That is the file to send.\n" :
			"\nThe text file, %s, could not be written, neither beside this program nor in the temporary folder.\n", name);
	fflush(stdout);
	return beside || in_temporary;
}

/* for the window alone: what a person can look at, how to play, and what is
   wrong with the player's copy of the game */
static void say_what_comes_next(void)
{
	char folder[PATH_ROOM], path[PATH_ROOM + 300];
	printf("What only a person can see is listed in by-hand.txt, a line for each.\n");
	if (own_folder(folder, sizeof(folder)) == 0 && find_image(path, sizeof(path)) > 0)
		printf(start_file_makes_drives(folder) ?
			"\n%s\ndrag the folder that holds the game's own maps folder onto play.cmd, beside this program.\n%s" :
			"\n%s\ndouble-click halo2-port.exe, beside this program. The first time it asks for your copy of the game.\n%s",
			counts[1] ? "To play, first put right what did not pass, where you can. Then" : "To play,",
			"At the game's title press Escape (the gamepad's start button). Then the arrow keys move,\n"
			"Enter chooses (A) and Backspace goes back (B). A new profile's name is picked on the\n"
			"screen's own keyboard; Escape there takes the name offered.\n");
	fflush(stdout);
	if (aloud_used)
	{
		/* (the names in it are in the program's own letters, UTF-8) */
		if (GetACP() == 65001)
			SetConsoleOutputCP(65001);
		printf("\nWhat is wrong with your copy of the game's files (this part is not in pc-check.txt):\n%s", aloud);
		fflush(stdout);
	}
}

int __cdecl main(int count, char **words)
{
	const int whole = count > 1 && !strcmp(words[1], "--report");
	const char *copy = count > 1 + whole ? words[1 + whole] : NULL;
	int written;
	if (count == 3 && !strcmp(words[1], "--part"))
		return do_part(words[2]);
	if (whole)
	{
		char own[PATH_ROOM], saves[PATH_ROOM];
		if (own_folder(own, sizeof(own)) != 0)
			*own = 0;
		if (saves_folder(saves, sizeof(saves)) < 0)
			*saves = 0;
		port_report_begin(own, saves);
	}
	settings_for_the_parts(copy);
	say_what_this_is();
	run_parts();
	say_in_short();
	written = write_and_say_where(whole ? "report.txt" : "pc-check.txt", whole);
	if (!whole)
		say_what_comes_next();
	wait_for_enter();
	return !written ? 2 : counts[1] && !whole ? 1 : 0;
}
