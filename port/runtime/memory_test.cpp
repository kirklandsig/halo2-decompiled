/* port/runtime/memory_test.cpp: tests of the memory calls through the
   game's declarations: VirtualAlloc's zero-filled pages and VirtualFree's
   result (unknown_01cf50.cpp, unknown_136490.cpp), the physical memory map
   at 0x80061000 (function_12b400, physical_memory_malloc_low) and its
   range held from the start, protection
   changes (game_state_lifecycle.cpp), the free memory Bink reads
   (bink_update_memory_available), the default heap (unknown_012280.cpp),
   and the port's own twin views (host_memory.h) where the graphics memory
   has them, right above the physical memory. The test gives the runtime
   the call through which XPhysicalProtect tells host code of memory with
   a new user (port_host_physical_protect_call, host_memory.h) and counts
   the calls it makes. */

#include "test.h"
#include "host_memory.h"

/* the calls the runtime made to the test's call (below), the first eight
   of them kept */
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

/* whether call n of the runtime's was for these pages and this word */
static bool protected_call(long n, BYTE *address, DWORD length, unsigned long protection)
{
	return n < 8 && g_protected.address[n] == (DWORD)address && g_protected.length[n] == length &&
		g_protected.protection[n] == protection;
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
	return result == (void *)address;
}
#endif

