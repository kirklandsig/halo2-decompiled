/* port/runtime/memory_test.cpp: tests of memory.c through the game's declarations
   (port/platform/system_memory.h), of the block seen at two addresses, and of the
   memory for instructions written at run time (code_memory.c; host_memory.h has
   both). places_test.cpp checks how the program gets its fixed addresses.

   Start at main for the order of the tests. test_twin_block checks how the
   game and graphics device share the address space. test_code_memory and
   test_code_pages check the two ways to write and run instructions.

   On a PC it runs again, by HALO2_PORT_TEST_MODE:
   - crash: a function written at run time reads address 0x10, and the crash
     report names the block it is in (output_checks.py);
   - low, as a Windows program: the link limits the program to 2 GB and
     windows/strict_system.c checks addresses. The runtime says why the game cannot run
     and ends the program with status 2. */

#include "test.h"
#include "test_root.h"
#include "host_memory.h"
#include "game_state_memory.h"

extern "C" int __cdecl fflush(void *stream);

/* Counts the notifications that XPhysicalProtect sends to protected_pages.
   Keeps the address, length and protection flags of the first eight. */
static struct
{
	long count;
	DWORD address[8];
	DWORD length[8];
	unsigned long protection[8];
} g_protected;

static void PORT_HOST_CALL protected_pages(void *address, size_t length, unsigned long protection)
{
	if (g_protected.count < 8)
	{
		g_protected.address[g_protected.count] = (DWORD)address;
		g_protected.length[g_protected.count] = (DWORD)length;
		g_protected.protection[g_protected.count] = protection;
	}
	g_protected.count++;
}

/* Returns true if saved notification n matches the address, length and
   protection flags. The first notification has index 0. */
static bool protected_call(long n, BYTE *address, DWORD length, unsigned long protection)
{
	return n < 8 && g_protected.address[n] == (DWORD)address && g_protected.length[n] == length &&
		g_protected.protection[n] == protection;
}

static const DWORD game_physical_start = 0x61000;
static const DWORD game_physical_end = 0x3145000;
static const DWORD game_length = game_physical_end - game_physical_start;
static const DWORD game_address = 0x80000000 | game_physical_start;
static const DWORD graphics_address = 0x80000000 | game_physical_end;
static const DWORD game_last_page = graphics_address - 0x1000;
static BYTE *const game_base = (BYTE *)game_address;
static const DWORD game_last = game_length - 1;

/* The graphics memory's two views start just above the game block and at its alias. */
static BYTE *const first_view = (BYTE *)graphics_address;
static BYTE *const second_view = (BYTE *)(0xf0000000 | game_physical_end);
static const DWORD view_length = 0x4000000 - game_physical_end;
/* On Windows the last 64 KB boundary in the game block starts the first view's mapping. */
static BYTE *const twin_boundary = (BYTE *)(graphics_address & ~0xfffful);

/* Request the whole range used by physical_memory_reserve_game_range. */
static void allocate_game_block()
{
	XPhysicalAlloc(game_length, game_physical_start, 0, PAGE_READWRITE);
}

/* the host's own mapping call, to see that the physical memory's range is
   held from the start: mmap on Linux (ELF; Linux values); on Windows
   VirtualAllocEx and VirtualFreeEx on the process itself, which the game
   does not call (the runtime's host layer reaches memory the same way) */
#ifdef __ELF__
extern "C" void *__cdecl mmap(void *address, unsigned long length, int protection, int flags, int fd, long offset);
extern "C" int __cdecl munmap(void *address, unsigned long length);
#define HOST_PROT_READ 1
#define HOST_PROT_WRITE 2
#define HOST_MAP_PRIVATE 0x02
#define HOST_MAP_ANONYMOUS 0x20
#define HOST_MAP_FIXED_NOREPLACE 0x100000

/* whether the host can map one page at an address (and then unmaps it) */
static bool host_can_map(DWORD address)
{
	void *result = mmap((void *)address, 0x1000, HOST_PROT_READ | HOST_PROT_WRITE,
		HOST_MAP_PRIVATE | HOST_MAP_ANONYMOUS | HOST_MAP_FIXED_NOREPLACE, -1, 0);
	if (result == (void *)-1)
		return false;
	munmap(result, 0x1000);
	return result == (void *)address;
}
#else
extern "C" __declspec(dllimport) void *__stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) void *__stdcall VirtualAllocEx(void *process, void *address, unsigned long size,
	unsigned long type, unsigned long protection);
extern "C" __declspec(dllimport) int __stdcall VirtualFreeEx(void *process, void *address, unsigned long size,
	unsigned long type);

static bool host_can_map(DWORD address)
{
	enum { HOST_MEM_COMMIT = 0x1000, HOST_MEM_RESERVE = 0x2000, HOST_MEM_RELEASE = 0x8000, HOST_PAGE_READWRITE = 4 };
	void *result = VirtualAllocEx(GetCurrentProcess(), (void *)address, 0x1000, HOST_MEM_RESERVE | HOST_MEM_COMMIT,
		HOST_PAGE_READWRITE);
	if (!result)
		return false;
	VirtualFreeEx(GetCurrentProcess(), result, 0, HOST_MEM_RELEASE);
	/* Reservation succeeded even if Windows rounded the base down to 64 KB. */
	return true;
}
#endif

/* ---- instructions written at run time (port_host_code_memory) ---- */

/* These two errno values are the same on Linux and Windows. */
enum { HOST_ENOMEM = 12, HOST_EINVAL = 22 };

typedef long (__cdecl *written_number)(void);
typedef void (__cdecl *written_rows)(float *rows, long count);

static const DWORD number_function_bytes = 6;
static const DWORD doubler_room = 32; /* Room reserved for the 24-byte loop. */

