/* port/runtime/windows/pc_check.c: check-pc.exe, the first thing a player
   starts on a Windows PC. It looks at what the port needs from the PC and
   could not be seen under Wine (port/docs/windows_by_hand.md, "What only a Windows PC
   can show"). It shows what passes and what fails and writes the results
   to pc-check.txt beside the program or in the temporary folder. The player
   can send this short file. Messages that name the player's folders appear
   only on the screen.
   port/runtime/pc_check.py builds it and pc_check_test.py tests it.

       check-pc.exe             with a double click, or
       check-pc.exe C:\copy     with the folder that holds the game's own
                                maps folder (or drag it onto the file)
       check-pc.exe --report    the same check, and with its text the last
                                games' logs, the settings and the build in
                                one file to send, report.txt (report.c).
                                make-report.cmd, a double click, does this

   Without an argument it tries HALO2_PORT_DRIVE_D, then a copy beside
   this program, then the saved path (choose_copy in pc_check_game.c).

   Each part runs in a process of its own, "--part NAME", and writes its
   results to a pipe. port/runtime/docs/checks_and_report.md, "How the check
   works", has what the text file may hold, what the check does to the PC,
   and the settings for its test.

   Start at main. For a normal check, run_parts goes through the list of
   parts and collects their results. With --part, do_part runs the named
   check in this process.

   This file also holds the list of parts and builds the text of the check.
   pc_check_base.c supplies the functions the parts share. The other
   pc_check_*.c files hold the parts and the test's stand-ins. pc_check.h
   holds their shared declarations. */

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

/* items: the numbers in port/docs/windows_by_hand.md's list; a part without a heading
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
	/* run_parts skips the helpers. Other parts start them with --part. Keep these last. */
	{"lock-holder", "", "", 10, part_lock_holder},
	{"break-self", "", "", 10, part_break_self},
};
#define PARTS (sizeof(parts) / sizeof(parts[0]))
#define HELPER_PARTS 2
#define SHOWN_PARTS (PARTS - HELPER_PARTS)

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

enum { PROGRAM_ROOM = 1024 };

/* Build the command for a named part, quoting the program path in case it contains spaces. */
static void build_part_command(port_wide *line, const port_wide *program, size_t length, const char *name)
{
	static const char option[] = "\" --part ";
	size_t i;
	line[0] = '"';
	memcpy(line + 1, program, length * sizeof(port_wide));
	length++;
	for (i = 0; option[i]; i++)
		line[length++] = (unsigned char)option[i];
	while (*name)
		line[length++] = (unsigned char)*name++;
	line[length] = 0;
}

/* Returns the system's handle of an open file, which a new process may now inherit, or NULL for -1. */
static void *inheritable_handle(int file)
{
	void *handle = file >= 0 ? (void *)_get_osfhandle(file) : NULL;
	if (handle)
		SetHandleInformation(handle, HANDLE_INHERITABLE, HANDLE_INHERITABLE);
	return handle;
}

void prepare_handles(struct port_start_up *start, int input, int output, int errors)
{
	memset(start, 0, sizeof(*start));
	start->size = sizeof(*start);
	start->flags = START_USES_HANDLES;
	start->input = inheritable_handle(input);
	start->output = inheritable_handle(output);
	start->errors = inheritable_handle(errors);
}

/* of the text that run_part writes, which another thread may look at (part_has_said) */
static pthread_mutex_t text_lock = PTHREAD_MUTEX_INITIALIZER;

int part_has_said(const char *text, const char *word)
{
	int said;
	pthread_mutex_lock(&text_lock);
	said = strstr(text, word) != NULL;
	pthread_mutex_unlock(&text_lock);
	return said;
}

struct part_output
{
	char *text;
	size_t size, used;
};