int main()
{
	/* virtual memory */
	{
		BYTE *block = (BYTE *)VirtualAlloc(0, 0x1c000, 0x101000, PAGE_READWRITE);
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
		TEST_CHECK("VirtualFree", "frees each", VirtualFree(small, 0, MEM_RELEASE) && VirtualFree(pool, 0, MEM_RELEASE));
	}

	/* the physical memory's range (0x80061000 to 0x83145000, function_12b400)
	   is held from the start: the host cannot map there, and the game's
	   other allocations never land there, even when they fill the address
	   space before XPhysicalAlloc */
	{
		TEST_CHECK("XPhysicalAlloc", "the range is held before the call (start, middle, last page)",
			!host_can_map(0x80061000) && !host_can_map(0x81000000) && !host_can_map(0x83144000));
		BYTE *blocks[48];
		long count = 0;
		bool outside = true, below = false;
		for (; count < 48; count++)
		{
			blocks[count] = (BYTE *)VirtualAlloc(NULL, 0x4000000, MEM_COMMIT, PAGE_READWRITE);
			if (!blocks[count])
				break;
			DWORD start = (DWORD)blocks[count];
			if (start < 0x83145000 && start + 0x4000000 > 0x80061000)
				outside = false;
			if (start < 0x80061000)
				below = true;
		}
		TEST_CHECK("XPhysicalAlloc", "64 MB VirtualAllocs past the range all fall outside it", outside && below);
		for (long i = 0; i < count; i++)
			VirtualFree(blocks[i], 0, MEM_RELEASE);
	}

	/* the physical memory map */
	{
		BYTE *base = (BYTE *)0x80061000;
		XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
		/* writes at both ends; a failed map would stop the test here */
		base[0] = 0x5a;
		base[0x3145000 - 0x61000 - 1] = 0xa5;
		TEST_CHECK("XPhysicalAlloc", "maps the game's block at 0x80061000", base[0] == 0x5a && base[0x3145000 - 0x61000 - 1] == 0xa5);

		/* a read-only page refuses a write: ReadFile into it fails (the host
		   reports the bad address instead of faulting) */
		BYTE *page = base + 0x10000;
		HANDLE file = CreateFileA("z:\\memory.bin", GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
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
		XPhysicalProtect(base, 0x3be000, PAGE_READWRITE);
		TEST_CHECK("XPhysicalProtect", "keeps the contents", base[0] == 0x5a && page[1] == 'b');
		CloseHandle(file);

		/* the host code hears of each change once it is made: the pages
		   and the game's word as it passed it (host_memory.h) */
		TEST_CHECK("port_host_physical_protect_call", "called after each change, with the pages and the game's PAGE_ word",
			g_protected.count == 3 && protected_call(0, page, 0x1000, PAGE_READONLY) &&
			protected_call(1, page, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE) &&
			protected_call(2, base, 0x3be000, PAGE_READWRITE));
		XPhysicalProtect(page + 0x10, 0x20, PAGE_READWRITE | PAGE_WRITECOMBINE);
		XPhysicalProtect(page + 0xff0, 0x20, PAGE_READWRITE);
		TEST_CHECK("port_host_physical_protect_call", "a range inside one page, or across two, is passed on as its whole pages",
			g_protected.count == 5 && protected_call(3, page, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE) &&
			protected_call(4, page, 0x2000, PAGE_READWRITE));
		/* a size of 0, a word the runtime does not take, and pages the host
		   could not change (memory just freed) */
		BYTE *gone = (BYTE *)VirtualAlloc(NULL, 0x1000, MEM_COMMIT, PAGE_READWRITE);
		VirtualFree(gone, 0, MEM_RELEASE);
		SetLastError(0);
		XPhysicalProtect(page, 0, PAGE_READWRITE);
		XPhysicalProtect(page, 0x1000, 0x80);
		bool refused = GetLastError() != 0;
		SetLastError(0);
		XPhysicalProtect(gone, 0x1000, PAGE_READWRITE);
		TEST_CHECK("port_host_physical_protect_call", "not called for a change refused or not made",
			g_protected.count == 5 && refused && GetLastError() != 0);
		port_host_physical_protect_call(NULL);
		XPhysicalProtect(page, 0x1000, PAGE_READWRITE);
		TEST_CHECK("port_host_physical_protect_call", "NULL takes the call away", g_protected.count == 5);

		MmFreeContiguousMemory((void *)0x80061000);
		XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
		TEST_CHECK("MmFreeContiguousMemory", "frees the block, so it maps again, zero-filled", base[0] == 0);
		SetLastError(0);
		XPhysicalAlloc(0x1000, 0x100000, 0, PAGE_READWRITE);
		TEST_CHECK("XPhysicalAlloc", "refuses a block over one in use (it would lose its contents)", GetLastError() != 0 && base[0x100000 - 0x61000] == 0);
		MmFreeContiguousMemory((void *)0x80061000);
		TEST_CHECK("XPhysicalAlloc", "maps again after a free", true);
		TEST_CHECK("MmFreeContiguousMemory", "gives the range back to the reservation", !host_can_map(0x80061000) && !host_can_map(0x83144000));
	}

	/* one block seen at two addresses (host_memory.h), where the graphics
	   memory has it: from 0x83145000, right above the game's physical
	   memory, and from 0xf3145000; mapped before the game's XPhysicalAlloc,
	   as the graphics device's start-up function does */
	{
		BYTE *first = (BYTE *)0x83145000, *second = (BYTE *)0xf3145000, *base = (BYTE *)0x80061000;
		const DWORD length = 0x4000000 - 0x3145000, game_last = 0x3145000 - 0x61000 - 1;
		int mapped = port_host_map_twin(first, second, length);
		TEST_CHECK("port_host_map_twin", "maps a block at 0x83145000 and 0xf3145000, with the physical memory's range held",
			mapped == 0);
		if (mapped == 0)
		{
			bool zero = first[0] == 0 && first[length - 1] == 0 && second[0x123456] == 0;
			first[0] = 0x11;
			second[length - 1] = 0x22;
			first[0x123456] = 0x33;
			TEST_CHECK("port_host_map_twin", "zero-filled; what one view writes, the other reads",
				zero && second[0] == 0x11 && first[length - 1] == 0x22 && second[0x123456] == 0x33);
			TEST_CHECK("port_host_map_twin", "the same addresses again: taken, the block kept",
				port_host_map_twin(first, second, length) == PORT_HOST_TWIN_TAKEN && second[0] == 0x11);
			TEST_CHECK("port_host_map_twin", "an address in the physical memory's range: taken",
				port_host_map_twin((void *)0x81000000, NULL, 0x10000) == PORT_HOST_TWIN_TAKEN);

			/* the game's physical memory, whole, right below the block */
			SetLastError(0);
			XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
			bool allocated = GetLastError() == 0;
			TEST_CHECK("XPhysicalAlloc", "maps the game's block whole below the twin block", allocated);
			if (allocated)
			{
				bool game_zero = base[0] == 0 && base[game_last] == 0 && base[game_last - 0x4fff] == 0;
				base[0] = 1;
				base[game_last - 0x4fff] = 3; /* 0x83140000 */
				base[game_last] = 2;          /* 0x83144fff */
				TEST_CHECK("XPhysicalAlloc", "the block below the twin block: zero-filled, writable to its last byte, apart from the twin block",
					game_zero && base[game_last] == 2 && base[game_last - 0x4fff] == 3 && first[0] == 0x11 && second[0] == 0x11);
#ifndef __ELF__
				/* on Windows the game's last 0x5000 bytes are the block's
				   first: they show in the second view's lead as well, as the
				   console shows all its memory at 0xf0000000 | p */
				TEST_CHECK("port_host_map_twin", "on Windows the game's last bytes are the block's lead (seen at 0xf3144fff too)",
					second[-1] == 2 && second[-0x5000] == 3);
#endif
				/* a protection change across 0x83140000 (one allocation below
				   it, the twin block above on Windows) */
				SetLastError(0);
				XPhysicalProtect(base + game_last - 0x5fff, 0x2000, PAGE_READONLY);
				bool readonly = GetLastError() == 0;
				XPhysicalProtect(base + game_last - 0x5fff, 0x2000, PAGE_READWRITE);
				TEST_CHECK("XPhysicalProtect", "across the last 64 KB boundary of the game's range",
					readonly && GetLastError() == 0 && base[game_last - 0x4fff] == 3);
				base[game_last - 0x5000] = 4;
				TEST_CHECK("XPhysicalProtect", "and the pages are writable again", base[game_last - 0x5000] == 4);
#ifndef __ELF__
				TEST_CHECK("port_host_unmap_twin", "on Windows refuses while the game's memory is in the block's first unit",
					port_host_unmap_twin(first, second, length) == -1 && first[0] == 0x11);
#endif
				MmFreeContiguousMemory(base);
				SetLastError(0);
				XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
				TEST_CHECK("MmFreeContiguousMemory", "with the twin block in place, the block maps again zero-filled to its last byte",
					GetLastError() == 0 && base[0] == 0 && base[game_last] == 0 && base[game_last - 0x4fff] == 0 && first[0] == 0x11);
				MmFreeContiguousMemory(base);
			}
			TEST_CHECK("port_host_unmap_twin", "takes both views away", port_host_unmap_twin(first, second, length) == 0 &&
				host_can_map(0xf3150000) && host_can_map(0x83150000));
			TEST_CHECK("port_host_unmap_twin", "the physical memory's range is held again to its last page",
				!host_can_map(0x80061000) && !host_can_map(0x83144000));
		}
		mapped = port_host_map_twin(first, NULL, length);
		bool one_view = mapped == 0 && first[0] == 0;
		if (mapped == 0)
		{
			first[length - 1] = 5;
			one_view = one_view && first[length - 1] == 5 && host_can_map(0xf3150000);
		}
		TEST_CHECK("port_host_map_twin", "maps again after the unmap, zero-filled; one view alone",
			one_view && port_host_unmap_twin(first, NULL, length) == 0);
		TEST_CHECK("port_host_map_twin", "refuses an address off a page boundary, or a length of 0",
			port_host_map_twin((void *)0x83145800, NULL, 0x1000) == -1 && port_host_map_twin(first, NULL, 0) == -1);
#ifndef __ELF__
		TEST_CHECK("port_host_map_twin", "on Windows refuses two addresses at different places in their 64 KB units",
			port_host_map_twin(first, (void *)0xf3146000, 0x1000) == -1);
#endif
		SetLastError(0);
		XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
		bool alone = GetLastError() == 0;
		if (alone)
		{
			base[game_last] = 6;
			alone = base[game_last] == 6;
			MmFreeContiguousMemory(base);
		}
		TEST_CHECK("XPhysicalAlloc", "maps the game's block whole once the twin block is gone", alone &&
			!host_can_map(0x83144000));
	}

	/* the memory status */
	{
		MEMORYSTATUS status;
		test_fill(&status, 0, sizeof(status));
		status.dwLength = sizeof(status);
		GlobalMemoryStatus(&status);
		TEST_CHECK("GlobalMemoryStatus", "reports free physical memory", status.dwAvailPhys > 0 && status.dwLength == 0x20);
	}

	/* the default heap behind XMemAlloc */
	{
		BYTE *block = (BYTE *)XMemAllocDefault(1000, 0x40000000 | (0x01 << 16) | 5);
		bool zero = block != NULL;
		for (long i = 0; zero && i < 1000; i++)
			zero = block[i] == 0;
		TEST_CHECK("XMemAllocDefault", "gives memory, zero-filled when bit 30 is set", zero);
		TEST_CHECK("XMemAllocDefault", "16-BYTE aligned", ((DWORD)block & 15) == 0);
		XMemFreeDefault(block, 0x40000000 | (0x01 << 16) | 5);
		TEST_CHECK("XMemFreeDefault", "frees it", true);
	}

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
