/* port/runtime/windows/host_layer_test_strict.h: part of the host layer's test
   (host_layer_test.c): what a real Windows refuses and Wine lets pass, on a stand-in
   for it (strict_system.c).

   Begin at test_strict_system at the end, which calls the file tests in order. main
   calls the others itself: test_strict_text_window, test_strict_language,
   test_strict_clock and test_strict_message.

   The port_strict_ variables are the stand-in's settings and counts. The first
   comment of strict_system.c explains most of them. port_strict_shared_locks
   counts calls to AcquireSRWLockShared, which lets several readers hold a
   lock at once. test_old_renames uses the count to check that rename takes
   the names lock on its first try. */

extern const char *port_strict_disk;
extern int port_strict_shared_locks;
extern uint64_t port_strict_time;
extern int port_strict_hold, port_strict_old, port_strict_early, port_strict_link, port_strict_refused;
extern int port_strict_pending, port_strict_empty, port_strict_renames, port_strict_full, port_strict_let;
extern int port_strict_mapped, port_strict_unlisted, port_strict_synced, port_strict_two_bytes, port_strict_closed;
extern int port_strict_window, port_strict_lines, port_strict_language, port_strict_lacked, port_strict_room;
extern volatile int port_strict_selecting;
/* the message window the player has open now, those opened so far, the most
   at once, and the last one's text */
extern volatile int port_strict_box_open, port_strict_boxes, port_strict_boxes_most;
extern unsigned short port_strict_box_text[];

/* Delete the files that a failed check left in a folder. Names that start
   with a dot are passed over. */
static void empty_folder(const char *folder)
{
	static char path[1400];
	DIR *directory = opendir(folder);
	struct dirent *entry;
	while (directory && (entry = readdir(directory)) != NULL)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		if (entry->d_name[0] != '.')
			unlink(path);
	}
	if (directory)
		closedir(directory);
}

/* Replace the same file repeatedly and keep the first 20 old files open.
   Return true if every replacement succeeds, the name holds the new
   bytes and the first open file still holds the original bytes.

   port_rename_aside uses the thread ID and the low eight bits of a shared counter.
   The caller asks for 300 replacements so those eight bits wrap around.
   The first 20 names then belong to open files. The rename must skip
   them even though 20 exceeds the usual retry limit for a held file. */
static int replace_with_old_ones_open(const char *folder, int times)
{
	static char name[1100], fresh[1100];
	char bytes[16];
	int kept[20], count = 0, fd, i, good;
	snprintf(name, sizeof(name), "%s/kept.bin", folder);
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	good = make_file(name, "old");
	for (i = 0; i < times && good; i++)
	{
		fd = open(name, O_RDONLY | O_CLOEXEC);
		good = fd >= 0 && make_file(fresh, "new") && rename(fresh, name) == 0;
		if (fd >= 0 && count < 20)
			kept[count++] = fd;
		else if (fd >= 0)
			close(fd);
	}
	if (!good)
		printf("NOTE rename %d of %d failed (error %d)\n", i, times, errno);
	good = good && holds(name, "new") && read(kept[0], bytes, 16) == 3 && memcmp(bytes, "old", 3) == 0;
	while (count)
		close(kept[--count]);
	unlink(fresh);
	unlink(name);
	return good;
}

/* a folder kept from the other programs that ask for it (the locks are the
   system's own, so a second lock of this program is refused too) */
static void test_folder_lock(const char *root)
{
	static char folder[1100], missing[1100], marked[1100];
	intptr_t lock = -1, other = -1;
	int good, held;
	snprintf(folder, sizeof(folder), "%s/locked", root);
	mkdir(folder, 0777);
	good = count_names(folder) == 0 && port_host_folder_take(folder, &lock) == 1;
	held = port_host_folder_take(folder, &other) == 0;
	TEST_CHECK("port_host_folder_take", "gives a folder to one at a time", good && held && other == -1);
	port_host_folder_let_go(lock);
	good = count_names(folder) == 0 && port_host_folder_take(folder, &other) == 1;
	port_host_folder_let_go(other);
	TEST_CHECK("port_host_folder_let_go", "lets it go, and leaves nothing in it", good && count_names(folder) == 0);
	snprintf(marked, sizeof(marked), "%s/port~saves.lock", folder);
	good = make_file(marked, "") && chmod(marked, 0400) == 0 && port_host_folder_take(folder, &lock) == 1;
	if (good)
		port_host_folder_let_go(lock);
	chmod(marked, 0600);
	unlink(marked);
	TEST_CHECK("port_host_folder_take", "takes one whose lock file came back from a backup, marked against writing", good);
	snprintf(missing, sizeof(missing), "%s/no_such_folder", folder);
	TEST_CHECK("port_host_folder_take", "says that a folder that is not there cannot be locked",
		port_host_folder_take(missing, &lock) == -1);
	empty_folder(folder);
	rmdir(folder);
}

