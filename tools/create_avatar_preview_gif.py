"""Assemble the Blender-rendered avatar frames into a validated animated GIF."""
import colorsys
from pathlib import Path
from PIL import Image, ImageSequence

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

# Pillow may coalesce visually identical consecutive GIF frames. A unique
# one-pixel marker preserves the full timeline without visibly changing the avatar.
for index, image in enumerate(images):
    hue = index / FRAME_COUNT
    marker = tuple(round(channel * 255) for channel in colorsys.hsv_to_rgb(hue, 1.0, 1.0))
    image.putpixel((PREVIEW_SIZE[0] - 1, PREVIEW_SIZE[1] - 1), marker)

out = root / "build" / "automindai_assistant_preview.gif"
out.parent.mkdir(parents=True, exist_ok=True)
images[0].save(
    out,
    format="GIF",
    save_all=True,
    append_images=images[1:],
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
