/* Show a picture in the Android window on the renderer's Vulkan device
   without copying it back to the processor. The first part defines the
   shared request, port_window_device. Start at port_vk_show_direct in
   the renderer's half, included by window_frames.h.

   The window owns the swapchain and appends the blits. Only the renderer
   submits the commands. The two sides use different Vulkan headers,
   so pass non-dispatchable handles as 64-bit words. */
#include <pthread.h>
#include <stdint.h>

enum port_window_operation
{
	PORT_WINDOW_QUEUE, PORT_WINDOW_DRAW, PORT_WINDOW_RELEASE, PORT_WINDOW_ABANDON,
	PORT_WINDOW_RETRY /* Has Android replaced the window that refused this device? */
};

enum { PORT_WINDOW_SLOTS = 2 }; /* pictures that can be at work, as many as the renderer's submissions */

struct port_window_device
{
	enum port_window_operation operation;
	struct VkInstance_T *instance;
	struct VkPhysicalDevice_T *gpu;
	unsigned family;
	int computes;
	struct VkDevice_T *device;
	struct VkQueue_T *queue;
	pthread_mutex_t *lock;
	struct VkCommandBuffer_T *commands;
	unsigned slot;
	uint64_t image;
	/* The renderer clears a slot's fence before reset and restores it
	   after a successful submission using that fence, even without a picture. */
	const uint64_t *fences;
	const int *hung; /* nonzero once the device has stopped answering */
	int (*submit)(uint64_t acquired, uint64_t ready);
	int lost, skipped, unsupported;
};

/* Send one request to the Android window. Only PORT_WINDOW_DRAW needs
   the picture's width and height.

   PORT_WINDOW_QUEUE returns 1 if a graphics queue can present or the
   check must wait, and 0 if none can. It may change family and computes,
   which says whether that queue also runs compute shaders.
   PORT_WINDOW_DRAW returns 1 for a presented picture or 0 otherwise.
   On a 0, lost signals device loss, skipped means the window could not
   take a picture now, and unsupported rules out this queue or format.
   PORT_WINDOW_RETRY returns 0 if the current window has refused the
   renderer's device and 1 otherwise.
   PORT_WINDOW_RELEASE closes the surface borrowing the renderer's device
   before teardown and returns 0.
   PORT_WINDOW_ABANDON forgets that surface without calling a hung Vulkan
   driver and returns 0. */
int port_window_on_device(struct port_window_device *job, unsigned width, unsigned height);

#ifndef PORT_VK_WINDOW_RENDERER
/* A frame without processor pixels carries a device request through the
   same synchronous call as an upload. Only the window adapters need this. */
struct port_device_frame
{
	struct port_frame frame;
	struct port_window_device *job;
};
#else

_Static_assert(PORT_VULKAN_SUBMITS == PORT_WINDOW_SLOTS, "the window waits for every submission");

/* Keep the resources for one command slot until port_vk_begin reclaims it.
   The buffer holds the 256 brightness words followed by the three corners
   of a triangle that fills corrected. The descriptor set gives the shader
   the source image and the curve. The window scales the resulting opaque
   BGRA image from its original size with the same blits as an upload. */
struct port_vk_picture
{
	struct port_vulkan_image corrected;
	VkDescriptorSet set;
	VkBuffer buffer;
	VkDeviceMemory memory;
	unsigned char *mapped;
};

static struct
{
	int unavailable; /* setup failed on this device */
	int refused;     /* the current window cannot use this device */
	VkPipeline pipeline;
	VkPipelineLayout layout;
	VkDescriptorSetLayout bindings;
	VkDescriptorPool pool;
	struct port_vk_picture pictures[PORT_VULKAN_SUBMITS];
} port_vk_window;

static void port_vk_corrected_image_free(struct port_vk_picture *picture)
{
	struct port_vulkan_image *image = &picture->corrected;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyFramebuffer, image->framebuffer);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImageView, image->view);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyImage, image->image);
	PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, image->image_memory);
	*image = (struct port_vulkan_image){0};
}

static void port_vk_free_window_resources(void)
{
	port_vk_window.unavailable = port_vk_window.refused = 0;
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipeline, port_vk_window.pipeline);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyPipelineLayout, port_vk_window.layout);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorPool, port_vk_window.pool);
	PORT_VK_DESTROY_AND_CLEAR(vkDestroyDescriptorSetLayout, port_vk_window.bindings);
	for (int i = 0; i < PORT_VULKAN_SUBMITS; i++)
	{
		struct port_vk_picture *picture = &port_vk_window.pictures[i];
		port_vk_corrected_image_free(picture);
		PORT_VK_DESTROY_AND_CLEAR(vkDestroyBuffer, picture->buffer);
		PORT_VK_DESTROY_AND_CLEAR(vkFreeMemory, picture->memory);
		picture->mapped = NULL;
		picture->set = VK_NULL_HANDLE;
	}
}

