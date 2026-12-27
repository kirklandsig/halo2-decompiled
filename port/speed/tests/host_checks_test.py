"""Check the speed runner's error path and the quiet card without running the game.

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


class HostChecks(unittest.TestCase):
    def test_missing_arm_tools(self):
        """A failed search must report the same result without probing the host again."""
        runner = runpy.run_path(str(SPEED / "test.py"))
        with patch.object(runner["programs"], "lacks_arm", return_value="missing: qemu-aarch64") as probe, \
                patch.object(sys, "argv", ["test.py", "--arm"]), self.assertRaises(SystemExit) as error:
            runner["main"]()
        probe.assert_called_once_with()
        self.assertEqual(str(error.exception),
                         "speed test: --arm: missing: qemu-aarch64 (port/compat/not_x86/README.md names the packages)")

    def test_pipeline_handles(self):
        """Both pipeline calls share one handle sequence and count their own requests, including empty ones."""
        source = r"""
#include "quiet_card.c"
#include <assert.h>

int main(void)
{
	VkPipeline handles[5] = { 0 };
	assert(vkCreateGraphicsPipelines(NULL, 0, 0, NULL, NULL, NULL) == VK_SUCCESS);
	assert(vkCreateComputePipelines(NULL, 0, 2, NULL, NULL, handles) == VK_SUCCESS);
	assert(vkCreateGraphicsPipelines(NULL, 0, 2, NULL, NULL, handles + 2) == VK_SUCCESS);
	for (unsigned i = 0; i < 4; i++)
		assert(handles[i] == 0x1000 + 16 * (i + 1));
	assert(!handles[4]);
	assert(made[AT_vkCreateGraphicsPipelines] == 2);
	assert(made[AT_vkCreateComputePipelines] == 1);
	return 0;
}
"""
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as folder:
            program = Path(folder) / "pipelines"
            subprocess.run(["clang", "-std=gnu99", "-I", SPEED / "host", "-I", ROOT / "port/platform",
                            "-x", "c", "-", "-o", program], input=source, text=True, check=True)
            env = os.environ.copy()
            env.pop("QUIET_LOG", None)
            subprocess.run([program], env=env, check=True)


if __name__ == "__main__":
    unittest.main()
