"""Test the quiet card, a stand-in Vulkan library that accepts draws without drawing.
quiet_card exercises the Linux library. quiet_card_windows checks the Windows exports."""
import os
import re
import subprocess

from measure import builds, folders
from tests.common import check, compiled, have, read, scratch
from tests.sampled import FIXED_32

# A C program that loads the library named by its last argument. It asks the
# card what the Vulkan path asks one before it opens it (port_vk_ordered_ask in
# port/graphics/vulkan/device.h) and prints "ordered" with the two answers.
# Then it gives the card one texture, one depth and one stencil of 64 by 32
# texels. The card's log has their bytes at the end.
CARD_PROGRAM = r"""
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "graphics/vulkan_api.h"
static VkImage image_of(void *card, uint32_t format)
{
	VkResult (*make)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *) =
		(VkResult (*)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *))dlsym(card, "vkCreateImage");
	VkImageCreateInfo info;
	VkImage image = 0;
	memset(&info, 0, sizeof(info));
	info.format = format;
	info.extent.width = 64;
	info.extent.height = 32;
	info.extent.depth = info.mipLevels = info.arrayLayers = 1;
	make(NULL, &info, NULL, &image);
	return image;
}
static void give(void *card, VkImage image, VkFlags part)
{
	void (*copy)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *) =
		(void (*)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *))dlsym(card,
			"vkCmdCopyBufferToImage");
	VkBufferImageCopy region;
	memset(&region, 0, sizeof(region));
	region.imageSubresource.aspectMask = part;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = 64;
	region.imageExtent.height = 32;
	region.imageExtent.depth = 1;
	copy(NULL, 0, image, 0, 1, &region);
}
int main(int argc, char **argv)
{
	void *card = dlopen(argv[argc - 1], RTLD_NOW);
	VkResult (*version_of)(uint32_t *);
	void (*features_of)(VkPhysicalDevice, port_vk_physical_device_features2 *);
	VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT reads;
	port_vk_physical_device_features2 features;
	VkImage depth;
	uint32_t version = 0;
	if (!card)
		return 2;
	version_of = (VkResult (*)(uint32_t *))dlsym(card, "vkEnumerateInstanceVersion");
	features_of = (void (*)(VkPhysicalDevice, port_vk_physical_device_features2 *))dlsym(card, "vkGetPhysicalDeviceFeatures2");
	memset(&features, 0, sizeof(features));
	memset(&reads, 0, sizeof(reads));
	features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
	features.pNext = &reads;
	reads.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT;
	if (version_of && features_of && version_of(&version) == VK_SUCCESS && version >= VK_API_VERSION_1_1)
		features_of(NULL, &features);
	printf("ordered %u %u\n", (unsigned)reads.rasterizationOrderColorAttachmentAccess,
		(unsigned)reads.rasterizationOrderDepthAttachmentAccess);
	give(card, image_of(card, VK_FORMAT_R32G32B32A32_SINT), VK_IMAGE_ASPECT_COLOR_BIT);
	depth = image_of(card, VK_FORMAT_D24_UNORM_S8_UINT);
	give(card, depth, VK_IMAGE_ASPECT_DEPTH_BIT);
	give(card, depth, VK_IMAGE_ASPECT_STENCIL_BIT);
	return 0;
}
"""


def vulkan_calls():
    """Every call the Vulkan path requires of its loader, by the path's own list."""
    return set(re.findall(r"^\s*X\((vk\w+),", read(os.path.join(folders.ROOT, "port", "graphics", "vulkan_api.h")), re.M))


def quiet_card():
    """Check that the quiet card builds and exports every required Vulkan call."""
    try:
        folder = builds.build_quiet_card(scratch("quiet-card"))
    except SystemExit as e:
        check("the quiet card builds", False, str(e)[-300:])
        return
    exports = subprocess.run(["nm", "-D", "--defined-only", os.path.join(folder, "libvulkan.so.1")], capture_output=True,
                             text=True)
    calls = vulkan_calls()
    missing = sorted(calls - set(line.split()[-1] for line in exports.stdout.splitlines() if line.strip()))
    check("the quiet card builds, and has every call the Vulkan path asks its loader for",
          exports.returncode == 0 and len(calls) > 80 and not missing,
          "exit %d, %d calls, missing %s" % (exports.returncode, len(calls), missing[:8]))
    program = compiled("speed_card", CARD_PROGRAM, *FIXED_32, "-I" + os.path.join(folders.ROOT, "port"), "-ldl")
    if not program:
        return
    log = os.path.join(folder, "calls.tsv")
    runs = [subprocess.run([program, os.path.join(folder, "libvulkan.so.1")], env=dict(os.environ, QUIET_LOG=log, **more),
                           capture_output=True, text=True) for more in ({}, {"QUIET_ORDER": "1"})]
    check("the quiet card: no ordered reads, and with QUIET_ORDER the way the Vulkan path asks for them",
          [(p.returncode, p.stdout.strip()) for p in runs] == [(0, "ordered 0 0"), (0, "ordered 1 1")], runs)
    # a texel of the texture has 16 bytes, a depth 4 and a stencil 1
    given = re.search(r"^bytes copied to images\t(\d+)$", read(log), re.M)
    check("the quiet card's log: the bytes of a texture, a depth and a stencil",
          given and int(given.group(1)) == 64 * 32 * (16 + 4 + 1), given and given.group(1))


def quiet_card_windows():
    """The same card for the Windows program, made with LLVM's tools alone; nothing runs it here."""
    tools = ("lld-link", "llvm-dlltool", "llvm-nm", "llvm-readobj")
    missing = [name for name in tools if not have(builds.llvm_tool(name))]
    if missing:
        print("speed test: skipping the quiet card for Windows, missing %s" % ", ".join(missing))
        return
    folder = scratch("quiet-card-windows")
    try:
        builds.build_quiet_card_windows(folder)
    except SystemExit as e:
        check("the quiet card builds for Windows", False, str(e)[-300:])
        return
    exports = subprocess.run([builds.llvm_tool("llvm-readobj"), "--coff-exports", os.path.join(folder, "vulkan-1.dll")],
                             capture_output=True, text=True)
    calls = vulkan_calls()
    missing = sorted(calls - set(re.findall(r"^\s*Name: (vk\w+)$", exports.stdout, re.M)))
    check("the quiet card builds for Windows, with every call under its plain name",
          exports.returncode == 0 and len(calls) > 80 and not missing,
          "exit %d, %d calls, missing %s" % (exports.returncode, len(calls), missing[:8]))