/* seconds a line for the player takes */
static double say_seconds(void)
{
	struct timespec from, to;
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_console_say("a line for the player\n");
	clock_gettime(CLOCK_MONOTONIC, &to);
	return seconds_between(&from, &to);
}

/* seconds a message window's call takes */
static double message_seconds(const char *text, int seconds)
{
	struct timespec from, to;
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_message(text, seconds);
	clock_gettime(CLOCK_MONOTONIC, &to);
	return seconds_between(&from, &to);
}

enum { SOME_SECONDS = 1000, A_MINUTE = 12000 }; /* so many sleeps of 5 ms */

/* Wait until a count of the stand-ins has come to WANT, for so many sleeps of 5 ms at the most. Return true only if it is
   exactly WANT then. */
static int count_becomes(const volatile int *count, int want, int sleeps)
{
	const struct timespec moment = {0, 5000000L};
	int i;
	for (i = 0; i < sleeps && *count < want; i++)
		nanosleep(&moment, NULL);
	return *count == want;
}

/* Wait until COUNT message windows have opened. Return true only if exactly so many have. */
static int messages_are(int count)
{
	return count_becomes(&port_strict_boxes, count, SOME_SECONDS);
}

static void *close_message(void *message_count)
{
	const struct timespec moment = {0, 300000000L};
	messages_are(*(int *)message_count);
	nanosleep(&moment, NULL);
	port_strict_box_open = 0;
	return NULL;
}

/* Check message windows: one at a time, none for a program that ends at
   once, and the two ways to wait. With 0 seconds port_host_message returns
   at once. Its window thread requests a 500 ms sleep and then waits for
   any earlier window to close. With more it returns when the player closes
   the window, or after that many seconds. */
static void test_strict_message(void)
{
	static const unsigned short want[] = {'T', 'h', 'e', ' ', 'd', 'i', 's', 'k', ' ', 0xe9, ' ', 0x65e5, 0};
	const struct timespec moment = {0, 100000000L};
	pthread_t player;
	int third = 3;
	double took = message_seconds("The disk \xc3\xa9 \xe6\x97\xa5", 0);
	TEST_CHECK("port_host_message", "a game that goes on does not wait for the window", took < 0.3);
	nanosleep(&moment, NULL);
	TEST_CHECK("port_host_message", "and none is there yet, for a program that ends now", port_strict_boxes == 0);
	message_seconds("the second", 0);
	TEST_CHECK("port_host_message", "it comes a moment later, every letter of it", messages_are(1) &&
		memcmp(port_strict_box_text, want, sizeof(want)) == 0);
	nanosleep(&moment, NULL);
	TEST_CHECK("port_host_message", "a second one waits until the first is closed", port_strict_boxes == 1);
	port_strict_box_open = 0;
	TEST_CHECK("port_host_message", "and comes then", messages_are(2) && port_strict_box_text[4] == 's');
	port_strict_box_open = 0;
	pthread_create(&player, NULL, close_message, &third);
	took = message_seconds("the last word", 20);
	pthread_join(player, NULL);
	TEST_CHECK("port_host_message", "a program that ends waits until its window is closed", port_strict_boxes == 3 &&
		took >= 0.25 && took < 15);
	took = message_seconds("nobody is there", 1);
	TEST_CHECK("port_host_message", "but no longer than it was told to", port_strict_boxes == 4 && took >= 0.9 && took < 10);
	port_strict_box_open = 0;
	TEST_CHECK("port_host_message", "never two at once", port_strict_boxes_most == 1);
}

/* Check a line for the text window, with and without a selection of the player's there.
   Each of the two lines also has to close its handle by CloseHandle: NtClose does not
   know a text window's handle of a Windows before 8. */
