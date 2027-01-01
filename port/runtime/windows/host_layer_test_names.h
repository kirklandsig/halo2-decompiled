/* This part of host_layer_test.c checks full file and stream tables,
   fopen modes, renames and threads sharing a file name. test_streams
   also checks replacing and deleting a file while a stream reads it.
   test_renames checks renames over open or read-only files, failed
   renames, errno at the end of readdir and unlink on a folder.

   Begin at test_files in host_layer_test.c, which calls test_full_tables,
   test_streams, test_renames and test_names_from_threads in this order. */

/* Return true if all calls fail when the table is full and the selected calls report EMFILE.
   Test fopen alone when streams is set, otherwise test both
   open and fopen. After it frees some room, test_full_tables checks
   that the existing file keeps its bytes and no new file appears. */
static int refused_without_room(const char *kept, const char *fresh, int streams)
{
	FILE *stream;
	int good = 1;
	if (!streams)
	{
		errno = 0;
		good = open(kept, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666) < 0 && errno == EMFILE &&
			open(kept, O_WRONLY | O_TRUNC | O_CLOEXEC, 0666) < 0 &&
			open(fresh, O_RDWR | O_CREAT | O_CLOEXEC, 0666) < 0 &&
			open(fresh, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666) < 0 && errno == EMFILE;
	}
	errno = 0;
	stream = fopen(kept, "w");
	good = good && !stream && errno == EMFILE;
	stream = fopen(fresh, "wb");
	good = good && !stream && errno == EMFILE;
	stream = fopen(fresh, "a");
	return good && !stream;
}

/* longer than the tables of the Windows C libraries: 8,192 files at most, 512 streams */
enum { MORE_THAN_ALL_FILES = 9000, MORE_THAN_ALL_STREAMS = 1200 };
/* the files open beside those that the test counts: the three standard streams and the first one of its own */
enum { FILES_BESIDE = 4 };

#ifndef _WIN32
/* Linux's table is as long as the process's limit says: a short one for the test */
static struct rlimit g_file_limit;

static void shorten_file_table(void)
{
	struct rlimit few;
	getrlimit(RLIMIT_NOFILE, &g_file_limit);
	few = g_file_limit;
	few.rlim_cur = 64;
	setrlimit(RLIMIT_NOFILE, &few);
}

static void restore_file_table(void)
{
	setrlimit(RLIMIT_NOFILE, &g_file_limit);
}
#else
static void shorten_file_table(void) {}
static void restore_file_table(void) {}
#endif

/* Check what open and fopen do when there is no room for another file, and then for another stream. */
static void test_full_tables(const char *folder)
{
	static int held[MORE_THAN_ALL_FILES];
	static FILE *streams[MORE_THAN_ALL_STREAMS];
	static char kept[1100], fresh[1100];
	struct stat status;
	int fd, count = 0, good;
	shorten_file_table();
	snprintf(kept, sizeof(kept), "%s/kept.bin", folder);
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	make_file(kept, "kept bytes");
	fd = open(kept, O_RDONLY | O_CLOEXEC);
	while (count < MORE_THAN_ALL_FILES && (held[count] = dup(fd)) >= 0)
		count++;
	good = count < MORE_THAN_ALL_FILES && refused_without_room(kept, fresh, 0);
	printf("NOTE %d files open at once\n", count + FILES_BESIDE);
	if (count > 0)
		close(held[--count]);
	TEST_CHECK("open", "with no room for another open file fails (EMFILE), as fopen does", good);
	TEST_CHECK("open", "and empties no file and makes none", holds(kept, "kept bytes") && stat(fresh, &status) != 0 && errno == ENOENT);
	good = make_file(fresh, "abc") && unlink(fresh) == 0;
	TEST_CHECK("open", "works again once a file is closed", good);
	while (count > 0)
		close(held[--count]);
	close(fd);
	while (count < MORE_THAN_ALL_STREAMS && (streams[count] = fopen(kept, "rb")) != NULL)
		count++;
	good = count < MORE_THAN_ALL_STREAMS && refused_without_room(kept, fresh, 1);
	printf("NOTE %d streams open at once\n", count);
	while (count > 0)
		fclose(streams[--count]);
	TEST_CHECK("fopen", "with no room for another stream fails (EMFILE), empties no file and makes none",
		good && holds(kept, "kept bytes") && stat(fresh, &status) != 0 && errno == ENOENT);
	unlink(kept);
	restore_file_table();
}

