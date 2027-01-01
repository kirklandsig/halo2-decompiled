/* port/graphics/vulkan_api.h: the part of the Vulkan interface that the port uses, declared here so that
   the backend needs no Vulkan package to build. It looks for the loader when the program runs. The names, the
   order of the members and the values are those of the public specification, version 1.0 where nothing else
   is said; what begins with port_ or PORT_ is named here. The drawing backend (graphics_vulkan.c) uses most
   of it. The tests' stand-ins for a loader, the lists of a PC's cards and room_test.cpp also use it.
   No file under src/ includes it.

   First the handles and number types, then the constants, a kind at a time, then the structures, then
   the calls. Begin at the calls (PORT_VULKAN_CALLS, near the end): each names the structures it takes. */
#ifndef PORT_GRAPHICS_VULKAN_API_H
#define PORT_GRAPHICS_VULKAN_API_H

#include <stddef.h>
#include <stdint.h>

/* the calls' convention: standard-call on 32-bit Windows, the C one elsewhere */
#if defined(_WIN32)
#define PORT_VKAPI __stdcall
#else
#define PORT_VKAPI
#endif

/* ---- handles and numbers ---- */

/* what the loader itself looks into is a pointer; every other handle is a
   64-bit number, on a 32-bit host too */
typedef struct VkInstance_T *VkInstance;
typedef struct VkPhysicalDevice_T *VkPhysicalDevice;
typedef struct VkDevice_T *VkDevice;
typedef struct VkQueue_T *VkQueue;
typedef struct VkCommandBuffer_T *VkCommandBuffer;

typedef uint64_t VkCommandPool;
typedef uint64_t VkImage;
typedef uint64_t VkImageView;
typedef uint64_t VkBuffer;
typedef uint64_t VkDeviceMemory;
typedef uint64_t VkRenderPass;
typedef uint64_t VkFramebuffer;
typedef uint64_t VkFence;
typedef uint64_t VkShaderModule;
typedef uint64_t VkPipelineLayout;
typedef uint64_t VkPipeline;
typedef uint64_t VkPipelineCache;
typedef uint64_t VkDescriptorSetLayout;
typedef uint64_t VkDescriptorPool;
typedef uint64_t VkDescriptorSet;
typedef uint64_t VkSampler;
typedef uint64_t VkQueryPool;

typedef uint64_t VkDeviceSize;
typedef uint32_t VkFlags;
typedef int32_t VkResult;      /* 0 is success, an error is below 0; above 0 is an answer that is no error */
typedef uint32_t VkBool32;

#define VK_SUCCESS 0
#define VK_TIMEOUT 2
#define VK_INCOMPLETE 5
#define VK_ERROR_OUT_OF_HOST_MEMORY (-1)
#define VK_ERROR_OUT_OF_DEVICE_MEMORY (-2)
#define VK_ERROR_DEVICE_LOST (-4)
#define VK_NULL_HANDLE 0
#define VK_WHOLE_SIZE (~0ull)
/* a version: major << 22 | minor << 12 | patch */
#define VK_API_VERSION_1_0 ((uint32_t)1 << 22)
#define VK_API_VERSION_1_1 ((uint32_t)1 << 22 | (uint32_t)1 << 12)

/* ---- constants: what kind of structure one is ---- */

#define VK_STRUCTURE_TYPE_APPLICATION_INFO 0
#define VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO 1
#define VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO 2
#define VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO 3
#define VK_STRUCTURE_TYPE_SUBMIT_INFO 4
#define VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO 5
#define VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE 6
#define VK_STRUCTURE_TYPE_FENCE_CREATE_INFO 8
#define VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO 11
#define VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO 12
#define VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO 14
#define VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO 15
#define VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO 16
#define VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO 17
#define VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO 18
#define VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO 19
#define VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO 20
#define VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO 22
#define VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO 23
#define VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO 24
#define VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO 25
#define VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO 26
#define VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO 27
#define VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO 28
#define VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO 29
#define VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO 30
#define VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO 31
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO 32
#define VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO 33
#define VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO 34
#define VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET 35
#define VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO 37
#define VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO 38
#define VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO 39
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO 40
#define VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO 42
#define VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO 43
#define VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER 45
#define VK_STRUCTURE_TYPE_MEMORY_BARRIER 46
/* Vulkan 1.1's, and an extension's */
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 1000059000
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 1000059001
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES 1000094000
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT 1000342000

/* ---- constants: cards, their queues and memory ---- */

/* physical device types */
#define VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU 1
#define VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU 2
#define VK_PHYSICAL_DEVICE_TYPE_CPU 4

/* queue capabilities */
#define VK_QUEUE_GRAPHICS_BIT 0x1
#define VK_QUEUE_COMPUTE_BIT 0x2
#define VK_QUEUE_FAMILY_IGNORED (~0u)

/* memory properties */
#define VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT 0x1
#define VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT 0x2
#define VK_MEMORY_PROPERTY_HOST_COHERENT_BIT 0x4
#define VK_MEMORY_PROPERTY_HOST_CACHED_BIT 0x8
#define VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT 0x10
#define VK_MEMORY_PROPERTY_PROTECTED_BIT 0x20   /* Vulkan 1.1's */

/* what a subgroup's lanes may do together in Vulkan 1.1: the basic operations, and the ballot ones
   (a value handed on from the first active lane is one of them). A subgroup is a group of runs of a shader
   that the card works on together. Each run is a lane */
#define VK_SUBGROUP_FEATURE_BASIC_BIT 0x1
#define VK_SUBGROUP_FEATURE_BALLOT_BIT 0x8

/* the places of the optional features in port_vk_physical_device_features */
#define PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS 0
#define PORT_VK_FEATURE_DEPTH_CLAMP 11
#define PORT_VK_FEATURE_SAMPLER_ANISOTROPY 19
#define PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE 23
#define PORT_VK_FEATURE_SHADER_FLOAT64 39
#define PORT_VK_FEATURE_SHADER_INT64 40
#define PORT_VK_FEATURE_WORDS 55                /* how many there are */

/* ---- constants: formats, images and buffers ---- */

#define VK_FORMAT_R8_UNORM 9             /* a depth buffer's stencil bytes, drawn into as colors */
#define VK_FORMAT_R8G8B8A8_UNORM 37      /* a texture's image of bytes, red first */
#define VK_FORMAT_B8G8R8A8_UNORM 44      /* a target's pixels, as the game's memory has them */
#define VK_FORMAT_R32_SFLOAT 100         /* a shadow map's raw depths */
#define VK_FORMAT_R32G32B32A32_SINT 108
#define VK_FORMAT_R32G32B32A32_SFLOAT 109
/* depth and stencil: 24-bit fixed-point depth and 8-bit stencil, or a
   32-bit floating-point depth and 8-bit stencil */
#define VK_FORMAT_D24_UNORM_S8_UINT 129
#define VK_FORMAT_D32_SFLOAT_S8_UINT 130

