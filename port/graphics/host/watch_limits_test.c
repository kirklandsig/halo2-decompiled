/* Check limits and failure paths of the Vulkan watch without submitting work to a card.
   The watch (vulkan_watch.c) stands in for the Vulkan loader. It forwards the backend's calls
   and reports those that break a rule.
   Start with main for the checks on cards, memory, fences, buffer accesses,
   barriers, copies, submissions and shaders that read the images their own pass draws into.
   The report checks cover deliberately invalid calls.

   Most handles are small numbers the tests choose. A number with no live object stands for a missing one.
   submissions_end(submission_recorded++) finishes the current submission. It discards the
   accesses recorded so far and starts the next submission.

   The test supplies the driver calls it uses, so it can run even if the watch finds no host loader.
   port/graphics/alone_tests.py builds and runs it. Run it with the WATCH_ settings unset. */

#include "vulkan_watch.c"   /* driver_ask_less installs the WATCH_NODRAW substitutes. */
#include <unistd.h>

#define TEST_NAME "watch"
#include "host_test.h"

/* Call the watch directly. Its real_vk... pointers below lead to test functions. */
#define X(name, result, arguments) extern result name arguments;
PORT_VULKAN_CALLS(X)
PORT_VULKAN_CALLS_ASKED(X)
#undef X

/* Supply a driver whose dimension limits under test exceed every simulated card's except for viewport height. */
static void test_properties(VkPhysicalDevice device, port_vk_physical_device_properties *p)
{
	port_vk_limits_start *limits = &p->rest.limits;
	memset(p, 0, sizeof(*p));
	limits->maxImageDimension2D = limits->maxViewportDimensions[0] = 65536;
	limits->maxFramebufferWidth = limits->maxFramebufferHeight = 65536;
	limits->maxViewportDimensions[1] = 4096;
}

/* Check the size limits and image memory types for the seven cards listed below. */
static void test_card_limits(void)
{
	static struct { int card; uint32_t side, images; } const cases[] = {
		{ GREEN, 32768, 0x02 }, { RED, 16384, 0x0f }, { BLUE, 16384, 0x07 },
		{ POWER, 8192, 0x06 }, { ADRENO, 16384, 0x0f }, { MALI, 16384, 0x03 },
		{ MALI_SMALL, 16384, 0x03 }
	};
	port_vk_physical_device_properties p;
	port_vk_limits_start const *limits = &p.rest.limits;
	unsigned k;
	real_vkGetPhysicalDeviceProperties = test_properties;
	for (k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
	{
		uint32_t const side = cases[k].side;
		card_played = cases[k].card;
		kinds_set();
		vkGetPhysicalDeviceProperties(NULL, &p);
		test_check(made_cards[card_played].word, image_kinds == cases[k].images &&
			limits->maxImageDimension2D == side && limits->maxViewportDimensions[0] == side &&
			limits->maxViewportDimensions[1] == 4096 && limits->maxFramebufferWidth == side &&
			limits->maxFramebufferHeight == side);
	}
	card_played = NO_CARD;
	option_kinds = option_not_coherent = 1;
	option_seen_mb = 1;
	kinds_set();
	test_check("only device-local memory by default", image_kinds == 1);
	setenv("WATCH_IMAGES_ANY", "1", 1);
	kinds_set();
	test_check("only the uncached coherent host type is added", image_kinds == (1 | (1 << 2)));
	unsetenv("WATCH_IMAGES_ANY");
}

/* Give images and buffers identical driver requirements before the simulated masks apply. */
static void test_requirements(VkDevice device, uint64_t handle, VkMemoryRequirements *m)
{
	m->size = 1024;
	m->alignment = 64;
	m->memoryTypeBits = 0xff;
}

/* Check that the watch replaces the driver's memory types with the simulated ones and records each resource's
   requirements.
   It uses the memory types that test_card_limits leaves set, then turns the simulation off.
   The image and the buffer have the same handle to catch a lookup by the wrong kind. */
static void test_recorded_requirements(void)
{
	struct object *image = object_make(IMAGE, 1), *buffer = object_make(BUFFER, 1);
	VkMemoryRequirements m;
	real_vkGetImageMemoryRequirements = real_vkGetBufferMemoryRequirements = test_requirements;
	vkGetImageMemoryRequirements(NULL, 1, &m);
	test_check("image requirements", m.memoryTypeBits == image_kinds && image->kinds_allowed == image_kinds &&
		image->alignment == 64 && image->needed == 1024);
	vkGetBufferMemoryRequirements(NULL, 1, &m);
	test_check("buffer requirements", m.memoryTypeBits == buffer_kinds && buffer->kinds_allowed == buffer_kinds &&
		buffer->alignment == 64 && buffer->needed == 1024 && image->kinds_allowed == image_kinds);
	option_kinds = option_not_coherent = 0;
	kinds_set();
	vkGetBufferMemoryRequirements(NULL, 1, &m);
	test_check("driver types without simulation", m.memoryTypeBits == 0xff && buffer->kinds_allowed == 0xff);
	object_drop(IMAGE, 1);
	object_drop(BUFFER, 1);
}

/* Check that neither fence operation acts on the first fence when the second is missing. */
static void test_watch_fences(void)
{
	VkFence const fences[] = { 1, 2, 3 };
	struct object *first = object_make(FENCE, fences[0]);
	first->pending = 1;
	first->submission = submission_recorded;
	test_check("reset stops at the missing fence", vkResetFences(NULL, 3, fences) == REFUSED && first->pending);
	test_check("wait stops at the missing fence", vkWaitForFences(NULL, 3, fences, 1, 0) == REFUSED &&
		submission_finished < first->submission);
	object_drop(FENCE, fences[0]);
}

/* Give both ways of checking a fence the driver result chosen by the test. */
static VkResult test_fence_answer;
static VkResult test_fence_status(VkDevice device, VkFence fence)
{
	return test_fence_answer;
}

static VkResult test_fence_wait(VkDevice device, uint32_t count, VkFence const *fences, VkBool32 all, uint64_t timeout)
{
	return test_fence_answer;
}

/* A successful poll retires work through the pending fence's submission.
   A successful wait retires work through the latest submission of the listed pending fences. */
static void test_fence_completion(void)
{
	VkFence const fences[] = { 1, 2, 3 };
	struct object *first = object_make(FENCE, fences[0]), *second = object_make(FENCE, fences[1]);
	struct object *idle = object_make(FENCE, fences[2]);
	real_vkGetFenceStatus = test_fence_status;
	real_vkWaitForFences = test_fence_wait;
	first->pending = second->pending = 1;
	first->submission = submission_recorded++;
	second->submission = submission_recorded++;
	idle->submission = submission_recorded;
	test_fence_answer = VK_ERROR_OUT_OF_DEVICE_MEMORY;
	test_check("a failed poll leaves the submission pending", vkGetFenceStatus(NULL, fences[0]) == test_fence_answer &&
		submission_finished < first->submission);
	test_fence_answer = VK_SUCCESS;
	test_check("a successful poll finishes through the first fence", vkGetFenceStatus(NULL, fences[0]) == VK_SUCCESS &&
		submission_finished == first->submission);
	test_fence_answer = VK_TIMEOUT;
	test_check("a timed out wait leaves the second submission pending", vkWaitForFences(NULL, 3, fences, 1, 0) == VK_TIMEOUT &&
		submission_finished == first->submission);
	test_fence_answer = VK_SUCCESS;
	test_check("a successful wait for any fence finishes through the last pending one",
		vkWaitForFences(NULL, 3, fences, 0, 0) == VK_SUCCESS && submission_finished == second->submission);
	for (unsigned i = 0; i < 3; i++)
		object_drop(FENCE, fences[i]);
}

/* Count dispatches and copies forwarded to the driver. */
static int dispatches, copies;
static void test_dispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	dispatches++;
}

