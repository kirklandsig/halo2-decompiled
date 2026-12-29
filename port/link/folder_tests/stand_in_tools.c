/* port/link/folder_tests/stand_in_tools.c: made-up programs for the test of update.cmd (update.py). One program does the
   work of the name it has:

   curl.exe      copies a file of the folder PORT_TEST_SERVER in the place of a download, and writes its arguments
                 separated by spaces into requests.txt there. With PORT_TEST_BROKEN_OFF it copies half a ZIP file
                 and ends with that status.
   tar.exe       unpacks a ZIP file whose files are stored as they are, without the first folder of each name.
   certutil.exe  prints a file's SHA-256 between two lines of words, as Windows's own does.
   any other     a game that runs until its input ends, such as halo2-port.exe. If given a file name on the command line,
                 it prevents other programs from opening that file while it runs. */
#include "port/runtime/host_windows.h"
#include "port/runtime/windows/dlfcn.h"
enum { NAME_SIZE = 1024, SHA256_SIZE = 32, FOR_NOBODY_ELSE = 0x10 };
enum { BROKEN_ZIP = 1, NOT_DONE = 2, NO_HOST = 6 };		/* what the programs end with */
int __cdecl _sopen(const char *name, int flags, int shared, ...);
static unsigned char *read_file(const char *name, size_t *size)
{
	FILE *file = fopen(name, "rb");
	unsigned char *data;
	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	*size = (size_t)ftell(file);
	fseek(file, 0, SEEK_SET);
	data = malloc(*size + 1);
	*size = fread(data, 1, *size, file);
	fclose(file);
	return data;
}
static void write_file(const char *name, const char *mode, const void *data, size_t size)
{
	FILE *file = fopen(name, mode);
	if (!file)
		exit(NOT_DONE);
	fwrite(data, 1, size, file);
	fclose(file);
}
static const char *option(int argc, char **argv, const char *name)
{
	int i;
	for (i = 1; i + 1 < argc; i++)
		if (strcmp(argv[i], name) == 0)
			return argv[i + 1];
	exit(NOT_DONE);
}
static int curl(int argc, char **argv)
{
	const char *link = argv[argc - 1], *broken_off = getenv("PORT_TEST_BROKEN_OFF");
	const int is_list = strstr(link, "api.github.com") != NULL;
	char name[NAME_SIZE];
	unsigned char *data;
	size_t size;
	int i;
	snprintf(name, sizeof(name), "%s\\requests.txt", getenv("PORT_TEST_SERVER"));
	for (i = 1; i < argc; i++)
	{
		write_file(name, "ab", argv[i], strlen(argv[i]));
		write_file(name, "ab", i + 1 < argc ? " " : "\n", 1);
	}
	snprintf(name, sizeof(name), "%s\\%s", getenv("PORT_TEST_SERVER"), is_list ? "releases.json" : strrchr(link, '/') + 1);
	data = read_file(name, &size);
	if (!data)
	{
		fprintf(stderr, "curl: (6) Could not resolve host\n");
		return NO_HOST;
	}
	write_file(option(argc, argv, "--output"), "wb", data, broken_off && !is_list ? size / 2 : size);
	return broken_off && !is_list ? atoi(broken_off) : 0;
}
static unsigned int little_endian(const unsigned char *at, int bytes)
{
	return bytes ? at[0] | little_endian(at + 1, bytes - 1) << 8 : 0;
}
/* Unpacks the ZIP file named by -xf into the folder named by -C. A missing option or a missing final argument
   ends the program with NOT_DONE. Returns BROKEN_ZIP if the value of --strip-components is not 1,
   the first header is missing or a file it checks extends past the end of the ZIP.
   It checks a file only when more than 30 bytes remain. It does not check whether more headers should follow.
   Each file header starts with "PK\3\4". The file size is at byte 18. The lengths of the name and
   the extra field are at bytes 26 and 28. */
static int tar(int argc, char **argv)
{
	enum { HEAD = 30 };
	const char *folder = option(argc, argv, "-C");
	char name[NAME_SIZE], path[NAME_SIZE];
	size_t size, at = 0;
	unsigned char *zip = read_file(option(argc, argv, "-xf"), &size);
	if (strcmp(option(argc, argv, "--strip-components"), "1") != 0 || !zip || size < HEAD || memcmp(zip, "PK\3\4", 4) != 0)
		return BROKEN_ZIP;
	while (at + HEAD < size && memcmp(zip + at, "PK\3\4", 4) == 0)
	{
		const unsigned char *head = zip + at;
		const unsigned int length = little_endian(head + 18, 4), name_length = little_endian(head + 26, 2);
		char *part;
		snprintf(name, sizeof(name), "%.*s", (int)name_length, (const char *)head + HEAD);
		at += HEAD + name_length + little_endian(head + 28, 2);
		if (at + length > size)
			return BROKEN_ZIP;
		part = strchr(name, '/');
		if (part)
		{
			snprintf(path, sizeof(path), "%s%s", folder, part);
			for (part = path + strlen(folder) + 1; (part = strchr(part, '/')) != NULL; *part++ = '/')
			{
				*part = 0;
				mkdir(path, 0777);
			}
			write_file(path, "wb", zip + at, length);
		}
		at += length;
	}
	return 0;
}
static int certutil(int argc, char **argv)
{
	long (__stdcall *open_algorithm)(void **algorithm, const unsigned short *name, const unsigned short *maker, unsigned long flags);
	long (__stdcall *hash)(void *algorithm, void *key, unsigned long key_size, void *data, unsigned long size, void *sum, unsigned long sum_size);
	void *library = dlopen("bcrypt.dll", RTLD_NOW), *algorithm = NULL;
	unsigned char sum[SHA256_SIZE];
	size_t size, i;
	unsigned char *data = read_file(option(argc, argv, "-hashfile"), &size);
	*(void **)&open_algorithm = dlsym(library, "BCryptOpenAlgorithmProvider");
	*(void **)&hash = dlsym(library, "BCryptHash");
	if (!data || strcmp(argv[argc - 1], "SHA256") != 0 || open_algorithm(&algorithm, L"SHA256", NULL, 0) != 0 ||
		hash(algorithm, NULL, 0, data, (unsigned long)size, sum, sizeof(sum)) != 0)
		return NOT_DONE;
	printf("SHA256 hash of %s:\n", argv[2]);
	for (i = 0; i < sizeof(sum); i++)
		printf("%02x", sum[i]);
	printf("\nCertUtil: -hashfile command completed successfully.\n");
	return 0;
}
int main(int argc, char **argv)
{
	char letter;
	const char *folder_end = strrchr(argv[0], '\\'), *name = folder_end ? folder_end + 1 : argv[0];
	if (strcmp(name, "curl.exe") == 0)
		return curl(argc, argv);
	if (strcmp(name, "tar.exe") == 0)
		return tar(argc, argv);
	if (strcmp(name, "certutil.exe") == 0)
		return certutil(argc, argv);
	if (argc > 1 && _sopen(argv[1], O_RDONLY, FOR_NOBODY_ELSE) < 0)
		return NOT_DONE;
	printf("the game runs\n");
	fflush(stdout);
	while (read(0, &letter, 1) == 1)
		;
	return 0;
}