/* what a format can do (VkFormatProperties) */
#define VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT 0x1
#define VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT 0x80
#define VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT 0x100
#define VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT 0x200
#define VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT 0x1000

/* images and their views */
#define VK_IMAGE_TYPE_2D 1
#define VK_IMAGE_TYPE_3D 2
#define VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT 0x10
#define VK_SAMPLE_COUNT_1_BIT 0x1
#define VK_IMAGE_TILING_OPTIMAL 0
#define VK_IMAGE_USAGE_TRANSFER_SRC_BIT 0x1
#define VK_IMAGE_USAGE_TRANSFER_DST_BIT 0x2
#define VK_IMAGE_USAGE_SAMPLED_BIT 0x4
#define VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT 0x10
#define VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT 0x20
#define VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT 0x80
#define VK_IMAGE_LAYOUT_UNDEFINED 0
#define VK_IMAGE_LAYOUT_GENERAL 1
#define VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL 2
#define VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL 3
#define VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL 5
#define VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL 6
#define VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL 7
#define VK_IMAGE_VIEW_TYPE_2D 1
#define VK_IMAGE_VIEW_TYPE_3D 2
#define VK_IMAGE_VIEW_TYPE_CUBE 3
#define VK_IMAGE_VIEW_TYPE_2D_ARRAY 5
#define VK_IMAGE_ASPECT_COLOR_BIT 0x1
#define VK_IMAGE_ASPECT_DEPTH_BIT 0x2
#define VK_IMAGE_ASPECT_STENCIL_BIT 0x4
#define VK_COMPONENT_SWIZZLE_ONE 2
#define VK_COMPONENT_SWIZZLE_R 3

/* buffers */
#define VK_BUFFER_USAGE_TRANSFER_SRC_BIT 0x1
#define VK_BUFFER_USAGE_TRANSFER_DST_BIT 0x2
#define VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT 0x10
#define VK_BUFFER_USAGE_STORAGE_BUFFER_BIT 0x20
#define VK_BUFFER_USAGE_INDEX_BUFFER_BIT 0x40
#define VK_BUFFER_USAGE_VERTEX_BUFFER_BIT 0x80

/* images and buffers alike: used by one queue family at a time */
#define VK_SHARING_MODE_EXCLUSIVE 0

/* ---- constants: commands and their order ---- */

#define VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT 0x2
#define VK_COMMAND_BUFFER_LEVEL_PRIMARY 0
#define VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT 0x1

/* the stages a barrier or a pass's order names, and the accesses in them */
#define VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT 0x1
#define VK_PIPELINE_STAGE_VERTEX_INPUT_BIT 0x4
#define VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT 0x80
#define VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT 0x100
#define VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT 0x200
#define VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT 0x400
#define VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT 0x800
#define VK_PIPELINE_STAGE_TRANSFER_BIT 0x1000
#define VK_PIPELINE_STAGE_HOST_BIT 0x4000
#define VK_ACCESS_INDEX_READ_BIT 0x2
#define VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT 0x4
#define VK_ACCESS_UNIFORM_READ_BIT 0x8
#define VK_ACCESS_INPUT_ATTACHMENT_READ_BIT 0x10
#define VK_ACCESS_SHADER_READ_BIT 0x20
#define VK_ACCESS_SHADER_WRITE_BIT 0x40
#define VK_ACCESS_COLOR_ATTACHMENT_READ_BIT 0x80
#define VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT 0x100
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT 0x200
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT 0x400
#define VK_ACCESS_TRANSFER_READ_BIT 0x800
#define VK_ACCESS_TRANSFER_WRITE_BIT 0x1000
#define VK_ACCESS_HOST_READ_BIT 0x2000
#define VK_ACCESS_HOST_WRITE_BIT 0x4000

/* ---- constants: render passes ---- */

#define VK_ATTACHMENT_LOAD_OP_LOAD 0
#define VK_ATTACHMENT_LOAD_OP_CLEAR 1
#define VK_ATTACHMENT_LOAD_OP_DONT_CARE 2
#define VK_ATTACHMENT_STORE_OP_STORE 0
#define VK_ATTACHMENT_STORE_OP_DONT_CARE 1
#define VK_SUBPASS_EXTERNAL (~0u)          /* in VkSubpassDependency: the commands outside the pass */
#define VK_SUBPASS_CONTENTS_INLINE 0
#define VK_DEPENDENCY_BY_REGION_BIT 0x1    /* each pixel waits for the same pixel alone */

/* The fragment shader reads the pass's own color, or its depth, as an input
   attachment and finds what the draws before it left there, and the earlier
   triangles of its own draw: the public extension
   VK_EXT_rasterization_order_attachment_access, on some drivers under its
   older name, VK_ARM_ in the place of VK_EXT_. The backend asks for it where
   the card supports the reads wanted and the drawing settings allow them
   (vulkan/device.h's port_vk_ordered_ask). The pass and the pipelines that
   use the ordered reads say so. */
#define VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT 0x10
#define VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT 0x20
#define VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT 0x1
#define VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT 0x1

/* ---- constants: pipelines and queries ---- */

#define VK_PIPELINE_BIND_POINT_GRAPHICS 0
#define VK_PIPELINE_BIND_POINT_COMPUTE 1
#define VK_SHADER_STAGE_VERTEX_BIT 0x1
#define VK_SHADER_STAGE_FRAGMENT_BIT 0x10
#define VK_SHADER_STAGE_COMPUTE_BIT 0x20
#define VK_VERTEX_INPUT_RATE_VERTEX 0
#define VK_INDEX_TYPE_UINT32 1
#define VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST 3
#define VK_POLYGON_MODE_FILL 0
#define VK_CULL_MODE_NONE 0
#define VK_FRONT_FACE_COUNTER_CLOCKWISE 0
#define VK_LOGIC_OP_COPY 3

/* the state set while commands are recorded, not in the pipeline */
#define VK_DYNAMIC_STATE_VIEWPORT 0
#define VK_DYNAMIC_STATE_SCISSOR 1
#define VK_DYNAMIC_STATE_BLEND_CONSTANTS 4
#define VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK 6
#define VK_DYNAMIC_STATE_STENCIL_WRITE_MASK 7
#define VK_DYNAMIC_STATE_STENCIL_REFERENCE 8

/* the depth and stencil tests: the comparisons are 0 to 7 in the order of the
   game's own (never, less, equal, less or equal, greater, not equal, greater
   or equal, always) */
#define VK_COMPARE_OP_ALWAYS 7
#define VK_STENCIL_OP_KEEP 0
#define VK_STENCIL_OP_ZERO 1
#define VK_STENCIL_OP_REPLACE 2
#define VK_STENCIL_OP_INCREMENT_AND_CLAMP 3
#define VK_STENCIL_OP_DECREMENT_AND_CLAMP 4
#define VK_STENCIL_OP_INVERT 5
#define VK_STENCIL_OP_INCREMENT_AND_WRAP 6
#define VK_STENCIL_OP_DECREMENT_AND_WRAP 7
#define VK_STENCIL_FACE_FRONT_AND_BACK 3

