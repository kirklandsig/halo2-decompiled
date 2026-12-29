"""Check that real_films in movie_test.py finds the frame index of a revision k film.

real_films plays the films in the bink folder of a copy of the game and compares them with their headers.
Here it gets a made-up folder with one film of that revision, which has four pictures and a stereo track.

port/library/test.py runs this check with the movie_film_test it builds.
To run it separately, use that build or pass another movie_film_test as the first argument.
"""
from pathlib import Path
import sys
import tempfile

import movie_test

CHECKS_PER_FILM = 2  # real_films checks the pictures and the sound separately.


def main():
    out = Path(__file__).resolve().parents[2] / "build" / "port" / "library"
    binary = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else out / "movie_film_test"
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as scratch:
        root = Path(scratch)
        movie_test.test_settings.own(root / "host")
        cases = movie_test.Cases(binary, None, root, sys.stdout)
        folder = root / "bink"
        folder.mkdir()
        # The extra word precedes the track tables. Reading the index one word early
        # would count part of the header as sound and miss the last packet.
        picture = movie_test.one_colour(128, 128, 128)
        packet = movie_test.sound_packet([movie_test.STEREO_TONES])
        data = movie_test.film([picture] * 4, [packet] * 4, channels=2, width=16, height=16, revision=b"k")
        (folder / "stereo.bik").write_bytes(data)
        movie_test.real_films(cases, root)
        return int(bool(cases.failed) or cases.passed != CHECKS_PER_FILM)


if __name__ == "__main__":
    sys.exit(main())
