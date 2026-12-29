/* The phone report compares a driver with these Vulkan limits, and asks it for
   images with the uses at the end of this file (app/driver.c). The renderer
   asks for its own (port/graphics/vulkan/device.h).
   PORT_DRAW_LIMITS calls check(field, comparison, value) for each limit. The
   field is one of VkPhysicalDeviceLimits.
   They require room for 64 components between shader stages and two input
   attachments. The renderer adds the colour and depth input bindings only
   when it uses the corresponding ordered reads.
   The 1152 allocations cover 1024 textures, 64 blocks, 24 target images
   with 24 staging buffers, and 16 buffers for rings, queries, copies and compute. */
#define PORT_DRAW_LIMITS(check) \
	check(maxImageDimension2D, >=, 2048) \
	check(maxMemoryAllocationCount, >=, 1152) \
	check(maxFramebufferLayers, >=, 1) \
	check(maxColorAttachments, >=, 1) \
	check(maxFramebufferWidth, >=, 2048) \
	check(maxFramebufferHeight, >=, 2048) \
	check(maxViewportDimensions[0], >=, 4096) \
	check(maxViewportDimensions[1], >=, 4096) \
	check(viewportBoundsRange[0], <=, -2048) \
	check(viewportBoundsRange[1], >=, 2048) \
	check(maxVertexInputAttributes, >=, 2) \
	check(maxVertexInputBindings, >=, 1) \
	check(maxVertexInputBindingStride, >=, 32) \
	check(maxVertexInputAttributeOffset, >=, 16) \
	check(maxVertexOutputComponents, >=, 64) \
	check(maxFragmentInputComponents, >=, 64) \
	check(maxFragmentOutputAttachments, >=, 1) \
	check(maxFragmentCombinedOutputResources, >=, 2) \
	check(maxBoundDescriptorSets, >=, 1) \
	check(maxPerStageResources, >=, 9) \
	check(maxPerStageDescriptorSamplers, >=, 4) \
	check(maxPerStageDescriptorSampledImages, >=, 4) \
	check(maxPerStageDescriptorInputAttachments, >=, 2) \
	check(maxPerStageDescriptorStorageBuffers, >=, 1) \
	check(maxPerStageDescriptorUniformBuffers, >=, 1) \
	check(maxDescriptorSetSamplers, >=, 4) \
	check(maxDescriptorSetSampledImages, >=, 4) \
	check(maxDescriptorSetInputAttachments, >=, 2) \
	check(maxDescriptorSetStorageBuffers, >=, 1) \
	check(maxDescriptorSetUniformBuffers, >=, 1) \
	check(maxUniformBufferRange, >=, 1024) \
	check(maxStorageBufferRange, >=, 8388608) \
	check(minUniformBufferOffsetAlignment, <=, 1024) \
	check(minStorageBufferOffsetAlignment, <=, 8388608) \
	check(maxSamplerAllocationCount, >=, 64)

#define PORT_TEXTURE_USAGE (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)
#define PORT_COLOUR_USAGE (PORT_TEXTURE_USAGE | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
#define PORT_DEPTH_USAGE (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | \
	VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)