static void test_strict_text_window(void)
{
	double held;
	int before;
	port_strict_window = 1;
	before = port_strict_lines;
	say_seconds();
	TEST_CHECK("port_host_console_say", "the line is in the text window when the call returns", port_strict_lines == before + 1);
	port_strict_selecting = 1;
	held = say_seconds();
	printf("NOTE port_host_console_say: %.2f s with a selection in the window\n", held);
	/* (the call gives its writer 500 sleeps of 1 ms and then returns; the
	   write itself would wait a minute for the player) */
	TEST_CHECK("port_host_console_say", "does not wait for a player who has a selection there",
		held >= 0.4 && port_strict_lines == before + 1);
	port_strict_selecting = 0;
	TEST_CHECK("port_host_console_say", "and the line comes when the selection is gone",
		count_becomes(&port_strict_lines, before + 2, A_MINUTE));
	TEST_CHECK("port_host_console_say", "each closes the text window's handle by CloseHandle, which knows one of Windows 7",
		count_becomes(&port_strict_closed, 2, A_MINUTE));
	port_strict_window = 0;
}

/* Check the two-letter language code that port_host_language returns for Windows
   UI language IDs. In each ID, the low ten bits name the primary language and
   the upper bits name the sublanguage. The last two IDs (0x0419 and 0x0415) are
   primary languages that the console does not have, so they return NULL. */
static void test_strict_language(void)
{
	static const struct { int id; const char *letters; } languages[] = {
		{0x0409, "en"}, {0x0809, "en"}, {0x0411, "ja"}, {0x0407, "de"}, {0x0c07, "de"}, {0x040c, "fr"}, {0x0c0c, "fr"},
		{0x0c0a, "es"}, {0x080a, "es"}, {0x0410, "it"}, {0x0412, "ko"}, {0x0404, "zh"}, {0x0416, "pt"}, {0x0419, NULL},
		{0x0415, NULL}};
	int i, good = 0;
	for (i = 0; i < (int)(sizeof(languages) / sizeof(languages[0])); i++)
	{
		const char *letters;
		port_strict_language = languages[i].id;
		letters = port_host_language();
		good += letters && languages[i].letters ? strcmp(letters, languages[i].letters) == 0 : letters == languages[i].letters;
	}
	port_strict_language = 0;
	TEST_CHECK("port_host_language", "the language of the user's Windows, whatever its country (15 of them)", good == 15);
}

/* Check the real-time clock of a Windows before 8, and a time before 1970. */
static void test_strict_clock(void)
{
	struct timespec now;
	TEST_CHECK("clock_gettime", "a Windows before 8 lacks the exact clock's call and gets the older one", port_strict_lacked >= 1);
	port_strict_time = PORT_UNIX_EPOCH_UNITS - 1;
	clock_gettime(CLOCK_REALTIME, &now);
	port_strict_time = 0;
	TEST_CHECK("clock_gettime", "one tick before 1970", now.tv_sec == -1 && now.tv_nsec == 999999900);
}

/* Check that open, rename, unlink, rmdir and fopen retry when another program
   briefly holds a file, and that unlink gives up with EACCES if the file stays
   held. Also check unlink on plain and read-only files without POSIX delete.
   Each loop makes up to five tries. While the simulated hold blocks both
   CreateFileW and DeleteFileW, each unlink attempt consumes two holds.
   Five holds allow a retry to succeed. Ten blocked calls exhaust all tries. */
