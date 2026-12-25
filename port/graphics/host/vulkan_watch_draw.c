/* port/graphics/host/vulkan_watch_draw.c: shaders, pipelines, descriptor sets, draws and queries. */

#include "vulkan_watch.h"

/* ---- shaders and pipelines ---- */
static uint64_t bytes_hash(uint64_t mark, void const *bytes, size_t count)
{
	unsigned char const *at = bytes;
	for (; count; count--, at++)
		mark = (mark ^ *at) * 0x100000001b3ull;
	return mark;
}

/* WATCH_CODE: the cache objects of a driver that compiles. An object's bytes:
   the head the interface asks for, then for each pipeline its mark, the mark
   once more with every bit turned, and as many bytes made from it as make 256 */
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
		object_drop(CODE, c);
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
	if (out && has_drawn && pthread_equal(pthread_self(), drawing_thread))
		report("the finished code asked for on the thread that draws");
	if (!getenv("WATCH_CODE"))
		return real_vkGetPipelineCacheData(d, c, size, out);
	if (out)
		call_slow("vkGetPipelineCacheData");
	pthread_mutex_lock(&watch_lock);
	code_bytes_asked += out != NULL;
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

/* a pipeline of a driver that compiles: its rest, or its code in the object */
static void driver_compiles(VkPipelineCache c, const VkGraphicsPipelineCreateInfo *i)
{
	struct codes *codes = (struct codes *)(uintptr_t)c;
	char const *ms = getenv("WATCH_CODE");
	uint64_t mark = 0xcbf29ce484222325ull;
	struct object *m;
	uint32_t k;
	int there;
	if (!ms)
		return;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < i->stageCount; k++)
		if ((m = object_find(MODULE, i->pStages[k].module)))
			mark = bytes_hash(mark, &m->words, sizeof(m->words));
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
		struct timespec rest = { atol(ms) / 1000, atol(ms) % 1000 * 1000000 };
		while (nanosleep(&rest, &rest))
			;
		pthread_mutex_lock(&watch_lock);
		if (codes && !code_in(codes, mark) && codes->count < CODES)
			codes->marks[codes->count++] = mark;
		pthread_mutex_unlock(&watch_lock);
	}
}

