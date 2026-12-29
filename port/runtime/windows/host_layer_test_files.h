/* port/runtime/windows/host_layer_test_files.h: part of the host layer's test
   (host_layer_test.c): what a file and a folder do for one program: names of every
   kind, reading and writing, a file whose name goes while it is open, times.

   Begin at test_files in host_layer_test.c, which calls the tests in order. The
   helpers come first here. The parts for names and for the strict system use
   make_file, holds, count_names and is_listed too. */

/* Return true if the folder lists the name exactly once, byte for byte. */
static int is_listed(const char *folder, const char *name)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int found = 0;
	if (!directory)
		return 0;
	while ((entry = readdir(directory)) != NULL)
		if (strcmp(entry->d_name, name) == 0)
			found++;
	closedir(directory);
	return found == 1;
}

/* Create a new file and write the string up to but excluding its first zero byte.
   Return true if the file is new and the write succeeds in full. */
static int make_file(const char *path, const char *bytes)
{
	int size = (int)strlen(bytes), fd = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	int good = fd >= 0 && write(fd, bytes, (size_t)size) == size;
	if (fd >= 0)
		close(fd);
	return good;
}

/* a folder of this name made, a file in it written, found and read,
   both listed by name, the file renamed and deleted and the folder removed:
   the number of the first step that failed, 0 when all worked */
static int use_folder(const char *parent, const char *name)
{
	static char folder[1100], file[1200], other[1200];
	char bytes[4] = {0};
	struct stat status;
	FILE *stream;
	int good;
	snprintf(folder, sizeof(folder), "%s/%s", parent, name);
	snprintf(file, sizeof(file), "%s/data.bin", folder);
	snprintf(other, sizeof(other), "%s/other.bin", folder);
	if (mkdir(folder, 0777) != 0)
		return 1;
	if (stat(folder, &status) != 0 || !S_ISDIR(status.st_mode))
		return 2;
	if (!make_file(file, "abc"))
		return 3;
	if (stat(file, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size != 3)
		return 4;
	stream = fopen(file, "rb");
	good = stream && fread(bytes, 1, 3, stream) == 3 && memcmp(bytes, "abc", 3) == 0;
	if (stream)
		fclose(stream);
	if (!good)
		return 5;
	if (!is_listed(parent, name) || !is_listed(folder, "data.bin"))
		return 6;
	if (rename(file, other) != 0 || stat(file, &status) == 0 || stat(other, &status) != 0)
		return 7;
	if (unlink(other) != 0 || stat(other, &status) == 0)
		return 8;
	return rmdir(folder) == 0 && stat(folder, &status) != 0 ? 0 : 9;
}

/* Return true if the file contains exactly the expected text.
   The expected text must be shorter than 64 bytes so the read can
   detect an extra byte. */
static int holds(const char *path, const char *text)
{
	char bytes[64];
	int size = (int)strlen(text), fd = open(path, O_RDONLY | O_CLOEXEC), good;
	if (fd < 0)
		return 0;
	good = read(fd, bytes, sizeof(bytes)) == size && memcmp(bytes, text, (size_t)size) == 0;
	close(fd);
	return good;
}

/* Returns how many entries the folder lists, excluding "." and "..",
   or -1 if the folder cannot be opened. */
static int count_names(const char *folder)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int count = 0;
	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
		if (strcmp(entry->d_name, ".") != 0 && strcmp(entry->d_name, "..") != 0)
			count++;
	closedir(directory);
	return count;
}

/* a text longer than any small buffer arrives whole */
static void test_long_text(const char *path)
{
	static char wide[3001];
	long length = -1;
	FILE *file;
	memset(wide, 'w', sizeof(wide) - 1);
	wide[sizeof(wide) - 1] = 0;
	file = fopen(path, "w");
	TEST_CHECK("fprintf", "writes a text of 3,000 characters whole", file && fprintf(file, "%s!", wide) == 3001);
	if (file)
		fclose(file);
	file = fopen(path, "r");
	if (file && fseek(file, 0, SEEK_END) == 0)
		length = ftell(file);
	TEST_CHECK("fprintf", "the file is as long as the text", length == 3001);
	if (file)
		fclose(file);
	remove(path);
}

