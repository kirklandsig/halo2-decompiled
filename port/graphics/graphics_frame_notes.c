/* port/graphics/graphics_frame_notes.c: builds the text that graphics_frame_file.c
   saves beside a frame's picture. The notes give the backend's name, the frame
   number and size, and the device's counts up to that present.
   Start at port_frame_notes at the end of this file. It calls the functions
   that write each section in the order the sections appear in the notes. */

#include <stdio.h>
#include <stdlib.h>

#include "graphics_present.h"
#include "graphics_vulkan.h"
#include "graphics_shapes.h"
#include "graphics_frames.h"
#include "graphics_visibility.h"
#include "graphics_time.h"

/* PORT_NOTE adds to the notes' text what fprintf would write; a text past the room is cut, and with no room (no
   memory) nothing is added */
#define PORT_NOTES_ROOM 65536
#define PORT_NOTE(notes, ...) \
	do \
	{ \
		struct port_notes *port_note_to = (notes); \
		size_t port_note_left = port_note_to->room - port_note_to->used; \
		int port_note_length = port_note_left > 1 ? \
			snprintf(port_note_to->text + port_note_to->used, port_note_left, __VA_ARGS__) : 0; \
		if (port_note_length > 0) \
			port_note_to->used += (size_t)port_note_length < port_note_left ? (size_t)port_note_length : \
				port_note_left - 1; \
	} while (0)

/* a line of numbers with a count each (a texture mode, a format): "number: count" for each one counted, or "none" */
static void port_frame_notes_numbers(struct port_notes *notes, char const *what, unsigned long const *counts, unsigned n)
{
	unsigned i;
	int any = 0;
	PORT_NOTE(notes, "%s\t", what);
	for (i = 0; i < n; i++)
		if (counts[i])
		{
			PORT_NOTE(notes, "%s%u: %lu", any ? ", " : "", i, counts[i]);
			any = 1;
		}
	PORT_NOTE(notes, "%s\n", any ? "" : "none");
}

/* Identify the frame and report clears, transfers between memory and
   backend images, and submissions to the graphics device. */
