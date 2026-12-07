from pathlib import Path
from PIL import Image

root = Path(__file__).resolve().parents[1]
frames_dir = root / "build" / "avatar_preview"
frames = sorted(frames_dir.glob("frame_*.png"))
if len(frames) != 24:
    raise SystemExit(f"Expected 24 rendered frames, found {len(frames)}")
images = [Image.open(path).convert("RGB").resize((480, 480), Image.Resampling.LANCZOS) for path in frames]
out = root / "build" / "automindai_assistant_preview.gif"
images[0].save(out, save_all=True, append_images=images[1:], duration=100, loop=0, optimize=True)
print(f"Created animated preview: {out}")