/* writes a function that returns a number */
static void write_number(BYTE *at, DWORD number)
{
	at[0] = 0xb8; /* mov eax, number */
	at[1] = (BYTE)number;
	at[2] = (BYTE)(number >> 8);
	at[3] = (BYTE)(number >> 16);
	at[4] = (BYTE)(number >> 24);
	at[5] = 0xc3; /* ret */
}

/* writes a function that doubles every float of count rows of four, each
   row on a 16-byte boundary. A loop of the kind the graphics folder
   writes (24 bytes). The count must be positive. */
static void write_doubler(BYTE *at)
{
	static const BYTE code[] = {
		0x8b, 0x44, 0x24, 0x04, /* mov eax, [esp + 4]: the rows */
		0x8b, 0x4c, 0x24, 0x08, /* mov ecx, [esp + 8]: their count */
		0x0f, 0x28, 0x00,       /* movaps xmm0, [eax] */
		0x0f, 0x58, 0xc0,       /* addps xmm0, xmm0 */
		0x0f, 0x29, 0x00,       /* movaps [eax], xmm0 */
		0x83, 0xc0, 0x10,       /* add eax, 16 */
		0x49,                   /* dec ecx */
		0x75, 0xf1,             /* jnz, back to the first movaps */
		0xc3};                  /* ret */
	for (size_t i = 0; i < sizeof(code); i++)
		at[i] = code[i];
}

/* a thread that calls one written function until it is told to stop */
static struct
{
	written_number call;
	long expected;
	volatile long started, stop, calls, wrong;
} g_runner;

static unsigned long __stdcall run_written(void *parameter)
{
	(void)parameter;
	g_runner.started = 1;
	while (!g_runner.stop)
	{
		if (g_runner.call() != g_runner.expected)
			g_runner.wrong = g_runner.wrong + 1;
		g_runner.calls = g_runner.calls + 1;
	}
	return 0;
}

static __declspec(align(16)) float g_rows[12];

/* what the host lets the program do with a page, beside reading it */
enum { HOST_PAGE_WRITES = 1, HOST_PAGE_RUNS = 2 };
static int host_page_rights(DWORD address);

#ifdef __ELF__
extern "C" int __cdecl open(const char *path, int flags, ...);
extern "C" long __cdecl read(int fd, void *buffer, unsigned long size);
extern "C" int __cdecl close(int fd);
extern "C" int __cdecl prctl(int option, ...);
#define HOST_PR_SET_VMA 0x53564d41
#define HOST_PR_SET_VMA_ANON_NAME 0

/* whether the kernel keeps names for anonymous mappings at all: the call that
   sets one, tried on a page of the test's own */
static bool host_names_mappings()
{
	void *page = mmap(NULL, 0x1000, HOST_PROT_READ | HOST_PROT_WRITE, HOST_MAP_PRIVATE | HOST_MAP_ANONYMOUS, -1, 0);
	bool named;
	if (page == (void *)-1)
		return false;
	named = prctl(HOST_PR_SET_VMA, HOST_PR_SET_VMA_ANON_NAME, (unsigned long)page, 0x1000UL,
		(unsigned long)"port test probe") == 0;
	munmap(page, 0x1000);
	return named;
}

static bool host_hex(const char **text, DWORD *value)
{
	const char *at = *text;
	DWORD number = 0;
	for (;; at++)
	{
		if (*at >= '0' && *at <= '9')
			number = number * 16 + (DWORD)(*at - '0');
		else if (*at >= 'a' && *at <= 'f')
			number = number * 16 + (DWORD)(*at - 'a' + 10);
		else
			break;
	}
	if (at == *text)
		return false;
	*text = at;
	*value = number;
	return true;
}

/* Returns the text read from /proc/self/maps, or NULL if the file fails to open.
   The text ends when the buffer fills, a read fails or the file ends. */
static const char *host_map()
{
	static char map[0x40000];
	long length = 0, got;
	int fd = open("/proc/self/maps", 0 /* O_RDONLY */);
	if (fd < 0)
		return NULL;
	while (length < (long)sizeof(map) - 1 && (got = read(fd, map + length, sizeof(map) - 1 - (unsigned long)length)) > 0)
		length += got;
	close(fd);
	map[length] = 0;
	return map;
}

/* Find the mapping containing address. Return its permissions and set end
   to the newline or end of the buffer. Return NULL if the range is absent. */
static const char *host_mapping(DWORD address, const char *&end)
{
	for (const char *line = host_map(); line && *line; line = *end ? end + 1 : end)
	{
		const char *at = line;
		DWORD first, past;
		end = line;
		while (*end && *end != '\n')
			end++;
		if (!host_hex(&at, &first) || *at != '-')
			continue;
		at++;
		if (host_hex(&at, &past) && first <= address && address < past)
			return at < end ? at + 1 : end; /* one space between start-end and rwxp */
	}
	return NULL;
}

static int host_page_rights(DWORD address)
{
	const char *end;
	const char *rights = host_mapping(address, end);
	if (!rights)
		return -1;
	/* The buffer can fill partway through the permissions. */
	return (end - rights >= 2 && rights[1] == 'w' ? HOST_PAGE_WRITES : 0) |
		(end - rights >= 3 && rights[2] == 'x' ? HOST_PAGE_RUNS : 0);
}

/* whether the mapping that holds an address is shown under a name,
   "[anon:NAME]": 1 or 0; -1 where there is no such mapping */
static int host_map_shows(DWORD address, const char *name)
{
	const char *end;
	const char *at = host_mapping(address, end);
	if (!at)
		return -1;
	char wanted[100] = "[anon:";
	test_copy(wanted + test_length(wanted), name);
	test_copy(wanted + test_length(wanted), "]");
	const unsigned long wanted_length = test_length(wanted);
	for (; (unsigned long)(end - at) >= wanted_length; at++)
	{
		unsigned long i = 0;
		while (i < wanted_length && at[i] == wanted[i])
			i++;
		if (i == wanted_length)
			return 1;
	}
	return 0;
}
#else
extern "C" __declspec(dllimport) unsigned long __stdcall VirtualQueryEx(void *process, const void *address, DWORD *place, unsigned long size);

