/* port/graphics/graphics_present.h: a presented frame's way out of the device, shared by graphics_present.c (the
   present, the gamma ramp, the window), graphics_frame_file.c (the frame file) and graphics_frame_notes.c (the notes
   beside it). */
#ifndef PORT_GRAPHICS_PRESENT_H
#define PORT_GRAPHICS_PRESENT_H

#include "graphics_target.h"

/* Grow a frame buffer if needed. Return 0 on failure and leave the buffer and capacity intact. */
int port_grow_pixels(unsigned char **pixels, size_t *room, size_t bytes);
/* A loss since the last present can leave the back buffer's memory out of date. */
int port_present_lost(void);

/* ---- the gamma ramp (graphics_present.c) ---- */

/* Return the frame's saved ramp, or NULL if the game sets no ramp or
   the ramp leaves every channel value unchanged.
   Each drawn frame's ramp is kept in one of 64 slots, chosen by its number.
   The pointer stays valid until another drawn frame reuses the slot.
   Skipped frames save no ramp. Do not look up their numbers.
   Pass 0 for pixels already corrected. */
D3DGAMMARAMP const *port_gamma_of(unsigned long frame);
/* Copy a row of 32-bit pixels, blue first, through the gamma ramp.
   The caller must supply a non-NULL ramp. Alpha stays unchanged. */
void port_gamma_row(D3DGAMMARAMP const *ramp, unsigned char *to, unsigned char const *from, DWORD width);

/* ---- the frame file (graphics_frame_file.c) ---- */

/* Choose how to write a frame on the periodic schedule, before the backend
   submits its commands so it can include the copy. port_frame_file handles
   the first frame and a specifically numbered frame separately, even when
   port_frame_due returns PORT_FRAME_NOT_DUE. */
enum port_frame_due
{
	PORT_FRAME_NOT_DUE,      /* no file asked, the one numbered frame, the first frame, a frame within the interval, a
	                            copy still awaited, the writer still busy */
	PORT_FRAME_FOR_WRITER,   /* the writer thread's */
	PORT_FRAME_AT_ONCE       /* the presenting thread's: there is no writer, or the notes alone are asked for */
};
enum port_frame_due port_frame_due(void);
/* Handle the frame file after the backend presents a drawn frame. If copied
   is set, the backend's commands include a copy that port_frame_copy can
   deliver later to the writer. */
void port_frame_file(struct port_target const *target, enum port_frame_due due, int copied);
/* whether the file awaits such a copy */
int port_frame_file_awaits(void);
/* a backend copy in rows of width * 4 bytes, valid during the call. A later frame cancels the awaited copy. */
void port_frame_copy(unsigned char const *pixels, DWORD width, DWORD height, unsigned long frame);
/* If a software copy is pending, wait for it and hand the frame to the writer. */
void port_frame_queued_hand(void);
/* whether the notes are written with no picture (HALO2_PORT_FRAME_NOTES=1) */
int port_frame_notes_alone(void);
/* Wait up to five seconds for the writer to finish its current frame.
   The app calls this before it pauses. The same wait runs at shutdown. */
void port_frame_file_finish(void);
/* the frame the window was handed, written to a file of its own (HALO2_PORT_WINDOW_FRAME_FILE, the frame numbered
   HALO2_PORT_FRAME_NUMBER alone), so a test can compare it with the frame file's */
void port_window_frame_file(unsigned char const *pixels, DWORD width, DWORD height, DWORD pitch, unsigned long number);

/* ---- the notes (graphics_frame_notes.c) ---- */

/* Notes for the current frame, written by port_frame_notes. used is the
   text length in bytes, room the buffer capacity. text is NULL if
   allocation fails. Start with a struct of zeros: port_frame_notes
   allocates text when it is NULL. Each later call with the same struct
   writes over the old notes. */
struct port_notes
{
	char *text;
	size_t used, room;
};
void port_frame_notes(struct port_notes *notes, struct port_target const *target);

#endif
