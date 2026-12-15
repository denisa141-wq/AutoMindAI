"""Assemble the Blender-rendered avatar frames into a validated animated GIF."""
import colorsys
from pathlib import Path
from PIL import Image, ImageChops, ImageSequence

FRAME_COUNT = 24
PREVIEW_SIZE = (480, 480)
root = Path(__file__).resolve().parents[1]
frames_dir = root / "build" / "avatar_preview"
frame_paths = sorted(frames_dir.glob("frame_*.png"))
if len(frame_paths) != FRAME_COUNT:
    raise SystemExit(f"Expected {FRAME_COUNT} rendered frames, found {len(frame_paths)}")

images = []
for path in frame_paths:
    try:
        with Image.open(path) as source:
            if source.size[0] < 1 or source.size[1] < 1:
                raise SystemExit(f"Invalid frame dimensions: {path}")
            images.append(source.convert("RGB").resize(PREVIEW_SIZE, Image.Resampling.LANCZOS))
    except OSError as exc:
        raise SystemExit(f"Cannot read rendered frame {path}: {exc}") from exc

# Check that the rendered expression controls produce visible pixel changes.
# Frame 13 is the full blink; frame 23 includes the smile.
def expression_delta(first, second):
    difference = ImageChops.difference(first, second).convert("L")
    histogram = difference.histogram()
    changed_pixels = sum(histogram[9:])
    return difference.getbbox() is not None and changed_pixels >= int(
        PREVIEW_SIZE[0] * PREVIEW_SIZE[1] * 0.001
    )

if not expression_delta(images[0], images[12]):
    raise SystemExit("Visual deformation check failed: blink did not change the rendered image")
if not expression_delta(images[0], images[22]):
    raise SystemExit("Visual deformation check failed: smile did not change the rendered image")

# Build a shared palette and reserve 24 distinct palette indices for frame
# identity. This prevents GIF encoders from coalescing visually similar frames.
palette_source = Image.new("RGB", (PREVIEW_SIZE[0], PREVIEW_SIZE[1] * FRAME_COUNT))
for index, image in enumerate(images):
    palette_source.paste(image, (0, index * PREVIEW_SIZE[1]))
shared_palette = palette_source.quantize(colors=232, method=Image.Quantize.MEDIANCUT)
palette = list(shared_palette.getpalette()[: 232 * 3])
while len(palette) < 232 * 3:
    palette.extend((0, 0, 0))
for index in range(FRAME_COUNT):
    hue = index / FRAME_COUNT
    rgb = tuple(round(channel * 255) for channel in colorsys.hsv_to_rgb(hue, 1.0, 1.0))
    palette.extend(rgb)
palette.extend([0] * (768 - len(palette)))

indexed_frames = []
for index, image in enumerate(images):
    frame = image.quantize(palette=shared_palette, dither=Image.Dither.NONE)
    frame.putpalette(palette)
    frame.putpixel((PREVIEW_SIZE[0] - 1, PREVIEW_SIZE[1] - 1), 232 + index)
    indexed_frames.append(frame)

out = root / "build" / "automindai_assistant_preview.gif"
out.parent.mkdir(parents=True, exist_ok=True)
indexed_frames[0].save(
    out,
    format="GIF",
    save_all=True,
    append_images=indexed_frames[1:],
    duration=100,
    loop=0,
    disposal=2,
    optimize=False,
)
with Image.open(out) as preview:
    frame_count = sum(1 for _ in ImageSequence.Iterator(preview))
    if frame_count != FRAME_COUNT:
        raise SystemExit(
            f"GIF validation failed: expected {FRAME_COUNT} frames, found {frame_count}"
        )
    if preview.size != PREVIEW_SIZE:
        raise SystemExit(f"GIF validation failed: unexpected size {preview.size}")
print(f"Created and validated {frame_count}-frame animated preview: {out}")
