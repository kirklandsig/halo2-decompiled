/* Test how settings_change.c edits the player's file in each supported encoding and line ending.
   Start at main for the test groups. The cases table gives the expected edits. For each case,
   test_lines compares the file byte for byte and reads the setting back. Other groups check refusals,
   failed saves, intervening hand edits and, on Linux, links and permissions.
   Run on 64-bit Linux in a test folder under TMPDIR with

   clang -std=c99 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-ignored-attributes \
       -Iport/platform port/runtime/windows/settings_change_test.c -o build/settings_change_test && build/settings_change_test
*/

/* the memory runs out when a test says so */
#ifdef _WIN32
#include "../host_windows.h"
#else
#define _GNU_SOURCE
#include <stdlib.h>
#endif
static int no_memory;
static void *test_realloc(void *block, size_t size)
{
	return no_memory ? NULL : realloc(block, size);
}
#define realloc test_realloc

#include "settings_change.c"

static int checks, failed;

static void check(const char *what, int good)
{
	checks++;
	if (good)
		return;
	failed++;
	printf("FAIL %s\n", what);
}

static char path[512], part[520];

static void file_put(const char *bytes, size_t length)
{
	const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0 || port_write_whole(file, bytes, length) != 0 || close(file) != 0)
	{
		printf("FAIL the test's own file %s cannot be written\n", path);
		exit(1);
	}
}

static int file_is(const char *bytes, size_t length)
{
	size_t now;
	int e, same;
	char *got = port_file_bytes(path, &now, &e);
	same = got && now == length && memcmp(got, bytes, length) == 0;
	if (!same)
		printf("  the file has: %.*s\n", got ? (int)now : 0, got ? got : "");
	free(got);
	return same;
}

static int is_there(const char *name)
{
	struct stat status;
	return stat(name, &status) == 0;
}

/* a name with a usual value in the table, one without, one that takes any text, and a path */
#define FULL "HALO2_PORT_WINDOW_FULLSCREEN" /* 0|1, usual 0 */
#define MOUSE "HALO2_PORT_WINDOW_MOUSE"     /* 0.0..100.0, usual 1 */
#define CARD "HALO2_PORT_VULKAN_DEVICE"
#define ADDRESS "PORT_ONLINE_ADDRESS"
#define SAVES "HALO2_PORT_ROOT"

static const struct
{
	const char *what, *before, *name, *value, *after;
	size_t trailing_zeros; /* bytes added after encoding */
} cases[] = {
	{"the game's own line loses its # and gets the value", "# words\n#" FULL " = 0\n# more\n", FULL, "1",
		"# words\n" FULL " = 1\n# more\n", 0},
	{"so does one with no usual value", "#" CARD " =\n", CARD, "Arc", CARD " = Arc\n", 0},
	{"a value alone is changed", "  " MOUSE "=2\t\nx\n", MOUSE, "3.5", "  " MOUSE "=3.5\t\nx\n", 0},
	{"the last of two lines counts and is the one changed", MOUSE " = 2\n" MOUSE " = 3\n", MOUSE, "4",
		MOUSE " = 2\n" MOUSE " = 4\n", 0},
	{"a line without a value gets one", MOUSE " =\n", MOUSE, "2", MOUSE " = 2\n", 0},
	{"a value the game does not take is replaced", MOUSE " = fast\n", MOUSE, "2", MOUSE " = 2\n", 0},
	{"a remark of the player's with another value stays, and the line comes below", "#" MOUSE " = 7\nx\n", MOUSE, "2",
		"#" MOUSE " = 7\n" MOUSE " = 2\nx\n", 0},
	{"also at the end of a file that ends without a new line", "x\n#" MOUSE " = 7 was too fast", MOUSE, "2",
		"x\n#" MOUSE " = 7 was too fast\n" MOUSE " = 2\n", 0},
	{"a hand-written remark with the default stays", "#" FULL "=0\n", FULL, "1",
		"#" FULL "=0\n" FULL " = 1\n", 0},
	{"a sentence about it is no line of it", "# " MOUSE " = 1 is what I like\n", MOUSE, "2",
		"# " MOUSE " = 1 is what I like\n" MOUSE " = 2\n", 0},
	{"a longer name is another setting", "#" MOUSE "_AIM = 0\n", MOUSE, "2", "#" MOUSE "_AIM = 0\n" MOUSE " = 2\n", 0},
	{"unknown names and broken lines stay", "NO_SUCH = 1\nrubbish\n\n#" FULL " = 0\n", FULL, "1",
		"NO_SUCH = 1\nrubbish\n\n" FULL " = 1\n", 0},
	{"an empty file gets the line", "", FULL, "1", NULL, 0},
	{"the ends of the lines stay: CRLF", "a\r\n#" FULL " = 0\r\nb\r\n", FULL, "1", "a\r\n" FULL " = 1\r\nb\r\n", 0},
	{"a new line gets the same: CRLF", "a\r\n", FULL, "1", "a\r\n" FULL " = 1\r\n", 0},
	{"a new line gets the same: CR", "a\rb", FULL, "1", "a\rb\r" FULL " = 1\r", 0},
	{"quotes of the line's own stay", CARD " = 'A 1'\n", CARD, "B 2", CARD " = 'B 2'\n", 0},
	{"blanks at the ends of a value need quotes", CARD " = A\n", CARD, " B ", CARD " = \" B \"\n", 0},
	{"so does a value with quotes around it", CARD " = A\n", CARD, "'B'", CARD " = \"'B'\"\n", 0},
	{"one quote needs none", CARD " = A\n", CARD, "5\"", CARD " = 5\"\n", 0},
	{"a # in a value is part of it", CARD " = A\n", CARD, "#1", CARD " = #1\n", 0},
	{"letters of any language", "# \xc3\xa9\n#" SAVES " =\n", SAVES, "D:\\Spiele \xe2\x82\xac\xf0\x9f\x8e\xae",
		"# \xc3\xa9\n" SAVES " = D:\\Spiele \xe2\x82\xac\xf0\x9f\x8e\xae\n", 0},
	{"without a value the line is the game's own again", "a\n" MOUSE " = 2.5\nb\n", MOUSE, NULL, "a\n#" MOUSE " = 1\nb\n", 0},
	{"an empty text is no value", CARD " = A\n", CARD, "", "#" CARD " =\n", 0},
	{"and an earlier line does not come back", MOUSE " = 2\n" MOUSE " = 3\n", MOUSE, NULL,
		"#" MOUSE " = 2\n#" MOUSE " = 1\n", 0},
	{"nothing to take back: the file stays", "# " MOUSE "\n#" MOUSE " = 1\nNO_SUCH = 1", MOUSE, NULL,
		"# " MOUSE "\n#" MOUSE " = 1\nNO_SUCH = 1", 0},
	{"zeros that a power cut has left do not hide the line", "a\n", FULL, "1", "a\n" FULL " = 1\n", 8},
};
#define CASES (sizeof(cases) / sizeof(cases[0]))

