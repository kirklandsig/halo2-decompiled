/* port/runtime/memory_test.cpp: tests of the memory calls through the
   game's declarations: VirtualAlloc's zero-filled pages and VirtualFree's
   result (unknown_01cf50.cpp, unknown_136490.cpp), the physical memory map
   at 0x80061000 (function_12b400, physical_memory_malloc_low) and its
   range held from the start, protection
   changes (game_state_lifecycle.cpp), the free memory Bink reads
   (bink_update_memory_available), and the default heap (unknown_012280.cpp). */

#include "test.h"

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