static void test_held_files(const char *root)
{
	static char path[1100], other[1100];
	struct stat status;
	struct timespec from, to;
	FILE *stream;
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_hold = 2;
	fd = open(path, O_RDWR | O_CLOEXEC);
	TEST_CHECK("open", "tries again when another program holds the file for a moment", fd >= 0 && port_strict_hold == 0);
	if (fd >= 0)
		close(fd);
	port_strict_hold = 3;
	TEST_CHECK("rename", "tries again when another program holds the file for a moment",
		rename(path, other) == 0 && port_strict_hold == 0 && stat(other, &status) == 0);
	port_strict_hold = 5;
	TEST_CHECK("unlink", "tries again when another program holds the file for a moment",
		unlink(other) == 0 && port_strict_hold == 0 && stat(other, &status) != 0);
	mkdir(path, 0777);
	port_strict_hold = 2;
	TEST_CHECK("rmdir", "tries again when a file just deleted still has its name in the folder",
		rmdir(path) == 0 && port_strict_hold == 0 && stat(path, &status) != 0);
	make_file(path, "abc");
	port_strict_hold = 1000;
	clock_gettime(CLOCK_MONOTONIC, &from);
	errno = 0;
	good = unlink(path) != 0 && errno == EACCES;
	clock_gettime(CLOCK_MONOTONIC, &to);
	TEST_CHECK("unlink", "gives up on a file that stays held (EACCES, ten calls)", good && port_strict_hold == 990);
	printf("NOTE the give-up took %.0f ms\n", seconds_between(&from, &to) * 1000.0);
	port_strict_hold = 0;
	port_strict_old = 1;
	TEST_CHECK("unlink", "deletes a file where the file system has no POSIX delete", unlink(path) == 0 && stat(path, &status) != 0);
	good = make_file(path, "abc") && chmod(path, 0400) == 0;
	TEST_CHECK("unlink", "and a read-only one", good && unlink(path) == 0 && stat(path, &status) != 0);
	port_strict_old = 0;
	make_file(path, "abc");
	port_strict_hold = 3;
	stream = fopen(path, "rb");
	TEST_CHECK("fopen", "tries again when another program holds the file for a moment", stream && port_strict_hold == 0);
	if (stream)
		fclose(stream);
	port_strict_hold = 0;
	unlink(path);
}

/* Check that open retries when another program briefly maps the file.
   Windows refuses to shorten a mapped file. If the mapping persists,
   open and ftruncate must give up and leave the bytes intact. */
static void test_mapped_files(const char *root)
{
	static char path[1100];
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	make_file(path, "abc");
	port_strict_mapped = 2;
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	TEST_CHECK("open", "empties a file that another program has mapped for a moment", fd >= 0 && port_strict_mapped == 0 &&
		lseek(fd, 0, SEEK_END) == 0);
	good = fd >= 0 && write(fd, "abcd", 4) == 4;
	port_strict_mapped = 1000;
	errno = 0;
	good = good && ftruncate(fd, 2) != 0 && errno == EACCES && port_strict_mapped == 995;
	TEST_CHECK("ftruncate", "gives up on one that stays mapped, as on a file another program holds (EACCES, five calls)", good);
	if (fd >= 0)
		close(fd);
	errno = 0;
	good = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666) < 0 && errno == EACCES;
	port_strict_mapped = 0;
	TEST_CHECK("open", "and so does an open that is to empty it, which leaves its bytes", good && holds(path, "abcd"));
	unlink(path);
}

/* a disk that fills up in the middle of a write, after a call that failed for another reason */
static void test_full_disk(const char *root)
{
	static char path[1100], back[16];
	struct stat status;
	int fd, good;
	snprintf(path, sizeof(path), "%s/none.bin", root);
	good = stat(path, &status) != 0;
	snprintf(path, sizeof(path), "%s/full.bin", root);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666);
	port_strict_room = 5;
	TEST_CHECK("write", "gives the part that a disk took as it filled up", good && fd >= 0 && write(fd, "12345678", 8) == 5);
	errno = 0;
	TEST_CHECK("write", "and fails for want of room after it (ENOSPC)", write(fd, "678", 3) < 0 && errno == ENOSPC);
	errno = 0;
	TEST_CHECK("pwrite", "a full disk leaves the write error and the original position",
		pwrite(fd, "x", 1, 0) == -1 && errno == ENOSPC && lseek(fd, 0, SEEK_CUR) == 5);
	port_strict_room = -1;
	TEST_CHECK("write", "append the remaining bytes when space is available", write(fd, "678", 3) == 3 &&
		pread(fd, back, sizeof(back), 0) == 8 && memcmp(back, "12345678", 8) == 0);
	close(fd);
	unlink(path);
}

/* Check that stat follows a link and lstat reports the link itself.
   For a file, stat must give its size and write time to 100 ns.
   For a folder, stat must report a folder. If the path does not exist,
   stat must fail with ENOENT. */