EXPORT VkResult vkCreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo *i, const void *a, VkShaderModule *m)
{
	VkResult r;
	struct object *o;
	uint32_t k, stage = 99, parts = 0;
	/* the blocks a shader may write (a buffer's block and its members marked
	   read-only), for the two stages that need a feature to write one */
	uint32_t blocks[8], block_count = 0, read_only[32][2], read_only_count = 0;
	/* the results marked as steps of their own, a bit each */
	uint32_t const names = i->codeSize >= 20 && i->pCode[3] < 0x400000 ? i->pCode[3] : 0;
	uint32_t *own;
	int half = 0;                          /* it has marks of half precision: its steps are the driver's to join */
	FAIL_IF_ASKED(vkCreateShaderModule);
	own = calloc(names / 32 + 1, sizeof(*own));
	if (getenv("WATCH_SHADERS"))
	{
		static int number;
		char name[512];
		FILE *out;
		snprintf(name, sizeof(name), "%s/%d.spv", getenv("WATCH_SHADERS"), __sync_add_and_fetch(&number, 1));
		out = fopen(name, "wb");
		if (out)
		{
			fwrite(i->pCode, 1, i->codeSize, out);
			fclose(out);
		}
	}
	r = real_vkCreateShaderModule(d, i, a, m);
	if (r)
	{
		free(own);
		return r;
	}
	pthread_mutex_lock(&watch_lock);
	o = object_make(MODULE, *m);
	o->words = bytes_hash(0xcbf29ce484222325ull, i->pCode, i->codeSize);
	for (k = 5; k < i->codeSize / 4;)
	{
		uint32_t n = i->pCode[k] >> 16, op = i->pCode[k] & 0xffff;
		if (op == 71 && i->pCode[k + 2] == 33 && i->pCode[k + 3] < 32)
			o->bindings |= 1u << i->pCode[k + 3];
		/* (the decorations come before the first step) */
		if (own && op == 71 && i->pCode[k + 2] == 42 && i->pCode[k + 1] < names)
			own[i->pCode[k + 1] / 32] |= 1u << i->pCode[k + 1] % 32;
		half |= op == 71 && i->pCode[k + 2] == 0;
		if (own && !half && (op == 129 || op == 131 || op == 133 || op == 136 || op == 142 || op == 148) &&
			i->pCode[k + 2] < names &&
			!(own[i->pCode[k + 2] / 32] >> i->pCode[k + 2] % 32 & 1))
			report("a shader's sum, product or quotient that a card may join with another (instruction %u, stage %u)",
				op, stage);
		/* (the one set of instructions the port takes, GLSL.std.450: its FMin, FMax and FClamp) */
		if (op == 12 && (i->pCode[k + 4] == 37 || i->pCode[k + 4] == 40 || i->pCode[k + 4] == 43))
			report("a shader's bound whose answer for no number a card may choose (instruction %u, stage %u)",
				i->pCode[k + 4], stage);
		if (op == 138 || op == 139)
			report("a shader's signed remainder, which a card may answer as it likes below 0 (instruction %u, stage %u)",
				op, stage);
		/* what every card must have: a shader and its input attachments */
		if (option_least && op == 17 && i->pCode[k + 1] != 1 && i->pCode[k + 1] != 40)
			report("a shader that asks for what this card does not have");
		/* the parts passed on: a variable that has a location counts as four */
		if (op == 15)
			stage = i->pCode[k + 1];
		if (op == 59 && ((stage == 0 && i->pCode[k + 3] == 3) || (stage == 4 && i->pCode[k + 3] == 1)))
			parts += 4;
		if (option_least && op == 71 && i->pCode[k + 2] == 30 && i->pCode[k + 3] >= 16)
			report("a location past those this card has");
		/* a capability that is a feature: the device must be opened with it */
		if (op == 17)
		{
			static struct { uint32_t capability; int feature; } const object_table[] = { { 2, F_GEOMETRY },
				{ 3, F_TESSELLATION },
				{ 10, F_FLOAT64 }, { 11, F_INT64 }, { 22, F_INT16 }, { 25, F_GATHER }, { 32, F_CLIP }, { 33, F_CULL },
				{ 34, F_CUBE_ARRAY }, { 35, F_SAMPLE_SHADING }, { 45, F_CUBE_ARRAY }, { 49, F_MORE_FORMATS },
				{ 52, F_SAMPLE_SHADING }, { 57, F_VIEWPORTS } };
			uint32_t t;
			for (t = 0; t < sizeof(object_table) / sizeof(object_table[0]); t++)
				if (object_table[t].capability == i->pCode[k + 1])
					check_feature(object_table[t].feature, "a shader's capability");
			/* (the subgroups' are Vulkan 1.1's) */
			if (i->pCode[k + 1] >= 61 && i->pCode[k + 1] <= 68 && asked_version < VK_API_VERSION_1_1)
				report("a shader reads its subgroup on an instance of Vulkan 1.0");
		}
		/* a compute shader's group: 128 invocations at least on every card */
		if (op == 16 && i->pCode[k + 2] == 17 && n >= 6 &&
			(uint64_t)i->pCode[k + 3] * i->pCode[k + 4] * i->pCode[k + 5] > own_limits.maxComputeWorkGroupInvocations &&
			own_limits.maxComputeWorkGroupInvocations)
			report("a compute shader's group of more invocations than this card runs (%u)",
				i->pCode[k + 3] * i->pCode[k + 4] * i->pCode[k + 5]);
		if (op == 71 && i->pCode[k + 2] == 3 && block_count < 8)
			blocks[block_count++] = i->pCode[k + 1];
		if (op == 72 && i->pCode[k + 3] == 24 && read_only_count < 32)
		{
			read_only[read_only_count][0] = i->pCode[k + 1];
			read_only[read_only_count++][1] = i->pCode[k + 2];
		}
		if (op == 30 && (stage == 0 || stage == 4))
		{
			uint32_t t, member, marked;
			for (t = 0; t < block_count; t++)
				if (blocks[t] == i->pCode[k + 1])
					for (member = 0; member + 2 < n; member++)
					{
						for (marked = 0; marked < read_only_count &&
							!(read_only[marked][0] == blocks[t] && read_only[marked][1] == member);)
							marked++;
						if (marked == read_only_count)
							check_feature(stage ? F_FRAGMENT_STORES : F_VERTEX_STORES,
								"a shader that may write a buffer in this stage");
					}
		}
		k += n ? n : 1;
	}
	if (i->codeSize >= 8 && i->pCode[1] > 0x00010000u && asked_version < VK_API_VERSION_1_1)
		report("a shader of a later SPIR-V than an instance of Vulkan 1.0 takes");
	if (option_least && parts > 64)
		report("more parts from one shader to the next than this card passes");
	pthread_mutex_unlock(&watch_lock);
	free(own);
	return r;
}

EXPORT void vkDestroyShaderModule(VkDevice d, VkShaderModule m, const void *a)
{
	object_drop(MODULE, m);
	real_vkDestroyShaderModule(d, m, a);
}