static void test_lines(void)
{
	static const enum port_letters all[] = {PORT_LETTERS_PLAIN, PORT_LETTERS_MARKED, PORT_LETTERS_LITTLE,
		PORT_LETTERS_BIG};
	size_t i, k;
	for (i = 0; i < CASES; i++)
		for (k = 0; k < sizeof(all) / sizeof(all[0]); k++)
		{
			struct port_text before = {NULL, 0, 0, 0}, after = {NULL, 0, 0, 0}, text = {NULL, 0, 0, 0};
			struct port_setting_change change;
			struct port_settings_file *file;
			const char *value;
			char what[200];
			int e;
			change.name = cases[i].name;
			change.value = cases[i].value;
			port_text_put(&text, cases[i].before);
			port_file_put(&before, &text, all[k]);
			for (size_t n = 0; n < cases[i].trailing_zeros; n++)
				port_text_add(&before, "\0", 1);
			text.length = 0;
			/* (the file with no line yet gets this system's own end of a line) */
			port_text_put(&text, cases[i].after ? cases[i].after :
				port_line_end(&text)[0] == '\r' ? FULL " = 1\r\n" : FULL " = 1\n");
			port_file_put(&after, &text, all[k]);
			file_put(before.data, before.length);
			e = port_settings_change(path, &change, 1);
			snprintf(what, sizeof(what), "%s (encoding %d)", cases[i].what, (int)k);
			check(what, e == 0 && file_is(after.data, after.length) && !is_there(part));
			file = port_settings_open(path, &e);
			snprintf(what, sizeof(what), "%s (encoding %d): it reads so", cases[i].what, (int)k);
			check(what, file && port_settings_find(file, change.name, &value) ==
				(change.value && *change.value ? PORT_FOUND_VALUE : PORT_FOUND_NONE) &&
				strcmp(value, change.value ? change.value : "") == 0);
			port_settings_close(file);
			free(before.data);
			free(after.data);
			free(text.data);
		}
}