/* Drain all available bytes even when the text buffer is full, so the child can finish writing. */
static void drain_pipe(int pipe, struct part_output *out)
{
	unsigned long there = 0;
	while (PeekNamedPipe((void *)_get_osfhandle(pipe), NULL, 0, NULL, &there, NULL) && there)
	{
		char more[512];
		int got = _read(pipe, more, there < sizeof(more) ? there : sizeof(more));
		if (got <= 0)
			break;
		if ((size_t)got > out->size - 1 - out->used)
			got = (int)(out->size - 1 - out->used);
		pthread_mutex_lock(&text_lock);
		memcpy(out->text + out->used, more, (size_t)got);
		out->used += (size_t)got;
		out->text[out->used] = 0;
		pthread_mutex_unlock(&text_lock);
	}
}

/* Collect the part's output and return 0 when the parent gets its exit status.
   Return 1 if the parent still has no exit status after the supplied number
   of seconds plus ten seconds. */
static int collect_output(void *process, int pipe, struct part_output *out, unsigned long *status, int seconds)
{
	struct timespec began;
	clock_gettime(CLOCK_MONOTONIC, &began);
	while (milliseconds_since(&began) < (seconds + 10) * 1000L)
	{
		/* Check for exit first so we drain the pipe after the child's last write. */
		int exited = GetExitCodeProcess(process, status) && *status != STILL_RUNNING;
		drain_pipe(pipe, out);
		if (exited)
			return 0;
		pause_ms(5);
	}
	return 1;
}

/* Remove carriage returns in place before the report adds its own line endings. */
static void remove_carriage_returns(char *text, size_t used)
{
	size_t i, plain = 0;
	pthread_mutex_lock(&text_lock);
	for (i = 0; i < used; i++)
		if (text[i] != '\r')
			text[plain++] = text[i];
	text[plain] = 0;
	pthread_mutex_unlock(&text_lock);
}

/* Run one part and return 0 with its status, including STATUS_TOO_LONG if its own timer ends it.
   Return 1 if the parent times out or -1 if the part could not start.
   The lock check looks at text while its helper is still running (part_has_said). */
int run_part(const char *name, char *text, size_t size, unsigned long *status, int seconds)
{
	port_wide program[PROGRAM_ROOM], line[1200];
	struct port_start_up start;
	struct port_process process;
	struct part_output out = {text, size, 0};
	int ends[2], errors, answer = -1;
	size_t length;
	pthread_mutex_lock(&text_lock);
	text[0] = 0;
	pthread_mutex_unlock(&text_lock);
	*status = 0;
	length = GetModuleFileNameW(NULL, program, PROGRAM_ROOM);
	if (!length || length >= PROGRAM_ROOM || _pipe(ends, 0x10000, PORT_O_BINARY | O_CLOEXEC) != 0)
		return -1;
	errors = open("NUL", O_WRONLY);
	build_part_command(line, program, length, name);
	prepare_handles(&start, -1, ends[1], errors); /* (the errors go nowhere: they may name folders) */
	if (CreateProcessW(program, line, NULL, NULL, 1, strcmp(name, "break-self") ? 0 : NO_WINDOW, NULL, NULL, &start, &process))
	{
		answer = collect_output(process.process, ends[0], &out, status, seconds);
		NtClose(process.process);
		NtClose(process.thread);
	}
	close(ends[0]);
	close(ends[1]);
	if (errors >= 0)
		close(errors);
	remove_carriage_returns(text, out.used);
	return answer;
}

/* ---- the text ---- */

static char report[65536], wrong[32768], aloud[16384];
static size_t report_used, wrong_used, aloud_used;
enum { COUNT_PASSED, COUNT_FAILED, COUNT_TO_KNOW, COUNT_NOT_CHECKED, RESULT_KINDS };
static unsigned long counts[RESULT_KINDS];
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

enum { REPORT_WIDTH = 96 };

/* Adds a line of the report, wrapped at REPORT_WIDTH, with its further lines under the first one's text. A word that is
   longer than a line is split. (The window's own words are never split: add_aloud.) */