/* the blend */
#define VK_BLEND_FACTOR_ZERO 0
#define VK_BLEND_FACTOR_ONE 1
#define VK_BLEND_FACTOR_SRC_COLOR 2
#define VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR 3
#define VK_BLEND_FACTOR_DST_COLOR 4
#define VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR 5
#define VK_BLEND_FACTOR_SRC_ALPHA 6
#define VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA 7
#define VK_BLEND_FACTOR_DST_ALPHA 8
#define VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA 9
#define VK_BLEND_FACTOR_CONSTANT_COLOR 10
#define VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR 11
#define VK_BLEND_FACTOR_CONSTANT_ALPHA 12
#define VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA 13
#define VK_BLEND_FACTOR_SRC_ALPHA_SATURATE 14
#define VK_BLEND_OP_ADD 0
#define VK_BLEND_OP_SUBTRACT 1
#define VK_BLEND_OP_REVERSE_SUBTRACT 2
#define VK_BLEND_OP_MIN 3
#define VK_BLEND_OP_MAX 4

/* what a shader is handed: descriptors, and samplers */
#define VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER 1
#define VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER 6
#define VK_DESCRIPTOR_TYPE_STORAGE_BUFFER 7
#define VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT 10
#define VK_FILTER_NEAREST 0
#define VK_FILTER_LINEAR 1
#define VK_SAMPLER_MIPMAP_MODE_NEAREST 0
#define VK_SAMPLER_MIPMAP_MODE_LINEAR 1
#define VK_SAMPLER_ADDRESS_MODE_REPEAT 0
#define VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT 1
#define VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE 2
#define VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER 3
#define VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK 0
#define VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK 2
#define VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE 4

/* the visibility tests' pixel count (vulkan/queries.h). An occlusion query
   counts the samples of the draws between its begin and its end that pass the
   depth and stencil tests; those a shader discards do not count. The number is
   exact with the precise bit alone, which a card need not have
   (PORT_VK_FEATURE_OCCLUSION_QUERY_PRECISE). A query is reset outside a render
   pass before it begins, and begins and ends inside one. */
#define VK_QUERY_TYPE_OCCLUSION 0
#define VK_QUERY_CONTROL_PRECISE_BIT 0x1
#define VK_QUERY_RESULT_64_BIT 0x1
#define VK_QUERY_RESULT_WAIT_BIT 0x2

/* ---- structures: small shapes ---- */

typedef struct VkOffset2D { int32_t x, y; } VkOffset2D;
typedef struct VkExtent2D { uint32_t width, height; } VkExtent2D;
typedef struct VkRect2D { VkOffset2D offset; VkExtent2D extent; } VkRect2D;
typedef struct VkOffset3D { int32_t x, y, z; } VkOffset3D;
typedef struct VkExtent3D { uint32_t width, height, depth; } VkExtent3D;

/* ---- structures: the instance and the devices ---- */

typedef struct VkApplicationInfo
{
	uint32_t sType;
	const void *pNext;
	const char *pApplicationName;
	uint32_t applicationVersion;
	const char *pEngineName;
	uint32_t engineVersion;
	uint32_t apiVersion;
} VkApplicationInfo;

typedef struct VkInstanceCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	const VkApplicationInfo *pApplicationInfo;
	uint32_t enabledLayerCount;
	const char *const *ppEnabledLayerNames;
	uint32_t enabledExtensionCount;
	const char *const *ppEnabledExtensionNames;
} VkInstanceCreateInfo;

/* an extension the host names */
typedef struct VkExtensionProperties
{
	char extensionName[256];
	uint32_t specVersion;
} VkExtensionProperties;

/* a library that the loader puts between a program and the driver */
typedef struct VkLayerProperties
{
	char layerName[256];
	uint32_t specVersion;
	uint32_t implementationVersion;
	char description[256];
} VkLayerProperties;

/* the start of a device's limits (VkPhysicalDeviceLimits), as far as anything
   here reads them. The backend asks how many parts a vertex shader may pass on
   and a fragment shader take; the tests' stand-in for a loader, which plays
   other cards, reads and writes the most of them */
typedef struct port_vk_limits_start
{
	uint32_t maxImageDimension1D;
	uint32_t maxImageDimension2D;
	uint32_t maxImageDimension3D;
	uint32_t maxImageDimensionCube;
	uint32_t maxImageArrayLayers;
	uint32_t maxTexelBufferElements;
	uint32_t maxUniformBufferRange;
	uint32_t maxStorageBufferRange;
	uint32_t maxPushConstantsSize;
	uint32_t maxMemoryAllocationCount;
	uint32_t maxSamplerAllocationCount;
	VkDeviceSize bufferImageGranularity;
	VkDeviceSize sparseAddressSpaceSize;
	uint32_t maxBoundDescriptorSets;
	uint32_t maxPerStageDescriptorSamplers;
	uint32_t maxPerStageDescriptorUniformBuffers;
	uint32_t maxPerStageDescriptorStorageBuffers;
	uint32_t maxPerStageDescriptorSampledImages;
	uint32_t maxPerStageDescriptorStorageImages;
	uint32_t maxPerStageDescriptorInputAttachments;
	uint32_t maxPerStageResources;
	uint32_t maxDescriptorSetSamplers;
	uint32_t maxDescriptorSetUniformBuffers;
	uint32_t maxDescriptorSetUniformBuffersDynamic;
	uint32_t maxDescriptorSetStorageBuffers;
	uint32_t maxDescriptorSetStorageBuffersDynamic;
	uint32_t maxDescriptorSetSampledImages;
	uint32_t maxDescriptorSetStorageImages;
	uint32_t maxDescriptorSetInputAttachments;
	uint32_t maxVertexInputAttributes;
	uint32_t maxVertexInputBindings;
	uint32_t maxVertexInputAttributeOffset;
	uint32_t maxVertexInputBindingStride;
	uint32_t maxVertexOutputComponents;
	uint32_t maxTessellationGenerationLevel;
	uint32_t maxTessellationPatchSize;
	uint32_t maxTessellationControlPerVertexInputComponents;
	uint32_t maxTessellationControlPerVertexOutputComponents;
	uint32_t maxTessellationControlPerPatchOutputComponents;
	uint32_t maxTessellationControlTotalOutputComponents;
	uint32_t maxTessellationEvaluationInputComponents;
	uint32_t maxTessellationEvaluationOutputComponents;
	uint32_t maxGeometryShaderInvocations;
	uint32_t maxGeometryInputComponents;
	uint32_t maxGeometryOutputComponents;
	uint32_t maxGeometryOutputVertices;
	uint32_t maxGeometryTotalOutputComponents;
	uint32_t maxFragmentInputComponents;
	uint32_t maxFragmentOutputAttachments;
	uint32_t maxFragmentDualSrcAttachments;
	uint32_t maxFragmentCombinedOutputResources;
	uint32_t maxComputeSharedMemorySize;
	uint32_t maxComputeWorkGroupCount[3];
	uint32_t maxComputeWorkGroupInvocations;
	uint32_t maxComputeWorkGroupSize[3];
	uint32_t subPixelPrecisionBits;
	uint32_t subTexelPrecisionBits;
	uint32_t mipmapPrecisionBits;
	uint32_t maxDrawIndexedIndexValue;
	uint32_t maxDrawIndirectCount;
	float maxSamplerLodBias;
	float maxSamplerAnisotropy;
	uint32_t maxViewports;
	uint32_t maxViewportDimensions[2];
	float viewportBoundsRange[2];
	uint32_t viewportSubPixelBits;
	size_t minMemoryMapAlignment;
	VkDeviceSize minTexelBufferOffsetAlignment;
	VkDeviceSize minUniformBufferOffsetAlignment;
	VkDeviceSize minStorageBufferOffsetAlignment;
	int32_t minTexelOffset;
	uint32_t maxTexelOffset;
	int32_t minTexelGatherOffset;
	uint32_t maxTexelGatherOffset;
	float minInterpolationOffset;
	float maxInterpolationOffset;
	uint32_t subPixelInterpolationOffsetBits;
	uint32_t maxFramebufferWidth;
	uint32_t maxFramebufferHeight;
} port_vk_limits_start;

