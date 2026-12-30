/* port/graphics/vulkan/corner_pieces.h: use the previous drawn frame's corner bytes to size
   the next frame's submissions. With a separate ring part for each command buffer, aim for
   equal pieces when a frame exceeds one part.
   Part of graphics_vulkan.c.

   A full first piece and a small second one leave the game waiting for the first buffer
   before it can start the next frame. Even pieces let the game and card work together. */

/* the bytes of a part that draws may use (port_vk_vertex_room) */
static size_t port_vk_vertex_part(void)
{
	return port_vk_vertex_room && port_vk_vertex_room < port_vk_corner_range ? port_vk_vertex_room :
		port_vk_corner_range;
}

/* the bytes a piece of this frame may have (0: a whole part) */
static size_t port_vk_piece_limit;
/* the corners of the pieces a frame has given, in bytes, and of its largest
   piece: this frame's so far, and the last whole frame's */
struct port_vk_pieces { size_t bytes, largest; };
static struct port_vk_pieces port_vk_pieces_now, port_vk_pieces_last;

/* Returns the corner bytes allowed in one piece of this frame, or a whole part if the frame has no piece limit. */
static size_t port_vk_vertex_limit(void)
{
	size_t const part = port_vk_vertex_part();
	return port_vk_piece_limit && port_vk_piece_limit < part ? port_vk_piece_limit : part;
}

/* the corners recorded so far are the card's now; the next ones begin a part */
static void port_vk_corners_given(void)
{
	port_vk_pieces_now.bytes += port_vk_vertex_used;
	if (port_vk_vertex_used > port_vk_pieces_now.largest)
		port_vk_pieces_now.largest = port_vk_vertex_used;
	port_vk_vertex_used = 0;
	port_vk_number_count = 0;
}

/* Saves the drawn frame's counts and sets the corner byte limit for each piece
   of the next frame. With separate ring parts, if this frame exceeds one part,
   allow 1/16 for growth and divide the estimate among the fewest pieces that fit.
   Only a drawn frame ends the count. Work from skipped frames counts toward the
   next drawn frame, so a skipped frame cannot lower the estimate on its own. */
static void port_vk_corners_frame(void)
{
	size_t const part = port_vk_vertex_part(), bytes = port_vk_pieces_now.bytes, room = bytes + bytes / 16;
	port_vk_piece_limit = port_vk_parts && bytes > part ? room / ((room + part - 1) / part) : 0;
	port_vk_pieces_last = port_vk_pieces_now;
	memset(&port_vk_pieces_now, 0, sizeof(port_vk_pieces_now));
}

/* Return the last drawn frame's total corner bytes and largest piece in bytes.
   With one shared part, only a flush counts its bytes. */
void port_vulkan_corner_pieces(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_pieces_last.bytes;
	counts[1] = port_vk_pieces_last.largest;
	pthread_mutex_unlock(&port_vulkan_lock);
}