static void test_streams(const char *folder)
{
	static char path[1100], other[1100];
	char bytes[32];
	struct stat status;
	FILE *stream, *second;
	int good;
	snprintf(path, sizeof(path), "%s/stream.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	stream = fopen(path, "wb");
	good = stream && fputs("0123456789", stream) >= 0 && fclose(stream) == 0 && holds(path, "0123456789");
	stream = fopen(path, "r+b");
	good = good && stream && fputs("AB", stream) >= 0 && fseek(stream, 1, SEEK_SET) == 0 && fread(bytes, 1, 3, stream) == 3 &&
		memcmp(bytes, "B23", 3) == 0 && fclose(stream) == 0 && holds(path, "AB23456789");
	TEST_CHECK("fopen", "r+ reads and writes a file that is there, its bytes kept", good);
	stream = fopen(path, "ab");
	second = fopen(path, "ab");
	good = stream && second && fputs("x", stream) >= 0 && fflush(stream) == 0 && fputs("y", second) >= 0 && fflush(second) == 0 &&
		fputs("z", stream) >= 0 && fclose(stream) == 0 && fclose(second) == 0 && holds(path, "AB23456789xyz");
	TEST_CHECK("fopen", "a writes at the end, wherever that is by then", good);
	stream = fopen(path, "w+b");
	good = stream && fputs("new", stream) >= 0 && fseek(stream, 0, SEEK_SET) == 0 && fread(bytes, 1, 8, stream) == 3 &&
		memcmp(bytes, "new", 3) == 0 && fclose(stream) == 0 && holds(path, "new");
	TEST_CHECK("fopen", "w+ empties the file and reads back what it writes", good);
	errno = 0;
	good = fopen(path, "wbx") == NULL && errno == EEXIST && holds(path, "new");
	errno = 0;
	good = good && fopen(other, "rb") == NULL && errno == ENOENT && fopen(other, "r+") == NULL && errno == ENOENT;
	errno = 0;
	TEST_CHECK("fopen", "x takes a new name only, r one that is there, and no other letter is a mode",
		good && fopen(path, "q") == NULL && errno == EINVAL && stat(other, &status) != 0);
	/* a file with a stream open on it, as one from open */
	stream = fopen(path, "rb");
	good = stream && make_file(other, "newer") && rename(other, path) == 0 && holds(path, "newer") &&
		fread(bytes, 1, 8, stream) == 3 && memcmp(bytes, "new", 3) == 0;
	if (stream)
		fclose(stream);
	TEST_CHECK("fopen", "another file can be put in the place of one a stream reads, which keeps its bytes", good);
	stream = fopen(path, "rb");
	good = stream && unlink(path) == 0 && stat(path, &status) != 0 && fread(bytes, 1, 8, stream) == 5 && memcmp(bytes, "newer", 5) == 0;
	if (stream)
		fclose(stream);
	TEST_CHECK("fopen", "a file a stream reads can be deleted, and its name is free at once", good && count_names(folder) == 0);
}

/* Replace two open files in one folder, one after the other in one thread.
   Return true if both names give the new bytes, both open files give the
   old bytes and the folder lists just two names after the files close.
   Remove the test files before returning. */
static int replace_two_open_files(const char *folder)
{
	static char names[2][1100], fresh[1100];
	char bytes[16];
	int fds[2], i, good = 1;
	snprintf(fresh, sizeof(fresh), "%s/fresh.bin", folder);
	for (i = 0; i < 2; i++)
	{
		snprintf(names[i], sizeof(names[i]), "%s/open_%d.bin", folder, i);
		good = make_file(names[i], "old") && good;
		fds[i] = open(names[i], O_RDONLY | O_CLOEXEC);
	}
	for (i = 0; i < 2; i++)
		good = make_file(fresh, "new") && rename(fresh, names[i]) == 0 && holds(names[i], "new") && good;
	for (i = 0; i < 2; i++)
	{
		good = fds[i] >= 0 && read(fds[i], bytes, 16) == 3 && memcmp(bytes, "old", 3) == 0 && good;
		close(fds[i]);
	}
	good = count_names(folder) == 2 && good;
	unlink(fresh);
	for (i = 0; i < 2; i++)
		unlink(names[i]);
	return good;
}

static void test_renames(const char *folder)
{
	static char name[1100], other[1100], inner[1100];
	char bytes[16];
	struct timespec from, to;
	int fd, good;
	snprintf(name, sizeof(name), "%s/name.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	snprintf(inner, sizeof(inner), "%s/inner", folder);
	good = make_file(name, "old bytes") && make_file(other, "new");
	fd = open(name, O_RDONLY | O_CLOEXEC);
	good = good && fd >= 0 && rename(other, name) == 0 && holds(name, "new") && read(fd, bytes, 16) == 9 && memcmp(bytes, "old bytes", 9) == 0;
	TEST_CHECK("rename", "replaces a file that is open, which keeps its bytes for whoever has it open", good);
	if (fd >= 0)
		close(fd);
	TEST_CHECK("rename", "and leaves the new name alone in the folder", count_names(folder) == 1);
	errno = 0;
	good = count_names(folder) == 1 && errno == 0;
	errno = EXDEV;
	TEST_CHECK("readdir", "leaves errno as it was at the list's end", good && count_names(folder) == 1 && errno == EXDEV);
	good = make_file(other, "newest") && chmod(name, 0400) == 0;
	TEST_CHECK("rename", "replaces a read-only file", good && rename(other, name) == 0 && holds(name, "newest"));
	/* what fails must leave both names as they were, open or not */
	fd = open(name, O_RDONLY | O_CLOEXEC);
	errno = 0;
	good = rename(other, name) != 0 && errno == ENOENT && holds(name, "newest");
	TEST_CHECK("rename", "of a file that is not there fails (ENOENT) and leaves the file at the new name", good);
	good = rename(name, name) == 0 && holds(name, "newest");
	TEST_CHECK("rename", "to its own name changes nothing", good);
	mkdir(inner, 0777);
	errno = 0;
	good = rename(name, inner) != 0 && errno == EISDIR && holds(name, "newest");
	snprintf(other, sizeof(other), "%s/no_such_folder/x.bin", folder);
	errno = 0;
	good = good && rename(name, other) != 0 && errno == ENOENT && holds(name, "newest");
	TEST_CHECK("rename", "to a folder's name (EISDIR) or into a folder that is not there (ENOENT) fails and changes nothing", good);
	if (fd >= 0)
		close(fd);
	clock_gettime(CLOCK_MONOTONIC, &from);
	errno = 0;
	good = unlink(inner) != 0 && errno == EISDIR;
	clock_gettime(CLOCK_MONOTONIC, &to);
	good = good && rename(inner, other) != 0 && errno == ENOENT;
	snprintf(other, sizeof(other), "%s/moved", folder);
	TEST_CHECK("unlink", "leaves a folder alone (EISDIR), and rename moves one", good && rename(inner, other) == 0 &&
		count_names(other) == 0 && rmdir(other) == 0);
	printf("NOTE the refusal of a folder took %.1f ms\n", seconds_between(&from, &to) * 1e3);
	mkdir(inner, 0777);
	errno = 0;
	good = rename(inner, name) != 0 && errno == ENOTDIR && holds(name, "newest") && count_names(inner) == 0;
	TEST_CHECK("rename", "of a folder to a file's name fails (ENOTDIR) and leaves both", good);
	rmdir(inner);
	unlink(name);
	rmdir(name); /* (a folder only where that rename went through by mistake) */
	TEST_CHECK("rename", "replaces two open files of a folder one after the other", replace_two_open_files(folder));
}

/* what the threads below work on, the first fault and the counts */
static char g_shared[1100], g_temporary[1100];
static volatile int g_race_over;
static struct { const char *what; int error; } g_race_fault;
enum { RACE_FILE_BYTES = 4096 };
enum look_method { LOOK_OPEN, LOOK_FOPEN, LOOK_STAT, LOOK_COUNT };
static int g_race_faults, g_race_found[LOOK_COUNT], g_folders_made;

static void race_fault(const char *what)
{
	int e = errno;
	pthread_mutex_lock(&g_guard);
	if (g_race_faults++ == 0)
	{
		g_race_fault.what = what;
		g_race_fault.error = e;
	}
	pthread_mutex_unlock(&g_guard);
}

/* Check the shared name once with open, fopen or stat.
   During replacement, stat must find a plain file and a read must give
   4,096 identical bytes. During creation and deletion, the name may be
   missing (ENOENT only), stat need not check the file type and a read
   may be short. The bytes read must still all be alike. */
static void look_once(enum look_method way, int gone_is_good)
{
	char bytes[RACE_FILE_BYTES];
	struct stat status;
	int got = -1, i;
	if (way == LOOK_STAT)
	{
		if (stat(g_shared, &status) == 0)
		{
			if (!gone_is_good && !S_ISREG(status.st_mode))
				race_fault("not a plain file");
			g_race_found[way]++;
		}
		else if (!gone_is_good || errno != ENOENT)
			race_fault("stat");
		return;
	}
	if (way == LOOK_FOPEN)
	{
		FILE *stream = fopen(g_shared, "rb");
		if (stream)
		{
			got = (int)fread(bytes, 1, sizeof(bytes), stream);
			fclose(stream);
		}
	}
	else
	{
		int fd = open(g_shared, O_RDONLY | O_CLOEXEC);
		if (fd >= 0)
		{
			got = (int)read(fd, bytes, sizeof(bytes));
			close(fd);
		}
	}
	if (got < 0)
	{
		if (!gone_is_good || errno != ENOENT)
			race_fault(way == LOOK_FOPEN ? "fopen" : "open");
		return;
	}
	/* a file being made may not have its bytes yet */
	if (got != RACE_FILE_BYTES && !gone_is_good)
		race_fault("a file of another size");
	for (i = 1; i < got; i++)
		if (bytes[i] != bytes[0])
		{
			race_fault("two files' bytes");
			break;
		}
	g_race_found[way]++;
}

static void *look_at_a_replaced_name(void *argument)
{
	while (!g_race_over)
		look_once(*(enum look_method *)argument, 0);
	return NULL;
}

static void *look_at_a_deleted_name(void *argument)
{
	while (!g_race_over)
		look_once(*(enum look_method *)argument, 1);
	return NULL;
}

/* Create a new file containing 4,096 copies of one letter.
   Return true if creation, the full write and the close all succeed. */
static int make_whole(const char *path, int letter)
{
	char bytes[RACE_FILE_BYTES];
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666), good;
	if (fd < 0)
		return 0;
	memset(bytes, letter, sizeof(bytes));
	good = write(fd, bytes, sizeof(bytes)) == (ssize_t)sizeof(bytes);
	return close(fd) == 0 && good;
}

/* Play ROUNDS rounds on the shared name while three threads look at it, one
   each by open, fopen and stat. With REPLACED a round makes a new file and
   renames it over the shared name. Without, it makes the file and deletes it.
   CALL and WHAT are the words of the check. It passes when all three threads
   started, every round worked and there was no fault. */
static void race(const char *call, const char *what, int replaced, int rounds)
{
	static enum look_method ways[LOOK_COUNT] = {LOOK_OPEN, LOOK_FOPEN, LOOK_STAT};
	char text[200];
	pthread_t threads[LOOK_COUNT];
	int i, started = 0, made = 0;
	memset(g_race_found, 0, sizeof(g_race_found));
	g_race_faults = g_race_over = 0;
	if (replaced)
		make_whole(g_shared, 'a');
	for (i = 0; i < LOOK_COUNT; i++)
		if (pthread_create(&threads[started], NULL, replaced ? look_at_a_replaced_name : look_at_a_deleted_name,
			&ways[i]) == 0)
			started++;
	for (i = 0; i < rounds; i++)
	{
		if (replaced)
		{
			if (!make_whole(g_temporary, 'b' + i % 20))
				race_fault("the new file's making");
			else if (rename(g_temporary, g_shared) != 0)
				race_fault("rename");
			else
				made++;
		}
		else if (!make_whole(g_shared, 'b' + i % 20))
			race_fault("a new file of the name just deleted");
		else if (unlink(g_shared) != 0)
			race_fault("unlink");
		else
			made++;
	}
	g_race_over = 1;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	unlink(g_shared);
	unlink(g_temporary);
	snprintf(text, sizeof(text), "%s (%d rounds)%s%s", what, rounds, g_race_faults ? "; first: " : "",
		g_race_faults ? g_race_fault.what : "");
	TEST_CHECK(call, text, started == LOOK_COUNT && made == rounds && g_race_faults == 0);
	printf("NOTE %s: %d of %d rounds, the name found %d, %d and %d times by open, fopen and stat; %d faults (errno %d)\n",
		call, made, rounds, g_race_found[LOOK_OPEN], g_race_found[LOOK_FOPEN], g_race_found[LOOK_STAT],
		g_race_faults, g_race_faults ? g_race_fault.error : 0);
}

/* each round two threads try to take one file's name away at once */
static int g_round, g_round_left, g_taken_away;
static pthread_cond_t g_round_changed = PTHREAD_COND_INITIALIZER;
enum { DELETE_ROUNDS = 150 };

static void *delete_each_round(void *argument)
{
	int round;
	for (round = 1; round <= DELETE_ROUNDS; round++)
	{
		int done;
		pthread_mutex_lock(&g_guard);
		while (g_round < round)
			pthread_cond_wait(&g_round_changed, &g_guard);
		pthread_mutex_unlock(&g_guard);
		done = unlink(g_shared) == 0;
		if (!done && errno != ENOENT)
			race_fault("unlink");
		pthread_mutex_lock(&g_guard);
		g_taken_away += done;
		g_round_left--;
		pthread_cond_broadcast(&g_round_changed);
		pthread_mutex_unlock(&g_guard);
	}
	return argument;
}

/* four threads make and remove one folder; each either makes it or finds it
   there, and the one that made it removes it */
static void *make_and_remove(void *argument)
{
	int i;
	for (i = 0; i < 60; i++)
	{
		if (mkdir(g_shared, 0777) == 0)
		{
			__atomic_add_fetch(&g_folders_made, 1, __ATOMIC_RELAXED);
			if (rmdir(g_shared) != 0)
				race_fault("rmdir");
		}
		else if (errno != EEXIST)
			race_fault("mkdir");
	}
	return argument;
}

static void test_names_from_threads(const char *folder)
{
	pthread_t threads[2];
	struct stat status;
	int i, started = 0;
	snprintf(g_shared, sizeof(g_shared), "%s/shared.bin", folder);
	snprintf(g_temporary, sizeof(g_temporary), "%s/temporary.bin", folder);
	race("rename", "over a name three threads look at: each finds a whole file every time", 1, 200);
	race("unlink", "of a name three threads look at: each finds a file or none, and the name is free for the next",
		0, 200);
	g_race_faults = g_round = g_taken_away = 0;
	for (i = 0; i < 2; i++)
		if (pthread_create(&threads[started], NULL, delete_each_round, NULL) == 0)
			started++;
	for (i = 1; started && i <= DELETE_ROUNDS; i++)
	{
		if (!make_whole(g_shared, 'x'))
			race_fault("the file's making");
		pthread_mutex_lock(&g_guard);
		g_round = i;
		g_round_left = started;
		pthread_cond_broadcast(&g_round_changed);
		while (g_round_left > 0)
			pthread_cond_wait(&g_round_changed, &g_guard);
		pthread_mutex_unlock(&g_guard);
	}
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	TEST_CHECK("unlink", "of one file by two threads at once: one takes the name, the other finds none (150 times)",
		started == 2 && g_race_faults == 0 && g_taken_away == DELETE_ROUNDS && stat(g_shared, &status) != 0);
	if (g_race_faults || g_taken_away != DELETE_ROUNDS)
		printf("NOTE %d names taken, %d faults, the first %s (errno %d)\n", g_taken_away, g_race_faults,
			g_race_faults ? g_race_fault.what : "none", g_race_faults ? g_race_fault.error : 0);
	g_race_faults = g_folders_made = 0;
	started = run_threads(4, make_and_remove, make_and_remove);
	TEST_CHECK("mkdir", "of one folder by four threads: made or there already, and removed by its maker",
		started == 4 && g_race_faults == 0 && g_folders_made > 0 && stat(g_shared, &status) != 0);
	if (g_race_faults)
		printf("NOTE %d faults, the first %s (errno %d)\n", g_race_faults, g_race_fault.what, g_race_fault.error);
}