/* VkPhysicalDeviceProperties: a device's versions, numbers, name and limits.
   The driver writes the whole of the specification's structure, which goes on
   where the limits above end, so there is room for more than it has on any
   host (under 1 KB) */
typedef struct port_vk_physical_device_properties
{
	uint32_t apiVersion;
	uint32_t driverVersion;
	uint32_t vendorID;
	uint32_t deviceID;
	uint32_t deviceType;
	char deviceName[256];
	uint8_t pipelineCacheUUID[16];
	union
	{
		port_vk_limits_start limits;
		uint8_t limits_and_sparse_properties[2048];
	} rest;
} port_vk_physical_device_properties;

/* What vkGetPhysicalDeviceProperties2 of Vulkan 1.1 fills: the properties
   above, and each structure chained to this one by pNext. Here that is the
   device's subgroups (the lanes of a shader that run together): how many lanes
   one has, and the stages and the operations it is good for */
typedef struct port_vk_physical_device_properties2
{
	uint32_t sType;
	void *pNext;
	port_vk_physical_device_properties properties;
} port_vk_physical_device_properties2;

typedef struct VkPhysicalDeviceSubgroupProperties
{
	uint32_t sType;
	void *pNext;
	uint32_t subgroupSize;
	VkFlags supportedStages;
	VkFlags supportedOperations;
	VkBool32 quadOperationsInAllStages;
} VkPhysicalDeviceSubgroupProperties;

/* VkPhysicalDeviceFeatures: the device's optional features, a yes or no each
   (PORT_VK_FEATURE_ROBUST_BUFFER_ACCESS and the others are places in it) */
typedef struct port_vk_physical_device_features
{
	VkBool32 words[PORT_VK_FEATURE_WORDS];
} port_vk_physical_device_features;

/* What vkGetPhysicalDeviceFeatures2 of Vulkan 1.1 fills: the features above,
   and each structure chained to this one by pNext. Here that is the ordered
   reads of a pass's own color and depth (explained with the constants for
   render passes) */
typedef struct port_vk_physical_device_features2
{
	uint32_t sType;
	void *pNext;
	port_vk_physical_device_features features;
} port_vk_physical_device_features2;

typedef struct VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT
{
	uint32_t sType;
	void *pNext;
	VkBool32 rasterizationOrderColorAttachmentAccess;
	VkBool32 rasterizationOrderDepthAttachmentAccess;
	VkBool32 rasterizationOrderStencilAttachmentAccess;
} VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT;

typedef struct VkQueueFamilyProperties
{
	VkFlags queueFlags;
	uint32_t queueCount;
	uint32_t timestampValidBits;
	VkExtent3D minImageTransferGranularity;
} VkQueueFamilyProperties;

typedef struct VkFormatProperties
{
	VkFlags linearTilingFeatures;
	VkFlags optimalTilingFeatures;
	VkFlags bufferFeatures;
} VkFormatProperties;

/* Image limits for a given format, type, tiling and combination of uses. */
typedef struct VkImageFormatProperties
{
	VkExtent3D maxExtent;
	uint32_t maxMipLevels;
	uint32_t maxArrayLayers;
	VkFlags sampleCounts;
	VkDeviceSize maxResourceSize;
} VkImageFormatProperties;

typedef struct VkMemoryType { VkFlags propertyFlags; uint32_t heapIndex; } VkMemoryType;
typedef struct VkMemoryHeap { VkDeviceSize size; VkFlags flags; } VkMemoryHeap;
typedef struct VkPhysicalDeviceMemoryProperties
{
	uint32_t memoryTypeCount;
	VkMemoryType memoryTypes[32];
	uint32_t memoryHeapCount;
	VkMemoryHeap memoryHeaps[16];
} VkPhysicalDeviceMemoryProperties;

typedef struct VkDeviceQueueCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t queueFamilyIndex;
	uint32_t queueCount;
	const float *pQueuePriorities;
} VkDeviceQueueCreateInfo;

typedef struct VkDeviceCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t queueCreateInfoCount;
	const VkDeviceQueueCreateInfo *pQueueCreateInfos;
	uint32_t enabledLayerCount;
	const char *const *ppEnabledLayerNames;
	uint32_t enabledExtensionCount;
	const char *const *ppEnabledExtensionNames;
	const void *pEnabledFeatures;      /* a port_vk_physical_device_features, or none */
} VkDeviceCreateInfo;

/* ---- structures: commands ---- */

/* a fence, which the device signals when it has finished a submission */
typedef struct VkFenceCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
} VkFenceCreateInfo;

typedef struct VkCommandPoolCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t queueFamilyIndex;
} VkCommandPoolCreateInfo;

typedef struct VkCommandBufferAllocateInfo
{
	uint32_t sType;
	const void *pNext;
	VkCommandPool commandPool;
	uint32_t level;
	uint32_t commandBufferCount;
} VkCommandBufferAllocateInfo;

typedef struct VkCommandBufferBeginInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	const void *pInheritanceInfo;
} VkCommandBufferBeginInfo;

typedef struct VkSubmitInfo
{
	uint32_t sType;
	const void *pNext;
	uint32_t waitSemaphoreCount;
	const uint64_t *pWaitSemaphores;
	const VkFlags *pWaitDstStageMask;
	uint32_t commandBufferCount;
	const VkCommandBuffer *pCommandBuffers;
	uint32_t signalSemaphoreCount;
	const uint64_t *pSignalSemaphores;
} VkSubmitInfo;

/* ---- structures: memory, images and buffers ---- */

