/* Runtime calls for the macOS graphics and window tests.
   The plain build cannot map video memory at 0x83145000 because macOS arm64
   reserves the low 4 GB. The lp64+bias build moves both views above that range. */
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../../runtime/host_faults.h"
#include "../../runtime/host_memory.h"

/* build.py compiles this file without the LLVM pass. In the biased build,
   PORT_MACOS_BASE must match the base host_bias.cpp uses for device accesses. */
#ifndef PORT_MACOS_BASE
#define PORT_MACOS_BASE 0ull
#endif

/* Aligns a video memory view to the Mac's pages and applies the build's base address.
   The video addresses are 4 KB aligned on a host with 16 KB pages, so the mapping starts
   at the page boundary below and grows by the leading bytes to cover the whole view. */
static void *port_mac_view(void *address, size_t *length)
{
	uintptr_t const page = (uintptr_t)getpagesize(), at = (uintptr_t)address;
	*length += at & (page - 1);
	return (void *)((uintptr_t)PORT_MACOS_BASE | (at & ~(page - 1)));
}

/* Map one shared block at both video addresses. Return 0 only if both mappings land
   at the requested page boundaries. Otherwise remove any views we mapped and return
   PORT_HOST_TWIN_TAKEN. Return -1 if we cannot create or size the shared block.

   The runtime interface in host_memory.h lets the caller request one view with a NULL
   second address. This test implementation still tries two mappings. With NULL,
   port_mac_view requests the second mapping at PORT_MACOS_BASE. */
int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length)
{
	char name[32];
	size_t first_length = length, second_length = length;
	void *want_a = port_mac_view(first, &first_length);
	void *want_b = port_mac_view(second, &second_length);
	void *a, *b;
	int file;
	snprintf(name, sizeof(name), "/halo2-twin-%d", (int)getpid());
	shm_unlink(name);
	file = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (file < 0)
		return -1;
	shm_unlink(name);
	if (ftruncate(file, (off_t)first_length) != 0)
	{
		close(file);
		return -1;
	}

	/* MAP_FIXED could overwrite an existing mapping. Check the returned addresses instead. */
	a = mmap(want_a, first_length, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
	b = mmap(want_b, second_length, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
	close(file);
	if (a == want_a && b == want_b)
		return 0;
	if (a != MAP_FAILED)
		munmap(a, first_length);
	if (b != MAP_FAILED)
		munmap(b, second_length);
	return PORT_HOST_TWIN_TAKEN;
}

int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length)
{
	size_t first_length = length, second_length = length;
	void *a = port_mac_view(first, &first_length), *b = port_mac_view(second, &second_length);
	return munmap(a, first_length) | munmap(b, second_length);
}

/* The tests discard the callback for changes to physical memory. */
void PORT_HOST_CALL port_host_physical_protect_call(port_host_physical_protected call)
{
	(void)call;
}

/* These runtime allocation calls are stubs. ARM64 vertex programs use
   vertex_pages.h directly from graphics_program_code.c. */
void *PORT_HOST_CALL port_host_code_memory(size_t length, const char *name)
{
	(void)length, (void)name;
	return NULL;
}

void *PORT_HOST_CALL port_host_code_pages(size_t length, const char *name)
{
	(void)length, (void)name;
	return NULL;
}

int PORT_HOST_CALL port_host_code_pages_run(void *at, size_t length, int run)
{
	(void)at, (void)length, (void)run;
	return -1;
}

int PORT_HOST_CALL port_host_code_memory_free(void *address)
{
	(void)address;
	return 0;
}

int PORT_HOST_CALL port_host_fault_stack(void)
{
	return 0;
}

void PORT_HOST_CALL port_host_interrupt(void)
{
}

/* The window needs these gamepad and player calls even though the graphics
   tests supply no gamepad input and save no player settings. */
#include "../../runtime/host_input.h"
#include "../../runtime/host_player.h"
#include "../../runtime/runtime.h"

void PORT_HOST_CALL port_gamepad_connect(int port) { (void)port; }
int PORT_HOST_CALL port_gamepad_claim(void) { return -1; }
void PORT_HOST_CALL port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	(void)port, (void)buttons, (void)analog, (void)left_x, (void)left_y, (void)right_x, (void)right_y;
}

int PORT_HOST_CALL port_gamepad_state_read(int port)
{
	(void)port;
	return 0;
}

unsigned PORT_HOST_CALL port_gamepad_forgotten(void) { return 0; }

void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port))
{
	(void)port, (void)before_read;
}
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}

int PORT_HOST_CALL port_gamepad_beside_there(int port)
{
	(void)port;
	return 0;
}
void PORT_HOST_CALL port_gamepad_away(unsigned ports) { (void)ports; }
int PORT_HOST_CALL port_gamepad_seat(int port) { return port; }
int PORT_HOST_CALL port_gamepad_lend(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
	return 0;
}
int PORT_HOST_CALL port_gamepad_script_port(void) { return -1; }
void PORT_HOST_CALL port_host_player_no_window(const char *why) { fprintf(stderr, "no window: %s\n", why); }

/* Copies the tests' root folder from HALO2_PORT_ROOT alone. Returns 0 if it is set and fits in the buffer. */
int port_root_folder(char *folder, size_t size)
{
	const char *value = getenv("HALO2_PORT_ROOT");
	return !(value && snprintf(folder, size, "%s", value) < (int)size);
}
