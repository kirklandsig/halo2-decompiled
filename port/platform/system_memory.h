/* port: memory allocation, protection and status of the console's system
   services, as the game calls them.
   Part of the platform layer's xtl.h; port/runtime has the calls.

   Values were read from the game's own compiled calls: VirtualAlloc in
   program_initialize (0x1000 alone) and transport_endpoint_allocate (0x101000
   with the top-down flag), VirtualFree in frame_buffers_release, XPhysicalProtect in
   bink_playback_open_movie. The game defines its own XMemAlloc and XMemFree, with C
   names in its build, so they are declared here with C linkage. */
#ifndef PORT_SYSTEM_MEMORY_H
#define PORT_SYSTEM_MEMORY_H

#include "system_types.h"

#define MEM_COMMIT 0x1000
#define MEM_RELEASE 0x8000
#define MEM_TOP_DOWN 0x100000

#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
#define PAGE_WRITECOMBINE 0x400

/* GlobalMemoryStatus's report: 0x20 bytes, the size stored first
   (bink_refresh_available_memory stores 0x20 and reads the free physical memory at +0xc) */
typedef struct port_memorystatus
{
	DWORD dwLength;
	DWORD port_unknown04;
	DWORD port_unknown08;
	DWORD dwAvailPhys;
	DWORD port_unknown10[4];
} MEMORYSTATUS;

/* the attribute word passed to XMemAlloc and XMemFree: the object type in
   bits 0-12 (sound_driver_static_block_allocate masks 0x1fff), the allocator in bits 16-23
   (XMemAlloc switches on the byte at bit 16), zero-filling in bit 30
   (sound_driver_static_block_allocate tests 0x40000000) */
typedef struct port_alloc_attributes
{
	DWORD dwObjectType : 13;
	DWORD port_bits13 : 3;
	DWORD dwAllocatorId : 8;
	DWORD port_bits24 : 6;
	DWORD dwZeroInitialize : 1;
	DWORD port_bit31 : 1;
} XALLOC_ATTRIBUTES;

#ifdef __cplusplus
extern "C" {
#endif

/* VirtualAlloc needs MEM_COMMIT in its type and returns NULL on failure.
   VirtualFree gives back a whole allocation: it takes only size 0 and
   MEM_RELEASE. It returns TRUE on success. */
LPVOID WINAPI VirtualAlloc(LPVOID address, SIZE_T size, DWORD allocation_type, DWORD protection);
BOOL WINAPI VirtualFree(LPVOID address, SIZE_T size, DWORD free_type);

/* XPhysicalAlloc maps contiguous memory at a fixed address. The game
   passes the physical address as an integer. The runtime sets bit 31
   to get the address where the game accesses the memory.
   An invalid request or failure to register the region sets an error
   and returns. Failure to map the registered region at the required
   address ends the program. */
void WINAPI XPhysicalAlloc(SIZE_T size, DWORD address, DWORD alignment, DWORD protection);
void WINAPI XPhysicalProtect(LPVOID address, SIZE_T size, DWORD protection);
void WINAPI MmFreeContiguousMemory(PVOID address);

/* XMemAlloc and XMemFree are the game's own (src/memory/xmemalloc_overrides.cpp).
   They choose an allocator by dwAllocatorId in the attributes: the sound
   driver's, the voice pool or, for any other, the default heap behind
   XMemAllocDefault and XMemFreeDefault. Sound driver requests with
   dwObjectType 1 share one static block. */
LPVOID WINAPI XMemAlloc(SIZE_T size, DWORD attributes);
void WINAPI XMemFree(PVOID address, DWORD attributes);
LPVOID WINAPI XMemAllocDefault(SIZE_T size, DWORD attributes);
void WINAPI XMemFreeDefault(PVOID address, DWORD attributes);

void WINAPI GlobalMemoryStatus(MEMORYSTATUS *status);

#ifdef __cplusplus
}
#endif

#endif