/* bytes of every kind, as a sound file's samples are written; the value given back is the byte written */
static void test_bytes(const char *path)
{
	unsigned char bytes[8];
	size_t got = 0;
	int given;
	FILE *file;
	file = fopen(path, "wb");
	given = file ? fputc('a', file) : -2;
	TEST_CHECK("fputc", "writes a character to a file's stream and gives it back", given == 'a');
	given = file ? fputc(0xff, file) : -2;
	TEST_CHECK("fputc", "gives back 255 as 255, not as -1", given == 0xff);
	given = file ? fputc(0, file) : -2;
	TEST_CHECK("fputc", "writes a zero byte", given == 0);
	given = file ? fputc(0x141, file) : -2;
	TEST_CHECK("fputc", "writes the low byte of a larger value and gives that back", given == 0x41);
	if (file)
		fclose(file);
	file = fopen(path, "rb");
	if (file)
	{
		got = fread(bytes, 1, sizeof(bytes), file);
		fclose(file);
	}
	TEST_CHECK("fputc", "the file holds the four bytes", got == 4 && memcmp(bytes, "a\xff\0A", 4) == 0);
	remove(path);
}

/* Check writing, renaming and replacing a file. A text stream reads SECOND
   as "line one\nvalue 42 text\n". On Windows each newline occupies two bytes
   on disk (CR LF). */
static void test_moved_file(const char *first, const char *second)
{
	char line[64];
	FILE *file;

	file = fopen(first, "w");
	TEST_CHECK("fputs", "writes to a file's stream", file && fputs("line one\n", file) >= 0);
	TEST_CHECK("fprintf", "writes to a file's stream", file && fprintf(file, "value %d %s\n", 42, "text") == 14);
	if (file)
		fclose(file);
	TEST_CHECK("rename", "moves a file", rename(first, second) == 0);
	file = fopen(first, "r");
	TEST_CHECK("rename", "the old name is gone", file == NULL);
	if (file)
		fclose(file);
	file = fopen(second, "r");
	TEST_CHECK("fprintf", "the file holds both lines", file && fgets(line, sizeof(line), file) && strcmp(line, "line one\n") == 0 &&
		fgets(line, sizeof(line), file) && strcmp(line, "value 42 text\n") == 0);
	if (file)
		fclose(file);
	/* a rename over a file already there replaces it (POSIX's rule) */
	file = fopen(first, "w");
	if (file)
	{
		fputs("newer\n", file);
		fclose(file);
	}
	file = NULL;
	if (rename(second, first) == 0 && rename(first, second) == 0)
	{
		/* the file moved back holds what it held */
		file = fopen(second, "r");
	}
	TEST_CHECK("rename", "replaces a file already at the new name", file && fgets(line, sizeof(line), file) &&
		strcmp(line, "line one\n") == 0 && fopen(first, "r") == NULL);
	if (file)
		fclose(file);
}

/* Checks that pwrite writes at an offset without moving the file's position.
   Expects path to begin with "line one" and overwrites the first four bytes
   with "LINE". */
static void test_write_at(const char *path)
{
	int fd = open(path, O_RDWR);
	char bytes[32];
	int moved = fd >= 0 && lseek(fd, 5, SEEK_SET) == 5;
	int wrote = fd >= 0 && pwrite(fd, "LINE", 4, 0) == 4;
	int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 5;
	int got = fd >= 0 && lseek(fd, 0, SEEK_SET) == 0 && read(fd, bytes, 8) == 8 && memcmp(bytes, "LINE one", 8) == 0;
	TEST_CHECK("pwrite", "writes at the offset and leaves the file's position", moved && wrote && stayed && got);
	if (fd >= 0)
		close(fd);
}

/* Checks that pread reads at the given offset without moving the file's position,
   and gives only the bytes left at the end. Expects path to have "one" at offset 5
   and end with a newline. port/runtime/log_limit.c reads the log this way. */
