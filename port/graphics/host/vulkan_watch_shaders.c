/* port/graphics/host/vulkan_watch_shaders.c checks SPIR-V instructions, layouts and pipelines
   against the card's limits, the enabled features and the port's shader rules.
   Start at vkCreateShaderModule to see how the watch reads a shader and records its bindings.
   vkCreateGraphicsPipelines checks the first pipeline and collects the bindings from its shaders.
   It calls driver_compiles, which simulates the driver's graphics pipeline cache and compilation
   time when WATCH_CODE is set. */

#include "vulkan_watch.h"
#include "../vulkan/light_numbers.h"

/* ---- a pipeline's finished code ---- */

static uint64_t const HASH_INITIAL = 0xcbf29ce484222325ull;

/* Extends a shader or pipeline hash with the next block of bytes. The hash is 64-bit FNV-1a:
   HASH_INITIAL is its start value and 0x100000001b3 its multiplier. */
static uint64_t bytes_hash(uint64_t mark, void const *bytes, size_t count)
{
	unsigned char const *at = bytes;
	for (; count; count--, at++)
		mark = (mark ^ *at) * 0x100000001b3ull;
	return mark;
}

/* The watch simulates a pipeline cache when WATCH_CODE is set. The VkPipelineCache handle then
   points to a struct codes. vkGetPipelineCacheData returns the cache as bytes. vkCreatePipelineCache
   checks those bytes when the caller supplies them again.
   The 32-byte header starts with four 32-bit words. They give the header size, header version 1,
   vendor ID and device ID. The 16-byte pipeline cache UUID follows.
   Each cached graphics pipeline has a 256-byte record after the header. It contains the pipeline
   hash, its bitwise complement and padding derived from the hash. */
enum { CODE_HEAD = 32, CODE_BYTES = 256, CODES = 4096 };
struct codes { int count; uint64_t marks[CODES]; };

static void code_head(unsigned char out[CODE_HEAD])
{
	static port_vk_physical_device_properties p;
	uint32_t const words[4] = { CODE_HEAD, 1, 0, 0 };
	vkGetPhysicalDeviceProperties(open_card, &p);
	memcpy(out, words, 8);
	memcpy(out + 8, &p.vendorID, 4);
	memcpy(out + 12, &p.deviceID, 4);
	memcpy(out + 16, p.pipelineCacheUUID, 16);
}

static void code_of(uint64_t mark, unsigned char out[CODE_BYTES])
{
	uint64_t const turned = ~mark;
	int k;
	memcpy(out, &mark, 8);
	memcpy(out + 8, &turned, 8);
	for (k = 16; k < CODE_BYTES; k++)
		out[k] = (unsigned char)(mark >> k % 8 * 8) ^ (unsigned char)(k * 7);
}

static int code_in(struct codes const *c, uint64_t mark)
{
	int k;
	for (k = 0; k < c->count; k++)
		if (c->marks[k] == mark)
			return 1;
	return 0;
}

EXPORT VkResult vkCreatePipelineCache(VkDevice d, const VkPipelineCacheCreateInfo *i, const void *a, VkPipelineCache *c)
{
	unsigned char const *bytes = i->pInitialData;
	unsigned char want[CODE_BYTES];
	struct codes *codes;
	size_t at;
	VkResult r;
	FAIL_IF_ASKED(vkCreatePipelineCache);
	if (!getenv("WATCH_CODE"))
	{
		r = real_vkCreatePipelineCache(d, i, a, c);
		if (!r)
		{
			pthread_mutex_lock(&watch_lock);
			object_make(CODE, *c);
			pthread_mutex_unlock(&watch_lock);
		}
		return r;
	}
	pthread_mutex_lock(&watch_lock);
	codes = calloc(1, sizeof(*codes));
	if (devices_opened == 1)
		code_bytes_given = (unsigned long)i->initialDataSize;
	if (i->initialDataSize)
	{
		code_head(want);
		if (i->initialDataSize < CODE_HEAD || memcmp(bytes, want, CODE_HEAD) ||
			(i->initialDataSize - CODE_HEAD) % CODE_BYTES)
			report("a driver given code that is not its own, or not whole");
		else
			for (at = CODE_HEAD; at < i->initialDataSize && codes->count < CODES; at += CODE_BYTES)
			{
				uint64_t mark;
				memcpy(&mark, bytes + at, 8);
				code_of(mark, want);
				if (memcmp(want, bytes + at, CODE_BYTES))
					report("a driver given damaged code");
				codes->marks[codes->count++] = mark;
			}
	}
	*c = (uint64_t)(uintptr_t)codes;
	object_make(CODE, *c);
	pthread_mutex_unlock(&watch_lock);
	return 0;
}