static void test_find(void)
{
	static const char text[] = MOUSE " = 2\n" MOUSE " = fast\n" FULL " = 1\n" FULL " =\n#" CARD " = A\n" SAVES " = ~/x\n";
	struct port_settings_file *file;
	const char *value;
	int e;
	file_put(text, sizeof(text) - 1);
	file = port_settings_open(path, &e);
	check("the last value is found, and that it cannot be used",
		file && port_settings_find(file, MOUSE, &value) == PORT_FOUND_UNUSABLE && strcmp(value, "fast") == 0);
	check("an empty last line leaves none", port_settings_find(file, FULL, &value) == PORT_FOUND_NONE && !*value);
	check("a remark sets nothing", port_settings_find(file, CARD, &value) == PORT_FOUND_NONE && !*value);
	check("a path is told as the file has it",
		port_settings_find(file, SAVES, &value) == PORT_FOUND_VALUE && strcmp(value, "~/x") == 0);
	port_settings_close(file);
}

static int matches_expected_refusal(const char *name, const char *value, const char *expected_message_fragment)
{
	char *refusal = port_settings_refusal(name, value);
	const int message_matches = expected_message_fragment ?
		refusal && strstr(refusal, expected_message_fragment) != NULL : !refusal;
	const int good = message_matches && port_settings_takes(name, value) == (expected_message_fragment == NULL);
	if (!good)
		printf("  %s = %s: %s\n", name, value, refusal ? refusal : "(taken)");
	free(refusal);
	return good;
}

static void test_refusals(void)
{
	check("what the game takes is taken",
		matches_expected_refusal(FULL, "1", NULL) &&
		matches_expected_refusal(MOUSE, "1.5", NULL) &&
		matches_expected_refusal(ADDRESS, "off", NULL) &&
		matches_expected_refusal(ADDRESS, "192.0.2.7", NULL) &&
		matches_expected_refusal("HALO2_PORT_DRIVE_Q", "x", NULL) &&
		matches_expected_refusal(FULL, "", NULL) &&
		matches_expected_refusal(FULL, NULL, NULL));
	check("what it does not take is refused, with words",
		matches_expected_refusal(FULL, "2", "0 or 1") &&
		matches_expected_refusal(MOUSE, "101", "from 0 to 100") &&
		matches_expected_refusal(ADDRESS, "192.0.2", "four numbers"));
	check("two lines are no value",
		matches_expected_refusal(CARD, "a\nb", "one line") &&
		matches_expected_refusal(CARD, "a\r", "one line"));
	check("broken UTF-8 is no value",
		matches_expected_refusal(CARD, "\xe9", "letters") &&
		matches_expected_refusal(CARD, "\xc0\x80", "letters") &&
		matches_expected_refusal(CARD, "\xed\xa0\x80", "letters") &&
		matches_expected_refusal(CARD, "\xe2\x82", "letters") &&
		matches_expected_refusal(CARD, "\xf5\x80\x80\x80", "letters"));
	check("a variable for work on the port is no setting of the file",
		matches_expected_refusal("HALO2_PORT_WINDOW_FILTER", "linear", "no setting") &&
		matches_expected_refusal("NO_SUCH", "1", "no setting"));
	no_memory = 1;
	check("without memory for the words it is refused all the same", !port_settings_takes(FULL, "2") &&
		!port_settings_takes("NO_SUCH", "1") && !port_settings_refusal(FULL, "2") && !port_settings_refusal("NO_SUCH", "1"));
	no_memory = 0;
}

/* Write BYTES and run port_settings_change with CHANGES. Return 1 if it
   returns WANT, the file still matches BYTES and no temporary file remains.
   Otherwise return 0. */
static int stays(const char *bytes, size_t length, const struct port_setting_change *changes, size_t count, int want)
{
	int e;
	file_put(bytes, length);
	e = port_settings_change(path, changes, count);
	if (e != want)
		printf("  the change gives %d, not %d\n", e, want);
	return e == want && file_is(bytes, length) && !is_there(part);
}