EXPORT VkResult vkCreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo *i, const void *a,
	VkPipelineLayout *l)
{
	VkPushConstantRange const *pushed = i->pPushConstantRanges;
	uint32_t k;
	FAIL_IF_ASKED(vkCreatePipelineLayout);
	if (i->setLayoutCount > (own_limits.maxBoundDescriptorSets ? own_limits.maxBoundDescriptorSets : 4))
		report("a pipeline layout of more sets than this card binds (%u)", i->setLayoutCount);
	for (k = 0; k < i->pushConstantRangeCount; k++)
		if (pushed[k].offset + pushed[k].size > (own_limits.maxPushConstantsSize ? own_limits.maxPushConstantsSize :
			128))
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
	/* what one stage reads of a set, by kind, against what the card allows a
	   stage (the port's pipelines bind one set) */
	static VkFlags const stages[3] = { 0x1, 0x10, 0x20 };
	uint32_t k, stage;
	FAIL_IF_ASKED(vkCreateDescriptorSetLayout);
	for (stage = 0; stage < 3 && own_limits.maxPerStageDescriptorSamplers; stage++)
	{
		uint32_t samplers = 0, uniforms = 0, storages = 0, sampled = 0, inputs = 0;
		for (k = 0; k < i->bindingCount; k++)
		{
			VkDescriptorSetLayoutBinding const *b = &i->pBindings[k];
			if (!(b->stageFlags & stages[stage]))
				continue;
			samplers += b->descriptorType <= 1 ? b->descriptorCount : 0;
			sampled += b->descriptorType == 1 || b->descriptorType == 2 || b->descriptorType == 4 ? b->descriptorCount : 0;
			uniforms += b->descriptorType == 6 || b->descriptorType == 8 ? b->descriptorCount : 0;
			storages += b->descriptorType == 7 || b->descriptorType == 9 ? b->descriptorCount : 0;
			inputs += b->descriptorType == 10 ? b->descriptorCount : 0;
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
				if (i->pBindings[k].descriptorType <= 10)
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

/* WATCH_NODRAW: the driver's compiler at work, and what stands in for the rest
   of it */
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

VkResult own_counts(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p, VkDeviceSize stride,
	VkFlags flags)
{
	/* (nothing passed; the word after a count says that it is there) */
	uint32_t k, wide = flags & 1 ? 8 : 4;
	memset(p, 0, size);
	for (k = 0; k < n && flags & 4; k++)
		*((unsigned char *)p + (size_t)(k * stride) + wide) = 1;
	return 0;
}

EXPORT VkResult vkCreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n,
	const VkGraphicsPipelineCreateInfo *i, const void *a, VkPipeline *p)
{
	VkResult r;
	double began;
	struct object *o, *m;
	uint32_t k;
	check_driver_data("vkCreateGraphicsPipelines");
	driver_data_make();
	__atomic_add_fetch(&pipelines_asked, 1, __ATOMIC_SEQ_CST);
	FAIL_IF_ASKED(vkCreateGraphicsPipelines);
	{
		/* what it is made from is there, and its state is state the device
		   was opened for */
		int openings_to_refuse;
		pthread_mutex_lock(&watch_lock);
		openings_to_refuse = !check_there(PASS, i->renderPass, "a pipeline made");
		for (k = 0; k < i->stageCount; k++)
			openings_to_refuse |= !check_there(MODULE, i->pStages[k].module, "a pipeline made");
		if (i->pVertexInputState)
		{
			/* the corners' buffers and what is read of them: 16 of each, a
			   stride of 2048 and a place of 2047 on every card */
			VkPipelineVertexInputStateCreateInfo const *v = i->pVertexInputState;
			uint32_t const most[4] = { own_limits.maxVertexInputBindings ? own_limits.maxVertexInputBindings : 16,
				own_limits.maxVertexInputAttributes ? own_limits.maxVertexInputAttributes : 16,
				own_limits.maxVertexInputBindingStride ? own_limits.maxVertexInputBindingStride : 2048,
				own_limits.maxVertexInputAttributeOffset ? own_limits.maxVertexInputAttributeOffset : 2047 };
			int past = v->vertexBindingDescriptionCount > most[0] || v->vertexAttributeDescriptionCount > most[1];
			for (k = 0; k < v->vertexBindingDescriptionCount && !past; k++)
				past = v->pVertexBindingDescriptions[k].binding >= most[0] || v->pVertexBindingDescriptions[k].stride > most[2];
			for (k = 0; k < v->vertexAttributeDescriptionCount && !past; k++)
				past = v->pVertexAttributeDescriptions[k].location >= most[1] ||
					v->pVertexAttributeDescriptions[k].binding >= most[0] || v->pVertexAttributeDescriptions[k].offset > most[3];
			if (past)
				report("a pipeline reads its corners past what this card takes (%u buffers of %u, %u parts of %u)",
					v->vertexBindingDescriptionCount, most[0], v->vertexAttributeDescriptionCount, most[1]);
		}
		if (i->pRasterizationState)
		{
			VkPipelineRasterizationStateCreateInfo const *z = i->pRasterizationState;
			if (z->depthClampEnable)
				check_feature(F_CLAMP, "a pipeline that holds depths at the range's ends");
			if (z->polygonMode)
				check_feature(F_NOT_SOLID, "a pipeline that draws edges or corners alone");
			if (z->depthBiasEnable && z->depthBiasClamp != 0.0f)
				check_feature(F_BIAS_CLAMP, "a pipeline with a limit to its depth bias");
			if (z->lineWidth != 1.0f)
				check_feature(F_WIDE, "a pipeline with wide lines");
		}
		if (i->pDepthStencilState && ((VkPipelineDepthStencilStateCreateInfo const *)i->pDepthStencilState)->depthBoundsTestEnable)
			check_feature(F_BOUNDS, "a pipeline with a test of depth bounds");
		if (i->pMultisampleState && i->pMultisampleState->sampleShadingEnable)
			check_feature(F_SAMPLE_SHADING, "a pipeline that shades each sample");
		if (i->pMultisampleState && i->pMultisampleState->alphaToOneEnable)
			check_feature(F_ALPHA_ONE, "a pipeline that sets alpha to one");
		if (i->pViewportState && i->pViewportState->viewportCount > 1)
			check_feature(F_VIEWPORTS, "a pipeline of several viewports");
		if (i->pColorBlendState)
		{
			VkPipelineColorBlendStateCreateInfo const *z = i->pColorBlendState;
			struct object *pass = object_find(PASS, i->renderPass);
			if (z->logicOpEnable)
				check_feature(F_LOGIC, "a pipeline with a logic operation");
			if ((z->flags & 1) && !order_on)
				report("a pipeline reads its target in the order drawn, an extension the device was not opened with");
			if (z->attachmentCount && z->pAttachments->blendEnable)
			{
				VkPipelineColorBlendAttachmentState const *b = z->pAttachments;
				if (b->srcColorBlendFactor >= 15 || b->dstColorBlendFactor >= 15 || b->srcAlphaBlendFactor >= 15 ||
					b->dstAlphaBlendFactor >= 15)
					check_feature(F_DUAL_BLEND, "a pipeline that blends with a second colour");
				if (pass && pass->colour >= 0 && !(format_uses(pass->attachments[pass->colour].format, 0) & 0x100))
					report("a pipeline blends into a format this card does not blend (%u)",
						pass->attachments[pass->colour].format);
			}
			if (pass && (int)z->attachmentCount != (pass->colour >= 0))
				report("a pipeline's blend states are not as many as its pass's colour images");
		}
		pthread_mutex_unlock(&watch_lock);
		if (openings_to_refuse)
			return -3;
	}
	__atomic_add_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	call_slow("vkCreateGraphicsPipelines");
	driver_compiles(c, i);
	began = milliseconds();
	r = real_vkCreateGraphicsPipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	pipeline_compiled(r, milliseconds() - began);
	__atomic_sub_fetch(&threads_in_driver, 1, __ATOMIC_SEQ_CST);
	if (r)
		return r;
	if (option_least && i->pRasterizationState && (i->pRasterizationState->depthClampEnable ||
		i->pRasterizationState->polygonMode || i->pRasterizationState->depthBiasClamp != 0.0f ||
		i->pRasterizationState->lineWidth != 1.0f))
		report("a pipeline that needs a feature this card does not have");
	pthread_mutex_lock(&watch_lock);
	o = object_make(PIPELINE, *p);
	for (k = 0; k < i->stageCount; k++)
		if ((m = object_find(MODULE, i->pStages[k].module)))
			o->bindings |= m->bindings;
	if (i->pDepthStencilState)
	{
		VkPipelineDepthStencilStateCreateInfo const *z = i->pDepthStencilState;
		o->depth_test = z->depthTestEnable || z->stencilTestEnable;
	}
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
		return -3;
	began = milliseconds();
	r = real_vkCreateComputePipelines(d, getenv("WATCH_CODE") ? VK_NULL_HANDLE : c, n, i, a, p);
	pipeline_compiled(r, milliseconds() - began);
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

EXPORT void vkCmdBindPipeline(VkCommandBuffer c, uint32_t point, VkPipeline p)
{
	struct object *o = object_find(PIPELINE, p);
	ENTER_BUFFER(vkCmdBindPipeline);
	if (!o)
	{
		report("a pipeline bound that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	if (point)
		compute_pipeline = o;
	else
	{
		bound.pipeline = o;
		bound.state |= S_PIPELINE;
	}
	real_vkCmdBindPipeline(c, point, p);
	LEAVE;
}

EXPORT void vkCmdBindVertexBuffers(VkCommandBuffer c, uint32_t f, uint32_t n, const VkBuffer *b,
	const VkDeviceSize *at)
{
	struct object *o;
	pthread_mutex_lock(&watch_lock);
	o = object_find(BUFFER, b[0]);
	if (!o)
		report("a buffer of corners bound that is gone");
	else if (!(o->usage & 0x80))
		report("a buffer of corners bound that was not made for it");
	object_use(o);
	check_in_memory(o);
	pthread_mutex_unlock(&watch_lock);
	if (!o)
		return;
	real_vkCmdBindVertexBuffers(c, f, n, b, at);
}

EXPORT void vkCmdSetViewport(VkCommandBuffer c, uint32_t f, uint32_t n, const VkViewport *v)
{
	float const most = 4096.0f;                /* (what every card takes) */
	if (v->width <= 0 || v->width > most || v->height == 0 || v->height > most || v->x < -2 * most ||
		v->y < -2 * most || v->x + v->width > 2 * most - 1 || v->y + v->height > 2 * most - 1 || v->minDepth < 0 ||
		v->maxDepth > 1)
		report("a viewport past what every card takes");
	bound.state |= S_VIEWPORT;
	real_vkCmdSetViewport(c, f, n, v);
}

EXPORT void vkCmdSetScissor(VkCommandBuffer c, uint32_t f, uint32_t n, const VkRect2D *s)
{
	if (s->offset.x < 0 || s->offset.y < 0)
		report("a scissor below 0");
	bound.state |= S_SCISSOR;
	real_vkCmdSetScissor(c, f, n, s);
}

EXPORT void vkCmdSetBlendConstants(VkCommandBuffer c, const float *b)
{
	bound.state |= S_BLEND;
	real_vkCmdSetBlendConstants(c, b);
}

EXPORT void vkCmdSetStencilCompareMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_COMPARE;
	real_vkCmdSetStencilCompareMask(c, f, m);
}

EXPORT void vkCmdSetStencilWriteMask(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_WRITE;
	real_vkCmdSetStencilWriteMask(c, f, m);
}

EXPORT void vkCmdSetStencilReference(VkCommandBuffer c, VkFlags f, uint32_t m)
{
	bound.state |= S_REFERENCE;
	real_vkCmdSetStencilReference(c, f, m);
}

static void check_set_reads(struct object *set, uint32_t bindings, uint32_t stage)
{
	int k;
	if (!set)
		return;
	object_use(set);
	for (k = 0; k < 8; k++)
	{
		struct slot *s = &set->slots[k];
		struct object *o;
		if (!(bindings & (1u << k)))
			continue;
		if (!s->type && !s->view && !s->buffer)
		{
			report("a draw reads binding %d of a set, which nothing was written to", k);
			continue;
		}
		if (s->type == 1 || s->type == 10)
		{
			struct object *v = object_still(VIEW, s->view, s->serial),
				*sampler = object_still(SAMPLER, s->sampler, s->sampler_serial);
			if (!v)
			{
				report("a draw reads a view that is gone (binding %d)", k);
				continue;
			}
			o = image_of_view(s->view);
			if (!o)
			{
				report("a draw reads an image that is gone (binding %d)", k);
				continue;
			}
			if (s->type == 1 && s->sampler && !sampler)
				report("a draw reads through a sampler that is gone (binding %d)", k);
			if (sampler && sampler->linear && !(format_uses(o->format, o->linear) & 0x1000))
				report("a draw reads a format through a filter that this card does not filter (%u)", o->format);
			if (!o->written)
				report("a draw reads an image that nothing was written to, or whose content a change of layout gave up");
			object_use(sampler);
			if (o->layout != s->layout)
				report("a draw reads a %s in layout %u as %u", image_name(o), o->layout, s->layout);
			access_check(o, 0x80, s->type == 10 ? 0x10 : 0x20, 0, 0, ~0ull,
				s->type == 10 ? "a shader reads the target" : "a shader reads it");
			if (s->type == 1 && in_pass && pass_now && framebuffer_now)
			{
				int at;
				for (at = 0; at < framebuffer_now->view_count; at++)
					if (image_of_view(framebuffer_now->views[at]) == o)
						report("a draw reads the image it draws into as a texture");
			}
		}
		else
		{
			o = object_still(BUFFER, s->buffer, s->serial);
			if (!o)
			{
				report("a draw reads a buffer that is gone (binding %d)", k);
				continue;
			}
			object_use(o);
			if (stage == 0x800)
				continue;
			access_check(o, stage, 0x20, 0, s->offset, s->range == ~0ull ? o->size : s->offset + s->range,
				"a shader reads it");
		}
	}
}

EXPORT void vkCmdDraw(VkCommandBuffer c, uint32_t n, uint32_t in, uint32_t f, uint32_t fi)
{
	int lacking;
	ENTER_BUFFER(vkCmdDraw);
	if (!in_pass)
		report("a draw outside a pass");
	/* (a set only where the pipeline's shaders read one) */
	lacking = ~bound.state & (S_VIEWPORT | S_SCISSOR | S_PIPELINE |
		(bound.pipeline && bound.pipeline->bindings ? S_SET : 0));
	if (lacking)
		report("a draw with state never set in its command buffer (%x)", lacking);
	if (bound.pipeline)
		check_set_reads(bound.set, bound.pipeline->bindings, 0x88);
	if (pass_now && framebuffer_now)
	{
		if (pass_now->colour >= 0)
			access_check(image_of_view(framebuffer_now->views[pass_now->colour]), 0x400, 0x100, 1, 0, ~0ull, "a draw");
		if (pass_now->deep >= 0 && bound.pipeline && bound.pipeline->depth_test)
			access_check(image_of_view(framebuffer_now->views[pass_now->deep]), 0x300, 0x400, 1, 0, ~0ull,
				"a draw's depth");
	}
	real_vkCmdDraw(c, n, in, f, fi);
	LEAVE;
}

EXPORT void vkCmdDispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z)
{
	int k;
	ENTER_BUFFER(vkCmdDispatch);
	check_outside_pass("a dispatch");
	if (families_played && !family_computes[family_open])
		report("a dispatch on a queue that runs no compute shaders");
	if (x > 65535 || y > 65535 || z > 65535)
		report("a dispatch of over 65535 groups");
	if (!compute_pipeline)
	{
		report("a dispatch with no pipeline bound, or one that is gone");
		LEAVE;
		return;
	}
	object_use(compute_pipeline);
	if (compute_set && compute_pipeline)
	{
		object_use(compute_set);
		for (k = 0; k < 8; k++)
			if ((compute_pipeline->bindings & (1u << k)) && compute_set->slots[k].type == 7)
			{
				struct slot *s = &compute_set->slots[k];
				struct object *o = object_find(BUFFER, s->buffer);
				if (o)
					access_check(o, 0x800, 0x60, 1, s->offset, s->range == ~0ull ? o->size : s->offset + s->range,
						"a compute shader's reads and writes");
			}
	}
	real_vkCmdDispatch(c, x, y, z);
	LEAVE;
}

EXPORT void vkCmdPushConstants(VkCommandBuffer c, VkPipelineLayout l, VkFlags s, uint32_t o, uint32_t n,
	const void *p)
{
	if (o + n > 128)
		report("over 128 bytes of push constants");
	real_vkCmdPushConstants(c, l, s, o, n, p);
}

/* ---- descriptor sets ---- */
EXPORT VkResult vkCreateSampler(VkDevice d, const VkSamplerCreateInfo *i, const void *a, VkSampler *s)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateSampler);
	if (i->anisotropyEnable)
	{
		check_feature(F_ANISOTROPY, "a sampler that reads along a slant");
		if (i->maxAnisotropy > own_limits.maxSamplerAnisotropy && own_limits.maxSamplerAnisotropy != 0.0f)
			report("a sampler of more reads along a slant than this card makes");
	}
	r = real_vkCreateSampler(d, i, a, s);
	if (!r)
	{
		pthread_mutex_lock(&watch_lock);
		object_make(SAMPLER, *s)->linear = i->magFilter == 1 || i->minFilter == 1;
		if (++samplers_live == (own_limits.maxSamplerAllocationCount ? own_limits.maxSamplerAllocationCount : 4000) +
			1ul)
			report("more samplers at once than this card makes (%lu)", samplers_live - 1);
		pthread_mutex_unlock(&watch_lock);
	}
	return r;
}

EXPORT void vkDestroySampler(VkDevice d, VkSampler s, const void *a)
{
	if (s && object_find(SAMPLER, s))
		samplers_live--;
	object_drop(SAMPLER, s);
	real_vkDestroySampler(d, s, a);
}

EXPORT VkResult vkCreateDescriptorPool(VkDevice d, const VkDescriptorPoolCreateInfo *i, const void *a,
	VkDescriptorPool *p)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateDescriptorPool);
	r = real_vkCreateDescriptorPool(d, i, a, p);
	if (!r)
	{
		/* the room it was made with: so many sets, so many descriptors of
		   each type. The software driver gives sets past it; a card says no,
		   and by Vulkan 1.0 alone what happens then is not defined at all */
		struct object *o;
		uint32_t k;
		pthread_mutex_lock(&watch_lock);
		o = object_make(POOL, *p);
		o->held_most[11] = i->maxSets;
		for (k = 0; k < i->poolSizeCount; k++)
			if (i->pPoolSizes[k].type <= 10)
				o->held_most[i->pPoolSizes[k].type] += i->pPoolSizes[k].descriptorCount;
		pthread_mutex_unlock(&watch_lock);
	}
	return r;
}

