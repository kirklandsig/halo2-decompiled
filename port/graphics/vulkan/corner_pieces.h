/* port/graphics/vulkan/corner_pieces.h: how much of a frame's corners goes to the card at once. A frame that does not
   fit in a part of the corners' ring goes in even pieces, judged by the frame before.

   With one full piece and a small rest the card would get nearly the whole frame in the piece that the game has to
   wait for before it can begin the next one. The two would work by turns, and the frame could take up to twice as
   long. */

/* the bytes of a part that draws may use (port_vk_vertex_room) */
static size_t port_vk_vertex_part(void)
{
	return port_vk_vertex_room && port_vk_vertex_room < PORT_VULKAN_VERTEX_BYTES ? port_vk_vertex_room :
		PORT_VULKAN_VERTEX_BYTES;
}

/* the bytes a piece of this frame may have (0: a whole part) */
static size_t port_vk_piece_limit;
/* the corners of the pieces a frame has given, in bytes, and of its largest
   piece: this frame's so far, and the last whole frame's */
struct port_vk_pieces { size_t bytes, largest; };
static struct port_vk_pieces port_vk_pieces_now, port_vk_pieces_last;

static size_t port_vk_vertex_limit(void)
{
	return port_vk_piece_limit ? port_vk_piece_limit : port_vk_vertex_part();
}

/* the corners recorded so far are the card's now; the next ones begin a part */
static void port_vk_corners_given(void)
{
	port_vk_pieces_now.bytes += port_vk_vertex_used;
	if (port_vk_vertex_used > port_vk_pieces_now.largest)
		port_vk_pieces_now.largest = port_vk_vertex_used;
	port_vk_vertex_used = 0;
}

/* a drawn frame has ended: the next one's pieces are even shares of its bytes
   and a sixteenth more, as the next one may be larger. (What a frame left out
   gives counts with the next that is drawn: by itself it would say that the
   next one fits.) */
static void port_vk_corners_frame(void)
{
	size_t const part = port_vk_vertex_part(), bytes = port_vk_pieces_now.bytes, room = bytes + bytes / 16;
	port_vk_piece_limit = port_vk_parts && bytes > part ? room / ((room + part - 1) / part) : 0;
	port_vk_pieces_last = port_vk_pieces_now;
	memset(&port_vk_pieces_now, 0, sizeof(port_vk_pieces_now));
}

void port_vulkan_corner_pieces(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_pieces_last.bytes;
	counts[1] = port_vk_pieces_last.largest;
	pthread_mutex_unlock(&port_vulkan_lock);
}