static void test_copy_queries(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n, VkBuffer b,
	VkDeviceSize offset, VkDeviceSize stride, VkFlags flags)
{
	copies++;
}

/* A draw needs only the watch's record of the buffer read. */
static void test_draw(VkCommandBuffer c, uint32_t vertices, uint32_t instances, uint32_t first, uint32_t instance)
{
}

static void test_draw_by_numbers(VkCommandBuffer c, uint32_t numbers, uint32_t instances, uint32_t first, int32_t add,
	uint32_t instance)
{
}

static void test_bind_numbers(VkCommandBuffer c, VkBuffer buffer, VkDeviceSize at, uint32_t type)
{
}

/* Check which bytes a draw by numbers reads. The index buffer is bound from byte 8 on, and the draw takes three numbers
   of four bytes from the second one on: bytes 12 through 23. The bound set reads the same buffer, so its list holds
   that read too. */
static void test_numbers(struct object *buffer)
{
	real_vkCmdBindIndexBuffer = test_bind_numbers;
	real_vkCmdDrawIndexed = test_draw_by_numbers;
	buffer->usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
	buffer->count = 0;
	vkCmdBindIndexBuffer(NULL, buffer->handle, 8, VK_INDEX_TYPE_UINT32);
	vkCmdDrawIndexed(NULL, 3, 1, 1, 0, 0);
	check_accesses(VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_INDEX_READ_BIT, "index read");
	test_check("a draw by numbers reads the bytes of its numbers", buffer->count == 2 &&
		buffer->list[1].access == VK_ACCESS_INDEX_READ_BIT);
	test_check("and from the place where they were bound", buffer->list[1].start == 12 && buffer->list[1].end == 24);
}