static void port_frame_notes_copies(struct port_notes *notes, struct port_target const *target)
{
	PORT_NOTE(notes, "backend\t%s\n", port_backend_name());
	PORT_NOTE(notes, "frame\t%lu\n", port_graphics.swaps + 1);
	/* the flips so far (graphics_device.c's port_flip) */
	PORT_NOTE(notes, "flips before this frame (the back and front buffers' memory exchanged)\t%lu\n", port_graphics.flips);
	PORT_NOTE(notes, "size\t%lu x %lu\n", (unsigned long)target->width, (unsigned long)target->height);
	PORT_NOTE(notes, "clears in memory\t%lu\n", port_target_counts.software_clears);
	PORT_NOTE(notes, "clears by the drawing backend\t%lu\n", port_target_counts.backend_clears);
	PORT_NOTE(notes, "clears not drawn (depth and stencil alone, or a target not worked on)\t%lu\n",
		port_target_counts.uncleared);
	PORT_NOTE(notes, "copies of the memory to the backend's image\t%lu\n", port_target_counts.uploads);
	PORT_NOTE(notes, "copies of the backend's image to the memory\t%lu\n", port_target_counts.downloads);
	PORT_NOTE(notes, "of them, by what asked: a lock, the surface found within a texture, a clear of some channels, a "
		"draw the software path took, a swizzled target's rows, a texture read from a target's memory, an image "
		"retired for another target over its memory, an image retired for room\t%lu, %lu, %lu, %lu, %lu, %lu, %lu, %lu\n",
		port_target_counts.downloads_by[PORT_DOWNLOAD_LOCK], port_target_counts.downloads_by[PORT_DOWNLOAD_FIND],
		port_target_counts.downloads_by[PORT_DOWNLOAD_CLEAR], port_target_counts.downloads_by[PORT_DOWNLOAD_SOFTWARE],
		port_target_counts.downloads_by[PORT_DOWNLOAD_SWIZZLED], port_target_counts.downloads_by[PORT_DOWNLOAD_TEXTURE],
		port_target_counts.downloads_by[PORT_DOWNLOAD_RETIRED], port_target_counts.downloads_by[PORT_DOWNLOAD_ROOM]);
	PORT_NOTE(notes, "the game's memory handed on (its page-protection calls), the backend's images dropped then, "
		"not copied back\t%lu, %lu\n", port_target_counts.memory_handed_on, port_target_counts.images_dropped);
	PORT_NOTE(notes, "of them, images whose pixels were newer than the memory (a write-back the drop kept out)\t%lu\n",
		port_target_counts.images_dropped_newer);
	{
		unsigned long submits[3] = {0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_submit_counts(submits);
		PORT_NOTE(notes, "presents whose commands went to the host device without a wait, command buffers waited for "
			"before recording into them again or for the window's frame, frames the window got from their copies "
			"(a frame behind while presents go without a wait)\t%lu, %lu, %lu\n", submits[0], submits[1], submits[2]);
	}
}

/* Report how the card preserves pixels when targets share memory. */
static void port_frame_notes_carried(struct port_notes *notes)
{
	unsigned long carry[CARRY_COUNTS] = {0};
	if (port_vulkan_on())
		port_vulkan_carry_counts(carry);
	PORT_NOTE(notes, "targets that share memory: images parked with their pixels carried on the host device, images "
		"filled over carried bytes, times carried bytes came to the memory (a wait each), parked images taken up "
		"again, targets not filled because their first use cleared all of them\t%lu, %lu, %lu, %lu, %lu\n",
		carry[CARRY_PARKED], carry[CARRY_FILLED], carry[CARRY_TO_MEMORY], carry[CARRY_REUSED], carry[CARRY_FULL_CLEARS]);
	PORT_NOTE(notes, "copies of a target made on the host device for a draw into it that reads it as a texture\t%lu\n",
		carry[CARRY_SELF_COPIES]);
	PORT_NOTE(notes, "times a ring's part was used up and the commands went on to the host device without a wait\t%lu\n",
		carry[CARRY_TURNS]);
}

/* Report reads of depth buffers as colour textures and shadow maps. */
static void port_frame_notes_depth_reads(struct port_notes *notes)
{
	{
		unsigned long depth_colour[2] = {0, 0};
		if (port_vulkan_on())
			port_vulkan_depth_colour_counts(depth_colour);
		PORT_NOTE(notes, "depth buffers made colour bytes on the host device for a draw that reads them as a texture, "
			"such reads left to the way through the memory\t%lu, %lu\n", depth_colour[0], depth_colour[1]);
	}
	{
		unsigned long raw[4] = {0, 0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_shadow_raw_counts(raw);
		PORT_NOTE(notes, "shadow maps' raw depths made on the host device for a draw that reads a depth target "
			"through the shadow compare, such reads left to the way through the memory, reads of raw depths made "
			"at an earlier draw (the map unchanged), reads of depth buffer words made at an earlier draw\t%lu, "
			"%lu, %lu, %lu\n", raw[0], raw[1], raw[2], raw[3]);
	}
}

/* Report comparisons of textures and targets with their copies in memory. */
static void port_frame_notes_compared(struct port_notes *notes)
{
	{
		unsigned long compared[4] = {0, 0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_texture_compare_counts(compared);
		PORT_NOTE(notes, "textures' bytes compared at a draw with the copy kept from their last filling, of them "
			"found changed (filled again), left out (compared or filled in the memory's epoch), bytes the copies hold\t%lu, %lu, "
			"%lu, %lu\n", compared[0], compared[1], compared[2], compared[3]);
	}
	{
		unsigned long long compares[6] = {0, 0, 0, 0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_memory_compare_counts(compares);
		PORT_NOTE(notes, "the memory compared with the backend's kept copies: textures' compares at a draw and their "
			"bytes; targets' compares (at their use and the present), of them the depth buffer's (whole), of them "
			"with a change, and their bytes\t%llu, %llu, %llu, %llu, %llu, %llu\n", compares[0], compares[1],
			compares[2], compares[3], compares[4], compares[5]);
	}
}

/* Report searches for a draw's shape and pipeline. */
static void port_frame_notes_lookups(struct port_notes *notes)
{
	unsigned long long lookups[3] = {0, 0, 0};
	if (port_vulkan_on())
		port_vulkan_lookup_counts(lookups);
	PORT_NOTE(notes, "the shapes' and the pipelines' lookups at a draw, entries passed by their key's hash, keys "
		"compared whole\t%llu, %llu, %llu\n", lookups[0], lookups[1], lookups[2]);
}

/* Report the memory marked by resource busy tests in graphics_resources.c. */
static void port_frame_notes_busy(struct port_notes *notes)
{
	unsigned long long busy[4];
	port_busy_counts(busy);
	PORT_NOTE(notes, "resources' busy tests of a texture or a surface that marked its own memory alone, the kept "
		"textures the marks marked, busy tests of the geometry's vertex words (type 0) and of any other kind that "
		"moved the whole memory's epoch\t%llu, %llu, %llu, %llu\n", busy[0], busy[1], busy[2], busy[3]);
}

/* Report how Vulkan stores textures and how much room they take.
   An image can store color channels as bytes or as four floats.
   In the counts for "fours", one image texel holds the bytes of four
   neighboring texture texels for a filtered read. */
static void port_frame_notes_textures(struct port_notes *notes)
{
	{
		/* the textures' images of bytes */
		unsigned long long bytes[4] = {0, 0, 0, 0}, fours[2] = {0, 0};
		if (port_vulkan_on())
		{
			port_vulkan_texture_byte_counts(bytes);
			port_vulkan_texture_four_counts(fours);
		}
		PORT_NOTE(notes, "textures' images made of bytes, of four floats, fillings of bytes, made again of four floats "
			"(a channel not a whole number over its divisor), images made of fours, fillings of fours\t%llu, %llu, "
			"%llu, %llu, %llu, %llu\n", bytes[0], bytes[1], bytes[2], bytes[3], fours[0], fours[1]);
	}
	{
		/* the textures kept */
		unsigned long long room[4] = {0, 0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_texture_room_counts(room);
		PORT_NOTE(notes, "textures the backend has room for, the most kept at one time, the most bytes of their images, "
			"let go to make room for another\t%llu, %llu, %llu, %llu\n", room[0], room[1], room[2], room[3]);
	}
}

/* Report the vertical blanks held back or left out when the device or the
   program stops for long, the graphics devices lost, the skipped frames
   whose draws still went to the host device, the draws merged into the one
   before, and the subgroup lanes the shaders use. */
static void port_frame_notes_stops(struct port_notes *notes)
{
	{
		/* the blanks of a stop (graphics_device.c) */
		struct port_stop_counts stops;
		port_stop_counts_get(&stops);
		PORT_NOTE(notes, "frames in which the device's calls took longer than the vertical blanks the game is given "
			"for them, the blanks held back\t%lu, %lu\n", stops.stops, stops.held);
		PORT_NOTE(notes, "times the program did not run (a PC that slept), whose vertical blanks were left out\t%lu\n",
			stops.sleeps);
	}
	{
		/* the host's device lost (graphics_vulkan.c) */
		unsigned long losses[3];
		port_vulkan_loss_counts(losses);
		PORT_NOTE(notes, "graphics devices lost while the program ran, opened again, tries that failed, frames not "
			"shown for it\t%lu, %lu, %lu, %lu\n", losses[0], losses[1], losses[2], port_frames_kept_back());
	}
	/* what frames left out still draw (graphics_target.c's port_target_passed) */
	PORT_NOTE(notes, "frames left out whose draws went to the host device at their own present\t%lu\n",
		port_vulkan_on() ? port_vulkan_given_left_out() : 0ul);
	{
		/* draws made as one */
		unsigned long long merged[3] = {0, 0, 0};
		if (port_vulkan_on())
			port_vulkan_merge_counts(merged);
		PORT_NOTE(notes, "the pixel stage's draw commands, draws added to the one before as their state is the same, "
			"their triangles\t%llu, %llu, %llu\n", merged[0], merged[1], merged[2]);
	}
	PORT_NOTE(notes, "pixel stage's shaders reading the triangle's flat numbers from the subgroup's first lane, "
		"the subgroup's lanes\t%d, %lu\n", port_vulkan_on() ? port_vulkan_first_lane() : 0,
		port_vulkan_on() ? port_vulkan_subgroup_lanes() : 0ul);
}

/* Report, by kind, the copies from the backend's images to the memory that
   a texture read, a clear of some channels or a parked image needs. Then
   report the clears and the parked depth images that need no such copy. */
static void port_frame_notes_back_kinds(struct port_notes *notes)
{
	char kinds[1536];
	kinds[0] = 0;
	if (port_vulkan_on())
		port_vulkan_back_kinds_text(kinds, sizeof(kinds));
	PORT_NOTE(notes, "copies back for a texture read of a target's memory, a clear of some channels or an image parked "
		"for another target over its memory, by kind\t%s\n",
		kinds[0] ? kinds : "none");
	PORT_NOTE(notes, "clears of some channels drawn on the host device (no copy back)\t%lu\n",
		port_vulkan_on() ? port_vulkan_clear_some_done() : 0ul);
	PORT_NOTE(notes, "depth images parked for another target over their memory with their words carried on the "
		"host device (no copy back)\t%lu\n", port_vulkan_on() ? port_vulkan_depth_carried() : 0ul);
}

/* Report the waits for the software path's queued draws and for the
   graphics card. This section also reports the triangles left out outside
   a draw's rectangle, the frames drawn and left out, and the textures let
   go. visibility holds the counts from port_visibility_counts. */
static void port_frame_notes_waits(struct port_notes *notes, unsigned long const visibility[PORT_VISIBILITY_COUNTS])
{
	PORT_NOTE(notes, "waits for the software path's queued draws (port_raster_finish)\t%lu\n",
		port_target_counts.raster_waits);
	{
		static char const *const names[PORT_STEPS] = {"locks", "palette locks", "busy tests of vertex memory",
			"other busy tests", "waits for a resource", "the device's busy test", "callbacks", "memory given back",
			"clears", "swizzled copies", "visibility tests", "frames for the file or the window", "checks",
			"the drawing backend"};
		struct port_step_counts asked;
		char steps[1536];
		size_t used = 0;
		int i;
		port_raster_wait_counts(&asked);
		for (i = 0; i < PORT_STEPS; i++)
			if (asked.waits[i] && used < sizeof(steps))
				used += (size_t)snprintf(steps + used, sizeof(steps) - used, "%s%s %lu (%lu long, %llu ms)",
					used ? ", " : "", names[i], asked.waits[i], asked.longer[i],
					asked.ns[i] / 1000000ull);
		/* Report all wait requests, the number of measured waits that take
		   at least 20 microseconds, and the total time of all measured waits.
		   The word "long" marks the second count. */
		PORT_NOTE(notes, "time: waits for every queued draw by the step that asked (those of 20 us or more, their time)\t%s\n",
			used ? steps : "none");
		{
			unsigned long own[3];
			port_resource_wait_counts(own);
			PORT_NOTE(notes, "locks and busy tests of vertex memory that waited for that memory's queued draws alone "
				"(HALO2_PORT_RESOURCE_WAITS), with the check compared after every draw, and different\t%lu, %lu, %lu\n",
				own[0], own[1], own[2]);
		}
	}
	{
		unsigned long outside[2];
		port_outside_counts_of(outside);
		PORT_NOTE(notes, "triangles left out as they lie outside the draw's rectangle (HALO2_PORT_OUTSIDE), draws not made as "
			"all their triangles do\t%lu, %lu\n", outside[0], outside[1]);
	}
	{
		struct port_frames_counts frames;
		port_frames_counts_of(&frames);
		PORT_NOTE(notes, "frames drawn, frames left out (HALO2_PORT_DRAW_FRAMES), the draws and clears passed over in them, "
			"those made in them as their target is kept\t%lu, %lu, %lu, %lu, %lu\n", frames.drawn, frames.left_out,
			frames.draws, frames.clears, frames.kept);
		PORT_NOTE(notes, "visibility tests ended in a frame left out, reads answered with the last count known "
			"(HALO2_PORT_VISIBILITY_WAIT)\t%lu, %lu\n", visibility[8], visibility[9]);
	}
	{
		struct port_vulkan_waits waits;
		int i, any = 0;
		port_vulkan_waits_of(&waits);
		PORT_NOTE(notes, "visibility reads whose count was not taken yet: found finished, waited for with the submission that "
			"holds it, with everything given to the host device\t%lu, %lu, %lu\n", waits.settles[0], waits.settles[1],
			waits.settles[2]);
		PORT_NOTE(notes, "textures let go: with nothing left that reads them, once the submission that does was finished, once "
			"everything given to the host device was, too early (never)\t%lu, %lu, %lu, %lu\n", waits.lets[0], waits.lets[1],
			waits.lets[2], waits.lets[3]);
		PORT_NOTE(notes, "time: waits for everything the host device was given, by what asked (waits, ms)\t");
		for (i = 0; i < PORT_VULKAN_DRAINS; i++)
			if (waits.drains[i])
				PORT_NOTE(notes, "%s%s %lu %lu", any++ ? ", " : "", waits.names[i], waits.drains[i], waits.milliseconds[i]);
		PORT_NOTE(notes, "%s\n", any ? "" : "none");
	}
}

/* Report frame captures, depth clears and comparisons of frames and
   depth buffers with memory. The "frame files written" count includes
   captures still waiting for pixels or the writer. It also includes
   captures that request notes alone. */
static void port_frame_notes_checks(struct port_notes *notes)
{
	PORT_NOTE(notes, "frame files written\t%lu\n", port_target_counts.frames_written);
	PORT_NOTE(notes, "frame pictures\t%s\n", port_frame_notes_alone() ? "none: the notes alone (HALO2_PORT_FRAME_NOTES=1)" :
		"written with the notes");
	PORT_NOTE(notes, "frames checked against the memory\t%lu\n", port_target_counts.frames_checked);
	PORT_NOTE(notes, "frames that differed\t%lu\n", port_target_counts.frames_different);
	PORT_NOTE(notes, "frames that differed by one step in a byte, in few pixels\t%lu\n", port_target_counts.frames_one_step_off);
	PORT_NOTE(notes, "depth clears in memory\t%lu\n", port_target_counts.depth_software_clears);
	PORT_NOTE(notes, "depth clears by the drawing backend\t%lu\n", port_target_counts.depth_backend_clears);
	PORT_NOTE(notes, "depth clears not done (no depth target, or one not worked on)\t%lu\n",
		port_target_counts.depth_uncleared);
	PORT_NOTE(notes, "depth buffers checked against the memory\t%lu\n", port_target_counts.depth_checked);
	PORT_NOTE(notes, "depth buffers that differed\t%lu\n", port_target_counts.depth_different);
}

/* the vertex stage */
static void port_frame_notes_vertices(struct port_notes *notes)
{
	{
		unsigned long runs, faults;
		port_program_counts(&runs, &faults);
		PORT_NOTE(notes, "vertices through the vertex stage\t%lu\n", runs);
		PORT_NOTE(notes, "vertex program operations not known\t%lu\n", faults);
	}
	{
		unsigned long reused, reuse_checked, reuse_different, checked, different, four_runs, four_lanes;
		port_stream_reuse_counts(&reused, &reuse_checked, &reuse_different);
		port_program_check_counts(&checked, &different);
		port_program_four_counts(&four_runs, &four_lanes);
		PORT_NOTE(notes, "vertices of draws through indices taken from the draw's earlier run of the same index, of "
			"them run again by the check, of those that differed\t%lu, %lu, %lu\n", reused, reuse_checked,
			reuse_different);
		PORT_NOTE(notes, "vertices run by the decoded program and by the words' interpreter and compared (the vertex "
			"plan's check), of them that differed\t%lu, %lu\n", checked, different);
		/* Count runs of four lanes and the vertices they process.
		   The label mentions only stream draws. Immediate draws also
		   reach port_program_block through port_program_run_block. */
		PORT_NOTE(notes, "vertices run four at once (draws from the streams): the runs, and the vertices they ran\t"
			"%lu, %lu\n", four_runs, four_lanes);
	}
	{
		unsigned long wide, lanes;
		port_program_wide_counts(&wide, &lanes);
		PORT_NOTE(notes, "scalar steps of the runs four at once: on all four lanes at once, lane by lane\t%lu, %lu\n",
			wide, lanes);
	}
	PORT_NOTE(notes, "vertex blocks run in rows, the rows' plans made (one a program loaded or selected and then run)\t%lu, %lu\n",
		port_program_block_count(), port_program_row_plan_count());
	{
		unsigned long code[6];
		port_program_code_counts(code);
		PORT_NOTE(notes, "vertex blocks run by their program's own code (HALO2_PORT_VERTEX_CODE), programs written, found "
			"again when loaded, refused, with the check blocks run by the loops too and compared, and different\t"
			"%lu, %lu, %lu, %lu, %lu, %lu\n", code[0], code[1], code[2], code[3], code[4], code[5]);
		PORT_NOTE(notes, "vertex blocks that code gave back, for the loops to run again\t%lu\n",
			port_program_code_again_count());
	}
	{
		unsigned long draws, blocks, checked, different;
		port_stream_plan_counts(&draws, &checked, &different);
		PORT_NOTE(notes, "draws from the streams with their reads worked out once, vertices whose reads were checked "
			"(the stream plan's check), of them that differed\t%lu, %lu, %lu\n", draws, checked, different);
		port_stream_rows_counts(&blocks, &checked, &different);
		PORT_NOTE(notes, "vertex blocks whose attributes were read straight into the vertex stage's rows "
			"(HALO2_PORT_STREAM_ROWS), vertices whose registers were also read at the vertex and compared (its check), of "
			"them that differed\t%lu, %lu, %lu\n", blocks, checked, different);
	}
}

/* the draws by where they were made and what they were of */
static void port_frame_notes_draws(struct port_notes *notes)
{
	PORT_NOTE(notes, "primitives drawn in memory\t%lu\n", port_target_counts.software_draws);
	PORT_NOTE(notes, "primitives drawn by the drawing backend\t%lu\n", port_target_counts.backend_draws);
	PORT_NOTE(notes, "primitives not drawn (no program, no target worked on, nothing to draw)\t%lu\n",
		port_target_counts.undrawn);
	PORT_NOTE(notes, "primitives drawn and clears done on a swizzled target\t%lu, %lu\n",
		port_target_counts.swizzled_draws, port_target_counts.swizzled_clears);
	PORT_NOTE(notes, "of them, by the drawing backend on its image (the rest in rows, by the software path)\t%lu, %lu\n",
		port_target_counts.swizzled_backend_draws, port_target_counts.swizzled_backend_clears);
	PORT_NOTE(notes, "copies of a swizzled target into rows made in the software path's queue (the rest after a wait), "
		"frames for the file copied in the queue; the queued copies' check (HALO2_PORT_SWIZZLED_QUEUE=check): copies "
		"compared, different; the queued frames' check (HALO2_PORT_FRAME_FILE_QUEUE=check): frames compared, "
		"different\t%lu, %lu, %lu, %lu, %lu, %lu\n", port_target_counts.swizzled_queued,
		port_target_counts.frames_queued, port_target_counts.swizzled_queue_checked,
		port_target_counts.swizzled_queue_different, port_target_counts.frames_queue_checked,
		port_target_counts.frames_queue_different);
	PORT_NOTE(notes, "the check: images of swizzled targets compared with the memory at a frame, different, one step "
		"apart at most\t%lu, %lu, %lu\n", port_target_counts.swizzled_checked, port_target_counts.swizzled_different,
		port_target_counts.swizzled_near);
	{
		size_t const capacity = sizeof(port_target_counts.swizzled_shapes) / sizeof(port_target_counts.swizzled_shapes[0]);
		size_t i;
		PORT_NOTE(notes, "of them, by the target's shape (width x height: draws, clears)\t");
		for (i = 0; i < capacity && port_target_counts.swizzled_shapes[i].width; i++)
			PORT_NOTE(notes, "%s%lu x %lu: %lu, %lu", i ? "; " : "",
				(unsigned long)port_target_counts.swizzled_shapes[i].width,
				(unsigned long)port_target_counts.swizzled_shapes[i].height,
				port_target_counts.swizzled_shapes[i].draws, port_target_counts.swizzled_shapes[i].clears);
		PORT_NOTE(notes, "%s\n", port_target_counts.swizzled_shapes[0].width ? "" : "none");
	}
	PORT_NOTE(notes, "draws of lines, of points (each line or point two triangles)\t%lu, %lu\n",
		port_target_counts.line_draws, port_target_counts.point_draws);
	PORT_NOTE(notes, "triangles\t%lu\n", port_target_counts.triangles);
	/* (the count includes the queue's finished draws even before the next wait for every draw) */
	PORT_NOTE(notes, "pixels drawn in memory\t%lu\n", port_target_counts.pixels + port_raster_queued_pixels());
	{
		unsigned long places[PORT_PLACES_COUNTS];
		port_target_places_counts(places);
		PORT_NOTE(notes, "draws by their triangles' places (HALO2_PORT_PLACES), their triangles, handed back by the "
			"backend; with its check draws compared with the triangles written out, different\t%lu, %lu, %lu, %lu, %lu\n",
			places[PORT_PLACES_DRAWS], places[PORT_PLACES_TRIANGLES], places[PORT_PLACES_SOFTWARE],
			places[PORT_PLACES_COMPARED], places[PORT_PLACES_DIFFERENT]);
	}
	PORT_NOTE(notes, "draws through a stipple pattern with a hole, by the drawing backend\t%lu\n",
		port_vulkan_stipple_draws());
	{
		unsigned long read, passed;
		port_push_counts(&read, &passed);
		PORT_NOTE(notes, "push words the game wrote, read\t%lu\n", read);
		PORT_NOTE(notes, "of them passed over (methods not run yet)\t%lu\n", passed);
	}
	{
		unsigned long drawn, vertices, undrawn;
		port_stream_counts(&drawn, &vertices, &undrawn);
		PORT_NOTE(notes, "draws from vertex streams\t%lu\n", drawn);
		PORT_NOTE(notes, "vertices read from the streams\t%lu\n", vertices);
		PORT_NOTE(notes, "stream draws not drawn (no table, a buffer the device cannot read, an attribute type not "
			"known)\t%lu\n", undrawn);
	}
}

/* the pixel stage in memory (graphics_pixel.c) */
static void port_frame_notes_pixels(struct port_notes *notes)
{
	PORT_NOTE(notes, "pixels through a pixel program\t%lu\n", port_pixel_counts.shaded);
	PORT_NOTE(notes, "pixels blended\t%lu\n", port_pixel_counts.blended);
	PORT_NOTE(notes, "pixels the alpha test kept out\t%lu\n", port_pixel_counts.alpha_tested_out);
	PORT_NOTE(notes, "triangles the cull mode dropped\t%lu\n", port_pixel_counts.culled);
	PORT_NOTE(notes, "stages with a texture of a format not read yet\t%lu\n", port_pixel_counts.formats_unknown);
	PORT_NOTE(notes, "stages with a volume texture where a cube map is read (its first slice read as every face)\t%lu\n",
		port_pixel_counts.volume_as_cube);
	PORT_NOTE(notes, "stages with a cube map where a flat texture is read (its first face read)\t%lu\n",
		port_pixel_counts.cube_faces_flat);
	PORT_NOTE(notes, "stages with a flat texture where a cube map is read (read as every face)\t%lu\n",
		port_pixel_counts.flat_as_cube);
	PORT_NOTE(notes, "stages with a volume where a flat texture is read (its first slice read), with a flat texture where "
		"a volume is read (read as one slice)\t%lu, %lu\n", port_pixel_counts.volume_as_flat,
		port_pixel_counts.flat_as_volume);
	PORT_NOTE(notes, "stages in a texture mode not run yet\t%lu\n", port_pixel_counts.texture_modes_unknown);
	port_frame_notes_numbers(notes, "of them, by the stage's texture mode (mode: stages)",
		port_pixel_unread.modes, sizeof(port_pixel_unread.modes) / sizeof(port_pixel_unread.modes[0]));
	port_frame_notes_numbers(notes, "stages with a texture of a format not read yet, by its format code (code: stages)",
		port_pixel_unread.formats, sizeof(port_pixel_unread.formats) / sizeof(port_pixel_unread.formats[0]));
	PORT_NOTE(notes, "draws the drawing backend handed to the pixel stage\t%lu\n",
		port_pixel_counts.software_for_backend);
	PORT_NOTE(notes, "pixels the depth test kept out\t%lu\n", port_pixel_counts.depth_tested_out);
	PORT_NOTE(notes, "pixels outside the depth clip planes\t%lu\n", port_pixel_counts.depth_clipped);
	PORT_NOTE(notes, "triangles the near plane cut (the depth test on w)\t%lu\n", port_pixel_counts.near_cut);
	PORT_NOTE(notes, "triangles cut at the depth range (the depth test on z, the depth clip's bit 0)\t%lu\n",
		port_pixel_counts.depth_range_cut);
	PORT_NOTE(notes, "triangles cut at the guard lines (a corner far outside the window)\t%lu\n",
		port_pixel_counts.guard_cut);
	PORT_NOTE(notes, "triangles with no depth test cut at the eye's plane (a corner at or behind the eye), and left out "
		"with a corner of no finite place\t%lu, %lu\n", port_pixel_counts.eye_cut, port_pixel_counts.eye_placeless);
	PORT_NOTE(notes, "triangles with a corner at or behind the eye on z without the cut at the depth range (drawn as "
		"they are)\t%lu\n", port_pixel_counts.behind_eye_z);
	PORT_NOTE(notes, "draws with the stencil test on\t%lu\n", port_pixel_counts.stencil_draws);
	PORT_NOTE(notes, "pixels the stencil test kept out\t%lu\n", port_pixel_counts.stencil_tested_out);
	PORT_NOTE(notes, "triangles weighed through 1/w (colours and texture coordinates)\t%lu\n",
		port_pixel_counts.perspective);
	PORT_NOTE(notes, "pixels read from a cube map\t%lu\n", port_pixel_counts.cube_lookups);
	PORT_NOTE(notes, "pixels read through a dot-product texture mode\t%lu\n", port_pixel_counts.dot_lookups);
	PORT_NOTE(notes, "pixels read from a volume\t%lu\n", port_pixel_counts.volume_lookups);
	PORT_NOTE(notes, "texture stages set up with a depth texture for the shadow compare, pixels so read\t%lu, %lu\n",
		port_pixel_counts.shadow_stages, port_pixel_counts.shadow_lookups);
	PORT_NOTE(notes, "of the two, read under the minifying filter (past level 0), in memory\t%lu (%lu)\n",
		port_pixel_counts.lookups_minified, port_pixel_counts.lookups_past_level0);
	PORT_NOTE(notes, "draws with fog on whose pixel program reads the fog register (the vertex program's fog factor)\t%lu\n",
		port_pixel_counts.fog_reads);
	PORT_NOTE(notes, "vertices whose program wrote no fog output (the factor read as 1)\t%lu\n",
		port_pixel_counts.fog_unwritten);
	PORT_NOTE(notes, "triangles that read a texture past level 0 (its mip levels)\t%lu\n",
		port_pixel_counts.past_level0);
	PORT_NOTE(notes, "triangles with the level of detail worked out at each pixel (weighed through 1/w, in memory)\t%lu\n",
		port_pixel_counts.lod_per_pixel);
	PORT_NOTE(notes, "pixels read from two levels weighed (the linear mip filter, in memory)\t%lu\n",
		port_pixel_counts.mip_weighed);
	PORT_NOTE(notes, "stages with a level bias that is no number within 16 levels (read as 0)\t%lu\n",
		port_pixel_counts.lod_biases_unknown);
	{
		unsigned long shared;
		unsigned threads;
		port_raster_thread_counts(&shared, &threads);
		PORT_NOTE(notes, "draws that lie in more than one band of rows (drawing threads)\t%lu (%u)\n", shared, threads);
	}
}

/* the pixel stage on the card */
static void port_frame_notes_backend_pixels(struct port_notes *notes, unsigned long const c[PORT_VULKAN_PIXEL_COUNTS])
{
	unsigned long shaders[3];
	port_vulkan_shader_counts(shaders);
	PORT_NOTE(notes, "pixel stage shapes drawn with on the drawing backend's host device (past its room)"
		"\t%lu (%lu)\n", shaders[0], shaders[2]);
	PORT_NOTE(notes, "of them, shapes that blend a pixel with the target's in the software path's steps"
		"\t%lu\n", port_vulkan_blending_shapes());
	PORT_NOTE(notes, "of them, shapes that test the depth early, before the pixel's colours"
		"\t%lu\n", port_vulkan_depth_reading_shapes());
	PORT_NOTE(notes, "shaders written for a draw that made its pipeline itself (refused)\t%lu (%lu)\n",
		port_vulkan_shaders_written(), shaders[1]);

	PORT_NOTE(notes, "draws through the drawing backend's pixel stage\t%lu\n", c[PORT_VKP_DRAWN]);
	PORT_NOTE(notes, "of them, drawn in the depth buffer's pass alone (no colour written)\t%lu\n", c[PORT_VKP_DEPTH_ONLY]);
	PORT_NOTE(notes, "of them left to the software path: shader refused, texture, depth buffer, "
		"other\t%lu, %lu, %lu, %lu\n", c[PORT_VKP_SHADER], c[PORT_VKP_TEXTURE], c[PORT_VKP_DEPTH], c[PORT_VKP_OTHER]);
	PORT_NOTE(notes, "the backend's texture images made, texture uploads\t%lu, %lu\n", c[PORT_VKP_TEXTURES_MADE], c[PORT_VKP_UPLOADS]);
	PORT_NOTE(notes, "the backend's pixel stage pipelines made (refused)\t%lu (%lu)\n", c[PORT_VKP_PIPELINES], c[PORT_VKP_PIPELINES_REFUSED]);
}

/* the shapes made ahead of their draws */
static void port_frame_notes_shapes(struct port_notes *notes)
{
	{
		unsigned long shapes[5];
		port_vulkan_shapes_counts(shapes);
		PORT_NOTE(notes, "shapes kept from earlier runs, made ahead, taken by a draw, waited for; made at a draw"
			"\t%lu, %lu, %lu, %lu; %lu\n", shapes[0], shapes[1], shapes[2], shapes[3], shapes[4]);
	}
	{
		unsigned long code[3];
		port_vulkan_code_counts(code);
		PORT_NOTE(notes, "the driver's finished code: bytes this run began with, bytes written last, times written\t%lu, "
			"%lu, %lu\n", code[0], code[1], code[2]);
	}
	{
		unsigned long own[3];
		port_vulkan_own_counts(own);
		PORT_NOTE(notes, "shapes of the game's own passes on the list, made ahead, taken by a draw\t%lu, %lu, %lu\n", own[0],
			own[1], own[2]);
	}
	{
		struct port_vulkan_level_counts level;
		struct port_level_counts read;
		unsigned long given[5];
		port_vulkan_level_counts(&level);
		port_level_counts_of(&read);
		port_vulkan_pipeline_counts(given);
		PORT_NOTE(notes, "the last level's shapes, worked out from its materials (levels so far; materials, their "
			"passes, different)\t%lu; %lu, %lu, %lu\n", level.levels, read.materials, read.passes, read.different);
		PORT_NOTE(notes, "of them put on the list, there already, left out, made ahead, made before the level's first "
			"frame; ms gone through and waited\t%lu, %lu, %lu, %lu, %lu; %.1f, %.1f\n", level.told, level.had, level.over,
			level.made, level.in_time, (double)level.walk / 1000.0, (double)level.waited / 1000.0);
		PORT_NOTE(notes, "the level's draws: shapes on the list, found made, drawn with an open one at first, made at the "
			"draw\t%lu, %lu, %lu, %lu\n", level.met, level.taken, level.stood, level.own);
		PORT_NOTE(notes, "pipelines given back: drawn with, undrawn, an earlier level's; made again; there now, drawn "
			"with and made ahead\t%lu, %lu, %lu; %lu; %lu, %lu\n", given[0], given[1], level.unused, given[2], given[3],
			given[4]);
		{
			unsigned long handed[2], asked[3];
			port_vulkan_level_handed(handed);
			port_vulkan_room_asks(asked);
			PORT_NOTE(notes, "pipelines undrawn when their level went: taken by the next one, kept for a later one\t%lu, "
				"%lu\n", handed[0], handed[1]);
			PORT_NOTE(notes, "the window's questions for a free piece of the host device's memory; those that had something "
				"let go first; those answered no\t%lu, %lu, %lu\n", asked[0], asked[1], asked[2]);
		}
	}
}

/* the checked pixels by how far apart */
static void port_frame_notes_checked_pixels(struct port_notes *notes, unsigned long const c[PORT_VULKAN_PIXEL_COUNTS])
{
	PORT_NOTE(notes, "checked pixels apart from the memory by one step at most, two to four, more\t%lu, %lu, %lu\n",
		c[PORT_VKP_NEAR], c[PORT_VKP_SMALL], c[PORT_VKP_FAR]);
	PORT_NOTE(notes, "of the checked pixels one step apart and two to four, where the software path blended the "
		"pixel with the target's\t%lu, %lu\n", c[PORT_VKP_NEAR_BLENDED], c[PORT_VKP_SMALL_BLENDED]);
	PORT_NOTE(notes, "frames one step apart at most in more than a few pixels (filtered and weighed colours)\t%lu\n",
		c[PORT_VKP_FRAMES_ONE_STEP]);
	PORT_NOTE(notes, "depth buffers one depth step apart at most, the stencils the same (the depth from 1/w)\t%lu\n",
		c[PORT_VKP_DEPTH_ONE_STEP]);
	PORT_NOTE(notes, "depths more than a step apart: where the alpha test was within a step of its reference, at the "
		"near plane's test, at the far plane, at a depth test a step apart, where the alpha test was within four "
		"steps, none of these\t%lu, %lu, %lu, %lu, %lu, %lu\n", c[PORT_VKP_APART_ALPHA], c[PORT_VKP_APART_NEAR_PLANE],
		c[PORT_VKP_APART_FAR_PLANE], c[PORT_VKP_APART_TEST], c[PORT_VKP_APART_ALPHA_FOUR], c[PORT_VKP_APART_OTHER]);
	PORT_NOTE(notes, "pixels of the checked depth buffers the software path decided on such a close call, in the same "
		"order\t%lu, %lu, %lu, %lu, %lu\n", c[PORT_VKP_MARK_ALPHA], c[PORT_VKP_MARK_NEAR_PLANE],
		c[PORT_VKP_MARK_FAR_PLANE], c[PORT_VKP_MARK_TEST], c[PORT_VKP_MARK_ALPHA_FOUR]);
	PORT_NOTE(notes, "render targets the backend's pixel stage read as textures from their own images\t%lu\n",
		c[PORT_VKP_TARGET_READS]);
}

/* the visibility tests (graphics_visibility.c) */
static void port_frame_notes_visibility(struct port_notes *notes, unsigned long const v[PORT_VISIBILITY_COUNTS])
{
	/* Group the counts by tests, comparisons and backend queries.
	   graphics_test_calls.h gives the array order. port_frame_notes_waits
	   reports the last two counts alongside the skipped frames. */
	PORT_NOTE(notes, "visibility tests ended, results read, ended with no clear before\t%lu, %lu, %lu\n", v[0], v[1],
		v[7]);
	PORT_NOTE(notes, "visibility results whose backend and software counts differed (the check), the largest "
		"difference\t%lu, %lu\n", v[2], v[3]);
	PORT_NOTE(notes, "the backend's pixel count queries made, read; counts that came after their test was gone (a query's, or a "
		"queued draw's of the software path), lost (precise)\t%lu, %lu, %lu (%s)\n", v[4], v[5],
		v[6], port_vulkan_queries_precise() ? "yes" : "no");
}

/* where the frames' time went (graphics_time.c). Each line here starts with "time:" */
static void port_frame_notes_time(struct port_notes *notes)
{
	struct port_time_totals t;
	struct port_second_counts second;
	unsigned long kept[2];
	int part, any = 0;
	port_time_totals_get(&t);
	PORT_NOTE(notes, "time: frames ended, their seconds, the mean and the slowest frame in milliseconds\t%lu, %.3f, "
		"%.3f, %.3f\n", t.frames, (double)t.frame_ns * 1e-9,
		t.frames ? (double)t.frame_ns * 1e-6 / (double)t.frames : 0.0, (double)t.slowest_ns * 1e-6);
	PORT_NOTE(notes, "time: the drawing thread's seconds by part (game: the game's own code)\t");
	for (part = 0; part < PORT_TIME_PARTS; part++)
		PORT_NOTE(notes, "%s%s %.3f", part ? ", " : "", port_time_part_name(part), (double)t.ns[part] * 1e-9);
	PORT_NOTE(notes, "\n");
	PORT_NOTE(notes, "time: of them, on the second thread beside the game\t");
	for (part = 0; part < PORT_TIME_PARTS; part++)
		if (t.beside_ns[part])
			PORT_NOTE(notes, "%s%s %.3f", any++ ? ", " : "", port_time_part_name(part), (double)t.beside_ns[part] * 1e-9);
	PORT_NOTE(notes, "%s\n", any ? "" : "none");
	any = 0;
	PORT_NOTE(notes, "time: the waits for the host device by the part that asked (part waits seconds)\t");
	for (part = 0; part < PORT_TIME_PARTS; part++)
		if (t.waits[part])
			PORT_NOTE(notes, "%s%s %lu %.3f", any++ ? ", " : "", port_time_part_name(part), t.waits[part],
				(double)t.wait_ns[part] * 1e-9);
	PORT_NOTE(notes, "%s\n", any ? "" : "none");
	PORT_NOTE(notes, "time: parts entered on a thread not measured\t%lu\n", t.other_threads);
	port_second_counts_get(&second);
	port_calls_check_counts(kept);
	PORT_NOTE(notes, "time: the second thread's calls queued, waits for them all and for room, times it slept, most bytes "
		"queued\t%lu, %lu, %lu, %lu, %lu\n", second.calls, second.waits, second.full, second.slept, second.most);
	PORT_NOTE(notes, "time: with its check, pieces of memory compared after the draws that needed them, and changed\t%lu, %lu\n",
		kept[0], kept[1]);
}

void port_frame_notes(struct port_notes *notes, struct port_target const *target)
{
	unsigned long visibility[PORT_VISIBILITY_COUNTS], pixels[PORT_VULKAN_PIXEL_COUNTS];
	if (!notes->text)
	{
		notes->text = malloc(PORT_NOTES_ROOM);
		notes->room = notes->text ? PORT_NOTES_ROOM : 0;
	}
	notes->used = 0;
	port_frame_notes_copies(notes, target);
	port_frame_notes_carried(notes);
	port_frame_notes_depth_reads(notes);
	port_frame_notes_compared(notes);
	port_frame_notes_lookups(notes);
	port_frame_notes_busy(notes);
	port_frame_notes_textures(notes);
	port_frame_notes_stops(notes);
	port_frame_notes_back_kinds(notes);
	port_visibility_counts(visibility);
	port_frame_notes_waits(notes, visibility);
	port_frame_notes_checks(notes);
	port_frame_notes_vertices(notes);
	port_frame_notes_draws(notes);
	port_frame_notes_pixels(notes);
	port_vulkan_pixel_counts(pixels);
	port_frame_notes_backend_pixels(notes, pixels);
	port_frame_notes_shapes(notes);
	port_frame_notes_checked_pixels(notes, pixels);
	port_frame_notes_visibility(notes, visibility);
	port_frame_notes_time(notes);
}