EXPORT void vkDestroyPipelineCache(VkDevice d, VkPipelineCache c, const void *a)
{
	if (!c)
		return;
	if (!getenv("WATCH_CODE"))
	{
		pthread_mutex_lock(&watch_lock);
		object_drop(CODE, c);
		pthread_mutex_unlock(&watch_lock);
		real_vkDestroyPipelineCache(d, c, a);
		return;
	}
	if (__atomic_load_n(&threads_in_driver, __ATOMIC_SEQ_CST))
		report("a cache object let go while a pipeline is made");
	pthread_mutex_lock(&watch_lock);
	object_drop(CODE, c);
	free((void *)(uintptr_t)c);
	pthread_mutex_unlock(&watch_lock);
}

EXPORT VkResult vkGetPipelineCacheData(VkDevice d, VkPipelineCache c, size_t *size, void *out)
{
	struct codes const *codes = (struct codes const *)(uintptr_t)c;
	unsigned char *bytes = out;
	size_t whole, at = CODE_HEAD;
	int k;
	FAIL_IF_ASKED(vkGetPipelineCacheData);
	if (device_is_lost && out)
		report("the finished code asked of a lost device");
	if (out && has_submitted && pthread_equal(pthread_self(), drawing_thread))
		report("the finished code asked for on the thread that draws");
	if (!getenv("WATCH_CODE"))
		return real_vkGetPipelineCacheData(d, c, size, out);
	if (out)
		call_slow("vkGetPipelineCacheData");
	pthread_mutex_lock(&watch_lock);
	code_requests += out != NULL;
	whole = CODE_HEAD + (size_t)codes->count * CODE_BYTES;
	if (!out)
	{
		*size = whole;
		pthread_mutex_unlock(&watch_lock);
		return 0;
	}
	if (*size < CODE_HEAD)
		*size = 0;
	else
	{
		code_head(bytes);
		for (k = 0; k < codes->count && at + CODE_BYTES <= *size; k++, at += CODE_BYTES)
			code_of(codes->marks[k], bytes + at);
		*size = at;
	}
	pthread_mutex_unlock(&watch_lock);
	return *size < whole ? VK_INCOMPLETE : 0;
}

/* Simulates the driver's pipeline cache and compilation time when WATCH_CODE is set.
   The cache key includes the shader module hashes, the first color attachment's blend
   settings and the depth and stencil settings, where present. On a miss, the watch
   sleeps for WATCH_CODE milliseconds and caches the hash if there is room. */
static void driver_compiles(VkPipelineCache c, const VkGraphicsPipelineCreateInfo *i)
{
	struct codes *codes = (struct codes *)(uintptr_t)c;
	char const *ms = getenv("WATCH_CODE");
	uint64_t mark = HASH_INITIAL;
	struct object *m;
	uint32_t k;
	int there;
	if (!ms)
		return;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < i->stageCount; k++)
		if ((m = object_find(MODULE, i->pStages[k].module)))
			mark = bytes_hash(mark, &m->shader_hash, sizeof(m->shader_hash));
	if (i->pColorBlendState && i->pColorBlendState->attachmentCount)
		mark = bytes_hash(mark, i->pColorBlendState->pAttachments, sizeof(*i->pColorBlendState->pAttachments));
	if (i->pDepthStencilState)
		mark = bytes_hash(mark, (char const *)i->pDepthStencilState +
			offsetof(VkPipelineDepthStencilStateCreateInfo, flags),
			sizeof(VkPipelineDepthStencilStateCreateInfo) - offsetof(VkPipelineDepthStencilStateCreateInfo, flags));
	there = codes && code_in(codes, mark);
	if (there)
		codes_found++;
	else
		codes_compiled++;
	pthread_mutex_unlock(&watch_lock);
	if (!there)
	{
		sleep_milliseconds(atol(ms));
		pthread_mutex_lock(&watch_lock);
		if (codes && !code_in(codes, mark) && codes->count < CODES)
			codes->marks[codes->count++] = mark;
		pthread_mutex_unlock(&watch_lock);
	}
}