static void test_links(const char *root)
{
	static char other[1100];
	struct stat status;
	int good;
	snprintf(other, sizeof(other), "%s/times/%s", root, timed_files[KEPT_TWO].name);
	port_strict_link = 1;
	good = stat(other, &status) == 0 && matches_kept_file(&status, &timed_files[KEPT_TWO]) && S_ISREG(status.st_mode);
	TEST_CHECK("stat", "gives a link the size and the time, to 100 ns, of the file it names", good);
	good = stat(root, &status) == 0 && S_ISDIR(status.st_mode);
	snprintf(other, sizeof(other), "%s/no_such_file.bin", root);
	TEST_CHECK("stat", "a link to a folder is a folder, and one to nothing fails (ENOENT)",
		good && stat(other, &status) != 0 && errno == ENOENT);
	good = lstat(root, &status) == 0 && !S_ISDIR(status.st_mode) && !S_ISREG(status.st_mode);
	TEST_CHECK("stat", "lstat gives the link's own entry, which is no folder", good);
	port_strict_link = 0;
}

/* Check that a file and a folder that OneDrive keeps are taken for what they are, and not
   for links. OneDrive and its like put the mark of a link on files that they have
   uploaded. Only the reparse tag distinguishes these files from links. Taken for links, saves
   there would be written over the old ones in place. */
static void test_synced_files(const char *root)
{
	static char path[1100];
	struct stat status;
	int good;
	snprintf(path, sizeof(path), "%s/times/%s", root, timed_files[KEPT_TWO].name);
	port_strict_synced = 1;
	good = lstat(path, &status) == 0 && matches_kept_file(&status, &timed_files[KEPT_TWO]) && S_ISREG(status.st_mode);
	TEST_CHECK("stat", "lstat gives a file that OneDrive keeps the same as the plain file it is", good);
	good = stat(path, &status) == 0 && matches_kept_file(&status, &timed_files[KEPT_TWO]) && S_ISREG(status.st_mode);
	TEST_CHECK("stat", "and so does stat", good);
	good = lstat(root, &status) == 0 && S_ISDIR(status.st_mode);
	TEST_CHECK("stat", "and a folder of that kind as a folder", good);
	snprintf(path, sizeof(path), "%s/synced", root);
	errno = 0;
	good = mkdir(path, 0777) == 0 && unlink(path) != 0 && errno == EISDIR;
	TEST_CHECK("unlink", "refuses a folder that OneDrive keeps, as any folder (EISDIR)", good && rmdir(path) == 0);
	port_strict_synced = 0;
}

#define LETTER_OF_TWO_BYTES "\x94\x5c"

/* Check that a letter whose second byte has the backslash's number stays whole, as in the code pages of older Japanese and
   Chinese Windows: at the end of a folder's name, where separators are taken off, and in front of a name.
   The letter here is 94 5C. The stand-in says that the program is a.exe in the folder C:\(that letter). */
static void test_letters_of_two_bytes(const char *root)
{
	static char folder[1100], with_backslash[1100], path[1100];
	struct stat status;
	int good;
	port_strict_two_bytes = 1;
	snprintf(folder, sizeof(folder), "%s/a" LETTER_OF_TWO_BYTES, root);
	snprintf(with_backslash, sizeof(with_backslash), "%s\\", folder);
	snprintf(path, sizeof(path), "%s/b" LETTER_OF_TWO_BYTES ".bin", folder);
	good = mkdir(folder, 0777) == 0 && make_file(path, "abc");
	good = good && stat(folder, &status) == 0 && S_ISDIR(status.st_mode) &&
		stat(with_backslash, &status) == 0 && S_ISDIR(status.st_mode);
	TEST_CHECK("stat", "finds a folder whose last letter ends in the backslash's number", good);
	TEST_CHECK("opendir", "lists it, with such a letter in a file's name", is_listed(folder, "b" LETTER_OF_TWO_BYTES ".bin") &&
		is_listed(with_backslash, "b" LETTER_OF_TWO_BYTES ".bin"));
	TEST_CHECK("port_host_program_folder", "keeps such a letter at the end of the program's own folder",
		port_host_program_folder(path, sizeof(path)) == 0 && strcmp(path, "C:\\" LETTER_OF_TWO_BYTES) == 0);
	empty_folder(folder);
	rmdir(folder);
	port_strict_two_bytes = 0;
}

/* Check free space on a network share and which file systems must write
   the added bytes when a file grows. The stand-in requires a trailing
   backslash on a plain share path and reports 1024 bytes available.
   FAT and FAT32 require those writes. NTFS and exFAT can record the new
   length without them. */
