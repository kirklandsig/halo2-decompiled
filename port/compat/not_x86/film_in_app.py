"""A film with sound for the tests that play one in the app's own library: family_test.py and port/android/test.py.

make_drive writes a small copy of the game: made-up maps, and the opening film, with pictures and sound of the film tests'
own making (port/library/movie_test.py). The game plays the opening film while it copies the menu's map.
heard looks for the two tones of the stand-in decoder (port/library/film_test_decoder.c) in a wave file.
"""
import array
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path += [str(ROOT / "port"), str(ROOT / "port/library")]
import movie_test  # noqa: E402  (port/library/movie_test.py)
import test_discs  # noqa: E402  (port/test_discs.py)

FILM = "bink/intro_60.bik"
PICTURES = 1000                     # 43 seconds, longer than a test looks at it
WAVE_HEADER_BYTES, RATE, STEREO_FRAME_BYTES = 44, 48000, 4
TONES = (441, 220.5)                # Hz, on the left and on the right
TONE_TOLERANCE = 0.02               # how far off a tone may be, as a share of it
MIN_REST_SAMPLES = RATE // 100      # a silence of so many samples ends a stretch of sound
LEAST_SECONDS, SECONDS_HEARD = 1, 10    # how long each tone has to last, and how much of the file is listened to


def make_drive(folder):
    """Write a made-up copy of the game with the film into folder."""
    files = {name: data for name, data in test_discs.taken(test_discs.game_files()).items() if not name.startswith("bink")}
    pictures, sound = [movie_test.scene_picture(0)] * PICTURES, [movie_test.sound_packet([movie_test.STEREO_TONES])] * PICTURES
    test_discs.make_folder(folder, {**files, FILM: movie_test.film(pictures, sound, channels=2)})


def longest_stretch(samples):
    """Return the longest part of one side's samples with no rest in it."""
    best, start, rest = samples[:0], 0, 0
    for i, value in enumerate(samples):
        rest = 0 if value else rest + 1
        if rest == MIN_REST_SAMPLES:
            best = max(best, samples[start:i + 1 - rest], key=len)
        if rest >= MIN_REST_SAMPLES:
            start = i + 1
    return max(best, samples[start:], key=len)


def heard(wave):
    """Return what is wrong with the film's sound in a wave file, or None if each side has its own tone."""
    data = array.array("h", wave.read_bytes()[WAVE_HEADER_BYTES:][:SECONDS_HEARD * RATE * STEREO_FRAME_BYTES])
    for side, name, want in ((0, "left", TONES[0]), (1, "right", TONES[1])):
        part = longest_stretch(data[side::2])
        if len(part) < LEAST_SECONDS * RATE:
            return "the %s side has %.2f s of sound in a row" % (name, len(part) / RATE)
        rises = sum(a <= 0 < b for a, b in zip(part, part[1:]))
        hertz = rises * RATE / len(part)
        if abs(hertz - want) > want * TONE_TOLERANCE:
            return "the %s side has %.1f Hz, not %.1f" % (name, hertz, want)
    return None
