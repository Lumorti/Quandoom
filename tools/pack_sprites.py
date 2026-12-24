# Copies the sprites folder, but with one bit per pixel rather than 24, since otherwise it's 1.5 GB.
# The files keep the same names, as the loader looks at the header rather than the extension.
#    python3 tools/pack_sprites.py <input folder> <output folder>

import sys
from pathlib import Path


def pack(data):

    # The header is the format, width, height and max value, possibly with comments
    fields = []
    pos = 0
    while len(fields) < 4:
        if data[pos:pos+1] == b"#":
            pos = data.index(b"\n", pos) + 1
        elif data[pos:pos+1].isspace():
            pos += 1
        else:
            start = pos
            while not data[pos:pos+1].isspace():
                pos += 1
            fields.append(data[start:pos])
    pos += 1
    width, height = int(fields[1]), int(fields[2])
    if fields[0] == b"P3":
        pixels = bytes(int(val) for val in data[pos:].split())
    elif fields[0] == b"P6":
        pixels = data[pos:]
    else:
        raise ValueError("unknown format")
    if len(pixels) != 3 * width * height:
        raise ValueError("wrong number of pixels")

    # Any pixel which isn't black is on, which in this format is a zero
    channels = [int.from_bytes(pixels[i::3], "big") for i in range(3)]
    combined = (channels[0] | channels[1] | channels[2]).to_bytes(width * height, "big")
    bits = combined.translate(b"1" + b"0" * 255)
    rowBytes = (width + 7) // 8
    rows = [int(bits[i:i+width].ljust(8 * rowBytes, b"0"), 2).to_bytes(rowBytes, "big")
            for i in range(0, width * height, width)]
    return b"P4\n%d %d\n" % (width, height) + b"".join(rows)


source, target = Path(sys.argv[1]), Path(sys.argv[2])
files = sorted(source.rglob("*.ppm"))
if not files:
    sys.exit(f"No sprites found in {source}")
for file in files:
    output = target / file.relative_to(source)
    output.parent.mkdir(parents=True, exist_ok=True)
    try:
        output.write_bytes(pack(file.read_bytes()))
    except ValueError as error:
        sys.exit(f"{file}: {error}")
print(f"Packed {len(files)} sprites")