static void test_disk_kinds(const char *root)
{
	struct statvfs disk;
	static char path[1100];
	int fd, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	make_file(path, "abc");
	fd = open(path, O_RDONLY | O_CLOEXEC);
	good = fd >= 0;
	TEST_CHECK("statvfs", "counts the room on a network share",
		statvfs("//203.0.113.1/share", &disk) == 0 && disk.f_bavail == 1024);
	port_strict_disk = "FAT32";
	good = good && port_host_disk_fills_room(fd);
	port_strict_disk = "FAT";
	good = good && port_host_disk_fills_room(fd);
	port_strict_disk = "exFAT";
	good = good && !port_host_disk_fills_room(fd);
	port_strict_disk = "NTFS";
	good = good && !port_host_disk_fills_room(fd);
	port_strict_disk = 0;
	TEST_CHECK("port_host_disk_fills_room", "FAT alone writes a longer length out", good && !port_host_disk_fills_room(-1));
	if (fd >= 0)
		close(fd);
	unlink(path);
}

/* a rename over an open file where the system knows no POSIX rename */
static void test_old_renames(const char *root)
{
	static char path[1100], other[1100];
	int fd = -1, good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_old = 1;
	good = make_file(other, "new") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_shared_locks = 0;
	good = good && rename(other, path) == 0;
	TEST_CHECK("rename", "the first try takes the names lock", port_strict_shared_locks > 0);
	good = good && holds(path, "new");
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "replaces an open file where the system has no POSIX rename", good && !is_listed(root, "held_other.bin"));
	/* and when its second step fails: the file at the new name stands aside
	   by then */
	good = make_file(other, "newer") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_full = 1;
	errno = 0;
	good = good && rename(other, path) != 0 && errno == ENOSPC && port_strict_full == 0;
	port_strict_full = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "that fails half way there leaves both files as they were", good && holds(path, "new") &&
		holds(other, "newer"));
	/* Check that rename retries when another program holds the old file
	   as rename tries to put it back. With port_strict_let set to four,
	   strict_held lets four calls pass before simulating the hold. These are
	   CreateFileW and MoveFileExW in port_rename_once, the move aside and
	   the move into place. The fourth fails on a full disk, so the hold
	   blocks the first attempt to restore the old file. */
	fd = open(path, O_RDONLY | O_CLOEXEC);
	port_strict_full = port_strict_hold = 1;
	port_strict_let = 4;
	errno = 0;
	good = rename(other, path) != 0 && errno == ENOSPC && port_strict_full == 0 && port_strict_hold == 0;
	port_strict_full = port_strict_hold = port_strict_let = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "that fails half way tries again to put the old file back", good && holds(path, "new") &&
		holds(other, "newer"));
	port_strict_old = 0;
	unlink(other);
	unlink(path);
}

/* Check that rename cleans up old files without POSIX rename. Replace two
   open files, then replace one name 300 times with the first 20 old files
   still open. For the retry check, let the same four calls pass as in the
   restore test above. Block both calls of the first delete attempt. */
static void test_old_files_aside(const char *root)
{
	static char folder[1100], path[1100], other[1100];
	int fd = -1, good;
	snprintf(folder, sizeof(folder), "%s/asides", root);
	snprintf(path, sizeof(path), "%s/asides/held.bin", root);
	snprintf(other, sizeof(other), "%s/asides/held_other.bin", root);
	mkdir(folder, 0777);
	port_strict_old = 1;
	good = make_file(path, "old") && make_file(other, "new") && (fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0;
	port_strict_hold = 2;
	port_strict_let = 4;
	good = good && rename(other, path) == 0 && port_strict_hold == 0 && holds(path, "new");
	port_strict_hold = port_strict_let = 0;
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "leaves no old file behind when another program holds it for a moment",
		good && count_names(folder) == 1);
	unlink(path);
	TEST_CHECK("rename", "replaces two open files of a folder there too", replace_two_open_files(folder));
	TEST_CHECK("rename", "replaces an open file 300 times with the first 20 old ones still open",
		replace_with_old_ones_open(folder, 300) && count_names(folder) == 0);
	empty_folder(folder);
	rmdir(folder);
	port_strict_old = 0;
}

/* Check that unlink restores the read-only attribute and leaves the
   file's contents intact when it gives up on a held file. */
static void test_marks_put_back(const char *root)
{
	static char path[1100];
	struct stat status;
	int good;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	make_file(path, "new");
	chmod(path, 0400);
	port_strict_hold = 1000;
	good = unlink(path) != 0 && errno == EACCES;
	port_strict_hold = 0;
	TEST_CHECK("unlink", "gives a read-only file its mark back when it gives up", good && stat(path, &status) == 0 &&
		!(status.st_mode & 0200) && holds(path, "new"));
	unlink(path);
}