typedef struct VkMemoryRequirements
{
	VkDeviceSize size;
	VkDeviceSize alignment;
	uint32_t memoryTypeBits;
} VkMemoryRequirements;

typedef struct VkMemoryAllocateInfo
{
	uint32_t sType;
	const void *pNext;
	VkDeviceSize allocationSize;
	uint32_t memoryTypeIndex;
} VkMemoryAllocateInfo;

/* a range of mapped memory to flush or invalidate */
typedef struct VkMappedMemoryRange
{
	uint32_t sType;
	const void *pNext;
	VkDeviceMemory memory;
	VkDeviceSize offset;
	VkDeviceSize size;
} VkMappedMemoryRange;

typedef struct VkImageCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t imageType;
	uint32_t format;
	VkExtent3D extent;
	uint32_t mipLevels;
	uint32_t arrayLayers;
	uint32_t samples;
	uint32_t tiling;
	VkFlags usage;
	uint32_t sharingMode;
	uint32_t queueFamilyIndexCount;
	const uint32_t *pQueueFamilyIndices;
	uint32_t initialLayout;
} VkImageCreateInfo;

typedef struct VkComponentMapping { uint32_t r, g, b, a; } VkComponentMapping;   /* 0: each as it is */

typedef struct VkImageSubresourceRange
{
	VkFlags aspectMask;
	uint32_t baseMipLevel;
	uint32_t levelCount;
	uint32_t baseArrayLayer;
	uint32_t layerCount;
} VkImageSubresourceRange;

typedef struct VkImageViewCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkImage image;
	uint32_t viewType;
	uint32_t format;
	VkComponentMapping components;
	VkImageSubresourceRange subresourceRange;
} VkImageViewCreateInfo;

typedef struct VkBufferCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkDeviceSize size;
	VkFlags usage;
	uint32_t sharingMode;
	uint32_t queueFamilyIndexCount;
	const uint32_t *pQueueFamilyIndices;
} VkBufferCreateInfo;

typedef struct VkImageSubresourceLayers
{
	VkFlags aspectMask;
	uint32_t mipLevel;
	uint32_t baseArrayLayer;
	uint32_t layerCount;
} VkImageSubresourceLayers;

typedef struct VkBufferImageCopy
{
	VkDeviceSize bufferOffset;
	uint32_t bufferRowLength;       /* in pixels; 0 means the copy's width */
	uint32_t bufferImageHeight;
	VkImageSubresourceLayers imageSubresource;
	VkOffset3D imageOffset;
	VkExtent3D imageExtent;
} VkBufferImageCopy;

typedef struct VkBufferCopy
{
	VkDeviceSize srcOffset;
	VkDeviceSize dstOffset;
	VkDeviceSize size;
} VkBufferCopy;

typedef struct VkImageCopy
{
	VkImageSubresourceLayers srcSubresource;
	VkOffset3D srcOffset;
	VkImageSubresourceLayers dstSubresource;
	VkOffset3D dstOffset;
	VkExtent3D extent;
} VkImageCopy;

/* what has to be done before what: for all memory, and for one image, whose
   layout it may change */
typedef struct VkMemoryBarrier
{
	uint32_t sType;
	const void *pNext;
	VkFlags srcAccessMask;
	VkFlags dstAccessMask;
} VkMemoryBarrier;

typedef struct VkImageMemoryBarrier
{
	uint32_t sType;
	const void *pNext;
	VkFlags srcAccessMask;
	VkFlags dstAccessMask;
	uint32_t oldLayout;
	uint32_t newLayout;
	uint32_t srcQueueFamilyIndex;
	uint32_t dstQueueFamilyIndex;
	VkImage image;
	VkImageSubresourceRange subresourceRange;
} VkImageMemoryBarrier;

/* ---- structures: render passes and clears ---- */

typedef struct VkAttachmentDescription
{
	VkFlags flags;
	uint32_t format;
	uint32_t samples;
	uint32_t loadOp;
	uint32_t storeOp;
	uint32_t stencilLoadOp;
	uint32_t stencilStoreOp;
	uint32_t initialLayout;
	uint32_t finalLayout;
} VkAttachmentDescription;

typedef struct VkAttachmentReference { uint32_t attachment; uint32_t layout; } VkAttachmentReference;

typedef struct VkSubpassDescription
{
	VkFlags flags;
	uint32_t pipelineBindPoint;
	uint32_t inputAttachmentCount;
	const VkAttachmentReference *pInputAttachments;
	uint32_t colorAttachmentCount;
	const VkAttachmentReference *pColorAttachments;
	const VkAttachmentReference *pResolveAttachments;
	const VkAttachmentReference *pDepthStencilAttachment;
	uint32_t preserveAttachmentCount;
	const uint32_t *pPreserveAttachments;
} VkSubpassDescription;

/* A dependency orders a pass's commands relative to commands before or after
   the pass. A subpass can also depend on itself. The backend uses that case
   to let a barrier inside the pass make clears visible to later shader reads. */
typedef struct VkSubpassDependency
{
	uint32_t srcSubpass;
	uint32_t dstSubpass;
	VkFlags srcStageMask;
	VkFlags dstStageMask;
	VkFlags srcAccessMask;
	VkFlags dstAccessMask;
	VkFlags dependencyFlags;
} VkSubpassDependency;

typedef struct VkRenderPassCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t attachmentCount;
	const VkAttachmentDescription *pAttachments;
	uint32_t subpassCount;
	const VkSubpassDescription *pSubpasses;
	uint32_t dependencyCount;
	const VkSubpassDependency *pDependencies;
} VkRenderPassCreateInfo;

typedef struct VkFramebufferCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkRenderPass renderPass;
	uint32_t attachmentCount;
	const VkImageView *pAttachments;
	uint32_t width;
	uint32_t height;
	uint32_t layers;
} VkFramebufferCreateInfo;

typedef union VkClearColorValue
{
	float float32[4];      /* red, green, blue, alpha */
	int32_t int32[4];
	uint32_t uint32[4];
} VkClearColorValue;

typedef struct VkClearDepthStencilValue { float depth; uint32_t stencil; } VkClearDepthStencilValue;

typedef union VkClearValue
{
	VkClearColorValue color;
	VkClearDepthStencilValue depthStencil;
} VkClearValue;

typedef struct VkClearAttachment
{
	VkFlags aspectMask;
	uint32_t colorAttachment;
	VkClearValue clearValue;
} VkClearAttachment;

typedef struct VkClearRect
{
	VkRect2D rect;
	uint32_t baseArrayLayer;
	uint32_t layerCount;
} VkClearRect;

typedef struct VkRenderPassBeginInfo
{
	uint32_t sType;
	const void *pNext;
	VkRenderPass renderPass;
	VkFramebuffer framebuffer;
	VkRect2D renderArea;
	uint32_t clearValueCount;
	const VkClearValue *pClearValues;
} VkRenderPassBeginInfo;

/* ---- structures: descriptors and samplers ---- */

