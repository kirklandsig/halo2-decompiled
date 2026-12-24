#ifndef PORT_ANDROID_SCREEN_H
#define PORT_ANDROID_SCREEN_H
#include <stddef.h>

struct ANativeWindow;
struct port_window_picture;
typedef void port_paint(void *frame, unsigned char *pixels, unsigned width, unsigned height);
typedef int port_show(port_paint *paint, void *frame);
port_show port_android_show;

/* One frame at a time, under the window lock. The pointer is good
   until present or close. It takes opaque blue, green, red, alpha. */
unsigned char *port_surface_begin(struct ANativeWindow *window, unsigned *width, unsigned *height);
int port_surface_present(void);
void port_surface_close(void);
void port_surface_error(const char *what, int code);
#endif