/* ---- a shader's words ---- */

/* the instructions looked at, by the numbers SPIR-V gives them */
enum
{
	OP_EXTENDED = 12, OP_ENTRY = 15, OP_MODE = 16, OP_CAPABILITY = 17, OP_STRUCT = 30,
	OP_MEMBER_DECORATE = 72, OP_ADD = 129, OP_SUBTRACT = 131, OP_MULTIPLY = 133, OP_DIVIDE = 136, OP_REMAINDER = 138,
	OP_MODULO = 139, OP_VECTOR_SCALE = 142, OP_DOT = 148
};
/* More of SPIR-V's own numbers. MARK_ names decorations, which mark properties of a result or variable.
   STORAGE_ names storage classes and STAGE_ names shader stages. MODE_GROUP is the execution mode that
   gives a compute group's size. STAGE_UNKNOWN is the watch's own value until the stage is read. */
enum
{
	MARK_BUFFER_BLOCK = 3, MARK_READ_ONLY = 24, MARK_LOCATION = 30, MARK_BINDING = 33, MARK_NO_CONTRACTION = 42,
	STORAGE_IN = 1, STORAGE_OUT = 3, STAGE_VERTEX = 0, STAGE_FRAGMENT = 4, STAGE_UNKNOWN = 99, MODE_GROUP = 17
};
enum { SPIRV_VERSION_1_0 = 0x00010000 };

/* what is known of a shader as its words are gone through */
struct shader_read
{
	uint32_t stage, bindings;
	uint32_t parts;                       /* vertex outputs or fragment inputs, four components per variable */
	uint32_t blocks[8], block_count;      /* IDs of structures marked BufferBlock, */
	uint32_t read_only[32][2], read_only_count;   /* and their members marked read-only (block, member) */
	uint32_t id_bound;                    /* one past the highest result ID the watch can track in this module */
	uint32_t *no_contraction_bits;        /* one bit per tracked ID, set for NoContraction */
};

/* Record what one decoration says: a binding, a result the driver must keep separate or a buffer block.
   With WATCH_LEAST, report a location of 16 or more.
   Decorations come before the instructions that define the decorated IDs.
   The entry point can name those IDs earlier. */
static void shader_mark(struct shader_read *s, uint32_t const *word)
{
	uint32_t const name = word[1], mark = word[2];
	if (mark == MARK_BINDING && word[3] < 32)
		s->bindings |= 1u << word[3];
	else if (mark == MARK_NO_CONTRACTION && s->no_contraction_bits && name < s->id_bound)
		s->no_contraction_bits[name / 32] |= 1u << name % 32;
	else if (mark == MARK_BUFFER_BLOCK && s->block_count < sizeof(s->blocks) / sizeof(s->blocks[0]))
		s->blocks[s->block_count++] = name;
	else if (mark == MARK_LOCATION && option_least && word[3] >= 16)
		report("a location past those this card has");
}

/* Report arithmetic whose result can vary from card to card.
   Unless WATCH_JOINS is set, check sums, differences, products, quotients, vector scaling and dot products.
   Report a missing NoContraction mark only when the watch tracks the result ID.
   This mark keeps the driver from combining an operation with another one.
   Also report minimum, maximum and clamp operations that can give different results for NaN,
   and signed remainder operations that can give different results for negative operands. */