static void pool_empty(VkDescriptorPool p, char const *what)
{
	int i;
	for (i = 0; i < 65536; i++)
	{
		struct object **at = &object_table[i];
		while (*at)
		{
			struct object *o = *at;
			if (o->kind == SET && o->pool == p)
			{
				struct object *const of = object_find(POOL, p);
				uint32_t type;
				for (type = 0; of && type < 12; type++)
					of->held[type] -= of->held[type] < o->held[type] ? of->held[type] : o->held[type];
				if (o->used > submission_finished)
					report("%s while commands use its sets", what);
				if (bound.set == o)
					bound.set = NULL;
				*at = o->next;
				free(o);
			}
			else
				at = &o->next;
		}
	}
}

EXPORT void vkDestroyDescriptorPool(VkDevice d, VkDescriptorPool p, const void *a)
{
	pthread_mutex_lock(&watch_lock);
	pool_empty(p, "a set pool destroyed");
	object_drop(POOL, p);
	pthread_mutex_unlock(&watch_lock);
	real_vkDestroyDescriptorPool(d, p, a);
}

EXPORT VkResult vkResetDescriptorPool(VkDevice d, VkDescriptorPool p, VkFlags f)
{
	FAIL_IF_ASKED(vkResetDescriptorPool);
	pthread_mutex_lock(&watch_lock);
	pool_empty(p, "a set pool emptied");
	pthread_mutex_unlock(&watch_lock);
	return real_vkResetDescriptorPool(d, p, f);
}

