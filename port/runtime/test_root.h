/* port/runtime/test_root.h checks the root and drive settings before
   a runtime test works on files. The tests create, truncate and delete
   files on the console's drives. HALO2_PORT_ROOT or a HALO2_PORT_DRIVE_X
   setting could point to the player's own copy of the game.

   test.py marks a test's root with the file named by TEST_ROOT_MARK.
   test_tools.py has its own copy of that name and of TEST_ROOT_STATUS.
   Change both files together.
   Call test_own_root() before working on files. The root must have
   the mark. Each drive with a nonempty setting must pass the path
   name check in test_root_holds or have its own mark, as the small
   disk in the drives test does. The path name check looks only at
   the text of the setting.

   If a check fails, the folder may be the player's. The program names
   the setting, leaves out the folder name and exits with status
   TEST_ROOT_STATUS. */
#ifndef PORT_RUNTIME_TEST_ROOT_H
#define PORT_RUNTIME_TEST_ROOT_H

#define TEST_ROOT_MARK "a test may write here.txt"
#define TEST_ROOT_STATUS 9

#ifdef __cplusplus
/* (a test in C has its host's own headers) */
extern "C" int __cdecl printf(const char *format, ...);
extern "C" char *__cdecl getenv(const char *name);
extern "C" void __cdecl exit(int status);
#ifdef __ELF__
extern "C" int __cdecl access(const char *path, int mode);
#else
extern "C" int __cdecl _access(const char *path, int mode);
#endif
#endif

static inline int test_root_marked(const char *folder)
{
	static const char mark[] = "/" TEST_ROOT_MARK;
	char path[1200];
	unsigned long i, length = 0;
	for (i = 0; folder[i]; i++)
	{
		if (length + sizeof(mark) >= sizeof(path))
			return 0;
		path[length++] = folder[i];
	}
	for (i = 0; i < sizeof(mark); i++)
		path[length + i] = mark[i];
#ifdef __ELF__
	return access(path, 0) == 0;
#else
	return _access(path, 0) == 0;
#endif
}

/* Return true if the folder name starts with the root followed by a slash
   or backslash and the remaining text contains no pair of consecutive dots.
   This checks the name alone and rejects even two dots within a filename. */
static inline int test_root_holds(const char *root, const char *folder)
{
	while (*root && *root == *folder)
	{
		root++;
		folder++;
	}
	if (*root || (*folder != '/' && *folder != '\\'))
		return 0;
	for (; *folder; folder++)
		if (folder[0] == '.' && folder[1] == '.')
			return 0;
	return 1;
}

static inline void test_root_refuse(const char *setting)
{
	printf("REFUSED: %s names no folder of this test's own (port/runtime/test.py makes them)\n", setting);
	exit(TEST_ROOT_STATUS);
}

static inline void test_own_root(void)
{
	const char *root = getenv("HALO2_PORT_ROOT"), *folder;
	char setting[] = "HALO2_PORT_DRIVE_A";
	char *letter = setting + sizeof(setting) - 2;
	if (!root || !*root || !test_root_marked(root))
		test_root_refuse("HALO2_PORT_ROOT");
	for (; *letter <= 'Z'; ++*letter)
	{
		folder = getenv(setting);
		if (folder && *folder && !test_root_holds(root, folder) && !test_root_marked(folder))
			test_root_refuse(setting);
	}
}

#endif
