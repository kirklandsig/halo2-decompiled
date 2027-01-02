/* Run each capture in a fresh folder. vulkan_test.py checks the files and messages. */
#define _GNU_SOURCE
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../graphics_present.h"
#include "../graphics_vulkan.h"
#include "../../window/window.h"

#define TEST_NAME "capture"
#include "host_test.h"

PORT_GFX_CALL(Direct3D_CreateDevice);

static int window, card, lost, copies;

int __wrap_port_window_wanted(void) { return window; }
int __wrap_port_vulkan_on(void) { return card; }

int __wrap_port_vulkan_present(struct port_target const *target, int copy, unsigned long frame, int *copied)
{
	*copied = copy;
	return 1;
}

/* The present succeeded. Lose the card only when the capture asks for the image. */
int __wrap_port_vulkan_sync(struct port_target const *target)
{
	card = 0;
	lost = 1;
	return 0;
}

void __wrap_port_vulkan_loss_counts(unsigned long counts[3])
{
	counts[0] = lost;
	counts[1] = counts[2] = 0;
}

int __wrap_port_raster_copy(struct port_target const *target, void *pixels, unsigned long *ticket)
{
	copies++;
	*ticket = 0;
	return 1;
}

static void present(void)
{
	port_target_present();
	port_graphics.swaps++;
	port_frame_file_finish();
}

int main(int argc, char **argv)
{
	D3DPRESENT_PARAMETERS parameters = {.BackBufferWidth = 64, .BackBufferHeight = 64};
	PORT_ADDRESS(struct D3DDevice *) device;
	if (argc != 2)
		return 1;
	port_Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, 0, &parameters, &device);
	if (!device)
		return 1;
	if (!strcmp(argv[1], "retry"))
	{
		if (mkdir("frame.bmp", 0700))
			return 1;
		present();
		if (rmdir("frame.bmp"))
			return 1;
		present();
		test_check("a failed first picture waits for the interval", !port_target_counts.frames_written);
	}
	else if (!strcmp(argv[1], "loss"))
	{
		memset(port_graphics.back_buffer->memory, 0x27, 64 * 64 * 4);
		present();
		window = card = 1;
		memset(port_graphics.back_buffer->memory, 0xff, 64 * 64 * 4);
		present();
		test_check("loss in the file read keeps the last window picture", lost && !copies && port_frames_kept_back() == 1);
		test_check("loss keeps the last file too", port_target_counts.frames_written == 1);
	}
	else
	{
		int const writer = !strcmp(argv[1], "writer");
		int const notes = !strcmp(argv[1], "notes") || !strcmp(argv[1], "long");
		if (writer)
		{
			present();
			if (unlink("frame.bmp.txt"))
				return 1;
		}
		/* The long name has no room for ".txt" and is refused without a folder in its way. */
		if (strcmp(argv[1], "long") && mkdir("frame.bmp.txt", 0700))
			return 1;
		present();
		present();
		test_check("only the pictures with a BMP count when the notes fail",
			port_target_counts.frames_written == (notes ? 0u : 2u + writer));
	}
	return test_done();
}