EXPORT VkResult vkAllocateDescriptorSets(VkDevice d, const VkDescriptorSetAllocateInfo *i, VkDescriptorSet *s)
{
	VkResult r;
	uint32_t k;
	FAIL_IF_ASKED(vkAllocateDescriptorSets);
	{
		/* the pool has room for them: sets, and descriptors of each type */
		struct object *pool, *layout;
		uint32_t wanted[12] = { 0 }, type;
		int full = 0;
		pthread_mutex_lock(&watch_lock);
		pool = object_find(POOL, i->descriptorPool);
		if (!pool)
			report("sets asked of a pool that is gone");
		for (k = 0; k < i->descriptorSetCount; k++)
		{
			wanted[11]++;
			if (!(layout = object_find(LAYOUT, i->pSetLayouts[k])))
				report("a set asked for with a layout that is gone");
			for (type = 0; layout && type < 11; type++)
				wanted[type] += layout->held[type];
		}
		for (type = 0; pool && type < 12; type++)
			if (wanted[type] && pool->held[type] + wanted[type] > pool->held_most[type])
			{
				if (!full)
					report(type == 11 ? "a set asked of a pool that has no room for one more (made for %u)" :
						"a set asked of a pool that has no room for its descriptors (made for %u of that type)",
						pool->held_most[type]);
				full = 1;
			}
		pthread_mutex_unlock(&watch_lock);
		if (!pool)
			return -3;
		if (full)
			return -1000069000;          /* the pool is out of memory, as a card says */
	}
	r = real_vkAllocateDescriptorSets(d, i, s);
	pthread_mutex_lock(&watch_lock);
	for (k = 0; !r && k < i->descriptorSetCount; k++)
	{
		struct object *const o = object_make(SET, s[k]), *const pool = object_find(POOL, i->descriptorPool);
		struct object *const layout = object_find(LAYOUT, i->pSetLayouts[k]);
		uint32_t type;
		o->pool = i->descriptorPool;
		o->held[11] = 1;
		for (type = 0; layout && type < 11; type++)
			o->held[type] = layout->held[type];
		for (type = 0; pool && type < 12; type++)
			pool->held[type] += o->held[type];
	}
	pthread_mutex_unlock(&watch_lock);
	return r;
}