static int port_vk_window_pipeline(void)
{
	VkDescriptorSetLayoutBinding bindings[] = {
		{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL},
		{1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL}};
	VkDescriptorSetLayoutCreateInfo set = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = 2, .pBindings = bindings};
	VkPipelineLayoutCreateInfo layout = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = 1, .pSetLayouts = &port_vk_window.bindings};
	VkDescriptorPoolSize sizes[] = {{bindings[0].descriptorType, PORT_VULKAN_SUBMITS},
		{bindings[1].descriptorType, PORT_VULKAN_SUBMITS}};
	VkDescriptorPoolCreateInfo pool = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = PORT_VULKAN_SUBMITS, .poolSizeCount = 2, .pPoolSizes = sizes};
	VkDescriptorSetLayout made_set;
	VkPipelineLayout made_layout;
	VkDescriptorPool made_pool;
	if (!port_vk_sampler() || vkCreateDescriptorSetLayout(port_vk_device, &set, NULL, &made_set) != VK_SUCCESS)
		return 0;
	port_vk_window.bindings = made_set;
	if (vkCreatePipelineLayout(port_vk_device, &layout, NULL, &made_layout) != VK_SUCCESS)
		return 0;
	port_vk_window.layout = made_layout;
	if (vkCreateDescriptorPool(port_vk_device, &pool, NULL, &made_pool) != VK_SUCCESS)
		return 0;
	port_vk_window.pool = made_pool;

	size_t count = 0;
	VkShaderModule vertex, fragment;
	uint32_t *words = port_shader_window_vertex(&count);
	if (!port_vk_shader(words, count, &vertex))
		return 0;
	words = port_shader_window_fragment(&count);
	if (port_vk_shader(words, count, &fragment))
	{
		enum { VECTORS_PER_VERTEX = 1, WRITE_RGBA = 15 };
		port_vk_make_pipeline(vertex, fragment, made_layout, VECTORS_PER_VERTEX, WRITE_RGBA,
			&port_vk_window.pipeline);
		vkDestroyShaderModule(port_vk_device, fragment, NULL);
	}
	vkDestroyShaderModule(port_vk_device, vertex, NULL);
	return port_vk_window.pipeline != VK_NULL_HANDLE;
}

enum { PORT_VK_CURVE_BYTES = 256 * sizeof(uint32_t) };

static int port_vk_picture_make(struct port_vk_picture *picture)
{
	static float const corners[][4] = {{-1, -1, 0, 1}, {3, -1, 0, 1}, {-1, 3, 0, 1}};
	VkDescriptorSetAllocateInfo set = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = port_vk_window.pool, .descriptorSetCount = 1, .pSetLayouts = &port_vk_window.bindings};
	VkBuffer buffer;
	if (!port_vk_host_buffer(PORT_VK_CURVE_BYTES + sizeof(corners),
			VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, PORT_VK_FOR_CARD,
			&buffer, &picture->memory, &picture->mapped))
		return 0;
	picture->buffer = buffer;
	memcpy(picture->mapped + PORT_VK_CURVE_BYTES, corners, sizeof(corners));
	return vkAllocateDescriptorSets(port_vk_device, &set, &picture->set) == VK_SUCCESS;
}

/* Reuse the corrected image if its size matches or replace it.
   Return 1 when it is ready for drawing or 0 on failure.
   A failed creation can overwrite its output, so keep each handle only
   after the driver accepts it. */
static int port_vk_picture_size(struct port_vk_picture *picture, unsigned width, unsigned height)
{
	struct port_vulkan_image *image = &picture->corrected;
	if (image->width == width && image->height == height)
		return 1;
	port_vk_corrected_image_free(picture);
	VkFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if (port_vk_blend_reads)
		usage |= VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT;
	VkImageCreateInfo info = port_vk_describe_image(VK_FORMAT_B8G8R8A8_UNORM, width, height, usage);
	VkImage handle;
	if (!port_vk_image_make(&info, &handle))
		return 0;
	image->image = handle;
	VkMemoryRequirements need;
	vkGetImageMemoryRequirements(port_vk_device, handle, &need);
	if (!port_vk_allocate_and_bind_image(handle, &need, &image->image_memory))
		return 0;
	VkImageViewCreateInfo color = port_vk_describe_view(handle, info.format, VK_IMAGE_ASPECT_COLOR_BIT);
	VkImageView view;
	if (vkCreateImageView(port_vk_device, &color, NULL, &view) != VK_SUCCESS)
		return 0;
	image->view = view;
	VkFramebufferCreateInfo frame = {.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
		.renderPass = port_vk_passes[PORT_VK_KEPT][PORT_VK_ABSENT],
		.attachmentCount = 1, .pAttachments = &view, .width = width, .height = height, .layers = 1};
	VkFramebuffer framebuffer;
	if (vkCreateFramebuffer(port_vk_device, &frame, NULL, &framebuffer) != VK_SUCCESS)
		return 0;
	image->framebuffer = framebuffer;
	image->width = width;
	image->height = height;
	return 1;
}

