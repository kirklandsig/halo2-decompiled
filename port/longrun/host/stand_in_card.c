/* This test library makes a sound card disappear on request, ends the game
   during a save, or signs the user out of Windows. It uses the sound test's
   stand-in for the host's sound library (port/sound/outputs_test_host.h).
   starts/stand_ins.py builds it as the Linux sound server's library and, with
   STAND_IN_WAVE, as the wave library of the Windows program.

   The asking is done by a file, whose name is in STAND_IN_CARD_ASK. It is
   looked for at each write of sound and removed once it is read. It says
   one of these:

   MS SPEAKERS     the card is gone for so many milliseconds. SPEAKERS, which
                   may be left out, is what it has when it is back
                   (SOUND_STAND_IN_SPEAKERS has the form)
   end MS FOLDER   the process ends so many milliseconds after it sees a
                   name containing .port-new- in FOLDER. It ignores up to
                   16 such names present when the watch starts. The save
                   may finish during the wait. The process ends with nothing told to
                   anyone, as when the list of tasks ends it. It does so
                   itself, since a program under Wine is not to be ended
                   from outside
   sign-out        the user signs out of Windows: each window of the program
                   is told as Windows tells it, and what is left of the
                   program then ends at once

   The included library's write gets the name card_write. The write at the end
   of this file takes its place: it looks for a request, then calls card_write. */
#ifdef STAND_IN_WAVE
#define stand_in_write card_write
#include "../../sound/outputs_test_wave.c"
#undef stand_in_write
#else
#define pa_stream_write card_write
#include "../../sound/outputs_test_pulse.c"
#undef pa_stream_write
#endif

#ifdef STAND_IN_WAVE
#define CALL(type) __declspec(dllimport) type __stdcall
int __cdecl _putenv(const char *text);
CALL(void *) FindFirstFileA(const char *pattern, void *found);
CALL(int) FindNextFileA(void *search, void *found);
CALL(int) FindClose(void *search);
CALL(void *) GetCurrentProcess(void);
CALL(unsigned long) GetCurrentProcessId(void);
CALL(int) TerminateProcess(void *process, unsigned status);
CALL(int) EnumWindows(int (__stdcall *each)(void *window, long message), long message);
CALL(unsigned long) GetWindowThreadProcessId(void *window, unsigned long *process);
CALL(long) SendMessageTimeoutA(void *window, unsigned message, unsigned long wparam, long lparam, unsigned flags,
	unsigned milliseconds, unsigned long *answer);
#else
#include <dirent.h>
#include <signal.h>
#include <unistd.h>
#endif

/* ---- the end in the middle of a save ---- */

#define BEING_WRITTEN ".port-new-" /* in the name of a save's file until it is whole (port/runtime/save_files.h) */

static unsigned long end_after_ms;
static char end_folder[600];

/* Ignore up to MAX_LEFTOVER_NAMES unfinished saves already in the folder
   when the watch starts. A program that ends during a save leaves its file behind. */
#define MAX_LEFTOVER_NAMES 16
static char left_there[MAX_LEFTOVER_NAMES][300];
static int left_count;

/* Return 1 if the name marks a save in progress and is absent from the list
   of files left behind. With keep set, add the name if the list has room.
   A full list leaves the return value unchanged. */
static int is_new(const char *name, int keep)
{
	int i;
	if (!strstr(name, BEING_WRITTEN))
		return 0;
	for (i = 0; i < left_count; i++)
		if (strcmp(left_there[i], name) == 0)
			return 0;
	if (keep && left_count < MAX_LEFTOVER_NAMES)
		snprintf(left_there[left_count++], sizeof(left_there[0]), "%s", name);
	return 1;
}

/* Return 1 if the folder contains a save in progress whose name is not
   already on the list of files left behind. With keep set, record such
   names up to MAX_LEFTOVER_NAMES so later checks ignore them. */
#ifdef STAND_IN_WAVE
static int being_written(int keep)
{
	int found = 0;
	enum { NAME_AT = 44 };  /* in the system's record of a file, which has 320 bytes */
	char pattern[640];
	unsigned long data[96];
	void *search;
	snprintf(pattern, sizeof(pattern), "%s\\*", end_folder);
	search = FindFirstFileA(pattern, data);
	if (search == (void *)-1)
		return 0;
	do
		found |= is_new((const char *)data + NAME_AT, keep);
	while (FindNextFileA(search, data));
	FindClose(search);
	return found;
}
#else
static int being_written(int keep)
{
	int found = 0;
	DIR *folder = opendir(end_folder);
	struct dirent *entry;
	while (folder && (entry = readdir(folder)) != NULL)
		found |= is_new(entry->d_name, keep);
	if (folder)
		closedir(folder);
	return found;
}
#endif