EXPORT void vkUpdateDescriptorSets(VkDevice d, uint32_t n, const VkWriteDescriptorSet *w, uint32_t cn, const void *cp)
{
	uint32_t k;
	int openings_to_refuse = 0;
	pthread_mutex_lock(&watch_lock);
	for (k = 0; k < n; k++)
	{
		/* (what is written into a set is there, and made for it) */
		struct object *o = object_find(SET, w[k].dstSet), *named;
		if (!o)
		{
			report("a set written that is gone");
			openings_to_refuse = 1;
		}
		if (w[k].pImageInfo && (w[k].descriptorType <= 2 || w[k].descriptorType == 10))
		{
			named = object_find(VIEW, w[k].pImageInfo->imageView);
			if (w[k].descriptorType != 0 && (!named || !object_still(IMAGE, named->of, named->of_serial)))
			{
				report("a set written with %s that is gone", named ? "a view of an image" : "a view");
				openings_to_refuse = 1;
			}
			else if (w[k].descriptorType != 0)
			{
				struct object *image = object_find(IMAGE, named->of);
				uint32_t const layout = w[k].pImageInfo->imageLayout;
				if (!(image->usage & (w[k].descriptorType == 10 ? 0x80 : 0x4)))
					report("a set written with an image that was not made to be read so (uses %x)", image->usage);
				if (layout != 1 && layout != 4 && layout != 5)
					report("a set written with an image to be read in a layout that is not for reading (%u)", layout);
			}
			if (w[k].descriptorType <= 1 && !check_there(SAMPLER, w[k].pImageInfo->sampler, "a set written"))
				openings_to_refuse = 1;
		}
		else if (w[k].pBufferInfo && w[k].descriptorType >= 6 && w[k].descriptorType <= 9)
		{
			named = object_find(BUFFER, w[k].pBufferInfo->buffer);
			if (!named)
			{
				report("a set written with a buffer that is gone");
				openings_to_refuse = 1;
			}
			else
			{
				if (!(named->usage & (w[k].descriptorType == 6 || w[k].descriptorType == 8 ? 0x10 : 0x20)))
					report("a set written with a buffer that was not made to be read so (uses %x)", named->usage);
				if (w[k].pBufferInfo->offset >= named->size || (w[k].pBufferInfo->range != ~(VkDeviceSize)0 &&
					w[k].pBufferInfo->offset + w[k].pBufferInfo->range > named->size))
					report("a set written with a part of a buffer past its end");
			}
		}
	}
	if (openings_to_refuse)
	{
		pthread_mutex_unlock(&watch_lock);
		return;
	}
	for (k = 0; k < n; k++)
	{
		struct object *o = object_find(SET, w[k].dstSet);
		struct slot *s;
		if (!o || w[k].dstBinding >= 8)
			continue;
		if (o->used > submission_finished)
			report("a set written while commands use it");
		s = &o->slots[w[k].dstBinding];
		s->type = w[k].descriptorType;
		if (w[k].pImageInfo && (s->type == 1 || s->type == 10))
		{
			struct object *named = object_find(VIEW, w[k].pImageInfo->imageView);
			s->view = w[k].pImageInfo->imageView;
			s->layout = w[k].pImageInfo->imageLayout;
			s->serial = named ? named->serial : 0;
			s->sampler = s->type == 1 ? w[k].pImageInfo->sampler : 0;
			named = s->sampler ? object_find(SAMPLER, s->sampler) : NULL;
			s->sampler_serial = named ? named->serial : 0;
		}
		else if (w[k].pBufferInfo)
		{
			struct object *named = object_find(BUFFER, w[k].pBufferInfo->buffer);
			s->buffer = w[k].pBufferInfo->buffer;
			s->serial = named ? named->serial : 0;
			s->offset = w[k].pBufferInfo->offset;
			s->range = w[k].pBufferInfo->range;
			if (s->offset % 256)
				report("a %s buffer's place in a set is no multiple of 256 (what a card may ask)",
					s->type == 6 ? "uniform" : "storage");
			if (s->type == 6 && s->range > 16384)
				report("a uniform buffer over 16384 bytes");
			if (s->type == 7 && s->range != ~0ull && s->range > 134217728)
				report("a storage buffer over 128 MB");
		}
	}
	pthread_mutex_unlock(&watch_lock);
	real_vkUpdateDescriptorSets(d, n, w, cn, cp);
}