static void shader_step(struct shader_read const *s, uint32_t op, uint32_t const *word)
{
	switch (op)
	{
	case OP_ADD: case OP_SUBTRACT: case OP_MULTIPLY: case OP_DIVIDE: case OP_VECTOR_SCALE: case OP_DOT:
		if (s->no_contraction_bits && !option_joins && word[2] < s->id_bound &&
			!(s->no_contraction_bits[word[2] / 32] >> word[2] % 32 & 1))
			report("a shader's sum, product or quotient that a card may join with another (instruction %u, stage %u)",
				op, s->stage);
		break;
	case OP_EXTENDED:
		/* (the one set of instructions the port takes, GLSL.std.450: its FMin, FMax and FClamp) */
		if (word[4] == 37 || word[4] == 40 || word[4] == 43)
			report("a shader's bound whose answer for no number a card may choose (instruction %u, stage %u)",
				word[4], s->stage);
		break;
	case OP_REMAINDER: case OP_MODULO:
		report("a shader's signed remainder, which a card may answer as it likes below 0 (instruction %u, stage %u)",
			op, s->stage);
		break;
	default:
		break;
	}
}

/* Check whether the shader can use a SPIR-V capability on this device.
   For the capabilities listed below, check that the backend enabled the corresponding feature.
   WATCH_LEAST reports every capability except Shader (1) and InputAttachment (40).
   The watch requires Vulkan 1.1 or later for subgroup capabilities 61 through 68. */
static void shader_capability(uint32_t capability)
{
	static struct { uint32_t capability; int feature; } const features[] = { { 2, F_GEOMETRY }, { 3, F_TESSELLATION },
		{ 10, F_FLOAT64 }, { 11, F_INT64 }, { 22, F_INT16 }, { 25, F_GATHER }, { 32, F_CLIP }, { 33, F_CULL },
		{ 34, F_CUBE_ARRAY }, { 35, F_SAMPLE_SHADING }, { 45, F_CUBE_ARRAY }, { 49, F_MORE_FORMATS },
		{ 52, F_SAMPLE_SHADING }, { 57, F_VIEWPORTS } };
	uint32_t k;
	if (option_least && capability != 1 && capability != 40)
		report("a shader that asks for what this card does not have");
	for (k = 0; k < sizeof(features) / sizeof(features[0]); k++)
		if (features[k].capability == capability)
			check_feature(features[k].feature, "a shader's capability");
	if (capability >= 61 && capability <= 68 && asked_version < VK_API_VERSION_1_1)
		report("a shader reads its subgroup on an instance of Vulkan 1.0");
}

/* Report a buffer block that a vertex or fragment shader may write while the device was opened without
   that stage's storage-write feature. A block may be written if any member lacks a read-only mark.
   NAME is the structure's result ID and MEMBERS its number of members. */
static void shader_block(struct shader_read const *s, uint32_t name, uint32_t members)
{
	uint32_t block, member, k;
	if (s->stage != STAGE_VERTEX && s->stage != STAGE_FRAGMENT)
		return;
	for (block = 0; block < s->block_count && s->blocks[block] != name;)
		block++;
	if (block == s->block_count)
		return;
	for (member = 0; member < members; member++)
	{
		for (k = 0; k < s->read_only_count && !(s->read_only[k][0] == name && s->read_only[k][1] == member);)
			k++;
		if (k == s->read_only_count)
			check_feature(s->stage == STAGE_FRAGMENT ? F_FRAGMENT_STORES : F_VERTEX_STORES,
				"a shader that may write a buffer in this stage");
	}
}

/* Read one SPIR-V instruction of LENGTH words. Record the shader stage, bindings,
   result marks and the number of components passed between stages. Check capabilities,
   compute group size, buffer writes and arithmetic as their instructions appear. */
static void shader_instruction(struct shader_read *s, uint32_t const *word, uint32_t length)
{
	uint32_t const op = word[0] & 0xffff;
	uint64_t group;
	switch (op)
	{
	case OP_ENTRY:
		s->stage = word[1];
		break;
	case OP_CAPABILITY:
		shader_capability(word[1]);
		break;
	case OP_MODE:
		/* a compute shader's group: 128 invocations at least on every card */
		group = word[2] == MODE_GROUP && length >= 6 ? (uint64_t)word[3] * word[4] * word[5] : 0;
		if (own_limits.maxComputeWorkGroupInvocations && group > own_limits.maxComputeWorkGroupInvocations)
			report("a compute shader's group of more invocations than this card runs (%u)", (uint32_t)group);
		break;
	case OP_VARIABLE:
		/* Count four components per vertex output or fragment input, including built-ins. */
		if ((s->stage == STAGE_VERTEX && word[3] == STORAGE_OUT) || (s->stage == STAGE_FRAGMENT && word[3] == STORAGE_IN))
			s->parts += 4;
		break;
	case OP_DECORATE:
		shader_mark(s, word);
		break;
	case OP_MEMBER_DECORATE:
		if (word[3] == MARK_READ_ONLY && s->read_only_count < sizeof(s->read_only) / sizeof(s->read_only[0]))
		{
			s->read_only[s->read_only_count][0] = word[1];
			s->read_only[s->read_only_count++][1] = word[2];
		}
		break;
	case OP_STRUCT:
		shader_block(s, word[1], length - 2);
		break;
	default:
		shader_step(s, op, word);
	}
}