/* what a shader finds at each binding */
typedef struct VkDescriptorSetLayoutBinding
{
	uint32_t binding;
	uint32_t descriptorType;
	uint32_t descriptorCount;
	VkFlags stageFlags;
	const void *pImmutableSamplers;
} VkDescriptorSetLayoutBinding;

typedef struct VkDescriptorSetLayoutCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t bindingCount;
	const VkDescriptorSetLayoutBinding *pBindings;
} VkDescriptorSetLayoutCreateInfo;

typedef struct VkDescriptorPoolSize
{
	uint32_t type;
	uint32_t descriptorCount;
} VkDescriptorPoolSize;

typedef struct VkDescriptorPoolCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t maxSets;
	uint32_t poolSizeCount;
	const VkDescriptorPoolSize *pPoolSizes;
} VkDescriptorPoolCreateInfo;

typedef struct VkDescriptorSetAllocateInfo
{
	uint32_t sType;
	const void *pNext;
	VkDescriptorPool descriptorPool;
	uint32_t descriptorSetCount;
	const VkDescriptorSetLayout *pSetLayouts;
} VkDescriptorSetAllocateInfo;

typedef struct VkDescriptorImageInfo
{
	VkSampler sampler;
	VkImageView imageView;
	uint32_t imageLayout;
} VkDescriptorImageInfo;

typedef struct VkDescriptorBufferInfo
{
	VkBuffer buffer;
	VkDeviceSize offset;
	VkDeviceSize range;
} VkDescriptorBufferInfo;

typedef struct VkWriteDescriptorSet
{
	uint32_t sType;
	const void *pNext;
	VkDescriptorSet dstSet;
	uint32_t dstBinding;
	uint32_t dstArrayElement;
	uint32_t descriptorCount;
	uint32_t descriptorType;
	const VkDescriptorImageInfo *pImageInfo;
	const VkDescriptorBufferInfo *pBufferInfo;
	const void *pTexelBufferView;
} VkWriteDescriptorSet;

typedef struct VkSamplerCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t magFilter;
	uint32_t minFilter;
	uint32_t mipmapMode;
	uint32_t addressModeU;
	uint32_t addressModeV;
	uint32_t addressModeW;
	float mipLodBias;
	VkBool32 anisotropyEnable;
	float maxAnisotropy;
	VkBool32 compareEnable;
	uint32_t compareOp;
	float minLod;
	float maxLod;
	uint32_t borderColor;
	VkBool32 unnormalizedCoordinates;
} VkSamplerCreateInfo;

/* ---- structures: pipelines and queries ---- */

typedef struct VkPipelineCacheCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	size_t initialDataSize;
	const void *pInitialData;
} VkPipelineCacheCreateInfo;

typedef struct VkShaderModuleCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	size_t codeSize;                /* bytes */
	const uint32_t *pCode;
} VkShaderModuleCreateInfo;

typedef struct VkPushConstantRange
{
	VkFlags stageFlags;
	uint32_t offset;
	uint32_t size;
} VkPushConstantRange;

typedef struct VkPipelineLayoutCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t setLayoutCount;
	const VkDescriptorSetLayout *pSetLayouts;
	uint32_t pushConstantRangeCount;
	const VkPushConstantRange *pPushConstantRanges;
} VkPipelineLayoutCreateInfo;

typedef struct VkPipelineShaderStageCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t stage;
	VkShaderModule module;
	const char *pName;
	const void *pSpecializationInfo;
} VkPipelineShaderStageCreateInfo;

typedef struct VkVertexInputBindingDescription
{
	uint32_t binding;
	uint32_t stride;
	uint32_t inputRate;
} VkVertexInputBindingDescription;

typedef struct VkVertexInputAttributeDescription
{
	uint32_t location;
	uint32_t binding;
	uint32_t format;
	uint32_t offset;
} VkVertexInputAttributeDescription;

typedef struct VkPipelineVertexInputStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t vertexBindingDescriptionCount;
	const VkVertexInputBindingDescription *pVertexBindingDescriptions;
	uint32_t vertexAttributeDescriptionCount;
	const VkVertexInputAttributeDescription *pVertexAttributeDescriptions;
} VkPipelineVertexInputStateCreateInfo;

typedef struct VkPipelineInputAssemblyStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t topology;
	VkBool32 primitiveRestartEnable;
} VkPipelineInputAssemblyStateCreateInfo;

typedef struct VkViewport { float x, y, width, height, minDepth, maxDepth; } VkViewport;

typedef struct VkPipelineViewportStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t viewportCount;
	const VkViewport *pViewports;
	uint32_t scissorCount;
	const VkRect2D *pScissors;
} VkPipelineViewportStateCreateInfo;

typedef struct VkPipelineRasterizationStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkBool32 depthClampEnable;
	VkBool32 rasterizerDiscardEnable;
	uint32_t polygonMode;
	VkFlags cullMode;
	uint32_t frontFace;
	VkBool32 depthBiasEnable;
	float depthBiasConstantFactor;
	float depthBiasClamp;
	float depthBiasSlopeFactor;
	float lineWidth;
} VkPipelineRasterizationStateCreateInfo;

typedef struct VkPipelineMultisampleStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t rasterizationSamples;
	VkBool32 sampleShadingEnable;
	float minSampleShading;
	const uint32_t *pSampleMask;
	VkBool32 alphaToCoverageEnable;
	VkBool32 alphaToOneEnable;
} VkPipelineMultisampleStateCreateInfo;

typedef struct VkStencilOpState
{
	uint32_t failOp;
	uint32_t passOp;
	uint32_t depthFailOp;
	uint32_t compareOp;
	uint32_t compareMask;
	uint32_t writeMask;
	uint32_t reference;
} VkStencilOpState;

typedef struct VkPipelineDepthStencilStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkBool32 depthTestEnable;
	VkBool32 depthWriteEnable;
	uint32_t depthCompareOp;
	VkBool32 depthBoundsTestEnable;
	VkBool32 stencilTestEnable;
	VkStencilOpState front;
	VkStencilOpState back;
	float minDepthBounds;
	float maxDepthBounds;
} VkPipelineDepthStencilStateCreateInfo;

typedef struct VkPipelineColorBlendAttachmentState
{
	VkBool32 blendEnable;
	uint32_t srcColorBlendFactor;
	uint32_t dstColorBlendFactor;
	uint32_t colorBlendOp;
	uint32_t srcAlphaBlendFactor;
	uint32_t dstAlphaBlendFactor;
	uint32_t alphaBlendOp;
	VkFlags colorWriteMask;
} VkPipelineColorBlendAttachmentState;

typedef struct VkPipelineColorBlendStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkBool32 logicOpEnable;
	uint32_t logicOp;
	uint32_t attachmentCount;
	const VkPipelineColorBlendAttachmentState *pAttachments;
	float blendConstants[4];
} VkPipelineColorBlendStateCreateInfo;

typedef struct VkPipelineDynamicStateCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t dynamicStateCount;
	const uint32_t *pDynamicStates;
} VkPipelineDynamicStateCreateInfo;