EXPORT void vkCmdBindDescriptorSets(VkCommandBuffer c, uint32_t point, VkPipelineLayout l, uint32_t f, uint32_t n,
	const VkDescriptorSet *s, uint32_t dn, const uint32_t *dp)
{
	struct object *o = object_find(SET, s[0]);
	ENTER_BUFFER(vkCmdBindDescriptorSets);
	if (!o)
		report("a set bound that is gone");
	object_use(o);
	if (point)
		compute_set = o;
	else
	{
		uint32_t k, filled = 0;
		bound.set = o;
		bound.state |= S_SET;
		for (k = 0; o && k < 8; k++)
			filled += o->slots[k].type == 1 && object_still(VIEW, o->slots[k].view, o->slots[k].serial);
		if (o && filled < o->held[1])
			report("a set bound with a texture's place empty (Mesa 22's software driver ends the program at one)");
	}
	if (dn)
	{
		uint32_t k;
		for (k = 0; k < dn; k++)
			if (dp[k] % 256)
				report("a buffer's place given with a set is no multiple of 256 (what a card may ask)");
	}
	real_vkCmdBindDescriptorSets(c, point, l, f, n, s, dn, dp);
	LEAVE;
}

/* ---- queries ---- */
EXPORT VkResult vkCreateQueryPool(VkDevice d, const VkQueryPoolCreateInfo *i, const void *a, VkQueryPool *q)
{
	VkResult r;
	FAIL_IF_ASKED(vkCreateQueryPool);
	r = real_vkCreateQueryPool(d, i, a, q);
	if (!r)
		object_make(QUERIES, *q)->size = i->queryCount;
	return r;
}