/* Save each original shader in a numbered .spv file in the folder named by WATCH_SHADERS.
   This runs before half_shader can change the code sent to the driver. */
static void shader_keep(const VkShaderModuleCreateInfo *i)
{
	static int number;
	char name[512];
	FILE *out;
	if (!getenv("WATCH_SHADERS"))
		return;
	snprintf(name, sizeof(name), "%s/%d.spv", getenv("WATCH_SHADERS"), __sync_add_and_fetch(&number, 1));
	out = fopen(name, "wb");
	if (out)
	{
		fwrite(i->pCode, 1, i->codeSize, out);
		fclose(out);
	}
}

EXPORT VkResult vkCreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo *i, const void *a, VkShaderModule *m)
{
	uint32_t const *words = i->pCode;
	size_t const count = i->codeSize / 4;
	size_t half_count = count;
	uint32_t *half;
	VkShaderModuleCreateInfo given = *i;
	struct shader_read read = { .stage = STAGE_UNKNOWN };
	struct object *o;
	size_t k;
	uint32_t length;
	VkResult r;
	FAIL_IF_ASKED(vkCreateShaderModule);
	shader_keep(i);
	half = half_shader(words, &half_count);
	if (half)
	{
		given.pCode = half;
		given.codeSize = half_count * 4;
	}
	r = real_vkCreateShaderModule(d, &given, a, m);
	free(half);
	if (r)
		return r;
	read.id_bound = count >= WORDS_HEAD && words[ID_BOUND_WORD] < RESULT_ID_LIMIT ? words[ID_BOUND_WORD] : 0;
	read.no_contraction_bits = calloc(read.id_bound / 32 + 1, sizeof(*read.no_contraction_bits));
	pthread_mutex_lock(&watch_lock);
	for (k = WORDS_HEAD; k < count; k += length)
	{
		length = words[k] >> 16 ? words[k] >> 16 : 1;
		shader_instruction(&read, words + k, length);
	}
	if (count >= 2 && words[1] > SPIRV_VERSION_1_0 && asked_version < VK_API_VERSION_1_1)
		report("a shader of a later SPIR-V than an instance of Vulkan 1.0 takes");
	if (option_least && read.parts > LEAST_STAGE_COMPONENTS)
		report("more parts from one shader to the next than this card passes");
	o = object_make(MODULE, *m);
	o->shader_hash = bytes_hash(HASH_INITIAL, i->pCode, i->codeSize);
	o->bindings = read.bindings;
	if (read.stage == STAGE_VERTEX)
		o->vertex_outputs = read.parts;
	pthread_mutex_unlock(&watch_lock);
	free(read.no_contraction_bits);
	return r;
}

EXPORT void vkDestroyShaderModule(VkDevice d, VkShaderModule m, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(MODULE, m);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyShaderModule(d, m, a);
}

/* ---- layouts and pipelines ---- */
EXPORT VkResult vkCreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo *i, const void *a,
	VkPipelineLayout *l)
{
	VkPushConstantRange const *pushed = i->pPushConstantRanges;
	uint32_t k;
	FAIL_IF_ASKED(vkCreatePipelineLayout);
	if (i->setLayoutCount > (own_limits.maxBoundDescriptorSets ? own_limits.maxBoundDescriptorSets : LEAST_BOUND_SETS))
		report("a pipeline layout of more sets than this card binds (%u)", i->setLayoutCount);
	for (k = 0; k < i->pushConstantRangeCount; k++)
		if (pushed[k].offset + pushed[k].size > (own_limits.maxPushConstantsSize ? own_limits.maxPushConstantsSize :
			LEAST_PUSH_CONSTANT_BYTES))
			report("a pipeline layout of more bytes of push constants than this card takes (%u)",
				pushed[k].offset + pushed[k].size);
	return real_vkCreatePipelineLayout(d, i, a, l);
}

