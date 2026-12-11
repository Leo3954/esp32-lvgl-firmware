"""Build the 20x22 four-bit music filename fallback from Noto Sans SC."""
from argparse import ArgumentParser
from pathlib import Path
from zlib import compress

from PIL import Image, ImageDraw, ImageFont


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path)
    args = parser.parse_args()
    chars = set(range(0xa1, 0x100)) | set(range(0x3041, 0x30fb))
    for lead in range(0xa1, 0xf8):
        for trail in range(0xa1, 0xff):
            try:
                chars.add(ord(bytes((lead, trail)).decode("gb2312")))
            except UnicodeDecodeError:
                continue
    width, height, scale = 20, 22, 3
    font = ImageFont.truetype(str(args.font), 19 * scale)
    glyphs = bytearray()
    for codepoint in sorted(chars):
        image = Image.new("L", (width * scale, height * scale))
        ImageDraw.Draw(image).text((width * scale // 2, 17 * scale), chr(codepoint), font=font,
                                   anchor="ms", fill=255, stroke_width=1, stroke_fill=255)
        levels = [(value + 8) // 17 for value in
                  image.resize((width, height), Image.Resampling.LANCZOS).tobytes()]
        glyphs.extend(codepoint.to_bytes(2, "little"))
        glyphs.extend((levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2))
    path = Path(__file__).resolve().parent.parent / "components/music_font/music_han.bin"
    packed = compress(glyphs, level=9)
    path.write_bytes(len(glyphs).to_bytes(4, "little") + packed)
    print(f"{len(chars)} glyphs, {len(packed) + 4} bytes")


if __name__ == "__main__":
    main()