typedef struct VkGraphicsPipelineCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t stageCount;
	const VkPipelineShaderStageCreateInfo *pStages;
	const VkPipelineVertexInputStateCreateInfo *pVertexInputState;
	const VkPipelineInputAssemblyStateCreateInfo *pInputAssemblyState;
	const void *pTessellationState;
	const VkPipelineViewportStateCreateInfo *pViewportState;
	const VkPipelineRasterizationStateCreateInfo *pRasterizationState;
	const VkPipelineMultisampleStateCreateInfo *pMultisampleState;
	const VkPipelineDepthStencilStateCreateInfo *pDepthStencilState;
	const VkPipelineColorBlendStateCreateInfo *pColorBlendState;
	const VkPipelineDynamicStateCreateInfo *pDynamicState;
	VkPipelineLayout layout;
	VkRenderPass renderPass;
	uint32_t subpass;
	VkPipeline basePipelineHandle;
	int32_t basePipelineIndex;
} VkGraphicsPipelineCreateInfo;

typedef struct VkComputePipelineCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	VkPipelineShaderStageCreateInfo stage;
	VkPipelineLayout layout;
	VkPipeline basePipelineHandle;
	int32_t basePipelineIndex;
} VkComputePipelineCreateInfo;

typedef struct VkQueryPoolCreateInfo
{
	uint32_t sType;
	const void *pNext;
	VkFlags flags;
	uint32_t queryType;
	uint32_t queryCount;
	VkFlags pipelineStatistics;
} VkQueryPoolCreateInfo;

/* ---- the calls: X(name, result, arguments) ----

   The backend keeps one pointer for each and fills it from the loader by the
   call's name; the tests' stand-ins define functions of these names. The
   allocator (the const void * of each vkCreate and vkDestroy) is always null
   here. Four calls that a loader may lack are not in the lists, as they are
   looked up where they are used: vkEnumerateInstanceVersion,
   vkEnumerateInstanceLayerProperties, vkGetPhysicalDeviceFeatures2 and
   vkGetPhysicalDeviceProperties2. */