/* Check the dispatch with and without a descriptor set and the exact ranges the commands accessed. */
static void test_buffer_accesses(void)
{
	struct object *buffer = object_make(BUFFER, 1), *memory = object_make(MEMORY, 1);
	struct object *queries = object_make(QUERIES, 1);
	buffer->memory = memory->handle;
	buffer->memory_serial = memory->serial;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	buffer->size = 64;
	queries->size = 2;
	real_vkCmdDispatch = test_dispatch;
	real_vkCmdCopyQueryPoolResults = test_copy_queries;
	compute_pipeline = object_make(PIPELINE, 1);
	compute_pipeline->bindings = 1;
	vkCmdDispatch(NULL, 1, 1, 1);
	test_check("dispatch without a set", dispatches == 1 && !buffer->count);
	compute_set = object_make(SET, 1);
	compute_set->slots[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
	compute_set->slots[0].buffer = buffer->handle;
	compute_set->slots[0].range = 16;
	vkCmdDispatch(NULL, 1, 1, 1);
	test_check("compute reads and writes the bound range", dispatches == 2 && buffer->count == 1 &&
		buffer->list[0].access == (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) &&
		buffer->list[0].start == 0 && buffer->list[0].end == 16);
	vkCmdCopyQueryPoolResults(NULL, 1, 0, 2, 1, 32, 8, VK_QUERY_RESULT_64_BIT);
	test_check("query results write the destination range", copies == 1 && buffer->count == 2 &&
		buffer->list[1].access == VK_ACCESS_TRANSFER_WRITE_BIT && buffer->list[1].start == 32 && buffer->list[1].end == 48);
	submissions_end(submission_recorded++);
	compute_set->slots[0].offset = 8;
	compute_set->slots[0].range = VK_WHOLE_SIZE;
	vkCmdDispatch(NULL, 1, 1, 1);
	test_check("a whole storage range ends at the buffer end", buffer->count == 1 &&
		buffer->list[0].start == 8 && buffer->list[0].end == buffer->size);
	submissions_end(submission_recorded++);

	real_vkCmdDraw = test_draw;
	bound = (struct bound_state){ compute_pipeline, compute_set, S_PIPELINE | S_SET | S_VIEWPORT | S_SCISSOR };
	bound.set->slots[0].serial = buffer->serial;
	in_pass = 1;
	vkCmdDraw(NULL, 3, 1, 0, 0);
	bound.set->slots[0].range = 16;
	vkCmdDraw(NULL, 3, 1, 0, 0);
	test_check("draws read the remaining bytes or the exact range from the offset", buffer->count == 2 &&
		buffer->list[0].start == 8 && buffer->list[0].end == buffer->size &&
		buffer->list[1].start == 8 && buffer->list[1].end == 24);
	test_numbers(buffer);
	in_pass = 0;
	bound = (struct bound_state){ 0 };
	compute_set = NULL;
	submissions_end(submission_recorded++);
	object_drop(SET, 1);
	object_drop(PIPELINE, 1);
	object_drop(QUERIES, 1);
	object_drop(BUFFER, 1);
	object_drop(MEMORY, 1);
}

/* A source must cover both the stage and the access unless a previous barrier made the write available. */
static void test_barrier_sources(void)
{
	struct object *image = object_make(IMAGE, 1);
	struct object *memory = object_make(MEMORY, 1);
	uint32_t const transfer = VK_PIPELINE_STAGE_TRANSFER_BIT, fragment = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	image->memory = memory->handle;
	image->memory_serial = memory->serial;
	access_check(image, transfer, VK_ACCESS_TRANSFER_WRITE_BIT, 1, 0, VK_WHOLE_SIZE, "test write");
	access_order(image, transfer, VK_ACCESS_TRANSFER_READ_BIT, fragment, VK_ACCESS_SHADER_READ_BIT, 1);
	test_check("source access must cover the write", !image->list[0].avail);
	access_order(image, transfer, VK_ACCESS_TRANSFER_WRITE_BIT, fragment, VK_ACCESS_SHADER_READ_BIT, 1);
	test_check("matching source makes the write available", image->list[0].avail);
	image_change_layout(image, fragment, 0, transfer, VK_ACCESS_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		"test layout change");
	test_check("layout change follows the first barrier", image->count == 1 && image->list[0].avail &&
		image->list[0].seen_access == VK_ACCESS_TRANSFER_READ_BIT);
	submissions_end(submission_recorded++);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Count copies that reach the driver, including those with a misaligned offset. */
static unsigned uploads, downloads;

static void test_copy_to_image(VkCommandBuffer c, VkBuffer b, VkImage i, uint32_t layout, uint32_t n,
	VkBufferImageCopy const *regions)
{
	uploads++;
}

static void test_copy_from_image(VkCommandBuffer c, VkImage i, uint32_t layout, VkBuffer b, uint32_t n,
	VkBufferImageCopy const *regions)
{
	downloads++;
}

/* Check copies between a buffer and an image in both directions. A missing end stops the copy.
   A misaligned offset is only reported, and the copy still reaches the driver.
   A stencil byte needs four-byte alignment and a float vector needs sixteen. */
static void test_watch_copies(void)
{
	struct object *buffer = object_make(BUFFER, 1), *image = object_make(IMAGE, 1);
	struct object *memory = object_make(MEMORY, 1);
	VkBufferImageCopy region = { 0 };
	real_vkCmdCopyBufferToImage = test_copy_to_image;
	real_vkCmdCopyImageToBuffer = test_copy_from_image;
	vkCmdCopyBufferToImage(NULL, 2, 1, VK_IMAGE_LAYOUT_GENERAL, 0, NULL);
	vkCmdCopyImageToBuffer(NULL, 2, VK_IMAGE_LAYOUT_GENERAL, 1, 0, NULL);
	test_check("missing endpoints stop both copies", !uploads && !downloads);

	buffer->memory = image->memory = memory->handle;
	buffer->memory_serial = image->memory_serial = memory->serial;
	buffer->size = 64;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	image->usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	image->width = image->height = image->levels = image->layers = 1;
	image->layout = VK_IMAGE_LAYOUT_GENERAL;
	region.imageExtent.width = region.imageExtent.height = region.imageExtent.depth = 1;
	region.imageSubresource.layerCount = 1;
	image->depth = 1;   /* a flag: the format has depth */
	image->format = VK_FORMAT_D24_UNORM_S8_UINT;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
	region.bufferOffset = 1;
	vkCmdCopyBufferToImage(NULL, 1, 1, image->layout, 1, &region);
	test_check("stencil upload reads one byte", uploads == 1 && buffer->count == 1 && buffer->list[0].end == 2);
	submissions_end(submission_recorded++);

	image->depth = 0;
	image->format = VK_FORMAT_R32G32B32A32_SFLOAT;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.bufferOffset = 4;
	vkCmdCopyImageToBuffer(NULL, 1, image->layout, 1, 1, &region);
	test_check("float download writes sixteen bytes", downloads == 1 && buffer->count == 1 && buffer->list[0].end == 20);
	submissions_end(submission_recorded++);

	/* Three one-pixel slices start at bytes 4, 28 and 52. The buffer lacks the last byte. */
	image->format = VK_FORMAT_B8G8R8A8_UNORM;
	region.bufferRowLength = 3;
	region.bufferImageHeight = 2;
	region.imageExtent.depth = 3;
	buffer->size = 55;
	vkCmdCopyBufferToImage(NULL, 1, 1, image->layout, 1, &region);
	test_check("a volume upload reads through the last slice", buffer->count == 1 &&
		buffer->list[0].start == 4 && buffer->list[0].end == 56);
	submissions_end(submission_recorded++);
	image->layers = region.imageSubresource.layerCount = 3;
	region.imageExtent.depth = 1;
	buffer->size = 56;
	vkCmdCopyImageToBuffer(NULL, 1, image->layout, 1, 1, &region);
	test_check("the same pixels in array layers fit exactly", buffer->count == 1 && buffer->list[0].end == 56);
	submissions_end(submission_recorded++);
	object_drop(BUFFER, 1);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Check that replacing a failure uses its existing slot even when the table is full.
   Canceling the failures for a leaves its slot occupied. The other seven slots take b through h.
   The table must reject i but still accept a new failure for a. */
static void test_failure_slots(void)
{
	int result, i;
	char name[] = "a";
	watch_fail(name, 2, -1);
	test_check("a new failure starts with the next call", call_fails(name, &result) && result == -1);
	watch_fail(name, 0, -1);
	test_check("zero cancels the remaining failures", !call_fails(name, &result));
	for (i = 1; i <= 8; i++)
	{
		name[0] = 'a' + i;
		watch_fail(name, 1, -2);
	}
	watch_fail("a", 1, -3);
	test_check("eight distinct failures fit and a full table still accepts replacements",
		call_fails("h", &result) && !call_fails("i", &result) && call_fails("a", &result) && result == -3 &&
		!call_fails("a", &result));
}

/* These two buffer handles share a bucket because their low 48 bits match. Drop the older one first. */
static void test_object_links(void)
{
	uint64_t const other = 1 + ((uint64_t)1 << 48);
	struct object *first = object_make(BUFFER, 1), *second = object_make(BUFFER, other);
	test_check("find the older object after a hash collision", second->next == first && object_find(BUFFER, 1) == first);
	object_drop(BUFFER, 1);
	test_check("unlink only the matching handle", !object_find(BUFFER, 1) && object_find(BUFFER, other) == second);
	object_drop(BUFFER, other);
}

/* Both binding commands should reach the driver only for a live allocation. */
static VkResult test_bind(VkDevice device, uint64_t resource, VkDeviceMemory memory, VkDeviceSize offset)
{
	return VK_SUCCESS;
}

static void test_bindings(void)
{
	struct object *image = object_make(IMAGE, 1), *buffer = object_make(BUFFER, 1), *memory = object_make(MEMORY, 1);
	real_vkBindBufferMemory = real_vkBindImageMemory = test_bind;
	image->needed = buffer->needed = 16;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	memory->size = 32;
	test_check("a missing allocation leaves both resources unbound",
		vkBindImageMemory(NULL, 1, 2, 0) == REFUSED && vkBindBufferMemory(NULL, 1, 2, 16) == REFUSED &&
		!image->memory && !buffer->memory);
	test_check("bindings retain the allocation serial and copy usage",
		!vkBindImageMemory(NULL, 1, 1, 0) && !vkBindBufferMemory(NULL, 1, 1, 16) &&
		image->memory_serial == memory->serial && buffer->memory_serial == memory->serial &&
		memory->bound_images == 1 && memory->bound_buffers == 1 && memory->copied_into == buffer->usage);
	object_drop(IMAGE, 1);
	object_drop(BUFFER, 1);
	object_drop(MEMORY, 1);
}

/* Return a distinct result to show that the optional call received the whole range. */
static VkResult test_range(VkDevice device, uint32_t count, VkMappedMemoryRange const *ranges)
{
	return count == 1 && ranges->memory == 1 && ranges->size == VK_WHOLE_SIZE ? REFUSED : VK_SUCCESS;
}

/* Missing optional calls still update the watch's record of which writes are visible. */
static void test_mapped_ranges(void)
{
	struct object *memory = object_make(MEMORY, 1);
	VkMappedMemoryRange range = { .memory = 1, .size = VK_WHOLE_SIZE };
	memory->size = memory->mapped_end = 256;
	memory->mapped = memory->card_wrote = 1;
	real_vkFlushMappedMemoryRanges = real_vkInvalidateMappedMemoryRanges = NULL;
	test_check("the watch tracks mapped ranges without a driver",
		!vkFlushMappedMemoryRanges(NULL, 1, &range) && memory->flushed == submission_recorded &&
		!vkInvalidateMappedMemoryRanges(NULL, 1, &range) && !memory->card_wrote);
	real_vkFlushMappedMemoryRanges = real_vkInvalidateMappedMemoryRanges = test_range;
	test_check("both optional calls return the driver result",
		vkFlushMappedMemoryRanges(NULL, 1, &range) == REFUSED &&
		vkInvalidateMappedMemoryRanges(NULL, 1, &range) == REFUSED);
	driver_ask_less();
	memory->flushed = 0;
	memory->card_wrote = 1;
	test_check("WATCH_NODRAW tracks flushes without sending its handles to the driver",
		vkFlushMappedMemoryRanges(NULL, 1, &range) == VK_SUCCESS && memory->flushed == submission_recorded);
	test_check("WATCH_NODRAW tracks invalidations without sending its handles to the driver",
		vkInvalidateMappedMemoryRanges(NULL, 1, &range) == VK_SUCCESS && !memory->card_wrote);
	memory->mapped = 0;
	object_drop(MEMORY, 1);
}

/* Only the watch needs to see the copy. */
static void test_copy_image(VkCommandBuffer c, VkImage source, uint32_t from, VkImage dest, uint32_t to,
	uint32_t count, VkImageCopy const *regions)
{
}

/* Copy from an image that nothing was written to, once into an image and once into a buffer.
   Both kinds of copy must report the same unwritten source. test_limit_reports checks that report. */
static void test_unwritten_image(void)
{
	struct object *src = object_make(IMAGE, 1), *dest = object_make(IMAGE, 2);
	struct object *buffer = object_make(BUFFER, 1), *memory = object_make(MEMORY, 1);
	src->memory = dest->memory = memory->handle;
	src->memory_serial = dest->memory_serial = memory->serial;
	src->layout = dest->layout = VK_IMAGE_LAYOUT_GENERAL;
	src->usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	dest->usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	buffer->usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	real_vkCmdCopyImage = test_copy_image;
	real_vkCmdCopyImageToBuffer = test_copy_from_image;
	vkCmdCopyImage(NULL, 1, src->layout, 2, dest->layout, 0, NULL);
	vkCmdCopyImageToBuffer(NULL, 1, src->layout, 1, 0, NULL);
	submissions_end(submission_recorded++);
	object_drop(BUFFER, 1);
	object_drop(IMAGE, 2);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Check that the watch rejects queries outside their pool or of a missing pool before forwarding any command.
   One range overflows 32 bits and one index equals the pool size.
   Then ask for a descriptor set when the pool has room for neither its descriptors nor the set.
   test_limit_reports checks the reports. */
static void test_pool_bounds(void)
{
	VkDescriptorSetLayout layout = 1;
	VkDescriptorSetAllocateInfo info = { .descriptorPool = 1, .descriptorSetCount = 1, .pSetLayouts = &layout };
	struct object *pool = object_make(POOL, 1), *set = object_make(LAYOUT, layout);
	struct object *queries = object_make(QUERIES, 1);
	queries->size = 2;
	vkCmdResetQueryPool(NULL, 1, 1, UINT32_MAX);
	vkCmdBeginQuery(NULL, 1, 2, 0);
	vkCmdEndQuery(NULL, 1, 2);
	vkCmdEndQuery(NULL, 2, 0);
	set->held[VK_DESCRIPTOR_TYPE_SAMPLER] = 2;
	pool->held_most[VK_DESCRIPTOR_TYPE_SAMPLER] = 1;
	test_check("a descriptor and a set shortage refuse the allocation",
		vkAllocateDescriptorSets(NULL, &info, NULL) == VK_ERROR_OUT_OF_POOL_MEMORY &&
		!pool->held[SET_COUNT_INDEX]);
	object_drop(QUERIES, 1);
	object_drop(LAYOUT, layout);
	object_drop(POOL, 1);
}

/* WATCH_LAZY must retain the two tracked buffers even if the original count is larger. */
static uint32_t submitted_buffers;
static VkResult test_submit(VkQueue queue, uint32_t n, VkSubmitInfo const *s, VkFence fence)
{
	submitted_buffers = n ? s->commandBufferCount : 0;
	return VK_SUCCESS;
}

static void test_submission_limit(void)
{
	VkCommandBuffer commands[] = { (VkCommandBuffer)1, (VkCommandBuffer)2, (VkCommandBuffer)3 };
	VkSubmitInfo info = { .commandBufferCount = 3, .pCommandBuffers = commands };
	struct object *first = object_make(COMMANDS, 1), *second = object_make(COMMANDS, 2);
	real_vkQueueSubmit = test_submit;
	option_lazy = 1;
	first->flags = second->flags = COMMANDS_ENDED;
	frame_commands = commands[2];
	test_check("only the original last buffer is the frame",
		!vkQueueSubmit(NULL, 1, &info, 0) && first->pending && second->pending &&
		!submissions_let_go() && submitted_buffers == 2);
	test_check("a fence-only submission needs no buffer list",
		!vkQueueSubmit(NULL, 0, NULL, 0) && !submissions_let_go() && !submitted_buffers);
	submissions_end(submission_recorded - 1);
	frame_commands = NULL;
	option_lazy = 0;
	object_drop(COMMANDS, 1);
	object_drop(COMMANDS, 2);
}

/* Make the watch write its report, then read the file at path into text, at most size - 1 bytes.
   Leaves text empty if the file cannot be opened. Use it after each group of checks. */
static void test_read_report(char const *path, char *text, size_t size)
{
	FILE *file;
	write_log();
	file = fopen(path, "r");
	text[0] = 0;
	if (file)
	{
		size_t const bytes = fread(text, 1, size - 1, file);
		text[bytes] = 0;
		fclose(file);
	}
}

/* Check the reports from the deliberately invalid fence operations and copies.
   The seven kinds found here must be all there are, so the tests main runs before this one may cause no others. */
static void test_watch_reports(char const *path)
{
	char text[2048];
	test_read_report(path, text, sizeof(text));
	test_check("both fence operations name the missing fence", strstr(text, "a wait: a fence that is gone") &&
		strstr(text, "a fence taken back: a fence that is gone"));
	test_check("each copy names the missing end", strstr(text, "a copy: a buffer that is gone") &&
		strstr(text, "a copy: an image that is gone"));
	test_check("both alignments reported", strstr(text, "no multiple of the pixel's 4 bytes") &&
		strstr(text, "no multiple of the pixel's 16 bytes"));
	test_check("only the short volume buffer overruns and no other faults",
		strstr(text, "REPORT 1 x a copy past its buffer's end") && strstr(text, "TOTAL reports 7,"));
}

/* Each reported fault should appear once with its count.
   When two pool capacities are exceeded, only the first shortage is reported. */
static void test_limit_reports(char const *path)
{
	char text[4096];
	test_read_report(path, text, sizeof(text));
	test_check("both copies report the unwritten image",
		strstr(text, "REPORT 2 x a copy out of an image that nothing was written to") != NULL);
	test_check("all three query commands reject indices outside the pool",
		strstr(text, "REPORT 3 x a query past its pool's count") && strstr(text, "REPORT 1 x a query of a pool that is gone"));
	test_check("only the first shortage is reported", strstr(text, "no room for its descriptors (made for 1") &&
		!strstr(text, "no room for one more"));
	test_check("the original buffer count is checked", strstr(text, "or of more than two (not followed)") &&
		!strstr(text, "in another order"));
}

/* The watch records the attachment accesses. The driver has no work to do. */
static void test_begin_pass(VkCommandBuffer c, VkRenderPassBeginInfo const *info, uint32_t contents)
{
}

static void test_end_pass(VkCommandBuffer c)
{
}

/* Check both ends of a pass with a layout change, then with just an explicit dependency. */
static void test_pass_dependencies(void)
{
	struct object *pass = object_make(PASS, 1), *frame = object_make(FRAMEBUFFER, 1);
	struct object *view = object_make(VIEW, 1), *image = object_make(IMAGE, 1), *memory = object_make(MEMORY, 1);
	VkRenderPassBeginInfo begin = { .renderPass = 1, .framebuffer = 1 };
	uint32_t const color_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	uint32_t const transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
	real_vkCmdBeginRenderPass = test_begin_pass;
	real_vkCmdEndRenderPass = test_end_pass;
	pass->attachment_count = frame->view_count = 1;
	frame->views[0] = view->handle;
	frame->view_serials[0] = view->serial;
	view->image_handle = image->handle;
	view->image_serial = image->serial;
	image->memory = memory->handle;
	image->memory_serial = memory->serial;
	pass->subpass_layouts[0] = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	pass->attachments[0].initialLayout = image->layout = VK_IMAGE_LAYOUT_GENERAL;
	pass->attachments[0].finalLayout = VK_IMAGE_LAYOUT_GENERAL;
	vkCmdBeginRenderPass(NULL, &begin, 0);
	test_check("the initial layout change precedes the load", image->layout == pass->subpass_layouts[0] &&
		image->count == 2 && !image->list[0].pass && image->list[1].pass == pass_number);
	vkCmdEndRenderPass(NULL);
	test_check("the final layout change replaces the store", image->layout == VK_IMAGE_LAYOUT_GENERAL &&
		image->count == 1 && !image->list[0].pass && image->list[0].avail);
	submissions_end(submission_recorded++);

	pass->subpass_layouts[0] = VK_IMAGE_LAYOUT_GENERAL;
	pass->has_in = pass->has_out = 1;
	pass->in = (VkSubpassDependency){ VK_SUBPASS_EXTERNAL, 0, transfer, color_stage,
		VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT, 0 };
	pass->out = (VkSubpassDependency){ 0, VK_SUBPASS_EXTERNAL, color_stage, transfer,
		VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0 };
	access_check(image, transfer, VK_ACCESS_TRANSFER_WRITE_BIT, 1, 0, VK_WHOLE_SIZE, "test upload");
	vkCmdBeginRenderPass(NULL, &begin, 0);
	test_check("the load sees the upload without a layout change", image->count == 2 &&
		image->list[0].seen_access == VK_ACCESS_COLOR_ATTACHMENT_READ_BIT);
	vkCmdEndRenderPass(NULL);
	test_check("a copy sees the store without a layout change", image->count == 2 &&
		image->list[1].seen_access == VK_ACCESS_TRANSFER_READ_BIT);
	submissions_end(submission_recorded++);
	pass->has_in = pass->has_out = 0;
	vkCmdBeginRenderPass(NULL, &begin, 0);
	vkCmdEndRenderPass(NULL);
	test_check("no implicit order without a layout change", image->count == 2 && !image->list[1].avail);
	submissions_end(submission_recorded++);
	object_drop(PASS, 1);
	object_drop(FRAMEBUFFER, 1);
	object_drop(VIEW, 1);
	object_drop(IMAGE, 1);
	object_drop(MEMORY, 1);
}

/* Count calls that reach the driver for an ordinary mapping. */
static unsigned maps, unmaps;
static VkResult test_map_memory(VkDevice device, VkDeviceMemory m, VkDeviceSize at, VkDeviceSize n,
	VkFlags flags, void **p)
{
	if (!at)
		return -5;
	maps++;
	*p = &maps;
	return VK_SUCCESS;
}

static void test_unmap_memory(VkDevice device, VkDeviceMemory m)
{
	unmaps++;
}

/* Missing and invisible allocations fail. Visible hollow allocations map successfully without calling the driver. */
static void test_mapping_paths(void)
{
	enum { TEST_MAP_FAILED = -5, DEVICE_ONLY_KIND = 0, HOST_VISIBLE_KIND = 1 };   /* (vulkan_watch_card.c's order) */
	struct object *memory = object_make(MEMORY, 1);
	void *p = NULL;
	real_vkMapMemory = test_map_memory;
	real_vkUnmapMemory = test_unmap_memory;
	option_kinds = 1;
	kinds_set();
	memory->size = 64;
	memory->memory_kind = DEVICE_ONLY_KIND;
	test_check("gone and device-only memory cannot be mapped",
		vkMapMemory(NULL, 2, 0, VK_WHOLE_SIZE, 0, &p) == TEST_MAP_FAILED &&
		vkMapMemory(NULL, 1, 0, VK_WHOLE_SIZE, 0, &p) == TEST_MAP_FAILED && !memory->mapped && !maps);
	memory->memory_kind = HOST_VISIBLE_KIND;
	memory->hollow = 1;
	test_check("hollow memory has no usable address", !vkMapMemory(NULL, 1, 16, VK_WHOLE_SIZE, 0, &p) &&
		p == (void *)(uintptr_t)-1 && memory->mapped && memory->mapped_end == 64 && !maps);
	vkUnmapMemory(NULL, 1);
	test_check("the watch alone unmaps hollow memory", !memory->mapped && !unmaps);
	memory->hollow = 0;
	test_check("map refused / still unmapped",
		vkMapMemory(NULL, 1, 0, VK_WHOLE_SIZE, 0, &p) == TEST_MAP_FAILED && !memory->mapped);
	test_check("a visible subrange reaches the driver", !vkMapMemory(NULL, 1, 16, 8, 0, &p) &&
		p == &maps && memory->mapped && memory->mapped_end == 24 && maps == 1);
	vkUnmapMemory(NULL, 1);
	test_check("the driver unmaps ordinary memory", !memory->mapped && unmaps == 1);
	option_kinds = 0;
	kinds_set();
	object_drop(MEMORY, 1);
}

/* Accept a stream containing only the SPIR-V instructions the watch needs for this check. */
static VkResult test_shader_module(VkDevice device, VkShaderModuleCreateInfo const *info,
	void const *allocator, VkShaderModule *module)
{
	*module = 1;
	return VK_SUCCESS;
}

/* Check that the watch's two tables for a shader stop at their limits of 8 buffer blocks and 32 read-only members
   (struct shader_read in vulkan_watch_shaders.c). The shader has one more of each. So the last of block 8's 33 members
   counts as writable, and block 9 is left out.
   The first word of a SPIR-V instruction has its length in words in the high half and its number in the low half. */
static void test_shader_capacity(char const *path)
{
	enum { ENTRY = 15, STRUCTURE = 30, MEMBER_DECORATE = 72, BUFFER_BLOCK = 3, NON_WRITABLE = 24,
		MEMBERS = 33 };
	uint32_t words[256] = { 0 }, n = WORDS_HEAD, i;
	VkShaderModuleCreateInfo info = { .pCode = words };
	VkShaderModule module;
	char text[4096];
	words[ID_BOUND_WORD] = 10;
	words[n++] = 2u << 16 | ENTRY;
	words[n++] = 0;   /* vertex stage */
	for (i = 1; i <= 9; i++)
	{
		words[n++] = 3u << 16 | OP_DECORATE;
		words[n++] = i;
		words[n++] = BUFFER_BLOCK;
	}
	for (i = 0; i < MEMBERS; i++)
	{
		words[n++] = 4u << 16 | MEMBER_DECORATE;
		words[n++] = 8;
		words[n++] = i;
		words[n++] = NON_WRITABLE;
	}
	words[n++] = (uint32_t)(2 + MEMBERS) << 16 | STRUCTURE;
	words[n++] = 8;
	n += MEMBERS;
	words[n++] = 3u << 16 | STRUCTURE;
	words[n++] = 9;
	n++;
	info.codeSize = n * sizeof(words[0]);
	open_device = (VkDevice)1;
	real_vkCreateShaderModule = test_shader_module;
	VkResult const result = vkCreateShaderModule(open_device, &info, NULL, &module);
	open_device = NULL;
	test_read_report(path, text, sizeof(text));
	test_check("shader block and read-only member tables stop at their limits",
		!result && strstr(text, "REPORT 1 x a shader that may write a buffer in this stage"));
	object_drop(MODULE, 1);
}

/* Returns how often the watch has reported a fault with these words in it. */
static int reported(char const *path, char const *words)
{
	char text[8192], *line, *next;
	int times = 0;
	test_read_report(path, text, sizeof(text));
	for (line = strtok_r(text, "\n", &next); line; line = strtok_r(NULL, "\n", &next))
		if (!strncmp(line, "REPORT ", 7) && strstr(line, words))
			times += atoi(line + 7);
	return times;
}

/* A reused handle still names a live allocation, but its serial must expose the lost binding. */
static void test_reused_memory(char const *path)
{
	struct object *buffer = object_make(BUFFER, 1), *memory = object_make(MEMORY, 1);
	buffer->memory = memory->handle;
	buffer->memory_serial = memory->serial;
	object_drop(MEMORY, 1);
	memory = object_make(MEMORY, 1);
	access_check(buffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0, 0, 4, "test read");
	test_check("a reused memory handle is tracked and the lost binding reported",
		memory->used == submission_recorded && reported(path, "a buffer used whose memory is gone") == 1);
	submissions_end(submission_recorded++);
	object_drop(BUFFER, 1);
	object_drop(MEMORY, 1);
}

/* An open pass that draws into a depth image which its shaders read: the pass, its image and the pipeline bound. */
static struct object *read_pass, *read_image, *read_pipeline;
static void test_open_reading_pass(void)
{
	struct object *view = object_make(VIEW, 21);
	read_pass = object_make(PASS, 21);
	read_image = object_make(IMAGE, 21);
	read_pipeline = object_make(PIPELINE, 21);
	framebuffer_now = object_make(FRAMEBUFFER, 21);
	framebuffer_now->view_count = 1;
	framebuffer_now->views[0] = view->handle;
	view->image_handle = read_image->handle;
	view->image_serial = read_image->serial;
	read_image->depth = 1;
	read_pass->color_attachment = -1;
	read_pipeline->writes = VK_IMAGE_ASPECT_DEPTH_BIT;
	pass_now = read_pass;
	bound.pipeline = read_pipeline;
	pass_number++;
	in_pass = 1;
}

static void test_close_reading_pass(void)
{
	in_pass = 0;
	object_drop(PIPELINE, 21);
	object_drop(PASS, 21);
	object_drop(FRAMEBUFFER, 21);
	object_drop(VIEW, 21);
	object_drop(IMAGE, 21);
}

/* Check when a shader can read depth written in the same pass.
   For a draw, the pipeline must request reads in the order the triangles are drawn.
   For a clear, the port requires a barrier that the subpass allows. The barrier must cover
   both early and late depth tests and make their writes visible to the fragment shader. */
static void test_reads_in_pass(char const *path)
{
	static char const unordered[] = "its pipeline does not ask for the order drawn";
	static char const cleared[] = "that a clear in the same pass wrote, with no barrier after the clear";
	VkFlags const tests = STAGE_DEPTH_TESTS, shader = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	VkFlags const depth = VK_IMAGE_ASPECT_DEPTH_BIT, writes = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkMemoryBarrier barrier = { .srcAccessMask = writes, .dstAccessMask = VK_ACCESS_INPUT_ATTACHMENT_READ_BIT };
	test_open_reading_pass();
	check_target_read(read_image, depth);
	test_check("a read of the own target without the order drawn is reported", reported(path, unordered) == 1);
	read_pipeline->order_parts = depth;
	target_drawn(read_image, BOTH_PARTS);
	check_target_read(read_image, depth);
	test_check("and one that asks for it is not", reported(path, unordered) == 1 && !reported(path, cleared));
	target_cleared(read_image, depth);
	check_target_read(read_image, depth);
	test_check("a read after a clear in the pass is reported without a barrier", reported(path, cleared) == 1);
	barrier_in_pass(tests, shader, VK_DEPENDENCY_BY_REGION_BIT, 1, &barrier, 0);
	check_target_read(read_image, depth);
	test_check("a barrier that the subpass does not allow is reported and brings nothing",
		reported(path, "whose subpass has no dependency on itself") == 1 && reported(path, cleared) == 2);
	read_pass->has_self = 1;
	read_pass->self = (VkSubpassDependency){ 0, 0, tests, shader, writes, VK_ACCESS_INPUT_ATTACHMENT_READ_BIT,
		VK_DEPENDENCY_BY_REGION_BIT };
	barrier_in_pass(VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, shader, VK_DEPENDENCY_BY_REGION_BIT, 1, &barrier, 0);
	check_target_read(read_image, depth);
	test_check("a clear writes the depth in both stages of the test", reported(path, cleared) == 3);
	barrier_in_pass(tests, shader, VK_DEPENDENCY_BY_REGION_BIT, 1, &barrier, 0);
	check_target_read(read_image, depth);
	test_check("a barrier for both brings the clear to the shader", reported(path, cleared) == 3 &&
		!reported(path, "not as the subpass's dependency on itself allows"));
	barrier_in_pass(tests, shader, 0, 1, &barrier, 0);
	test_check("a barrier that is not pixel by pixel is another than the subpass's",
		reported(path, "not as the subpass's dependency on itself allows") == 1);
	pass_number++;
	check_target_read(read_image, depth);
	test_check("the next pass begins with nothing cleared in it", reported(path, cleared) == 3);
	test_close_reading_pass();
}

/* Check that the device enables ordered reads for each part of an image the subpass requests
   and that the pipeline requests them only for parts the subpass allows.
   Also check that the image layout permits both drawing and reading and that the subpass
   requires barriers within it to work pixel by pixel. */
static void test_order_agreed(char const *path)
{
	VkAttachmentReference const drawn = { 0, VK_IMAGE_LAYOUT_GENERAL };
	VkAttachmentReference const read = { 0, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
	VkSubpassDescription subpass = { .flags = VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT,
		.inputAttachmentCount = 1, .pInputAttachments = &drawn, .pDepthStencilAttachment = &drawn };
	VkSubpassDependency const itself = { .dependencyFlags = 0 };
	VkRenderPassCreateInfo info = { .subpassCount = 1, .pSubpasses = &subpass };
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT asked = {
		.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT,
		.rasterizationOrderDepthAttachmentAccess = 1 };
	VkDeviceCreateInfo const device = { .pNext = &asked };
	VkPipelineColorBlendStateCreateInfo const blend = {
		.flags = VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT };
	VkGraphicsPipelineCreateInfo const made = { .renderPass = 31, .pColorBlendState = &blend };
	struct object *pass = object_make(PASS, 31), *pipeline = object_make(PIPELINE, 31);
	pass->color_attachment = -1;
	pass->subpass_layouts[0] = VK_IMAGE_LAYOUT_GENERAL;
	order_on = 1;
	order_parts = 0;
	pass_reads_record(pass, &info);
	test_check("a part whose ordered read the device was not opened for is reported",
		reported(path, "that the device was not opened for") == 1);
	/* The device may read the color in order too, so that the pipeline below breaks its subpass's rule alone. */
	order_parts = order_parts_asked(&device) | VK_IMAGE_ASPECT_COLOR_BIT;
	pass_reads_record(pass, &info);
	test_check("a pass that keeps the rules is not", pass->order_parts == VK_IMAGE_ASPECT_DEPTH_BIT && pass->inputs == 1 &&
		reported(path, "that the device was not opened for") == 1 && !reported(path, "in a layout that is not for both"));
	pipeline_reads_record(pipeline, &made);
	test_check("a pipeline reads in order what its subpass was made for alone",
		reported(path, "that its subpass was not made for") == 1);
	subpass.pInputAttachments = &read;
	info.dependencyCount = 1;
	info.pDependencies = &itself;
	pass_reads_record(pass, &info);
	test_check("an image drawn into and read needs a layout for both, and a barrier in the pass goes pixel by pixel",
		reported(path, "in a layout that is not for both") == 1 && reported(path, "not pixel by pixel") == 1);
	order_on = 0;
	order_parts = 0;
	object_drop(PASS, 31);
	object_drop(PIPELINE, 31);
}

/* Ask through the watch so the estimate uses the dimensions saved at creation. */
static VkDeviceSize test_image_bytes(VkImageCreateInfo const *info)
{
	VkImage image;
	VkMemoryRequirements m = { 0 };
	if (vkCreateImage(NULL, info, NULL, &image) != VK_SUCCESS)
		return 0;
	vkGetImageMemoryRequirements(NULL, image, &m);
	vkDestroyImage(NULL, image, NULL);
	return m.size;
}

static void test_image_sizes(char const *path)
{
	VkImageCreateInfo info = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_3D,
		.format = VK_FORMAT_R32G32B32A32_SFLOAT, .extent = { 2, 2, 8 }, .mipLevels = 4, .arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT, .usage = VK_IMAGE_USAGE_SAMPLED_BIT
	};
	driver_ask_less();
	test_check("WATCH_NODRAW counts all eight slices and reserves as much again for smaller levels",
		test_image_bytes(&info) == 2 * 2 * 8 * 16 * 2);
	test_check("a 2 by 2 by 8 volume has room for four levels", !reported(path, "more levels than its size has"));

	info.imageType = VK_IMAGE_TYPE_2D;
	info.extent.depth = info.mipLevels = 1;
	info.arrayLayers = 8;
	test_check("WATCH_NODRAW counts all eight array layers", test_image_bytes(&info) == 2 * 2 * 8 * 16);
}

/* A single real queue stands in for every simulated family. */
static void one_family(VkPhysicalDevice card, uint32_t *count, VkQueueFamilyProperties *out)
{
	*count = 1;
	*out = (VkQueueFamilyProperties){ .queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT };
}

/* A probe can create a device without ever requesting a queue. */
static VkResult make_device(VkPhysicalDevice card, const VkDeviceCreateInfo *info, const void *allocator, VkDevice *out)
{
	*out = (VkDevice)card;
	return VK_SUCCESS;
}

/* The family supplied to the underlying driver is always zero. */
static void get_queue(VkDevice device, uint32_t family, uint32_t index, VkQueue *out)
{
	*out = (VkQueue)device;
}

/* Try both family orders with and without a probe after the queue opens.
   Further probes can only repeat one of those two states. */
static void test_family_orders(void)
{
	VkQueueFamilyProperties out[2];
	VkDeviceQueueCreateInfo queue = {0};
	VkDeviceCreateInfo info = { .pQueueCreateInfos = &queue, .queueCreateInfoCount = 1 };
	VkDevice d;
	VkQueue q;
	real_vkGetPhysicalDeviceQueueFamilyProperties = one_family;
	real_vkCreateDevice = make_device;
	real_vkGetDeviceQueue = get_queue;
	families_played = "draws,both";
	for (uint32_t room = 0; room <= 2; room++)
	{
		uint32_t n = room;
		vkGetPhysicalDeviceQueueFamilyProperties(NULL, &n, out);
		test_check("the watch returns the number of families written", n == room);
	}
	for (int first = 0; first < 2; first++)
	{
		queue.queueFamilyIndex = first;
		vkCreateDevice((VkPhysicalDevice)1, &info, NULL, &d);
		vkGetDeviceQueue(d, first, 0, &q);
		test_check("get queue / family matches", family_open == first);
		for (int probe = 0; probe < 2; probe++)
		{
			queue.queueFamilyIndex = probe;
			vkCreateDevice((VkPhysicalDevice)2, &info, NULL, &d);
			test_check(first ? "open both / probe draws or both" : "open draws / probe draws or both",
				family_open == first);
		}
		open_device = NULL;
	}
	families_played = NULL;
}

/* Newly allocated visible bytes get the pattern even with the driver disabled. */
static void test_fill(void)
{
	VkMemoryAllocateInfo info = { .allocationSize = 256, .memoryTypeIndex = 1 };
	VkDeviceMemory m;
	void *bytes;
	option_kinds = option_fill = option_no_draw = 1;
	kinds_set();
	if (vkAllocateMemory(NULL, &info, NULL, &m))
	{
		test_check("allocate test bytes", 0);
		return;
	}
	int mapped = !vkMapMemory(NULL, m, 0, VK_WHOLE_SIZE, 0, &bytes);
	test_check("allocate / map sees the fill", mapped && *(uint32_t *)bytes == 0x5a5a5a5a);
	if (mapped)
		vkUnmapMemory(NULL, m);
	vkFreeMemory(NULL, m, NULL);
}

int main(void)
{
	char path[] = "build/watch-limits-XXXXXX";
	int fd = mkstemp(path);
	if (fd < 0)
		return 1;
	close(fd);
	setenv("WATCH_LOG", path, 1);
	test_card_limits();
	test_recorded_requirements();
	test_watch_fences();
	test_fence_completion();
	test_buffer_accesses();
	test_barrier_sources();
	test_watch_copies();
	test_pass_dependencies();
	test_watch_reports(path);
	test_failure_slots();
	test_object_links();
	test_bindings();
	test_mapping_paths();
	test_shader_capacity(path);
	test_unwritten_image();
	test_pool_bounds();
	test_submission_limit();
	test_limit_reports(path);
	test_reused_memory(path);
	test_reads_in_pass(path);
	test_order_agreed(path);
	test_mapped_ranges();   /* leaves the WATCH_NODRAW substitutes installed */
	test_image_sizes(path);
	test_fill();
	test_family_orders();
	unsetenv("WATCH_LOG");
	remove(path);
	return test_done();
}
