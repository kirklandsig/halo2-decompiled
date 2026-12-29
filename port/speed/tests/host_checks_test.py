"""Check parts of the speed tools without running the game: how test.py stops when a tool or a build is missing,
the reader of the sampler's file, and the calls of the quiet card, a stand-in graphics card that draws nothing.

    python3 -B port/speed/tests/host_checks_test.py
"""
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

SPEED = Path(__file__).resolve().parents[1]
ROOT = SPEED.parents[1]


def temporary_build_folder():
    """A temporary folder in build/, which is made if it is not there. For a with statement."""
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    return tempfile.TemporaryDirectory(dir=build)


class HostChecks(unittest.TestCase):
    def test_missing_arm_tools(self):
        """test.py --arm stops with the names of the missing tools, and looks for them only once."""
        runner = runpy.run_path(str(SPEED / "test.py"))
        with patch.object(runner["programs"], "lacks_arm", return_value="missing: qemu-aarch64") as probe, \
                patch.object(sys, "argv", ["test.py", "--arm"]), self.assertRaises(SystemExit) as error:
            runner["main"]()
        probe.assert_called_once_with()
        self.assertEqual(str(error.exception),
                         "speed test: --arm: missing: qemu-aarch64 (port/compat/not_x86/README.md names the packages)")

    def test_missing_sample_program(self):
        """Both tables stop after the compiler reports failure, even when the failure is cached."""
        runner = runpy.run_path(str(SPEED / "test.py"))
        sampled = runner["sampled"]
        sampled.known_program.cache_clear()
        self.addCleanup(sampled.known_program.cache_clear)
        with patch.object(sampled, "compiled", return_value=None) as build:
            runner["run_table"].main_table()
            runner["other_tables"].lines()
        build.assert_called_once()

    def test_sample_header(self):
        """Reject a truncated or foreign header, but accept a header with no samples."""
        common = runpy.run_path(str(SPEED / "test.py"))["common"]
        files = common.run_files
        with temporary_build_folder() as folder:
            path = Path(folder) / files.SAMPLES
            common.write_samples(folder, [])
            header, samples = files.read_samples(path)
            self.assertEqual(header["taken"], 0)
            self.assertEqual(samples, [])
            data = path.read_bytes()
            path.write_bytes(data[:-1])
            with self.assertRaisesRegex(ValueError, "^short header$"):
                files.read_samples(path)
            path.write_bytes(bytes(len(data)))
            with self.assertRaisesRegex(ValueError, "^not a sampler file$"):
                files.read_samples(path)

    def run_card(self, body):
        """Build and run a native check against the quiet card in the same translation unit."""
        source = r"""
#include "quiet_card.c"
#include <assert.h>

int main(void)
{
""" + body + """
	return 0;
}
"""
        with temporary_build_folder() as folder:
            program = Path(folder) / "card"
            subprocess.run(["clang", "-std=gnu99", "-I", SPEED / "host", "-I", ROOT / "port/platform",
                            "-x", "c", "-", "-o", program], input=source, text=True, check=True)
            env = os.environ.copy()
            env.pop("QUIET_LOG", None)
            subprocess.run([program], env=env, check=True)

    def test_pipeline_handles(self):
        """Pipelines and descriptor sets share a handle sequence and count their own requests, including empty ones."""
        self.run_card(r"""
	uint64_t handles[7] = { 0 };
	VkDescriptorSetAllocateInfo info = { 0 };
	assert(vkCreateGraphicsPipelines(NULL, 0, 0, NULL, NULL, NULL) == VK_SUCCESS);
	assert(vkCreateComputePipelines(NULL, 0, 2, NULL, NULL, handles) == VK_SUCCESS);
	assert(vkAllocateDescriptorSets(NULL, &info, NULL) == VK_SUCCESS);
	info.descriptorSetCount = 2;
	assert(vkAllocateDescriptorSets(NULL, &info, handles + 2) == VK_SUCCESS);
	assert(vkCreateGraphicsPipelines(NULL, 0, 2, NULL, NULL, handles + 4) == VK_SUCCESS);
	for (unsigned i = 0; i < 6; i++)
		assert(handles[i] == HANDLE_BASE + HANDLE_STEP * (i + 1));
	assert(!handles[6]);
	assert(made[AT_vkCreateGraphicsPipelines] == 2);
	assert(made[AT_vkCreateComputePipelines] == 1);
	assert(made[AT_vkAllocateDescriptorSets] == 2);
""")

    def test_memory_requirements(self):
        """Buffers and images round sizes up at different boundaries and allow different memory types."""
        self.run_card(r"""
	struct buffer buffer = { 0 };
	struct image image = { 0 };
	VkMemoryRequirements out;
	for (unsigned i = 0; i <= 2; i++)
	{
		buffer.size = i == 2 ? 257 : i * 256;
		image.size = i == 2 ? 65537 : i * 65536;
		vkGetBufferMemoryRequirements(NULL, (VkBuffer)(uintptr_t)&buffer, &out);
		assert(out.size == i * 256 && out.alignment == 256 && out.memoryTypeBits == ALL_MEMORY_TYPES);
		vkGetImageMemoryRequirements(NULL, (VkImage)(uintptr_t)&image, &out);
		assert(out.size == i * 65536 && out.alignment == 65536 && out.memoryTypeBits == DEVICE_ONLY_MASK);
	}
""")

    def test_visibility_records(self):
        """vkGetQueryPoolResults writes 32-bit or 64-bit counts, each with or without the word that says it is ready.
        The results are 24 bytes apart, and the bytes between them must stay as they were."""
        self.run_card(r"""
	uint32_t const narrow[] = { 7, 1 };
	uint64_t const wide[] = { 0x100000007ull, 1 };
	unsigned char got[48], expected[48];
	pixels_seen = wide[0];
	assert(vkGetQueryPoolResults(NULL, 0, 0, 0, 0, NULL, 0, 0) == VK_SUCCESS);
	for (unsigned width = 0; width < 2; width++)
		for (unsigned available = 0; available < 2; available++)
		{
			VkFlags flags = (width ? VK_QUERY_RESULT_64_BIT : 0) |
				(available ? VK_QUERY_RESULT_WITH_AVAILABILITY_BIT : 0);
			memset(got, 0xa5, sizeof(got));
			memset(expected, 0xa5, sizeof(expected));
			for (unsigned i = 0; i < 2; i++)
				if (width)
					memcpy(expected + 24 * i, wide, available ? 16 : 8);
				else
					memcpy(expected + 24 * i, narrow, available ? 8 : 4);
			assert(vkGetQueryPoolResults(NULL, 0, 0, 2, sizeof(got), got, 24, flags) == VK_SUCCESS);
			assert(!memcmp(got, expected, sizeof(got)));
		}
""")


if __name__ == "__main__":
    unittest.main()