static void port_vk_window_triangle(struct port_vk_picture *picture, struct port_vulkan_image *source,
	D3DGAMMARAMP const *curve)
{
	struct port_vulkan_image *image = &picture->corrected;
	uint32_t *table = (uint32_t *)picture->mapped;
	for (unsigned i = 0; i < 256; i++)
		table[i] = curve ? curve->red[i] | curve->green[i] << 8 | curve->blue[i] << 16 : i * 0x010101u;

	VkDescriptorImageInfo input = {port_vk_the_sampler, source->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
	VkDescriptorBufferInfo ramp = {picture->buffer, 0, PORT_VK_CURVE_BYTES};
	VkWriteDescriptorSet writes[2];
	port_vk_set_writes(&writes[0], picture->set, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &input, NULL);
	port_vk_set_writes(&writes[1], picture->set, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, NULL, &ramp);
	vkUpdateDescriptorSets(port_vk_device, 2, writes, 0, NULL);

	VkViewport viewport = {0, 0, image->width, image->height, 0, 1};
	VkRect2D area = {{0, 0}, {image->width, image->height}};
	VkDeviceSize offset = PORT_VK_CURVE_BYTES;
	port_vk_layout(source, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	port_vk_layout(image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
	image->clear_waits = 1;
	image->clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	image->cleared.rect = area;
	image->cleared.layerCount = 1;
	port_vk_pass_alone(image);
	vkCmdBindPipeline(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_window.pipeline);
	vkCmdSetViewport(port_vk_commands, 0, 1, &viewport);
	vkCmdSetScissor(port_vk_commands, 0, 1, &area);
	vkCmdBindVertexBuffers(port_vk_commands, 0, 1, &picture->buffer, &offset);
	vkCmdBindDescriptorSets(port_vk_commands, VK_PIPELINE_BIND_POINT_GRAPHICS, port_vk_window.layout,
		0, 1, &picture->set, 0, NULL);
	vkCmdDraw(port_vk_commands, 3, 1, 0, 0);
	port_vk_state_forget();
	port_vk_layout(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
}

/* Apply the brightness curve and ask the window to show the corrected image.
   A NULL curve leaves the colors unchanged.
   Return 1 for a presentation, 2 if the window skips the picture but the
   renderer submits the work, or 0 on failure. The original image stays
   intact for readback if setup or presentation fails. */
static int port_vk_show_direct(struct port_vulkan_image *source, D3DGAMMARAMP const *curve)
{
	if (!port_vk_begin())
		return 0;
	struct port_vk_picture *picture = &port_vk_window.pictures[port_vk_current];
	struct port_vulkan_image *image = &picture->corrected;
	/* Keep partly built resources for teardown, never for a second try. */
	port_vk_window.unavailable = 1;
	if ((!port_vk_window.pipeline && !port_vk_window_pipeline()) ||
		(!picture->mapped && !port_vk_picture_make(picture)) ||
		!port_vk_picture_size(picture, source->width, source->height))
		return 0;
	/* Making room can flush commands recorded earlier. */
	if (port_vulkan_state <= 0 || !port_vk_begin())
		return 0;
	port_vk_window.unavailable = 0;
	port_vk_window_triangle(picture, source, curve);
	struct port_window_device job = {.operation = PORT_WINDOW_DRAW, .instance = port_vk_instance,
		.gpu = port_vk_physical, .family = port_vk_queue_family, .device = port_vk_device,
		.queue = port_vk_queue, .lock = &port_vulkan_lock, .commands = port_vk_commands,
		.slot = port_vk_current, .image = image->image, .fences = port_vk_window_fences, .hung = &port_vk_hung,
		.submit = port_vk_window_submit};
	int shown = port_window_on_device(&job, image->width, image->height);
	if (job.unsupported)
	{
		port_vk_window.refused = 1;
		port_graphics_note("window: this surface cannot use the renderer's queue or formats, "
			"using uploads until the window changes");
	}
	if (job.lost)
		return port_vk_broke(VK_ERROR_DEVICE_LOST, "showing the picture");
	/* A detached or busy window needs neither a readback nor a second
	   acquire. Submit the game's work just as for a frame left out. */
	if (job.skipped)
		return port_vk_give(1) ? 2 : 0;
	return shown;
}
#endif