/* those the backend does not start without */
#define PORT_VULKAN_CALLS(X) \
	X(vkCreateInstance, VkResult, (const VkInstanceCreateInfo *, const void *, VkInstance *)) \
	X(vkDestroyInstance, void, (VkInstance, const void *)) \
	X(vkEnumeratePhysicalDevices, VkResult, (VkInstance, uint32_t *, VkPhysicalDevice *)) \
	X(vkEnumerateInstanceExtensionProperties, VkResult, (const char *, uint32_t *, VkExtensionProperties *)) \
	X(vkEnumerateDeviceExtensionProperties, VkResult, (VkPhysicalDevice, const char *, uint32_t *, \
		VkExtensionProperties *)) \
	X(vkGetPhysicalDeviceProperties, void, (VkPhysicalDevice, port_vk_physical_device_properties *)) \
	X(vkGetPhysicalDeviceQueueFamilyProperties, void, (VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *)) \
	X(vkGetPhysicalDeviceMemoryProperties, void, (VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *)) \
	X(vkGetPhysicalDeviceFormatProperties, void, (VkPhysicalDevice, uint32_t, VkFormatProperties *)) \
	X(vkGetPhysicalDeviceFeatures, void, (VkPhysicalDevice, port_vk_physical_device_features *)) \
	X(vkCreateDevice, VkResult, (VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *)) \
	X(vkDestroyDevice, void, (VkDevice, const void *)) \
	X(vkGetDeviceQueue, void, (VkDevice, uint32_t, uint32_t, VkQueue *)) \
	X(vkDeviceWaitIdle, VkResult, (VkDevice)) \
	X(vkCreateCommandPool, VkResult, (VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *)) \
	X(vkDestroyCommandPool, void, (VkDevice, VkCommandPool, const void *)) \
	X(vkAllocateCommandBuffers, VkResult, (VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *)) \
	X(vkBeginCommandBuffer, VkResult, (VkCommandBuffer, const VkCommandBufferBeginInfo *)) \
	X(vkEndCommandBuffer, VkResult, (VkCommandBuffer)) \
	X(vkQueueSubmit, VkResult, (VkQueue, uint32_t, const VkSubmitInfo *, VkFence)) \
	X(vkQueueWaitIdle, VkResult, (VkQueue)) \
	X(vkCreateFence, VkResult, (VkDevice, const VkFenceCreateInfo *, const void *, VkFence *)) \
	X(vkDestroyFence, void, (VkDevice, VkFence, const void *)) \
	X(vkResetFences, VkResult, (VkDevice, uint32_t, const VkFence *)) \
	X(vkWaitForFences, VkResult, (VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t)) \
	X(vkGetFenceStatus, VkResult, (VkDevice, VkFence)) \
	X(vkCreateImage, VkResult, (VkDevice, const VkImageCreateInfo *, const void *, VkImage *)) \
	X(vkDestroyImage, void, (VkDevice, VkImage, const void *)) \
	X(vkGetImageMemoryRequirements, void, (VkDevice, VkImage, VkMemoryRequirements *)) \
	X(vkBindImageMemory, VkResult, (VkDevice, VkImage, VkDeviceMemory, VkDeviceSize)) \
	X(vkCreateImageView, VkResult, (VkDevice, const VkImageViewCreateInfo *, const void *, VkImageView *)) \
	X(vkDestroyImageView, void, (VkDevice, VkImageView, const void *)) \
	X(vkCreateBuffer, VkResult, (VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *)) \
	X(vkDestroyBuffer, void, (VkDevice, VkBuffer, const void *)) \
	X(vkGetBufferMemoryRequirements, void, (VkDevice, VkBuffer, VkMemoryRequirements *)) \
	X(vkBindBufferMemory, VkResult, (VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize)) \
	X(vkAllocateMemory, VkResult, (VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *)) \
	X(vkFreeMemory, void, (VkDevice, VkDeviceMemory, const void *)) \
	X(vkMapMemory, VkResult, (VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **)) \
	X(vkUnmapMemory, void, (VkDevice, VkDeviceMemory)) \
	X(vkCreateRenderPass, VkResult, (VkDevice, const VkRenderPassCreateInfo *, const void *, VkRenderPass *)) \
	X(vkDestroyRenderPass, void, (VkDevice, VkRenderPass, const void *)) \
	X(vkCreateFramebuffer, VkResult, (VkDevice, const VkFramebufferCreateInfo *, const void *, VkFramebuffer *)) \
	X(vkDestroyFramebuffer, void, (VkDevice, VkFramebuffer, const void *)) \
	X(vkCmdPipelineBarrier, void, (VkCommandBuffer, VkFlags, VkFlags, VkFlags, uint32_t, const void *, uint32_t, \
		const void *, uint32_t, const VkImageMemoryBarrier *)) \
	X(vkCmdBeginRenderPass, void, (VkCommandBuffer, const VkRenderPassBeginInfo *, uint32_t)) \
	X(vkCmdEndRenderPass, void, (VkCommandBuffer)) \
	X(vkCmdClearAttachments, void, (VkCommandBuffer, uint32_t, const VkClearAttachment *, uint32_t, const VkClearRect *)) \
	X(vkCmdCopyBufferToImage, void, (VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *)) \
	X(vkCmdCopyImageToBuffer, void, (VkCommandBuffer, VkImage, uint32_t, VkBuffer, uint32_t, const VkBufferImageCopy *)) \
	X(vkCmdCopyImage, void, (VkCommandBuffer, VkImage, uint32_t, VkImage, uint32_t, uint32_t, const VkImageCopy *)) \
	X(vkCmdCopyBuffer, void, (VkCommandBuffer, VkBuffer, VkBuffer, uint32_t, const VkBufferCopy *)) \
	X(vkCreateComputePipelines, VkResult, (VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *, \
		const void *, VkPipeline *)) \
	X(vkCmdDispatch, void, (VkCommandBuffer, uint32_t, uint32_t, uint32_t)) \
	X(vkCmdPushConstants, void, (VkCommandBuffer, VkPipelineLayout, VkFlags, uint32_t, uint32_t, const void *)) \
	X(vkCreateShaderModule, VkResult, (VkDevice, const VkShaderModuleCreateInfo *, const void *, VkShaderModule *)) \
	X(vkDestroyShaderModule, void, (VkDevice, VkShaderModule, const void *)) \
	X(vkCreatePipelineLayout, VkResult, (VkDevice, const VkPipelineLayoutCreateInfo *, const void *, VkPipelineLayout *)) \
	X(vkDestroyPipelineLayout, void, (VkDevice, VkPipelineLayout, const void *)) \
	X(vkCreateDescriptorSetLayout, VkResult, (VkDevice, const VkDescriptorSetLayoutCreateInfo *, const void *, \
		VkDescriptorSetLayout *)) \
	X(vkDestroyDescriptorSetLayout, void, (VkDevice, VkDescriptorSetLayout, const void *)) \
	X(vkCreateGraphicsPipelines, VkResult, (VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *, \
		const void *, VkPipeline *)) \
	X(vkDestroyPipeline, void, (VkDevice, VkPipeline, const void *)) \
	X(vkCreatePipelineCache, VkResult, (VkDevice, const VkPipelineCacheCreateInfo *, const void *, VkPipelineCache *)) \
	X(vkDestroyPipelineCache, void, (VkDevice, VkPipelineCache, const void *)) \
	X(vkGetPipelineCacheData, VkResult, (VkDevice, VkPipelineCache, size_t *, void *)) \
	X(vkCmdBindPipeline, void, (VkCommandBuffer, uint32_t, VkPipeline)) \
	X(vkCmdBindVertexBuffers, void, (VkCommandBuffer, uint32_t, uint32_t, const VkBuffer *, const VkDeviceSize *)) \
	X(vkCmdBindIndexBuffer, void, (VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t)) \
	X(vkCmdSetViewport, void, (VkCommandBuffer, uint32_t, uint32_t, const VkViewport *)) \
	X(vkCmdSetScissor, void, (VkCommandBuffer, uint32_t, uint32_t, const VkRect2D *)) \
	X(vkCmdDraw, void, (VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t)) \
	X(vkCmdDrawIndexed, void, (VkCommandBuffer, uint32_t, uint32_t, uint32_t, int32_t, uint32_t)) \
	X(vkCreateSampler, VkResult, (VkDevice, const VkSamplerCreateInfo *, const void *, VkSampler *)) \
	X(vkDestroySampler, void, (VkDevice, VkSampler, const void *)) \
	X(vkCreateDescriptorPool, VkResult, (VkDevice, const VkDescriptorPoolCreateInfo *, const void *, \
		VkDescriptorPool *)) \
	X(vkDestroyDescriptorPool, void, (VkDevice, VkDescriptorPool, const void *)) \
	X(vkResetDescriptorPool, VkResult, (VkDevice, VkDescriptorPool, VkFlags)) \
	X(vkAllocateDescriptorSets, VkResult, (VkDevice, const VkDescriptorSetAllocateInfo *, VkDescriptorSet *)) \
	X(vkUpdateDescriptorSets, void, (VkDevice, uint32_t, const VkWriteDescriptorSet *, uint32_t, const void *)) \
	X(vkCmdBindDescriptorSets, void, (VkCommandBuffer, uint32_t, VkPipelineLayout, uint32_t, uint32_t, \
		const VkDescriptorSet *, uint32_t, const uint32_t *)) \
	X(vkCmdSetBlendConstants, void, (VkCommandBuffer, const float *)) \
	X(vkCmdSetStencilCompareMask, void, (VkCommandBuffer, VkFlags, uint32_t)) \
	X(vkCmdSetStencilWriteMask, void, (VkCommandBuffer, VkFlags, uint32_t)) \
	X(vkCmdSetStencilReference, void, (VkCommandBuffer, VkFlags, uint32_t)) \
	X(vkCreateQueryPool, VkResult, (VkDevice, const VkQueryPoolCreateInfo *, const void *, VkQueryPool *)) \
	X(vkDestroyQueryPool, void, (VkDevice, VkQueryPool, const void *)) \
	X(vkCmdResetQueryPool, void, (VkCommandBuffer, VkQueryPool, uint32_t, uint32_t)) \
	X(vkCmdBeginQuery, void, (VkCommandBuffer, VkQueryPool, uint32_t, VkFlags)) \
	X(vkCmdEndQuery, void, (VkCommandBuffer, VkQueryPool, uint32_t)) \
	X(vkGetQueryPoolResults, VkResult, (VkDevice, VkQueryPool, uint32_t, uint32_t, size_t, void *, VkDeviceSize, \
		VkFlags)) \
	X(vkCmdCopyQueryPoolResults, void, (VkCommandBuffer, VkQueryPool, uint32_t, uint32_t, VkBuffer, VkDeviceSize, \
		VkDeviceSize, VkFlags))

/* These calls check image support and make writes to mapped memory visible
   to the processor or the card. Every loader has them. Some test stand-ins
   omit them.

   Without the image query, vulkan/device.h assumes the card supports every
   image it asks about. If either memory call is missing, vulkan/memory.h
   chooses memory for processor reads that needs no flush or invalidation. */
#define PORT_VULKAN_CALLS_ASKED(ASKED) \
	ASKED(vkGetPhysicalDeviceImageFormatProperties, VkResult, (VkPhysicalDevice, uint32_t, uint32_t, uint32_t, VkFlags, \
		VkFlags, VkImageFormatProperties *)) \
	ASKED(vkFlushMappedMemoryRanges, VkResult, (VkDevice, uint32_t, const VkMappedMemoryRange *)) \
	ASKED(vkInvalidateMappedMemoryRanges, VkResult, (VkDevice, uint32_t, const VkMappedMemoryRange *))

#endif
