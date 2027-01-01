"""Check parts of the speed tools without running the game: how test.py stops when a tool is missing,
how the table tests return when the sample program fails to build, the reader of the sampler's file,
the waiting bands test's summary and the calls of the quiet card, a stand-in graphics card that draws nothing.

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
    def test_drawing_jobs(self):
        """Compilation and the runs of one test both use the requested limit."""
        runner = runpy.run_path(str(SPEED / "test.py"))
        programs = runner["programs"]
        futures = programs.concurrent.futures
        with patch.object(programs, "JOBS", 2), patch.object(subprocess, "run") as run, \
                patch.object(futures, "ThreadPoolExecutor", wraps=futures.ThreadPoolExecutor) as pool:
            run.return_value = subprocess.CompletedProcess([], 0, "draw: 1", "")
            programs.compile_all(programs.PC, ["a.c", "b.c", "c.c"], "out")
            pool.assert_called_once_with(2)
            pool.reset_mock()
            with patch.object(programs, "built", return_value=(sys.executable, "")):
                runs = programs.host_test("draw", "draw_test.c", [("one",), ("four",), ("as set",)])
            pool.assert_called_once_with(2)
            self.assertEqual([r.form for r in runs], ["one", "four", "as set"])

    def test_processor_sets(self):
        """Keep complete sets at each node's end, even with gaps in the available processors."""
        own = runpy.run_path(str(SPEED / "test.py"))["forms"].processors.own_processors
        nodes = [range(4), range(4, 8), range(8, 10)]
        free = [0, 2, 3, 4, 5, 6, 7, 9]
        self.assertEqual([own(free, 2, i, nodes) for i in range(3)], [{6, 7}, {4, 5}, {2, 3}])
        with self.assertRaises(ValueError):
            own(free, 2, 3, nodes)
        with self.assertRaises(ValueError):
            own([], 1, 0)
        with self.assertRaises(ZeroDivisionError):
            own(free, 0, 0, nodes)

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

    def test_missing_windows_card_tool(self):
        """With only llvm-nm missing, skip the DLL build and name the missing tool."""
        with temporary_build_folder() as folder:
            for tool in ("clang", "nm", "addr2line", "lld-link", "llvm-dlltool", "llvm-readobj"):
                (Path(folder) / tool).touch(mode=0o755)
            result = subprocess.run([sys.executable, SPEED / "test.py", "-k", "quiet_card_windows"],
                                    env=dict(os.environ, PATH=folder), capture_output=True, text=True)
        self.assertIn("missing llvm-nm", result.stdout)
        self.assertEqual(result.stderr.strip(), "speed test: no checks ran for 'quiet_card_windows'")

    def test_frame_endpoints(self):
        """Every timestamp belongs to exactly one interval, including the last frame."""
        frames = runpy.run_path(str(SPEED / "test.py"))["small_pcs"].frame_times
        for first, last in ((-0.1, 0.9), (0.5, 1.0), (0.0, 0.0)):
            with self.subTest(first=first, last=last):
                rows = [{"at": first}, {"at": last}]
                windows = frames.every_seconds(first, last, 1)
                self.assertEqual([r for w in windows for r in frames.of_window(rows, w)], rows)

    def test_sample_edge(self):
        """Converting seconds to milliseconds can move an edge just past the sample."""
        runner = runpy.run_path(str(SPEED / "test.py"))
        files = runner["common"].run_files
        with temporary_build_folder() as folder:
            samples = [(2007, 1, 1)]
            runner["common"].write_samples(folder, samples)
            kept = files.KeptRun(folder, "program")
            self.assertEqual(kept.between(0, 2.007), [])
            self.assertEqual(kept.between(2.007, 3), samples)
            table = runner["run_table"].write_tables
            self.assertIn("(0 samples)", table(folder, span=(0, 2.007)))
            self.assertIn("(1 samples)", table(folder, span=(2.007, 3)))

    def test_source_path_spaces(self):
        """Keep the whole file name and drop the discriminator after the line number."""
        lines = runpy.run_path(str(SPEED / "test.py"))["other_tables"].source_lines
        with patch.object(lines.symbols, "source_lines", return_value=["my folder/a b.c:1 (discriminator 2)"]):
            self.assertEqual(lines.places("program", [1]), {1: "a b.c:1"})

    def test_process_name_cut(self):
        """Linux cuts the name at 15 bytes, even in the middle of a character."""
        processes = runpy.run_path(str(SPEED / "test.py"))["small_pcs"].processes
        with temporary_build_folder() as folder:
            name = Path(folder) / ("é" * 8)
            name.symlink_to("/bin/cat")
            with subprocess.Popen([name], stdin=subprocess.PIPE) as process:
                self.assertEqual(processes.game_process(process.pid, str(name)), process.pid)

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

    def run_sampler(self, wrap, source):
        """Run the sampler's file operations directly with one call intercepted at link time."""
        with temporary_build_folder() as folder:
            program = Path(folder) / "sampler"
            subprocess.run(["clang", "-std=gnu99", "-I", SPEED / "host", "-Wl,--wrap=" + wrap,
                            "-x", "c", "-", "-o", program, "-lpthread", "-ldl", "-lrt"],
                           input='#include "sampler.c"\n#include <assert.h>\n' + source, text=True, check=True)
            env = os.environ.copy()
            env.pop("HALO2_SPEED_SAMPLES", None)
            subprocess.run([program], cwd=folder, env=env, check=True)

    def test_drop_during_drain(self):
        """While the first sample goes to disk, fill the ring and lose one tick."""
        self.run_sampler("write", r"""
static ucontext_t context;
ssize_t __real_write(int fd, const void *data, size_t bytes);
ssize_t __wrap_write(int fd, const void *data, size_t bytes)
{
	if (speed_taken == 1)
		for (unsigned i = 0; i <= SPEED_RING; i++)
			speed_tick(0, NULL, &context);
	return __real_write(fd, data, bytes);
}
int main(void)
{
	speed_file = open("samples", O_WRONLY | O_CREAT, 0600);
	assert(lseek(speed_file, sizeof speed_header, SEEK_SET) >= 0);
	speed_tick(0, NULL, &context);
	speed_drain();
	assert(speed_dropped == 1);
	assert(speed_header[SPEED_HEADER_TAKEN] == 1 && speed_header[SPEED_HEADER_DROPPED] == 0);
	speed_drain();
	assert(speed_header[SPEED_HEADER_TAKEN] == SPEED_RING + 2 && speed_header[SPEED_HEADER_DROPPED] == 1);
	return 0;
}
""")

    def test_map_read_error(self):
        """Reading a directory fails after fopen succeeds. The last good map must survive."""
        self.run_sampler("fopen", r"""
FILE *__real_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode)
{
	return __real_fopen(!strcmp(path, "/proc/self/maps") ? "." : path, mode);
}
int main(void)
{
	strcpy(speed_path, "samples");
	FILE *map = fopen("samples.maps", "w");
	assert(map && fputs("previous map\n", map) >= 0 && fclose(map) == 0);
	speed_copy_maps();
	map = fopen("samples.maps", "r");
	char line[64];
	assert(map && fgets(line, sizeof line, map) && !strcmp(line, "previous map\n"));
	assert(access("samples.maps.tmp", F_OK) != 0);
	return 0;
}
""")

    def test_pixel_plan_differences(self):
        programs = runpy.run_path(str(SPEED / "test.py"))["programs"]
        for pixels, packed in ((0, 0), (1, 0), (0, 2), (3, 4)):
            line = (f"graphics: pixel plan check: 5 draws, 90 pixels shaded both ways, {pixels} different "
                    f"(color {pixels}, level of detail 0, alpha test and blend 0); 90 pixels' bytes compared, "
                    f"{packed} different")
            run = programs.Run("as set", 0, "", [], line)
            with self.subTest(pixels=pixels, packed=packed):
                self.assertEqual(programs.compared_wrong(run), line if pixels or packed else "")

    def test_waiting_bands_summary(self):
        """Check that the summary reads the sleep and wake counters together.
        A worker updates both while the summary can still read them. Join it only after
        printing so ThreadSanitizer can catch an unlocked read even if the worker runs first.
        With zero scenes we can set distinct draw counts and omit the drawing code."""
        source = r"""
#define _GNU_SOURCE
#include "test_random.h"
#define test_count_of(argc, argv, count) 0
#define main waiting_bands
#include "waiting_bands_test.c"
#undef main

/* No draws to wait for or report on. */
struct port_raster_rows_queued port_raster_rows_queued;
void port_raster_visibility_note(void) {}
void port_pixel_kept_report(FILE *out) {}
void port_raster_copy_wait(unsigned long ticket) {}

static void *worker(void *unused)
{
	pthread_mutex_lock(&port_pipe_lock);
	port_pipe_slept++;
	port_pipe_called++;
	pthread_mutex_unlock(&port_pipe_lock);
	return NULL;
}

int main(int argc, char **argv)
{
	pthread_t thread;
	port_pipe_totals.whole_waits = 5;
	port_pipe_totals.row_waits = 7;
	port_pipe_slept = 2;
	port_pipe_called = 1;
	if (pthread_create(&thread, NULL, worker, NULL))
		return 2;
	int status = waiting_bands(argc, argv);
	pthread_join(thread, NULL);
	return status;
}
"""
        with temporary_build_folder() as folder:
            program = Path(folder) / "waiting_bands"
            build = ["clang", "-fsanitize=thread", "-no-pie", "-o", program, "-x", "c", "-"]
            probe = subprocess.run(build, input="int main(void) { return 0; }", text=True, capture_output=True)
            if probe.returncode or subprocess.run([program], capture_output=True).returncode:
                self.skipTest("ThreadSanitizer cannot run here")
            subprocess.run(build + ["-O1", "-g", "-Wno-ignored-attributes", "-ffunction-sections", "-Wl,--gc-sections",
                                    "-pthread", "-lm", "-I", SPEED / "host", "-I", ROOT / "port/platform"],
                           input=source, text=True, check=True)
            env = dict(os.environ, HALO2_PORT_RASTER_QUEUE="1", TSAN_OPTIONS="halt_on_error=1")
            result = subprocess.run([program], env=env, text=True, capture_output=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("5 draws waiting for a whole earlier draw, 7 draws depending on specific rows,", result.stdout)
            self.assertRegex(result.stdout, r", (2 sleeps, 1 called|3 sleeps, 2 called),")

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
