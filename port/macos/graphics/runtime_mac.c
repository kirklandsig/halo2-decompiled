/* port/macos/graphics/runtime_mac.c: the few calls of port/runtime that the
   graphics device and its tests make, for macOS, in place of
   port/runtime/memory.c (Linux). Enough for tests, not for the game: the
   addresses asked for are used as they are, so a place below 4 GB (the video
   memory at 0x83145000) is refused, as macOS arm64 gives none there. */
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../../runtime/host_faults.h"
#include "../../runtime/host_memory.h"

/* Where the views go: 0 for the plain build; the second build (the device
   under port/macos/pass/host_bias.cpp) gives the base from
   port/macos/pass/guest_bias.h, which that pass adds to the device's own
   accesses. */
#ifndef PORT_MACOS_BASE
#define PORT_MACOS_BASE 0ull
#endif

/* Apple Silicon has 16 KB pages and the views start on 4 KB (0x83145000):
   each is mapped from the 16 KB boundary below, as Windows does from its 64 KB
   one (the game's own memory would share that page) */
static void *port_mac_view(void *address, size_t *length)
{
	uintptr_t const page = (uintptr_t)getpagesize(), at = (uintptr_t)address;
	*length += at & (page - 1);
	return (void *)((uintptr_t)PORT_MACOS_BASE | (at & ~(page - 1)));
}

int PORT_HOST_CALL port_host_map_twin(void *first, void *second, size_t length)
{
	char name[32];
	size_t whole = length, other = length;
	void *want_a = port_mac_view(first, &whole), *want_b = port_mac_view(second, &other), *a, *b;
	int file;
	snprintf(name, sizeof(name), "/halo2-twin-%d", (int)getpid());
	shm_unlink(name);
	file = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (file < 0)
		return -1;
	shm_unlink(name);
	if (ftruncate(file, (off_t)whole) != 0)
	{
		close(file);
		return -1;
	}
	/* (no MAP_FIXED: it would take what is there) */
	a = mmap(want_a, whole, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
	b = mmap(want_b, other, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
	close(file);
	if (a == want_a && b == want_b)
		return 0;
	if (a != MAP_FAILED)
		munmap(a, whole);
	if (b != MAP_FAILED)
		munmap(b, other);
	return PORT_HOST_TWIN_TAKEN;
}

int PORT_HOST_CALL port_host_unmap_twin(void *first, void *second, size_t length)
{
	size_t whole = length, other = length;
	void *a = port_mac_view(first, &whole), *b = port_mac_view(second, &other);
	return munmap(a, whole) | munmap(b, other);
}

void PORT_HOST_CALL port_host_physical_protect_call(port_host_physical_protected call)
{
	(void)call;
}

/* machine code is written for x86 alone */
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

/* the window's calls on the gamepad and the player's folder: the tests here
   press nothing and keep nothing (port/runtime/input.c, gamepad_evdev.c and
   player.c are tied to Linux) */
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
int PORT_HOST_CALL port_gamepad_state_read(int port) { (void)port; return 0; }
unsigned PORT_HOST_CALL port_gamepad_forgotten(void) { return 0; }
void PORT_HOST_CALL port_gamepad_port_calls(int port, void (PORT_HOST_CALL *before_read)(int port)) { (void)port, (void)before_read; }
void PORT_HOST_CALL port_gamepad_beside(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	port_gamepad_set_state(port, buttons, analog, left_x, left_y, right_x, right_y);
}
int PORT_HOST_CALL port_gamepad_beside_there(int port) { (void)port; return 0; }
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
/* HALO2_PORT_ROOT alone: nothing is written to the user's own folders. 0 when
   the folder has a name, as port/runtime/paths.c answers */
int port_root_folder(char *folder, size_t size)
{
	const char *value = getenv("HALO2_PORT_ROOT");
	return !(value && snprintf(folder, size, "%s", value) < (int)size);
}