static int host_page_rights(DWORD address)
{
	enum { WRITABLE_PROTECTIONS = 0xcc, EXECUTABLE_PROTECTIONS = 0xf0 };
	DWORD place[7]; /* its sixth word: the page's protection now */
	if (!VirtualQueryEx(GetCurrentProcess(), (const void *)address, place, sizeof(place)))
		return -1;
	return (place[5] & WRITABLE_PROTECTIONS ? HOST_PAGE_WRITES : 0) | (place[5] & EXECUTABLE_PROTECTIONS ? HOST_PAGE_RUNS : 0);
}

/* the highest address the system gives the program (host_windows.c) */
extern "C" unsigned int __cdecl port_host_highest_address(void);

/* Tests the way without addresses above 2 GB: neither the graphics memory nor the game's own can be had, asked for in
   the game's order. One line says why (output_checks.py), and the program ends. */
static int below_two_gigabytes()
{
	TEST_CHECK("XPhysicalAlloc", "the program has no address above 2 GB in this run", port_host_highest_address() < 0x80000000);
	TEST_CHECK("port_host_places_again", "makes no new start, which would not help", port_host_places_again(NULL) == 0);
	BYTE *block = (BYTE *)VirtualAlloc(NULL, 0x4000000, MEM_COMMIT, PAGE_READWRITE);
	TEST_CHECK("VirtualAlloc", "still gives memory there", block != NULL && VirtualFree(block, 0, MEM_RELEASE));
	TEST_CHECK("port_host_map_twin", "finds no place for the graphics memory",
		port_host_map_twin(first_view, second_view, view_length) == PORT_HOST_TWIN_TAKEN);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	allocate_game_block();
	printf("FAIL XPhysicalAlloc ends the program where the system has no such address\n");
	return 1;
}
#endif

#ifdef __ELF__
/* Vary the allocation size from 1 to 90000 bytes, keeping it the same on each turn. */
static DWORD block_size(DWORD index)
{
	return 1 + index * 1237 % 90000;
}

/* Checks that VirtualAlloc gives 300 blocks of many sizes below 0x80000000, each zeroed and with its own bytes, while
   half of them are freed and asked for again. The runtime picks these places itself on Linux. */
static void test_many_blocks()
{
	enum { BLOCKS = 300 };
	static BYTE *blocks[BLOCKS];
	bool low = true, own = true, again = true;
	for (int turn = 0; turn < 2; turn++)
		for (int i = 0; i < BLOCKS; i++)
		{
			DWORD size = block_size(i);
			if (turn && i % 2)
				continue;
			if (turn)
				again = VirtualFree(blocks[i], 0, MEM_RELEASE) && again;
			blocks[i] = (BYTE *)VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE);
			low = low && (long)blocks[i] > 0;
			if (!blocks[i])
				continue;
			own = own && blocks[i][0] == 0 && blocks[i][size - 1] == 0;
			test_fill(blocks[i], i + 1, size);
		}
	for (int i = 0; i < BLOCKS; i++)
	{
		DWORD size = block_size(i);
		own = own && blocks[i] && blocks[i][0] == (BYTE)(i + 1) && blocks[i][size / 2] == (BYTE)(i + 1) &&
			blocks[i][size - 1] == (BYTE)(i + 1);
		again = VirtualFree(blocks[i], 0, MEM_RELEASE) && again;
	}
	TEST_CHECK("VirtualAlloc", "300 blocks of many sizes, all below 0x80000000", low);
	TEST_CHECK("VirtualAlloc", "each zeroed and with its own bytes, places used again too", own);
	TEST_CHECK("VirtualFree", "frees them all", again);
}

/* Checks that VirtualAlloc uses addresses above 0x80000000 once the lower
   range fills, then uses the lower range again after the blocks are freed. */
static void test_full_below()
{
	enum { LARGE = 40, LARGE_SIZE = 0x4000000 };
	static BYTE *large[LARGE];
	int below = 0, above = 0;
	for (int i = 0; i < LARGE && !above; i++)
	{
		large[i] = (BYTE *)VirtualAlloc(NULL, LARGE_SIZE, MEM_COMMIT, PAGE_READWRITE);
		if ((long)large[i] > 0)
			below++;
		else if (large[i])
			above++;
	}
	printf("NOTE VirtualAlloc: %d blocks of 64 MB below 0x80000000, then %d above it\n", below, above);
	TEST_CHECK("VirtualAlloc", "1.5 GB below 0x80000000, and what is left above it once that is full", below >= 24 && above == 1);
	for (int i = 0; i < LARGE; i++)
		if (large[i])
			VirtualFree(large[i], 0, MEM_RELEASE);
	/* The search can start again from the top if there is no room
	   below the last low block. */
	BYTE *last = (BYTE *)VirtualAlloc(NULL, LARGE_SIZE, MEM_COMMIT, PAGE_READWRITE);
	TEST_CHECK("VirtualAlloc", "and below again once there is room", (long)last > 0 && VirtualFree(last, 0, MEM_RELEASE));
}

#endif

