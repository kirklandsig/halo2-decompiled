"""The frames a run keeps: the graphics device's 32-bit bitmaps, their counts, and a copy to look at."""
import os
import shutil
import struct
import zlib

BMP_MIN_HEADER_SIZE = 54
BMP_PIXEL_OFFSET, BMP_DIMENSIONS, BMP_BITS_PER_PIXEL = 10, 18, 28

PNG_BIT_DEPTH, PNG_RGB = 8, 2
PNG_DEFLATE, PNG_FILTER_METHOD, PNG_NO_INTERLACE = 0, 0, 0
PNG_ROW_UNFILTERED = 0


def bmp_pixels(path):
    """A frame file's picture: width, height and its rows from the top, four bytes a pixel: blue,
    green, red and one more."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < BMP_MIN_HEADER_SIZE or data[:2] != b"BM":
        raise ValueError("not a bitmap picture")
    offset, = struct.unpack_from("<I", data, BMP_PIXEL_OFFSET)
    width, height = struct.unpack_from("<ii", data, BMP_DIMENSIONS)
    bits, = struct.unpack_from("<H", data, BMP_BITS_PER_PIXEL)
    if bits != 32 or width <= 0 or height == 0:
        raise ValueError("not a 32-bit picture")
    rows = [data[offset + 4 * width * y:offset + 4 * width * (y + 1)] for y in range(abs(height))]
    return width, abs(height), rows[::-1] if height > 0 else rows


def picture_counts(path):
    """Return the frame size, pixel and nonblack pixel counts, distinct colours up to 65536, and CRC.
    The colour counts use three bytes per pixel. The CRC covers all four."""
    width, height, rows = bmp_pixels(path)
    lit, colours, crc = 0, set(), 0
    for row in rows:
        crc = zlib.crc32(row, crc)
        for i in range(0, len(row), 4):
            colour = row[i:i + 3]
            if colour != b"\0\0\0":
                lit += 1
            if len(colours) < 65536:
                colours.add(colour)
    return {"size": "%d x %d" % (width, height), "lit": lit, "pixels": width * height, "colours": len(colours),
            "crc": "%08x" % (crc & 0xffffffff)}


def bmp_to_png(path, out):
    """A PNG copy of a picture."""
    width, height, rows = bmp_pixels(path)
    raw = bytearray()
    for row in rows:
        raw.append(PNG_ROW_UNFILTERED)
        for i in range(0, len(row), 4):
            raw += bytes((row[i + 2], row[i + 1], row[i]))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xffffffff)

    with open(out, "wb") as f:
        header = struct.pack(">IIBBBBB", width, height, PNG_BIT_DEPTH, PNG_RGB,
                             PNG_DEFLATE, PNG_FILTER_METHOD, PNG_NO_INTERLACE)
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def frame_note_number(path):
    """Read the first frame entry in the picture's .txt note. Return None if it is missing or invalid.
    The keeper checks that entry alone. frame_time.note_counts keeps the last all-digit value for each counter."""
    try:
        with open(path) as f:
            for line in f:
                key, _, value = line.rstrip("\n").partition("\t")
                if key == "frame":
                    return int(value)
    except (OSError, ValueError):
        pass
    return None


class FrameKeeper:
    """Copies selected frames during a run. Keeps a new frame when it reaches a requested number or time,
    or when the interval since the last copy expires. Each entry in kept is (frame number, run second, path, why)."""

    def __init__(self, frame_file, out_dir, numbers=(), every=None, at=(), png=False):
        self.frame_file, self.note_file, self.out_dir = frame_file, frame_file + ".txt", out_dir
        self.numbers, self.every, self.at, self.png = sorted(set(numbers)), every, sorted(set(at)), png
        self.kept = []
        self.last_copy = self.last_number = None            # the run second of the last copy, and its frame's number

    def wanted(self):
        return bool(self.numbers or self.every or self.at)

    def poll(self, second):
        """Copies the latest frame if a request is due and the frame is new.
        One copy can satisfy several requests. A failed copy still uses up the frame and time requests."""
        if not os.path.exists(self.note_file) or not os.path.exists(self.frame_file):
            return
        number = frame_note_number(self.note_file)
        if number is None or number == self.last_number:
            return
        why = []
        while self.numbers and self.numbers[0] <= number:
            why.append("frame %d asked" % self.numbers.pop(0))
        while self.at and self.at[0] <= second:
            why.append("second %g asked" % self.at.pop(0))
        if self.every and (self.last_copy is None or second - self.last_copy >= self.every):
            why.append("every %g s" % self.every)
        copy = self.copy(number) if why else None
        if copy is None:
            return
        self.last_number, self.last_copy = number, second
        if self.png:
            try:
                bmp_to_png(copy, copy[:-4] + ".png")
            except (OSError, ValueError):
                pass
        self.kept.append((number, second, copy, ", ".join(why)))

    def copy(self, number):
        """Copy the picture and its note. Return the picture's path if the pair passes the checks.
        The writer replaces the picture first. Reject the pair if the note changes frame number
        or the picture is more than half a second newer than the note.
        Return None if either copy fails or the pair fails the checks. Creating the directory,
        checking file times or removing rejected copies can raise OSError."""
        os.makedirs(self.out_dir, exist_ok=True)
        copy = os.path.join(self.out_dir, "frame-%06d.bmp" % number)
        try:
            shutil.copyfile(self.frame_file, copy)
            shutil.copyfile(self.note_file, copy + ".txt")
        except OSError:
            return None
        if frame_note_number(self.note_file) == number and \
                os.path.getmtime(self.frame_file) <= os.path.getmtime(self.note_file) + 0.5:
            return copy
        for path in (copy, copy + ".txt"):
            if os.path.exists(path):
                os.unlink(path)
        return None