static void test_read_at(const char *path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	char bytes[8] = {0};
	int moved = fd >= 0 && lseek(fd, 2, SEEK_SET) == 2;
	int got = fd >= 0 && pread(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0;
	int stayed = fd >= 0 && lseek(fd, 0, SEEK_CUR) == 2;
	/* the file's lines end as its text stream wrote them (CR LF
	   on Windows), so the end is found, not counted, and the last
	   bytes are compared with a plain read's */
	char tail[4] = {0};
	off_t length = fd >= 0 ? lseek(fd, 0, SEEK_END) : -1;
	int short_read = length > 3 && lseek(fd, length - 3, SEEK_SET) == length - 3 && read(fd, tail, 3) == 3 &&
		pread(fd, bytes, 8, length - 3) == 3 && memcmp(bytes, tail, 3) == 0 && tail[2] == '\n';
	int past_end = length > 0 && pread(fd, bytes, 8, length + 100) == 0;
	TEST_CHECK("O_NONBLOCK", "an open of a plain file with it succeeds", fd >= 0);
	TEST_CHECK("pread", "reads at the offset and leaves the file's position", moved && got && stayed);
	TEST_CHECK("pread", "gives fewer bytes at the file's end, 0 past it", short_read && past_end);
	errno = 0;
	TEST_CHECK("pread", "a negative offset fails without moving the position or blocking the next read",
		fd >= 0 && pread(fd, bytes, 1, -1) == -1 && errno != 0 && lseek(fd, 0, SEEK_CUR) == length &&
		pread(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0);
	if (fd >= 0)
		close(fd);
}

static void test_file_kinds(const char *root, const char *file)
{
	struct stat file_status, folder_status;
	int file_ok = stat(file, &file_status) == 0, folder_ok = stat(root, &folder_status) == 0;
	TEST_CHECK("S_ISREG", "is true for a plain file and false for a folder",
		file_ok && folder_ok && S_ISREG(file_status.st_mode) && !S_ISREG(folder_status.st_mode) &&
		S_ISDIR(folder_status.st_mode));
}

/* The files in the times folder, with the write time that each must show.
   test_tools.py writes "kept\n" and sets each modification time. The link names one.bin. */
enum { KEPT_ONE, KEPT_TWO, KEPT_OLD, KEPT_LINK, KEPT_COUNT };
static const struct kept_file
{
	const char *name;
	long long seconds;
	long units; /* the rest of the second, in units of 100 ns */
} timed_files[KEPT_COUNT] = {
	[KEPT_ONE] = {"one.bin", 1766454400, 1234567},
	[KEPT_TWO] = {"two.bin", 1766454400, 9999999},
	[KEPT_OLD] = {"old.bin", 946684800, 1},
	[KEPT_LINK] = {"link.bin", 1766454400, 1234567}
};

/* Returns true if status has the size of "kept\n" and matches expected's
   write time at the 100 ns precision Windows stores. */
static int matches_kept_file(const struct stat *status, const struct kept_file *expected)
{
	return status->st_mtim.tv_sec == expected->seconds && status->st_mtim.tv_nsec / 100 == expected->units &&
		status->st_size == sizeof("kept\n") - 1;
}

/* a file's write time to 100 ns, where the Windows C library's own is a whole second. Both systems' programs must
   read the same units from the files in the times folder. A link has the time of the file it names */
static void test_file_times(const char *root)
{
	int i, fd, by_name = 0, by_handle = 0;
	for (i = 0; i < KEPT_COUNT; i++)
	{
		char path[1024];
		struct stat status;
		snprintf(path, sizeof(path), "%s/times/%s", root, timed_files[i].name);
		if (stat(path, &status) == 0 && matches_kept_file(&status, &timed_files[i]))
			by_name++;
		fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd >= 0 && fstat(fd, &status) == 0 && matches_kept_file(&status, &timed_files[i]))
			by_handle++;
		if (fd >= 0)
			close(fd);
	}
	TEST_CHECK("stat", "gives a file's write time to 100 ns, a link the time of its file (4 names)", by_name == KEPT_COUNT);
	TEST_CHECK("fstat", "gives an open file's write time to 100 ns (4 files)", by_handle == KEPT_COUNT);
}

static void test_unusual_folder_names(const char *root)
{
	/* a space; a letter of Western Europe; Cyrillic; Japanese; a device's
	   names and one with an ending; a dot at the end */
	static const struct { const char *what, *name; } folders[] = {
		{"with a space in its name", "with a space"}, {"named with a Latin letter past ASCII", "Zo\xc3\xab"},
		{"named in Cyrillic", "\xd0\x98\xd0\xb3\xd1\x80\xd1\x8b"},
		{"named in Japanese", "\xe3\x83\x98\xe3\x82\xa4\xe3\x83\xad\xe3\x83\xbc"},
		{"named as a device (aux)", "aux"}, {"named as a device with an ending (nul.map)", "nul.map"},
		{"named as a numbered device (Com1.bin)", "Com1.bin"}, {"with a dot at its name's end", "dot."}};
	static char deep[1024], text[200];
	size_t i, length;
	int step;
	for (i = 0; i < sizeof(folders) / sizeof(folders[0]); i++)
	{
		step = use_folder(root, folders[i].name);
		snprintf(text, sizeof(text), "a folder %s and a file in it (made, read, listed, renamed, deleted)%s%d",
			folders[i].what, step ? ": step " : "; steps failed: ", step);
		TEST_CHECK("mkdir", text, step == 0);
	}
	/* a path past the system's 260 characters */
	length = (size_t)snprintf(deep, sizeof(deep), "%s", root);
	for (i = 0; i < 5 && length < sizeof(deep) - 80; i++)
	{
		length += (size_t)snprintf(deep + length, sizeof(deep) - length, "/a_folder_whose_name_makes_the_path_long_%d", (int)i);
		if (mkdir(deep, 0777) != 0)
			break;
	}
	step = use_folder(deep, "the last one");
	snprintf(text, sizeof(text), "a folder at the end of a path past 260 characters and a file in it%s%d",
		step ? ": step " : "; steps failed: ", step);
	TEST_CHECK("mkdir", text, i == 5 && length > 260 && step == 0);
	while (i-- > 0)
	{
		rmdir(deep);
		*strrchr(deep, '/') = 0;
	}
	TEST_CHECK("rmdir", "the long path's folders are gone again", !is_listed(root, "a_folder_whose_name_makes_the_path_long_0"));
}

/* A file whose name goes while it is open: its bytes stay for whoever has it open, and a new file can have the name. */
static void test_deleted_open_file(const char *root)
{
	static char path[1100];
	char bytes[8] = {0};
	struct stat status;
	int fd, again, good;
	snprintf(path, sizeof(path), "%s/open_file.bin", root);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	good = fd >= 0 && write(fd, "abcde", 5) == 5;
	TEST_CHECK("stat", "gives the size of a file that is still being written", good && stat(path, &status) == 0 && status.st_size == 5);
	good = unlink(path) == 0 && stat(path, &status) != 0;
	TEST_CHECK("unlink", "takes an open file's name away at once", good);
	again = open(path, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
	good = again >= 0 && write(again, "new", 3) == 3 && lseek(fd, 0, SEEK_SET) == 0 && read(fd, bytes, 8) == 5 &&
		memcmp(bytes, "abcde", 5) == 0;
	TEST_CHECK("open", "makes a new file of that name while the old one is open, which keeps its bytes", good);
	if (again >= 0)
		close(again);
	if (fd >= 0)
		close(fd);
	TEST_CHECK("unlink", "the new file is still there when the old one is closed, and goes in its turn",
		stat(path, &status) == 0 && status.st_size == 3 && unlink(path) == 0 && stat(path, &status) != 0);
}

/* The mark that a file may only be read, set and taken away, and a delete of such a file. */
static void test_write_protected_file(const char *root)
{
	static char path[1100];
	struct stat status;
	int fd, good;
	snprintf(path, sizeof(path), "%s/open_file.bin", root);
	good = make_file(path, "abc") && chmod(path, 0400) == 0 && stat(path, &status) == 0 && !(status.st_mode & 0200);
	errno = 0;
	good = good && open(path, O_RDWR | O_CLOEXEC) < 0 && errno == EACCES;
	fd = good && chmod(path, status.st_mode | 0200) == 0 ? open(path, O_RDWR | O_CLOEXEC) : -1;
	TEST_CHECK("chmod", "a file that may only be read, and then be written to again", fd >= 0);
	if (fd >= 0)
		close(fd);
	errno = 0;
	TEST_CHECK("chmod", "fails on a missing file", chmod("no such file", 0400) != 0 && errno == ENOENT);
	good = chmod(path, 0400) == 0;
	TEST_CHECK("unlink", "deletes a read-only file, as on Linux", good && unlink(path) == 0 && stat(path, &status) != 0);
}

/* Check that extending a file adds zeros without moving the file position, then check truncation. */
static void test_file_length(const char *root)
{
	static char path[1100];
	char bytes[8] = {0};
	struct stat status;
	int fd, good, i;
	snprintf(path, sizeof(path), "%s/open_file.bin", root);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	good = fd >= 0 && write(fd, "abcde", 5) == 5 && ftruncate(fd, 3 << 20) == 0 && lseek(fd, 0, SEEK_CUR) == 5 &&
		fstat(fd, &status) == 0 && status.st_size == 3 << 20 && pread(fd, bytes, 8, 0) == 8;
	for (i = 5; i < 8; i++)
		good = good && bytes[i] == 0;
	good = good && pread(fd, bytes, 8, (3 << 20) - 4) == 4 && bytes[0] == 0 && bytes[3] == 0;
	TEST_CHECK("ftruncate", "makes a file longer with zeros and leaves the position", good);
	TEST_CHECK("ftruncate", "makes it shorter", fd >= 0 && ftruncate(fd, 2) == 0 && fstat(fd, &status) == 0 && status.st_size == 2);
	if (fd >= 0)
		close(fd);
	unlink(path);
}