EXPORT void vkDestroyQueryPool(VkDevice d, VkQueryPool q, const void *a)
{
	object_drop(QUERIES, q);
	real_vkDestroyQueryPool(d, q, a);
}

EXPORT void vkCmdResetQueryPool(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n)
{
	struct object *o = object_find(QUERIES, q);
	uint32_t k;
	ENTER_BUFFER(vkCmdResetQueryPool);
	check_outside_pass("a query's reset");
	if (!o || (uint64_t)f + n > o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	for (k = 0; o && k < n && f + k < 4096; k++)
		o->query[f + k] = 1;
	real_vkCmdResetQueryPool(c, q, f, n);
	LEAVE;
}

EXPORT void vkCmdBeginQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k, VkFlags f)
{
	struct object *o = object_find(QUERIES, q);
	ENTER_BUFFER(vkCmdBeginQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	if (f & 1)
		check_feature(F_PRECISE, "an exact count of pixels");
	object_use(o);
	/* (its count would say only whether any pixel passed) */
	if (option_least)
		report("a count of pixels asked of a card that has no exact one");
	if (!in_pass)
		report("a query begun outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 1)
			report("a query begun that was not taken back first");
		o->query[k] = 2;
	}
	real_vkCmdBeginQuery(c, q, k, f);
	LEAVE;
}

EXPORT void vkCmdEndQuery(VkCommandBuffer c, VkQueryPool q, uint32_t k)
{
	struct object *o = object_find(QUERIES, q);
	ENTER_BUFFER(vkCmdEndQuery);
	if (!o || k >= o->size)
	{
		report(o ? "a query past its pool's count" : "a query of a pool that is gone");
		LEAVE;
		return;
	}
	object_use(o);
	if (!in_pass)
		report("a query ended outside a pass");
	if (o && k < 4096)
	{
		if (o->query[k] != 2)
			report("a query ended that was not begun");
		o->query[k] = 3;
	}
	real_vkCmdEndQuery(c, q, k);
	LEAVE;
}

EXPORT VkResult vkGetQueryPoolResults(VkDevice d, VkQueryPool q, uint32_t f, uint32_t n, size_t size, void *p,
	VkDeviceSize stride, VkFlags flags)
{
	FAIL_IF_ASKED(vkGetQueryPoolResults);
	FAIL_IF_LOST();
	if (flags & 2)
	{
		pthread_mutex_lock(&watch_lock);
		submissions_let_go();
		pthread_mutex_unlock(&watch_lock);
	}
	return real_vkGetQueryPoolResults(d, q, f, n, size, p, stride, flags);
}

EXPORT void vkCmdCopyQueryPoolResults(VkCommandBuffer c, VkQueryPool q, uint32_t f, uint32_t n, VkBuffer b,
	VkDeviceSize at, VkDeviceSize stride, VkFlags flags)
{
	struct object *o = object_find(QUERIES, q), *into = object_find(BUFFER, b);
	ENTER_BUFFER(vkCmdCopyQueryPoolResults);
	check_outside_pass("a query's copy");
	if (!o || !into || (uint64_t)f + n > o->size)
	{
		report(!o ? "a query of a pool that is gone" : !into ? "a copy: a buffer that is gone" :
			"a query past its pool's count");
		LEAVE;
		return;
	}
	if (!(into->usage & 0x2))
		report("a query's copy into a buffer that was not made for it");
	object_use(o);
	access_check(object_find(BUFFER, b), 0x1000, 0x1000, 1, at, at + stride * n, "a query's copy into it");
	real_vkCmdCopyQueryPoolResults(c, q, f, n, b, at, stride, flags);
	LEAVE;
}
