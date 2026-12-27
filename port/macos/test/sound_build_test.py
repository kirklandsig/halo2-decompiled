"""Check the Mac sound test driver on any host without opening an audio device.

    python3 -B port/macos/test/sound_build_test.py
"""
import importlib.util
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

MAC = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("mac_sound", MAC / "sound" / "build.py")
sound = importlib.util.module_from_spec(SPEC)
with patch("subprocess.check_output", return_value=""):  # no Apple SDK needed for these checks
    SPEC.loader.exec_module(sound)


class SoundBuild(unittest.TestCase):
    def test_output_libraries(self):
        """Both stand-ins must use the selected runner, output folder and matching source."""
        commands = []
        for kind in ("alsa", "pulse"):
            library = sound.build_output_stand_in(sound.OUT, kind, commands.append)
            self.assertEqual(library, sound.OUT / f"stand_in_{kind}.dylib")
            self.assertEqual(commands[-1], sound.STAND_IN + ["-o", library, sound.SOUND / f"outputs_test_{kind}.c"])

    def test_device_compiles(self):
        """Keep source order and apply the Mac header and language rules only to the files that need them."""
        sound.OUT.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=sound.OUT.parent) as folder, patch.object(sound, "run") as run:
            out = Path(folder)
            objects = sound.compile_device(out)
            names = [*sound.DEVICE, "coreaudio", "host_faults_darwin"]
            self.assertEqual(objects, [out / (name + ".o") for name in names])
            self.assertEqual([call.args[0][-1] for call in run.call_args_list], objects)
            for name, call in zip(names, run.call_args_list):
                command = call.args[0]
                self.assertEqual("-std=gnu11" in command, name == "coreaudio")
                self.assertEqual("-std=c99" in command, name != "coreaudio")
                self.assertEqual(sound.HERE / "music_names.h" in command, name == "music_linux")

            run.reset_mock()
            sound.compile_device(out, sound.HOSTWIDTH, {"common": ["-Dlocal"]}, linux_outputs=True)
            for call in run.call_args_list:
                command = call.args[0]
                self.assertIn("-DPORT_SOUND_LINUX_OUTPUTS", command)
                self.assertIn("-DPORT_GAME_ADDRESS_H", command)
                self.assertEqual("-Dlocal" in command, command[-3].stem == "common")

            run.reset_mock()
            run.side_effect = ["", RuntimeError("compile failed")]
            with self.assertRaisesRegex(RuntimeError, "compile failed"):
                sound.compile_device(out)
            self.assertEqual(run.call_count, 2)

    def test_recordings(self):
        """An absent device leaves no samples, even after a successful run in the same folder."""
        sound.OUT.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=sound.OUT.parent) as folder:
            program = Path(folder) / "outputs_test"
            record = program.parent / "record.pcm"
            record.write_bytes(struct.pack("<hhhh", -1, 0, 0, 1))
            self.assertEqual(sound.frame_numbers(sound.read_samples(record)), [32767, 32768])
            with patch("subprocess.run") as run:
                result, samples = sound.run_recording(program, ["gap"], {}, "CA_STAND_IN_RECORD", 60)
                run.assert_called_once_with([program, "gap"], env={"CA_STAND_IN_RECORD": str(record)},
                                            capture_output=True, text=True, timeout=60)
                self.assertIs(result, run.return_value)
                self.assertEqual(samples, ())

    def test_recording_lengths(self):
        """The gap and burst tests must agree on the length, even with six channels."""
        done = subprocess.CompletedProcess([], 0, "DONE", "using 6 channels")
        stereo = tuple(value for i in range(9600) for value in (i, 0))
        self.assertIsNone(sound.check_stereo(done, stereo))
        self.assertTrue(sound.check_stereo(done, stereo[:-2]))
        # Fill the first four channels at the frames checked against outputs_test.c.
        samples = [0] * (6 * 9600)
        for frame, values in ((0, (20000, 0, 0, 12345)), (1, (1, -1, 3, 12345)),
                              (101, (101, -101, 303, 12345)), (9599, (2599, -4599, 797, 12345))):
            samples[6 * frame:6 * frame + 4] = values
        six = tuple(samples)
        self.assertIsNone(sound.check_auto_channels(done, six))
        self.assertIsNone(sound.check_six(done, six))
        self.assertTrue(sound.check_six(done, six[:-6]))
        self.assertTrue(sound.check_six(done, six[:-6] + (0,) * 6))

    def test_interrupted_playback(self):
        """Check that a gap requires a reported device loss and recovery, and that repeated frames fail.
        The six-second recording has 48,000 frames per second. The left sample holds the low 15 bits
        of the frame number. The right sample holds the remaining bits."""
        done = subprocess.CompletedProcess([], 0, "DONE", "")
        last = 6 * 48000 - 1
        samples = (0, 0, last & 0x7fff, last >> 15)
        self.assertEqual(sound.check_resumed(done, samples), "the loss or the return was not said")
        done.stderr = "no sound device now\na sound device opened"
        self.assertIsNone(sound.check_resumed(done, samples))
        self.assertTrue(sound.check_resumed(done, samples + samples))
        self.assertTrue(sound.check_resumed(done, ()))
        self.assertTrue(sound.check_stereo(done, samples))


if __name__ == "__main__":
    unittest.main()