/* Ends this process as a forced end does, without a word to anyone. */
static void end_this_process(void)
{
#ifdef STAND_IN_WAVE
	enum { simulated_kill_status = 137 };  /* UnderWine.killed_end in starts/wine.py */
	TerminateProcess(GetCurrentProcess(), simulated_kill_status);
#else
	kill(getpid(), SIGKILL);
#endif
}

/* Sets what the stand-in card says of its speakers from its next start on, or that it refuses to say it. The words are those of
   SOUND_STAND_IN_SPEAKERS (outputs_test_host.h). */
static void set_speakers(const char *speakers)
{
#ifdef STAND_IN_WAVE
	char setting[160];
	snprintf(setting, sizeof(setting), "SOUND_STAND_IN_SPEAKERS=%s", speakers);
	_putenv(setting);
#else
	setenv("SOUND_STAND_IN_SPEAKERS", speakers, 1);
#endif
}

static void *end_in_a_save(void *unused)
{
	enum { save_poll_ns = 200000 };
	struct timespec pause = { 0, save_poll_ns };
	(void)unused;
	while (!being_written(0))
		nanosleep(&pause, NULL);
	pause.tv_sec = (time_t)(end_after_ms / 1000);
	pause.tv_nsec = (long)(end_after_ms % 1000) * 1000000;
	nanosleep(&pause, NULL);
	end_this_process();
	return NULL;
}

/* ---- the user signs out of Windows ---- */

#ifdef STAND_IN_WAVE
/* Windows asks each window whether the session may end, then tells each that it ends. */
enum { QUERY_END_SESSION = 0x11, END_SESSION = 0x16 };

/* Send the message if the window belongs to this program. Wait for the answer
   as long as Windows does. Always return 1 so EnumWindows continues to the
   next window, whatever the answer. */
static int __stdcall tell_window(void *window, long message)
{
	enum { signs_out = -0x7fffffff - 1 /* ENDSESSION_LOGOFF */, answer_ms = 5000 };
	unsigned long process = 0, answer;
	GetWindowThreadProcessId(window, &process);
	if (process == GetCurrentProcessId())
		SendMessageTimeoutA(window, (unsigned)message, message == END_SESSION, signs_out, 0, answer_ms, &answer);
	return 1;
}

static void *sign_out(void *unused)
{
	(void)unused;
	EnumWindows(tell_window, QUERY_END_SESSION);
	EnumWindows(tell_window, END_SESSION);
	end_this_process();
	return NULL;
}
#endif

static void start_thread(void *(*work)(void *))
{
	pthread_t thread;
	if (pthread_create(&thread, NULL, work, NULL) == 0)
		pthread_detach(thread);
}

/* Read one request, if there is one, and begin what it asks for. */
static void process_request(void)
{
	const char *ask = getenv("STAND_IN_CARD_ASK");
	FILE *file = ask ? fopen(ask, "r") : NULL;
	char text[700] = "", *speakers;
	size_t length;
	if (!file)
		return;
	length = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	unlink(ask);
	while (length && (text[length - 1] == '\n' || text[length - 1] == '\r' || text[length - 1] == ' '))
		length--;
	text[length] = 0;

	if (strncmp(text, "end ", 4) == 0)
	{
		char *folder;
		end_after_ms = strtoul(text + 4, &folder, 10);
		snprintf(end_folder, sizeof(end_folder), "%s", *folder == ' ' ? folder + 1 : folder);
		being_written(1);
		start_thread(end_in_a_save);
		return;
	}
#ifdef STAND_IN_WAVE
	if (strcmp(text, "sign-out") == 0)
	{
		start_thread(sign_out);
		return;
	}
#endif

	/* the card is gone from this write on, as with the test library's
	   SOUND_STAND_IN_LOSE; one that went before is back */
	lose_ms = strtoul(text, &speakers, 10);
	if (speakers == text)
		return;
	lose_read = 1;
	lose_how = lose_write;
	lose_after = lose_writes = 0;
	gone = 0;
	gone_until = 0;
	if (*speakers == ' ')
		set_speakers(speakers + 1);
}

/* ---- the library's write, which looks for a request first ---- */

#ifdef STAND_IN_WAVE
unsigned __stdcall stand_in_write(void *device, struct stand_in_block *block, unsigned size)
{
	process_request();
	return card_write(device, block, size);
}
#else
int pa_stream_write(void *stream, const void *data, size_t bytes, void (*release)(void *), int64_t offset, int seek)
{
	process_request();
	return card_write(stream, data, bytes, release, offset, seek);
}
#endif