static void test_virtual_memory()
{
	BYTE *block = (BYTE *)VirtualAlloc(0, 0x1c000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	TEST_CHECK("VirtualAlloc", "gives memory", block != NULL);
	bool zero = block != NULL;
	for (long i = 0; zero && i < 0x1c000; i++)
		zero = block[i] == 0;
	TEST_CHECK("VirtualAlloc", "the memory is zero-filled", zero);
	TEST_CHECK("VirtualAlloc", "the memory is page-aligned", ((DWORD)block & 0xfff) == 0);
	if (block)
	{
		for (long i = 0; i < 0x1c000; i++)
			block[i] = (BYTE)i;
		bool kept = true;
		for (long i = 0; i < 0x1c000; i++)
			kept = kept && block[i] == (BYTE)i;
		TEST_CHECK("VirtualAlloc", "the memory is writable", kept);
	}
	TEST_CHECK("VirtualFree", "frees a whole allocation", VirtualFree(block, 0, MEM_RELEASE) != 0);
	SetLastError(0);
	TEST_CHECK("VirtualFree", "fails on memory already freed", VirtualFree(block, 0, MEM_RELEASE) == 0 && GetLastError() != 0);
	BYTE *small = (BYTE *)VirtualAlloc(NULL, 12, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	BYTE *pool = (BYTE *)VirtualAlloc(0, 0x23000, MEM_COMMIT, PAGE_READWRITE);
	TEST_CHECK("VirtualAlloc", "small blocks and MEM_COMMIT alone", small != NULL && pool != NULL && small != pool);
	/* At ages 8 and up physical_memory_allocator_reserve reads the blocks pointer as a signed limit. */
	TEST_CHECK("VirtualAlloc", "memory asked for without an address lies below 0x80000000",
		(long)block > 0 && (long)small > 0 && (long)pool > 0);
	TEST_CHECK("VirtualFree", "frees each", VirtualFree(small, 0, MEM_RELEASE) && VirtualFree(pool, 0, MEM_RELEASE));
}

/* Checks that the runtime holds the game's physical memory range from startup.
   physical_memory_reserve_game_range uses 0x80061000 up to but excluding 0x83145000.
   The host cannot map pages there. Before XPhysicalAlloc, the test requests up
   to 48 blocks of 64 MB and checks that none overlaps the range. */
static void test_range_held()
{
	TEST_CHECK("XPhysicalAlloc", "the range is held before the call (start, middle, last page)",
		!host_can_map(game_address) && !host_can_map(0x81000000) && !host_can_map(game_last_page));
	BYTE *blocks[48];
	long count = 0;
	bool outside = true, below = false;
	for (; count < 48; count++)
	{
		blocks[count] = (BYTE *)VirtualAlloc(NULL, 0x4000000, MEM_COMMIT, PAGE_READWRITE);
		if (!blocks[count])
			break;
		DWORD start = (DWORD)blocks[count];
		if (start < graphics_address && start + 0x4000000 > game_address)
			outside = false;
		if (start < game_address)
			below = true;
	}
	TEST_CHECK("XPhysicalAlloc", "64 MB VirtualAllocs past the range all fall outside it", outside && below);
	for (long i = 0; i < count; i++)
		VirtualFree(blocks[i], 0, MEM_RELEASE);
}

/* a read-only page refuses a write: ReadFile into it fails (the host reports the bad address instead of faulting) */
static void test_protection(BYTE *base, BYTE *page)
{
	HANDLE file = test_open("z:\\memory.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS, 0);
	DWORD count;
	WriteFile(file, "abcdefgh", 8, &count, NULL);
	page[0] = 1;
	port_host_physical_protect_call(protected_pages);
	XPhysicalProtect(page, 0x1000, PAGE_READONLY);
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	BOOL read_into_readonly = ReadFile(file, page, 8, &count, NULL);
	TEST_CHECK("XPhysicalProtect", "PAGE_READONLY refuses writes", !read_into_readonly && page[0] == 1);
	XPhysicalProtect(page, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
	SetFilePointer(file, 0, NULL, FILE_BEGIN);
	TEST_CHECK("XPhysicalProtect", "PAGE_READWRITE | PAGE_WRITECOMBINE allows them again",
		ReadFile(file, page, 8, &count, NULL) && count == 8 && page[0] == 'a' && page[7] == 'h');
	XPhysicalProtect(base, k_game_state_cpu_bytes, PAGE_READWRITE);
	TEST_CHECK("XPhysicalProtect", "keeps the contents", base[0] == 0x5a && page[1] == 'b');
	CloseHandle(file);
}

/* the host code hears of each change once it is made: the pages and the game's word as it passed it (host_memory.h).
   The first three are test_protection's */
static void test_protection_calls(BYTE *base, BYTE *page)
{
	TEST_CHECK("port_host_physical_protect_call", "called after each change, with the pages and the game's PAGE_ word",
		g_protected.count == 3 && protected_call(0, page, 0x1000, PAGE_READONLY) &&
		protected_call(1, page, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE) &&
		protected_call(2, base, k_game_state_cpu_bytes, PAGE_READWRITE));
	XPhysicalProtect(page + 0x10, 0x20, PAGE_READWRITE | PAGE_WRITECOMBINE);
	XPhysicalProtect(page + 0xff0, 0x20, PAGE_READWRITE);
	TEST_CHECK("port_host_physical_protect_call", "a range inside one page, or across two, is passed on as its whole pages",
		g_protected.count == 5 && protected_call(3, page, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE) &&
		protected_call(4, page, 0x2000, PAGE_READWRITE));
	/* a size of 0, a word the runtime does not take, and pages the host
	   could not change (memory just freed; not on 32-bit ARM, whose emulator
	   says that it changed them) */
	BYTE *gone = (BYTE *)VirtualAlloc(NULL, 0x1000, MEM_COMMIT, PAGE_READWRITE);
	VirtualFree(gone, 0, MEM_RELEASE);
	SetLastError(0);
	XPhysicalProtect(page, 0, PAGE_READWRITE);
	XPhysicalProtect(page, 0x1000, 0x80);
	bool refused = GetLastError() != 0;
#ifndef __arm__
	SetLastError(0);
	XPhysicalProtect(gone, 0x1000, PAGE_READWRITE);
#endif
	TEST_CHECK("port_host_physical_protect_call", "not called for a change refused or not made",
		g_protected.count == 5 && refused && GetLastError() != 0);
	port_host_physical_protect_call(NULL);
	XPhysicalProtect(page, 0x1000, PAGE_READWRITE);
	TEST_CHECK("port_host_physical_protect_call", "NULL takes the call away", g_protected.count == 5);
}

/* Checks the game's physical memory: XPhysicalAlloc maps it at its fixed address and
   refuses a block over one in use, and MmFreeContiguousMemory gives the range back.
   physical_memory_malloc_low sets the high bit of the physical address, so the game's
   allocation at 0x61000 must be accessible at 0x80061000. */
static void test_physical_memory()
{
	allocate_game_block();
	/* writes at both ends; a failed map would stop the test here */
	game_base[0] = 0x5a;
	game_base[game_last] = 0xa5;
	TEST_CHECK("XPhysicalAlloc", "maps the game's block at 0x80061000", game_base[0] == 0x5a && game_base[game_last] == 0xa5);
	test_protection(game_base, game_base + 0x10000);
	test_protection_calls(game_base, game_base + 0x10000);
	MmFreeContiguousMemory(game_base);
	SetLastError(0);
	allocate_game_block();
	const bool mapped_again = GetLastError() == 0;
	TEST_CHECK("MmFreeContiguousMemory", "frees the block, so it maps again, zero-filled", mapped_again && game_base[0] == 0);
	SetLastError(0);
	XPhysicalAlloc(0x1000, 0x100000, 0, PAGE_READWRITE);
	TEST_CHECK("XPhysicalAlloc", "refuses a block over one in use (it would lose its contents)",
		mapped_again && GetLastError() != 0 && game_base[0x100000 - game_physical_start] == 0);
	TEST_CHECK("XPhysicalAlloc", "maps again after a free", mapped_again && game_base[game_last] == 0);
	MmFreeContiguousMemory(game_base);
	TEST_CHECK("MmFreeContiguousMemory", "gives the range back to the reservation",
		!host_can_map(game_address) && !host_can_map(game_last_page));
}

/* a protection change across 0x83140000 (one allocation below it, the twin block above on Windows) */
static void test_twin_protection()
{
	SetLastError(0);
	XPhysicalProtect(twin_boundary - 0x1000, 0x2000, PAGE_READONLY);
	bool readonly = GetLastError() == 0;
	XPhysicalProtect(twin_boundary - 0x1000, 0x2000, PAGE_READWRITE);
	TEST_CHECK("XPhysicalProtect", "across the last 64 KB boundary of the game's range",
		readonly && GetLastError() == 0 && twin_boundary[0] == 3);
	twin_boundary[-1] = 4;
	TEST_CHECK("XPhysicalProtect", "and the pages are writable again", twin_boundary[-1] == 4);
#ifndef __ELF__
	TEST_CHECK("port_host_unmap_twin", "on Windows refuses while the game's memory is in the block's first unit",
		port_host_unmap_twin(first_view, second_view, view_length) == -1 && first_view[0] == 0x11);
#endif
}

/* Checks that the game's physical memory maps whole right below the graphics
   data while both views are in place, and that neither overwrites the other.
   test_two_views has written 0x11 to the first byte of graphics data. */
static void test_game_below_twin()
{
	SetLastError(0);
	allocate_game_block();
	bool allocated = GetLastError() == 0;
	TEST_CHECK("XPhysicalAlloc", "maps the game's block whole below the twin block", allocated);
	if (!allocated)
		return;
	bool game_zero = game_base[0] == 0 && game_base[game_last] == 0 && twin_boundary[0] == 0;
	game_base[0] = 1;
	twin_boundary[0] = 3;
	game_base[game_last] = 2; /* 0x83144fff */
	TEST_CHECK("XPhysicalAlloc", "the block below the twin block: zero-filled, writable to its last byte, apart from the twin block",
		game_zero && game_base[game_last] == 2 && twin_boundary[0] == 3 && first_view[0] == 0x11 && second_view[0] == 0x11);
#ifndef __ELF__
	/* on Windows the game's last 0x5000 bytes are the block's
	   first: they show in the second view's lead as well, as the
	   console shows all its memory at 0xf0000000 | p */
	TEST_CHECK("port_host_map_twin", "on Windows the game's last bytes are the block's lead (seen at 0xf3144fff too)",
		second_view[-1] == 2 && second_view[-0x5000] == 3);
#endif
	test_twin_protection();
	MmFreeContiguousMemory(game_base);
	SetLastError(0);
	allocate_game_block();
	TEST_CHECK("MmFreeContiguousMemory", "with the twin block in place, the block maps again zero-filled to its last byte",
		GetLastError() == 0 && game_base[0] == 0 && game_base[game_last] == 0 && twin_boundary[0] == 0 && first_view[0] == 0x11);
	MmFreeContiguousMemory(game_base);
}

static void test_two_views()
{
	bool zero = first_view[0] == 0 && first_view[view_length - 1] == 0 && second_view[0x123456] == 0;
	first_view[0] = 0x11;
	second_view[view_length - 1] = 0x22;
	first_view[0x123456] = 0x33;
	TEST_CHECK("port_host_map_twin", "zero-filled; what one view writes, the other reads",
		zero && second_view[0] == 0x11 && first_view[view_length - 1] == 0x22 && second_view[0x123456] == 0x33);
	TEST_CHECK("port_host_map_twin", "the same addresses again: taken, the block kept",
		port_host_map_twin(first_view, second_view, view_length) == PORT_HOST_TWIN_TAKEN && second_view[0] == 0x11);
	TEST_CHECK("port_host_map_twin", "an address in the physical memory's range: taken",
		port_host_map_twin((void *)0x81000000, NULL, 0x10000) == PORT_HOST_TWIN_TAKEN);
	test_game_below_twin();
	TEST_CHECK("port_host_unmap_twin", "takes both views away, and their places are held again",
		port_host_unmap_twin(first_view, second_view, view_length) == 0 && !host_can_map(0xf3150000) && !host_can_map(0x83150000));
	TEST_CHECK("port_host_unmap_twin", "the physical memory's range is held again to its last page",
		!host_can_map(game_address) && !host_can_map(game_last_page));
}

static void test_one_view()
{
	int mapped = port_host_map_twin(first_view, NULL, view_length);
	bool one_view = mapped == 0 && first_view[0] == 0;
	if (mapped == 0)
	{
		first_view[view_length - 1] = 5;
		one_view = one_view && first_view[view_length - 1] == 5 && !host_can_map(0xf3150000);
	}
	TEST_CHECK("port_host_map_twin", "maps again after the unmap, zero-filled; one view alone",
		one_view && port_host_unmap_twin(first_view, NULL, view_length) == 0);
	TEST_CHECK("port_host_map_twin", "refuses an address off a page boundary, or a length of 0",
		port_host_map_twin((void *)0x83145800, NULL, 0x1000) == -1 && port_host_map_twin(first_view, NULL, 0) == -1);
#ifndef __ELF__
	TEST_CHECK("port_host_map_twin", "on Windows refuses two addresses at different places in their 64 KB units",
		port_host_map_twin(first_view, (void *)0xf3146000, 0x1000) == -1);
#endif
}

/* one block seen at two addresses (host_memory.h), mapped before the game's XPhysicalAlloc, as the graphics device's
   start-up function does */
static void test_twin_block()
{
	TEST_CHECK("port_host_places", "both views' places are held before the call",
		!host_can_map(0xf3150000) && !host_can_map(0xf3ff0000) && !host_can_map(0x83150000) && !host_can_map(0x83ff0000));
	int mapped = port_host_map_twin(first_view, second_view, view_length);
	TEST_CHECK("port_host_map_twin", "maps a block at 0x83145000 and 0xf3145000, with the physical memory's range held",
		mapped == 0);
	if (mapped == 0)
		test_two_views();
	test_one_view();
	SetLastError(0);
	allocate_game_block();
	bool alone = GetLastError() == 0;
	if (alone)
	{
		game_base[game_last] = 6;
		alone = game_base[game_last] == 6;
		MmFreeContiguousMemory(game_base);
	}
	TEST_CHECK("XPhysicalAlloc", "maps the game's block whole once the twin block is gone", alone &&
		!host_can_map(game_last_page));
}

#ifndef __arm__
static const DWORD code_length = 0x2800, code_whole_length = 0x3000; /* two and a half pages are three */

/* zero-filled, and code written into it runs: a function, and a loop at the end of its last page */
static void test_code_runs(BYTE *code)
{
	bool zero = true;
	for (DWORD i = 0; zero && i < code_whole_length; i++)
		zero = code[i] == 0;
	TEST_CHECK("port_host_code_memory", "zero-filled and readable to the end of its last page", zero);

	write_number(code, 0x12345678);
	TEST_CHECK("port_host_code_memory", "a function written into it runs", ((written_number)code)() == 0x12345678);

	/* a loop over rows of floats, in the block's last 32 bytes */
	bool doubled = true;
	BYTE *const loop = code + code_whole_length - doubler_room;
	write_doubler(loop);
	for (long i = 0; i < 12; i++)
		g_rows[i] = (float)i + 0.5f;
	((written_rows)loop)(g_rows, 3);
	for (long i = 0; i < 12; i++)
		doubled = doubled && g_rows[i] == 2.0f * (float)i + 1.0f;
	TEST_CHECK("port_host_code_memory", "a loop of SSE instructions written at the end of its last page runs", doubled);

#ifdef __ELF__
	if (host_names_mappings())
		TEST_CHECK("port_host_code_memory", "on Linux the process's map shows the block under its name",
			host_map_shows((DWORD)code, "port test code") == 1 &&
			host_map_shows((DWORD)code + code_whole_length - 1, "port test code") == 1);
	else
		printf("NOTE written code: the host's kernel keeps no names for anonymous mappings; the name is not checked\n");
#endif
}

/* Checks that one thread can keep running a function while another writes
   and runs new functions elsewhere in the block, even on the same page.
   test_code_runs must first write the function that returns 0x12345678
   at the start of the block. Each round rewrites the other functions
   at the same addresses with new return values. Both threads must get
   the numbers they expect. */
static void test_code_beside(BYTE *code)
{
	g_runner.call = (written_number)code;
	g_runner.expected = 0x12345678;
	HANDLE thread = CreateThread(NULL, 0x4000, run_written, NULL, 0, NULL);
	DWORD start = GetTickCount();
	while (thread && !g_runner.started && GetTickCount() - start < 10000)
		SwitchToThread();
	bool all_calls_passed = thread != NULL && g_runner.started;
	long before = g_runner.calls, rounds = 0, written = 0;
	while (all_calls_passed && (rounds < 20 || g_runner.calls - before < 1000) && GetTickCount() - start < 30000)
	{
		for (DWORD at = 16; all_calls_passed && at + number_function_bytes <= code_whole_length - doubler_room;
			at += number_function_bytes)
		{
			DWORD number = ((DWORD)rounds << 16) | at;
			write_number(code + at, number);
			all_calls_passed = ((written_number)(code + at))() == (long)number;
			written++;
		}
		rounds++;
	}
	long beside = g_runner.calls - before;
	g_runner.stop = 1;
	if (thread)
	{
		WaitForSingleObject(thread, INFINITE);
		CloseHandle(thread);
	}
	TEST_CHECK("port_host_code_memory", "one thread writes and runs new functions while another runs one written before in the same page",
		all_calls_passed && rounds >= 20 && beside >= 1000 && g_runner.wrong == 0);
	printf("NOTE written code: %ld functions written and run in %ld rounds, beside %ld calls on the other thread\n",
		written, rounds, beside);
}

/* Checks that a one-byte request gets a separate page that can run code.
   Invalid lengths give EINVAL. A valid request too large for the host gives ENOMEM. */
static void test_code_refusals(BYTE *code, BYTE *other)
{
	bool apart = other != NULL && ((DWORD)other & 0xfff) == 0 && (other + 0x1000 <= code || other >= code + code_whole_length);
	if (apart)
	{
		BYTE *const last_function = other + 0x1000 - number_function_bytes;
		write_number(last_function, 77);
		apart = ((written_number)last_function)() == 77 && ((written_number)code)() == 0x12345678;
	}
	TEST_CHECK("port_host_code_memory", "a second block, of 1 byte and with no name, is a whole page of its own", apart);
	TEST_CHECK("port_host_code_memory", "refuses a length of 0, and one that does not round up to pages (errno EINVAL)",
		port_host_code_memory(0, "port test code") == NULL && host_errno() == HOST_EINVAL &&
		port_host_code_memory(0xfffff001, NULL) == NULL && host_errno() == HOST_EINVAL);
	TEST_CHECK("port_host_code_memory", "gives NULL for more than the host has (errno ENOMEM)",
		port_host_code_memory(0xfffff000, NULL) == NULL && host_errno() == HOST_ENOMEM);
}

/* whose code an address is in, for a crash's report */
static void test_code_names(BYTE *code, BYTE *other)
{
	size_t first_byte = 1, last_byte = 0, unnamed = 1;
	const char *names[3] = {port_host_code_memory_name(code, &first_byte),
		port_host_code_memory_name(code + code_whole_length - 1, &last_byte), port_host_code_memory_name(other, &unnamed)};
	TEST_CHECK("port_host_code_memory_name", "names an address's block and gives its place there, from the first byte to the last",
		names[0] && test_same(names[0], "port test code") && first_byte == 0 &&
		names[1] && test_same(names[1], "port test code") && last_byte == code_whole_length - 1);
	TEST_CHECK("port_host_code_memory_name", "an empty name for a block given none",
		names[2] && names[2][0] == 0 && unnamed == 0);
	long own = 0;
	TEST_CHECK("port_host_code_memory_name", "NULL for an address in no block (the program's code, its stack, NULL)",
		port_host_code_memory_name((const void *)&test_code_names, NULL) == NULL && port_host_code_memory_name(&own, NULL) == NULL &&
		port_host_code_memory_name(NULL, NULL) == NULL);
}

/* Checks the limit of 32 live code blocks and whether freeing blocks
   makes room for another. test_code_memory already holds two blocks,
   so 30 more allocations should succeed before the next fails. */
static void test_code_blocks()
{
	BYTE *many[32];
	long got = 0;
	int last_error = 0;
	for (; got < 32; got++)
	{
		many[got] = (BYTE *)port_host_code_memory(0x1000, "port test code");
		if (!many[got])
		{
			last_error = host_errno();
			break;
		}
	}
	TEST_CHECK("port_host_code_memory", "gives 32 blocks at a time, and then none (errno ENOMEM)",
		got == 30 && last_error == HOST_ENOMEM);
	bool freed = true;
	for (long i = 0; i < got; i++)
		freed = port_host_code_memory_free(many[i]) == 0 && freed;
	BYTE *again = (BYTE *)port_host_code_memory(0x1000, NULL);
	TEST_CHECK("port_host_code_memory_free", "frees each, and the places are there again",
		freed && again != NULL && port_host_code_memory_free(again) == 0);
}

/* Checks that a block's name of more than 79 characters is kept to its first 79. */
static void test_code_long_name()
{
	char kept[100];
	for (long i = 0; i < 99; i++)
		kept[i] = (char)('a' + i % 26);
	kept[99] = 0;
	BYTE *renamed = (BYTE *)port_host_code_memory(0x1000, kept);
	const char *cut = renamed ? port_host_code_memory_name(renamed + 5, NULL) : NULL;
	kept[79] = 0;
	TEST_CHECK("port_host_code_memory_name", "a longer name is kept to its first 79 characters", cut && test_same(cut, kept));
	if (renamed)
		port_host_code_memory_free(renamed);
}

/* frees code and tests the refusals before and after */
static void test_code_freed(BYTE *code)
{
	TEST_CHECK("port_host_code_memory_free", "refuses an address inside a block, and NULL (errno EINVAL); the block stays",
		port_host_code_memory_free(code + 0x1000) == -1 && host_errno() == HOST_EINVAL &&
		port_host_code_memory_free(NULL) == -1 && host_errno() == HOST_EINVAL &&
		((written_number)code)() == 0x12345678);
	bool held = !host_can_map((DWORD)code) && !host_can_map((DWORD)code + 0x2000);
	TEST_CHECK("port_host_code_memory_free", "takes a whole block away: the host can map its first page again",
		held && port_host_code_memory_free(code) == 0 && host_can_map((DWORD)code));
	TEST_CHECK("port_host_code_memory_name", "NULL for an address of a block freed", port_host_code_memory_name(code, NULL) == NULL);
	test_code_long_name();	/* reuse the free slot on the list */
	TEST_CHECK("port_host_code_memory_free", "refuses a block freed already (errno EINVAL)",
		port_host_code_memory_free(code) == -1 && host_errno() == HOST_EINVAL);
}

/* memory for instructions written at run time (host_memory.h): what the graphics folder's writer of a draw's
   color steps relies on */
static void test_code_memory()
{
	BYTE *code = (BYTE *)port_host_code_memory(code_length, "port test code");
	TEST_CHECK("port_host_code_memory", "gives memory on a page boundary", code != NULL && ((DWORD)code & 0xfff) == 0);
	if (!code)
		return;
	test_code_runs(code);
	test_code_beside(code);
	BYTE *other = (BYTE *)port_host_code_memory(1, NULL);
	test_code_refusals(code, other);
	test_code_names(code, other);
	test_code_blocks();
	test_code_freed(code);
	if (other)
		port_host_code_memory_free(other);
}

/* the same memory with its pages never writable and runnable at once */
static void test_code_pages()
{
	const DWORD length = 0x4000;
	BYTE *code = (BYTE *)port_host_code_pages(length - 0x800, "port test pages");
	TEST_CHECK("port_host_code_pages", "gives memory on a page boundary", code != NULL && ((DWORD)code & 0xfff) == 0);
	if (code)
	{
		TEST_CHECK("port_host_code_pages", "that may be written and not run at first", host_page_rights((DWORD)code) == HOST_PAGE_WRITES &&
			host_page_rights((DWORD)code + length - 1) == HOST_PAGE_WRITES);
		const DWORD crossing_offset = 0x2000 - number_function_bytes / 2;
		BYTE *const across_pages = code + crossing_offset;
		write_number(across_pages, 0x12345678);
		TEST_CHECK("port_host_code_pages_run", "makes the pages a part touches runnable, and no other",
			port_host_code_pages_run(across_pages, number_function_bytes, 1) == 0 && host_page_rights((DWORD)code) == HOST_PAGE_WRITES &&
			host_page_rights((DWORD)code + 0x1000) == HOST_PAGE_RUNS && host_page_rights((DWORD)code + 0x2000) == HOST_PAGE_RUNS &&
			host_page_rights((DWORD)code + 0x3000) == HOST_PAGE_WRITES);
		TEST_CHECK("port_host_code_pages_run", "and a function written there runs", ((written_number)across_pages)() == 0x12345678);
		bool all_rewrites_passed = true;
		for (DWORD i = 0; all_rewrites_passed && i < 200; i++)
		{
			all_rewrites_passed = port_host_code_pages_run(across_pages, number_function_bytes, 0) == 0 &&
				host_page_rights((DWORD)code + 0x2000) == HOST_PAGE_WRITES;
			if (all_rewrites_passed)
				write_number(across_pages, i);
			all_rewrites_passed = all_rewrites_passed && port_host_code_pages_run(across_pages, number_function_bytes, 1) == 0 &&
				((written_number)across_pages)() == (long)i;
		}
		TEST_CHECK("port_host_code_pages_run", "written again and run again, 200 times", all_rewrites_passed);
		size_t offset = 0;
		const char *name = port_host_code_memory_name(across_pages, &offset);
		TEST_CHECK("port_host_code_memory_name", "names such a block too",
			name && test_same(name, "port test pages") && offset == crossing_offset);
		BYTE *other = (BYTE *)port_host_code_memory(0x1000, NULL);
		TEST_CHECK("port_host_code_pages_run", "refuses no length, a part past the block's end, one in no block, and a block of the other call's (errno EINVAL)",
			port_host_code_pages_run(code, 0, 1) == -1 && host_errno() == HOST_EINVAL &&
			port_host_code_pages_run(code + 0x3000, 0x1001, 1) == -1 && host_errno() == HOST_EINVAL &&
			port_host_code_pages_run(g_rows, 16, 1) == -1 && host_errno() == HOST_EINVAL &&
			other != NULL && port_host_code_pages_run(other, 16, 1) == -1 && host_errno() == HOST_EINVAL &&
			host_page_rights((DWORD)other) == (HOST_PAGE_WRITES | HOST_PAGE_RUNS));
		TEST_CHECK("port_host_code_memory_free", "frees both kinds", port_host_code_memory_free(code) == 0 &&
			(!other || port_host_code_memory_free(other) == 0));
	}
}

/* the crash way: a function written at byte 0x1230 of a block, whose first
   instruction reads address 0x10 (nothing is mapped there). Asking for its frame's
   address gives the caller a frame pointer, as most functions of the game have */
static void *volatile g_frame;
static __declspec(noinline) int crash_in_written_code()
{
	g_frame = __builtin_frame_address(0);
	BYTE *code = (BYTE *)port_host_code_memory(code_length, "port test code");
	TEST_CHECK("port_host_code_memory", "gives the block the crash is in", code != NULL);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	if (!code)
		return 1;
	write_number(code + 0x1230, 0x10);
	code[0x1230] = 0xa1; /* mov eax, [0x10] */
	fflush(NULL);
	((written_number)(code + 0x1230))();
	g_frame = NULL; /* so that the call is no jump */
	return 1;
}

#endif

/* Checks for nonzero free physical memory and an unchanged structure length.
   bink_update_memory_available reads dwAvailPhys to track free memory for movie playback. */
static void test_status()
{
	MEMORYSTATUS status;
	test_fill(&status, 0, sizeof(status));
	status.dwLength = sizeof(status);
	GlobalMemoryStatus(&status);
	TEST_CHECK("GlobalMemoryStatus", "reports free physical memory", status.dwAvailPhys > 0 && status.dwLength == 0x20);
}

/* the default heap behind XMemAlloc */
static void test_default_heap()
{
	enum { OBJECT_TYPE = 5, ALLOCATOR_ID = 1, ZERO_INITIALIZE = 1 << 30 };
	const DWORD attributes = ZERO_INITIALIZE | (ALLOCATOR_ID << 16) | OBJECT_TYPE;
	BYTE *block = (BYTE *)XMemAllocDefault(1000, attributes);
	bool zero = block != NULL;
	for (long i = 0; zero && i < 1000; i++)
		zero = block[i] == 0;
	TEST_CHECK("XMemAllocDefault", "gives memory, zero-filled when bit 30 is set", zero);
	TEST_CHECK("XMemAllocDefault", "16-BYTE aligned", ((DWORD)block & 15) == 0);
	XMemFreeDefault(block, attributes);
	TEST_CHECK("XMemFreeDefault", "frees it", true);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	(void)mode; /* (on ARM Linux there is no other way) */
#ifndef __arm__
	if (mode && test_same(mode, "crash"))
		return crash_in_written_code();
#endif
#ifndef __ELF__
	if (mode && test_same(mode, "low"))
		return below_two_gigabytes();
#endif
	test_virtual_memory();
#ifdef __ELF__
	test_many_blocks();
	test_full_below();
#endif
	test_range_held();
	test_physical_memory();
	test_twin_block();
#ifndef __arm__
	test_code_memory();
	test_code_pages();
#endif
	test_status();
	test_default_heap();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
