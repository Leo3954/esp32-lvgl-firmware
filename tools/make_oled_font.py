"""Build the OLED242 1-bit UI and song-title font from Noto Sans SC."""
from argparse import ArgumentParser
from pathlib import Path
from zlib import compress

from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT, BASELINE, SCALE = 12, 14, 11, 4


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("font", type=Path)
    args = parser.parse_args()
    chars = set(range(0x20, 0x100)) | set(range(0x3041, 0x30FB))
    for lead in range(0xA1, 0xF8):
        for trail in range(0xA1, 0xFF):
            try:
                chars.add(ord(bytes((lead, trail)).decode("gb2312")))
            except UnicodeDecodeError:
                continue

    latin = ImageFont.truetype(str(args.font), 11 * SCALE)
    cjk = ImageFont.truetype(str(args.font), 12 * SCALE)
    glyphs = bytearray()
    for codepoint in sorted(chars):
        char = chr(codepoint)
        font = latin if codepoint < 0x100 else cjk
        image = Image.new("L", (WIDTH * SCALE, HEIGHT * SCALE))
        ImageDraw.Draw(image).text((0, BASELINE * SCALE), char, font=font, anchor="ls", fill=255)
        pixels = image.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS).tobytes()
        glyphs.extend(codepoint.to_bytes(2, "little"))
        glyphs.append(max(1, min(WIDTH, round(font.getlength(char) / SCALE))))
        for i in range(0, len(pixels), 8):
            glyphs.append(sum(1 << (7 - j) for j, value in enumerate(pixels[i:i + 8]) if value >= 112))

    output = Path(__file__).resolve().parents[1] / "apps/oled/desktop/oled_thin.bin"
    output.write_bytes(len(glyphs).to_bytes(4, "little") + compress(glyphs, level=9))
    print(f"{len(chars)} glyphs, {output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