EXPORT void vkDestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const void *a)
{
	real_vkDestroyPipelineLayout(d, l, a);
}

EXPORT VkResult vkCreateDescriptorSetLayout(VkDevice d, const VkDescriptorSetLayoutCreateInfo *i, const void *a,
	VkDescriptorSetLayout *l)
{
	/* Check the descriptors visible to each stage, by type, against what the card allows one stage.
	   The port's pipelines use at most one set, so this counts all descriptors visible to the stage.
	   Skip the check while the card's limits are unknown (own_limits is still zero). */
	static VkFlags const stages[] = { VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_FRAGMENT_BIT,
		VK_SHADER_STAGE_COMPUTE_BIT };
	uint32_t k, stage;
	FAIL_IF_ASKED(vkCreateDescriptorSetLayout);
	for (stage = 0; stage < sizeof(stages) / sizeof(stages[0]) && own_limits.maxPerStageDescriptorSamplers; stage++)
	{
		uint32_t samplers = 0, uniforms = 0, storages = 0, sampled = 0, inputs = 0;
		for (k = 0; k < i->bindingCount; k++)
		{
			VkDescriptorSetLayoutBinding const *b = &i->pBindings[k];
			uint32_t const type = b->descriptorType;
			if (!(b->stageFlags & stages[stage]))
				continue;
			if (type == VK_DESCRIPTOR_TYPE_SAMPLER || type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
				samplers += b->descriptorCount;
			if (type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
				type == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER)
				sampled += b->descriptorCount;
			if (type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC)
				uniforms += b->descriptorCount;
			if (type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER || type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
				storages += b->descriptorCount;
			if (type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT)
				inputs += b->descriptorCount;
		}
		if (samplers > own_limits.maxPerStageDescriptorSamplers ||
			sampled > own_limits.maxPerStageDescriptorSampledImages ||
			uniforms > own_limits.maxPerStageDescriptorUniformBuffers ||
			storages > own_limits.maxPerStageDescriptorStorageBuffers ||
			inputs > own_limits.maxPerStageDescriptorInputAttachments)
			report("a set layout of more than this card gives one stage (%u samplers, %u images, %u uniform and %u storage "
				"buffers, %u targets read)", samplers, sampled, uniforms, storages, inputs);
	}
	{
		VkResult const r = real_vkCreateDescriptorSetLayout(d, i, a, l);
		if (!r)
		{
			/* what a set of this layout takes of its pool */
			struct object *o;
			pthread_mutex_lock(&watch_lock);
			o = object_make(LAYOUT, *l);
			for (k = 0; k < i->bindingCount; k++)
				if (i->pBindings[k].descriptorType <= VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT)
					o->held[i->pBindings[k].descriptorType] += i->pBindings[k].descriptorCount;
			pthread_mutex_unlock(&watch_lock);
		}
		return r;
	}
}

EXPORT void vkDestroyDescriptorSetLayout(VkDevice d, VkDescriptorSetLayout l, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(LAYOUT, l);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyDescriptorSetLayout(d, l, a);
}

/* Count calls to the driver's pipeline compiler and record their duration in milliseconds.
   WATCH_NODRAW also reports any pipeline the driver refuses. */
static void pipeline_compiled(VkResult r, double took)
{
	pthread_mutex_lock(&watch_lock);
	if (option_no_draw && r)
		report("a pipeline the driver refuses (%d)", (int)r);
	driver_pipelines++;
	driver_time += took;
	if (took > driver_longest)
		driver_longest = took;
	pthread_mutex_unlock(&watch_lock);
}

/* Check vertex input bindings and attributes against the card's limits.
   Where a limit is missing, use the minimum every card supports. These are
   16 bindings, 16 attributes, a stride of 2048 bytes and an offset of 2047 bytes. */
static void check_pipeline_vertex_input(const VkPipelineVertexInputStateCreateInfo *v)
{
	uint32_t const bindings = own_limits.maxVertexInputBindings ? own_limits.maxVertexInputBindings :
		LEAST_VERTEX_BINDINGS;
	uint32_t const attributes = own_limits.maxVertexInputAttributes ? own_limits.maxVertexInputAttributes :
		LEAST_VERTEX_ATTRIBUTES;
	uint32_t const stride = own_limits.maxVertexInputBindingStride ? own_limits.maxVertexInputBindingStride :
		LEAST_VERTEX_STRIDE;
	uint32_t const offset = own_limits.maxVertexInputAttributeOffset ? own_limits.maxVertexInputAttributeOffset :
		LEAST_ATTRIBUTE_OFFSET;
	int past = v->vertexBindingDescriptionCount > bindings || v->vertexAttributeDescriptionCount > attributes;
	uint32_t k;
	for (k = 0; k < v->vertexBindingDescriptionCount && !past; k++)
		past = v->pVertexBindingDescriptions[k].binding >= bindings || v->pVertexBindingDescriptions[k].stride > stride;
	for (k = 0; k < v->vertexAttributeDescriptionCount && !past; k++)
		past = v->pVertexAttributeDescriptions[k].location >= attributes ||
			v->pVertexAttributeDescriptions[k].binding >= bindings || v->pVertexAttributeDescriptions[k].offset > offset;
	if (past)
		report("a pipeline reads its corners past what this card takes (%u buffers of %u, %u parts of %u)",
			v->vertexBindingDescriptionCount, bindings, v->vertexAttributeDescriptionCount, attributes);
}

static void check_pipeline_raster(const VkPipelineRasterizationStateCreateInfo *z)
{
	if (z->depthClampEnable)
		check_feature(F_CLAMP, "a pipeline that holds depths at the range's ends");
	if (z->polygonMode)
		check_feature(F_NOT_SOLID, "a pipeline that draws edges or corners alone");
	if (z->depthBiasEnable && z->depthBiasClamp != 0.0f)
		check_feature(F_BIAS_CLAMP, "a pipeline with a limit to its depth bias");
	if (z->lineWidth != 1.0f)
		check_feature(F_WIDE, "a pipeline with wide lines");
	if (option_least && (z->depthClampEnable || z->polygonMode || z->depthBiasClamp != 0.0f || z->lineWidth != 1.0f))
		report("a pipeline that needs a feature this card does not have");
}

static void check_pipeline_blend(const VkPipelineColorBlendStateCreateInfo *z, struct object const *pass)
{
	VkPipelineColorBlendAttachmentState const *b = z->pAttachments;
	uint32_t const format = pass && pass->color_attachment >= 0 ? pass->attachments[pass->color_attachment].format : 0;
	if (z->logicOpEnable)
		check_feature(F_LOGIC, "a pipeline with a logic operation");
	if (z->attachmentCount && b->blendEnable)
	{
		if (b->srcColorBlendFactor >= FIRST_DUAL_SOURCE_BLEND_FACTOR ||
			b->dstColorBlendFactor >= FIRST_DUAL_SOURCE_BLEND_FACTOR ||
			b->srcAlphaBlendFactor >= FIRST_DUAL_SOURCE_BLEND_FACTOR ||
			b->dstAlphaBlendFactor >= FIRST_DUAL_SOURCE_BLEND_FACTOR)
			check_feature(F_DUAL_BLEND, "a pipeline that blends with a second color");
		if (format && !(format_uses(format, 0) & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT))
			report("a pipeline blends into a format this card does not blend (%u)", format);
	}
	if (pass && (int)z->attachmentCount != (pass->color_attachment >= 0))
		report("a pipeline's blend states are not as many as its pass's color images");
}

/* Check the resources, limits and enabled features of the first pipeline in the call.
   The watch neither checks nor records any others.
   Return 0 only if a named render pass or shader module is gone. */
static int check_pipeline(const VkGraphicsPipelineCreateInfo *i)
{
	int there;
	uint32_t k;
	pthread_mutex_lock(&watch_lock);
	there = check_there(PASS, i->renderPass, "a pipeline made");
	for (k = 0; k < i->stageCount; k++)
		there &= check_there(MODULE, i->pStages[k].module, "a pipeline made");
	if (i->pVertexInputState)
		check_pipeline_vertex_input(i->pVertexInputState);
	if (i->pRasterizationState)
		check_pipeline_raster(i->pRasterizationState);
	if (i->pDepthStencilState &&
		((VkPipelineDepthStencilStateCreateInfo const *)i->pDepthStencilState)->depthBoundsTestEnable)
		check_feature(F_BOUNDS, "a pipeline with a test of depth bounds");
	if (i->pMultisampleState && i->pMultisampleState->sampleShadingEnable)
		check_feature(F_SAMPLE_SHADING, "a pipeline that shades each sample");
	if (i->pMultisampleState && i->pMultisampleState->alphaToOneEnable)
		check_feature(F_ALPHA_ONE, "a pipeline that sets alpha to one");
	if (i->pViewportState && i->pViewportState->viewportCount > 1)
		check_feature(F_VIEWPORTS, "a pipeline of several viewports");
	if (i->pColorBlendState)
		check_pipeline_blend(i->pColorBlendState, object_find(PASS, i->renderPass));
	pthread_mutex_unlock(&watch_lock);
	return there;
}

EXPORT VkResult vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkGraphicsPipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkPipelineDepthStencilStateCreateInfo const *depth;
	struct object *o, *m;
	double began;
	uint32_t k;
	VkResult r;
	check_driver_data("vkCreateGraphicsPipelines");
	driver_data_make();
	__atomic_add_fetch(&pipelines_asked, 1, __ATOMIC_SEQ_CST);
	FAIL_IF_ASKED(vkCreateGraphicsPipelines);
	if (!check_pipeline(i))
		return REFUSED;
	__atomic_add_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	call_slow("vkCreateGraphicsPipelines");
	driver_compiles(c, i);
	began = milliseconds();
	r = real_vkCreateGraphicsPipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	pipeline_compiled(r, milliseconds() - began);
	__atomic_sub_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	o = object_make(PIPELINE, *p);
	if (i->pVertexInputState && i->pVertexInputState->vertexAttributeDescriptionCount == 1)
	{
		VkPipelineVertexInputStateCreateInfo const *v = i->pVertexInputState;
		VkVertexInputAttributeDescription const *a = v->pVertexAttributeDescriptions;
		if (a->format == PORT_VK_NUMBER_FORMAT)
		{
			o->corner_numbers = 1;
			if (a->binding || a->location || a->offset || v->vertexBindingDescriptionCount != 1 ||
				v->pVertexBindingDescriptions->binding || v->pVertexBindingDescriptions->stride != sizeof(uint32_t) ||
				v->pVertexBindingDescriptions->inputRate != VK_VERTEX_INPUT_RATE_VERTEX)
				report("corner numbers must be one word per vertex at location zero");
		}
	}
	for (k = 0; k < i->stageCount; k++)
		if ((m = object_find(MODULE, i->pStages[k].module)))
		{
			o->bindings |= m->bindings;
			if (m->vertex_outputs)
				o->vertex_outputs = m->vertex_outputs;
		}
	depth = i->pDepthStencilState;
	if (depth)
		o->depth_or_stencil_test = depth->depthTestEnable || depth->stencilTestEnable;
	pipeline_reads_record(o, i);
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT VkResult vkCreateComputePipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkComputePipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkResult r;
	double began;
	struct object *m;
	FAIL_IF_ASKED(vkCreateComputePipelines);
	pthread_mutex_lock(&watch_lock);
	m = object_find(MODULE, i->stage.module);
	if (!m)
		report("a pipeline made: a module that is gone");
	pthread_mutex_unlock(&watch_lock);
	if (!m)
		return REFUSED;
	__atomic_add_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	began = milliseconds();
	r = real_vkCreateComputePipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	pipeline_compiled(r, milliseconds() - began);
	__atomic_sub_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
	pthread_mutex_lock(&watch_lock);
	m = object_find(MODULE, i->stage.module);
	object_make(PIPELINE, *p)->bindings = m ? m->bindings : 0;
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkDestroyPipeline(VkDevice d, VkPipeline p, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	object_drop(PIPELINE, p);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyPipeline(d, p, a);
}