static void add_wrapped(char *to, size_t size, size_t *used, const char *label, const char *text)
{
	const size_t indent = 17;
	char line[128];
	size_t at;
	at = (size_t)snprintf(line, sizeof(line), "  %-15s", label);
	while (*text)
	{
		size_t word = strcspn(text, " ");
		if (word > REPORT_WIDTH - indent)
			word = REPORT_WIDTH - indent;
		if (at > indent && at + 1 + word > REPORT_WIDTH)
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

/* the words for the window alone (ALOUD), in lines of REPORT_WIDTH bytes
   where the folders' names leave it: a line breaks only at a space */
static void add_aloud(const char *text)
{
	size_t at = 0, word;
	add(aloud, sizeof(aloud), &aloud_used, "\n");
	for (; *text; text += word)
	{
		char part[2400];
		int new_line;
		while (*text == ' ')
			text++;
		word = strcspn(text, " ");
		if (word >= sizeof(part))
			word = sizeof(part) - 1;
		new_line = at + 1 + word > REPORT_WIDTH;
		snprintf(part, sizeof(part), "%s%.*s", !at ? "  " : new_line ? "\n  " : " ", (int)word, text);
		at = !at || new_line ? 2 + word : at + 1 + word;
		add(aloud, sizeof(aloud), &aloud_used, part);
	}
	add(aloud, sizeof(aloud), &aloud_used, "\n");
}

static void tell(char kind, const char *text)
{
	static const char *const labels[RESULT_KINDS] = {
		[COUNT_PASSED] = "passed", [COUNT_FAILED] = "DID NOT PASS",
		[COUNT_TO_KNOW] = "to know", [COUNT_NOT_CHECKED] = "not checked"};
	static const char codes[RESULT_KINDS] = {
		[COUNT_PASSED] = PASSED, [COUNT_FAILED] = FAILED, [COUNT_TO_KNOW] = TO_KNOW, [COUNT_NOT_CHECKED] = NOT_CHECKED};
	const char *place = memchr(codes, kind, sizeof(codes));
	size_t before = report_used;
	int which = place ? (int)(place - codes) : COUNT_TO_KNOW;
	counts[which]++;
	add_wrapped(report, sizeof(report), &report_used, labels[which], text);
	if (kind == FAILED)
		add_wrapped(wrong, sizeof(wrong), &wrong_used, "", text);
	fputs(report + before, stdout);
	fflush(stdout);
}

/* a part's lines, and how it ended when that was not by itself.
   Cuts the text up into lines */
static void tell_part(const struct part *part, char *text, int answer, unsigned long status)
{
	char line[256], *at = text, *end;
	const int memory_failure_already_reported = strcmp(part->name, "memory") == 0 && status == 1;
	while (at && *at)
	{
		end = strchr(at, '\n');
		if (end)
			*end = 0;
		if (!strncmp(at, RESULT_MARK, sizeof(RESULT_MARK) - 1))
		{
			/* A code and one space precede the message. Only ALOUD can be empty. */
			const char *code = at + sizeof(RESULT_MARK) - 1;
			const char *message = *code && code[1] ? code + 2 : "";
			if (*code == ALOUD)
				add_aloud(message);
			else if (*message && *code == NEEDLESS)
				spared |= 1ul << (atoi(message) & 31);
			else if (*message && *code != AGAIN)
				tell(*code, message);
		}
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
	else if (status && !memory_failure_already_reported)
	{
		snprintf(line, sizeof(line), "This part ended at a fault (status %lx) in what it asked of Windows or of a driver.", status);
		tell(FAILED, line);
	}
}

/* the successful memory checks in which a place was taken at first (AGAIN):
   how many, the most new starts one of them made, and by what in the first of them */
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
		if (!taken_at_first.starts++ && who && end && end > who)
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

/* Runs nine more memory checks in parallel and reports how many of the ten
   starts succeed. Each process has its own memory layout. The caller reports
   the first start and passes 1 for first on success or 0 on failure.
   Only the first failure of the ten gets a full report. */
static void ten_starts(const struct part *part, int first)
{
	enum { TOTAL_STARTS = 10, EXTRA_STARTS = TOTAL_STARTS - 1 };
	static struct one_start starts[EXTRA_STARTS];
	char line[500];
	pthread_t threads[EXTRA_STARTS];
	int good = first, told = !first, i;
	for (i = 0; i < EXTRA_STARTS; i++)
	{
		starts[i].answer = -1;
		if (pthread_create(&threads[i], NULL, start_once, &starts[i]) != 0)
			threads[i] = 0;
	}
	for (i = 0; i < EXTRA_STARTS; i++)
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
	snprintf(line, sizeof(line), good == TOTAL_STARTS ? "%d of %d starts got the game's memory and the graphics memory where they must be." :
		"Only %d of %d starts got the game's memory and the graphics memory where they must be: the game may need several "
		"starts.", good, TOTAL_STARTS);
	tell(good == TOTAL_STARTS ? PASSED : FAILED, line);
	if (!taken_at_first.starts)
		return;
	snprintf(line, sizeof(line), "In %d of the %d something was in one of these places first (%s), and the program started again "
		"by itself until it had them, %d time%s at most. The game does the same, so there is nothing to do.", taken_at_first.starts,
		TOTAL_STARTS, taken_at_first.who, taken_at_first.most, taken_at_first.most == 1 ? "" : "s");
	tell(TO_KNOW, line);
}

/* the report with Windows's line ends; 0, or -1, which may leave part of it */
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
	if (port_host_program_folder(own, sizeof(own)) != 0)
		*own = 0;
	find_image(image, sizeof(image));
	return port_report_write(path, own, image, report);
}

/* Waits for Enter if this program has the console window to itself.
   After a double click the window would otherwise close before the player
   could read the last line. An Enter from before the prompt does not
   count: the window keeps what is typed during the parts. If the program restarts to get its fixed memory
   addresses, count both processes. The first waits for this one. */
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
	FlushConsoleInputBuffer((void *)_get_osfhandle(0));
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
   the folder, disc image or default.xbe given on the command line */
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
		"those of port/docs/windows_by_hand.md in the source.\n");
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
	snprintf(line, sizeof(line), "\nIn short: %lu passed, %lu did not pass, %lu to know, %lu not checked.\n",
		counts[COUNT_PASSED], counts[COUNT_FAILED], counts[COUNT_TO_KNOW], counts[COUNT_NOT_CHECKED]);
	say(line);
	if (counts[COUNT_FAILED])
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
	if (port_host_program_folder(folder, sizeof(folder)) == 0)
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
	char path[PATH_ROOM + 300];
	printf("What only a person can see is listed in by-hand.txt, a line for each.\n");
	if (find_image(path, sizeof(path)) > 0)
		printf("\n%s\ndouble-click halo2-port.exe, beside this program. The first time it asks for your copy of the game.\n%s",
			counts[COUNT_FAILED] ? "To play, first put right what did not pass, where you can. Then" : "To play,",
			"At the game's title press Escape (the gamepad's start button). Then the arrow keys move,\n"
			"Enter chooses (A) and Backspace goes back (B). A new profile's name is picked on the\n"
			"screen's own keyboard; Escape there takes the name offered.\n");
	fflush(stdout);
	if (aloud_used)
	{
		/* The folder names use the program's code page. */
		if (GetACP() == UTF_8)
			SetConsoleOutputCP(UTF_8);
		printf("\nWhat is wrong with your game's files (this part is not in pc-check.txt):\n%s", aloud);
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
		if (port_host_program_folder(own, sizeof(own)) != 0)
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
	return !written ? 2 : counts[COUNT_FAILED] && !whole ? 1 : 0;
}