static void test_failures(void)
{
	static const struct port_setting_change good = {FULL, "1"}, none = {MOUSE, NULL},
		mixed[] = {{FULL, "1"}, {MOUSE, "fast"}}, both[] = {{FULL, "1"}, {MOUSE, "2"}, {FULL, NULL}};
	static const char text[] = "#" FULL " = 0\n#" MOUSE " = 1\n", changed[] = "#" FULL " = 0\n" MOUSE " = 2\n";
	char *much = (char *)malloc(PORT_SETTINGS_MOST);
	int e;
	check("one bad change stops all of them", stays(text, sizeof(text) - 1, mixed, 2, EINVAL));
	check("UTF-16 with half a letter at its end is not touched", stays("\xff\xfe" "a\0b", 5, &good, 1, EINVAL));
	memset(much, '#', PORT_SETTINGS_MOST);
	check("a file does not grow past what the game reads", stays(much, PORT_SETTINGS_MOST, &good, 1, EINVAL));
	free(much);
	file_put(text, sizeof(text) - 1);
	check("several changes at once, the last of a name counts",
		port_settings_change(path, both, 3) == 0 && file_is(changed, sizeof(changed) - 1));
	unlink(path);
	e = port_settings_change(path, &good, 1);
	check("no file: ENOENT, and none is made", e == ENOENT && !is_there(path) && !is_there(part));
	/* An interruption can leave a temporary name behind. No writer may reuse it. */
	file_put("unfinished", 10);
	check("an interrupted write leaves a temporary file", rename(path, part) == 0);
	file_put(text, sizeof(text) - 1);
	check("an occupied name is skipped", port_settings_change(path, &good, 1) == 0 && is_there(part));
	check("the other writer's bytes stay intact", rename(part, path) == 0 && file_is("unfinished", 10));
	for (int i = 0; i < 100; i++)
	{
		snprintf(part, sizeof(part), "%s.part%d", path, i);
		mkdir(part, 0777);
	}
	file_put(text, sizeof(text) - 1);
	check("where the new file cannot be written the old one stays",
		port_settings_change(path, &good, 1) != 0 && file_is(text, sizeof(text) - 1));
	/* (and so nothing may try to write it where there is nothing to change) */
	check("no change, no new file", port_settings_change(path, NULL, 0) == 0 &&
		port_settings_change(path, &none, 1) == 0 && file_is(text, sizeof(text) - 1));
	for (int i = 99; i >= 0; i--)
	{
		snprintf(part, sizeof(part), "%s.part%d", path, i);
		rmdir(part);
	}
}

/* A window has the file open, the player changes it in an editor, and then the window saves: both changes stay. */
static void test_edited_meanwhile(void)
{
	static const char before[] = "#" FULL " = 0\n#" MOUSE " = 1\n",
		edited[] = "# mine\n#" FULL " = 0\n" MOUSE " = 2.5\nNO_SUCH = 1\n",
		after[] = "# mine\n" FULL " = 1\n" MOUSE " = 2.5\nNO_SUCH = 1\n",
		both[] = "# mine\n" FULL " = 1\n" MOUSE " = 3\nNO_SUCH = 1\n";
	static const struct port_setting_change other = {FULL, "1"}, same = {MOUSE, "3"};
	struct port_settings_file *file;
	const char *value;
	int e;
	file_put(before, sizeof(before) - 1);
	file = port_settings_open(path, &e);
	file_put(edited, sizeof(edited) - 1);
	check("a file that is open tells what it had when it was read",
		file && port_settings_find(file, MOUSE, &value) == PORT_FOUND_NONE);
	check("a setting edited by hand meanwhile stays when another one is saved",
		port_settings_change(path, &other, 1) == 0 && file_is(after, sizeof(after) - 1));
	check("where both changed the same one, what is saved last counts",
		port_settings_change(path, &same, 1) == 0 && file_is(both, sizeof(both) - 1));
	port_settings_close(file);
}

#ifdef _WIN32
static int default_folder(char *folder, size_t room)
{
	printf("usage: settings_change_test FOLDER\n");
	return 0;
}

static void test_links(void) {}
#else
static int default_folder(char *folder, size_t room)
{
	const char *temporary = getenv("TMPDIR");
	snprintf(folder, room, "%s/settings-change-%d", temporary ? temporary : "/tmp", (int)getpid());
	return 1;
}

static void test_links(void)
{
	static const struct port_setting_change good = {FULL, "1"};
	static const char text[] = FULL " = 0\n", after[] = FULL " = 1\n";
	char other[520];
	struct stat status;
	snprintf(other, sizeof(other), "%s.other", path);
	file_put(text, sizeof(text) - 1);
	chmod(path, 0600);
	rename(path, other);
	/* The target is relative to the link's folder, however the caller named it. */
	check("a link can be made", symlink(strrchr(other, '/') + 1, path) == 0);
	check("a link stays one, and its file is changed", port_settings_change(path, &good, 1) == 0 &&
		file_is(after, sizeof(after) - 1) && lstat(path, &status) == 0 && S_ISLNK(status.st_mode));
	check("who may read the file stays", stat(other, &status) == 0 && (status.st_mode & 0777) == 0600);
	unlink(path);
	unlink(other);
}
#endif

int main(int argc, char **argv)
{
	char folder[400];
	if (argc > 1)
		snprintf(folder, sizeof(folder), "%s", argv[1]);
	else if (!default_folder(folder, sizeof(folder)))
		return 2;
	mkdir(folder, 0777);
	snprintf(path, sizeof(path), "%s/settings.txt", folder);
	snprintf(part, sizeof(part), "%s.part0", path);
	test_lines();
	test_find();
	test_refusals();
	test_failures();
	test_edited_meanwhile();
	test_links();
	unlink(path);
	rmdir(folder);
	printf("the changes to the settings file: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}