/* Check how the host layer treats a deleted file that is still open.
   Calls that look for the file must report ENOENT. Calls that create a
   file or folder must retry until the name is free or they give up.
   If the name stays taken, open must report EACCES and mkdir EEXIST. */
static void test_pending_names(const char *root)
{
	static char path[1100], other[1100];
	struct stat status;
	int fd, good, pending_before;
	snprintf(path, sizeof(path), "%s/held.bin", root);
	snprintf(other, sizeof(other), "%s/held_other.bin", root);
	make_file(path, "abc");
	port_strict_pending = 1000;
	errno = 0;
	good = open(path, O_RDWR | O_CLOEXEC) < 0 && errno == ENOENT && stat(path, &status) != 0 && errno == ENOENT &&
		unlink(path) != 0 && errno == ENOENT && fopen(path, "rb") == NULL && errno == ENOENT && rename(path, other) != 0 &&
		errno == ENOENT;
	TEST_CHECK("open", "finds no file at a name on its way out, nor do stat, unlink, fopen and rename (ENOENT)", good);
	pending_before = port_strict_pending;
	errno = 0;
	fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
	TEST_CHECK("open", "gives up on a new file at a name that stays so (EACCES, five calls)", fd < 0 && errno == EACCES &&
		port_strict_pending == pending_before - 5);
	port_strict_pending = 0;
	unlink(path);
	port_strict_pending = 2;
	fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	good = fd >= 0 && port_strict_pending == 0;
	if (fd >= 0)
		close(fd);
	unlink(path);
	port_strict_pending = 2;
	good = good && mkdir(path, 0777) == 0 && port_strict_pending == 0 && rmdir(path) == 0;
	TEST_CHECK("open", "waits for a name on its way out to be free for a new file, and mkdir for a new folder", good);
	port_strict_pending = 1000;
	errno = 0;
	TEST_CHECK("mkdir", "says that a name that stays on its way out is taken (EEXIST)", mkdir(path, 0777) != 0 && errno == EEXIST);
	port_strict_pending = 0;
}

/* a drive that lists nothing, not even itself */
static void test_empty_folder(const char *root)
{
	static char other[1100];
	int good;
	port_strict_empty = 1;
	good = count_names(root) == 0;
	snprintf(other, sizeof(other), "%s/no_such_folder", root);
	errno = 0;
	good = good && count_names(other) == -1 && errno == ENOENT;
	port_strict_empty = 0;
	TEST_CHECK("opendir", "lists an empty drive as an empty folder, and fails for a folder that is not there", good);
}

/* a folder whose names the system does not give */
static void test_unlisted_folder(const char *root)
{
	int good;
	port_strict_unlisted = 5; /* access denied */
	errno = 0;
	good = opendir(root) == NULL && errno == EACCES;
	port_strict_unlisted = 0;
	TEST_CHECK("opendir", "says that a folder may not be read (EACCES)", good);
	port_strict_unlisted = 53; /* no such network path */
	errno = 0;
	good = opendir(root) == NULL && errno != 0 && errno != ENOENT;
	port_strict_unlisted = 0;
	TEST_CHECK("opendir", "does not call a folder missing whose server is silent", good);
}

static void test_strict_system(const char *root)
{
	test_held_files(root);
	test_mapped_files(root);
	test_full_disk(root);
	test_links(root);
	test_synced_files(root);
	test_letters_of_two_bytes(root);
	test_disk_kinds(root);
	test_old_renames(root);
	test_old_files_aside(root);
	test_folder_lock(root);
	test_marks_put_back(root);
	test_pending_names(root);
	test_empty_folder(root);
	test_unlisted_folder(root);
	/* (the race over a replaced name, host_layer_test_names.h, makes 200 alone) */
	TEST_CHECK("rename", "went by POSIX's rule where the system has it", port_strict_renames > 200);
	printf("NOTE %d renames by POSIX's rule\n", port_strict_renames);
	TEST_CHECK("port_host_wide_name", "no call gave the system a path in a form Windows refuses", port_strict_refused == 0);
	if (port_strict_refused)
		printf("NOTE %d paths refused\n", port_strict_refused);
}
