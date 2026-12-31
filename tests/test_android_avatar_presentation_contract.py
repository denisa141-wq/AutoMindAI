from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_android_packages_the_existing_portrait_assets():
    resources = ROOT / "android/app/src/main/res"
    assert (resources / "drawable-nodpi/assistant_portrait.jpg").is_file()
    assert (resources / "drawable-nodpi/assistant_portrait_speaking.jpg").is_file()
    assert (resources / "raw/assistant_portrait_tech.gif").is_file()


def test_android_main_activity_uses_a_local_2d_avatar_and_state_updates():
    source = (ROOT / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text(
        encoding="utf-8"
    )
    assert "AvatarPortraitView(this)" in source
    assert "val safeActivity = AvatarPortraitMotion.normalizeActivity(activity)" in source
    assert "avatarPortraitView?.activity = safeActivity" in source
    assert "setPortraitStyle(AvatarPortraitView.Style.CLASSIC)" in source
    assert "AvatarPortraitView.Style.TECH" in source
    assert "portrait.setPortraitStyle(nextStyle)" in source
    assert "3D-АВАТАР\\nRELAY НЕ ПОДКЛЮЧЁН" not in source


def test_android_portrait_renderer_uses_real_gif_and_four_frame_sprite():
    source = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitView.kt").read_text(
        encoding="utf-8"
    )
    assert "Movie.decodeStream" in source
    assert "assistant_portrait_speaking" in source
    assert "FRAME_COUNT = 4" in source
    assert "FRAME_INTERVAL_MS" in source


def test_portrait_motion_contract_is_bounded_and_tested():
    source = (ROOT / "android/app/src/main/java/com/automindai/AvatarPortraitMotion.kt").read_text(
        encoding="utf-8"
    )
    tests = (ROOT / "android/app/src/test/java/com/automindai/AvatarPortraitMotionTest.kt").read_text(
        encoding="utf-8"
    )
    assert '"speaking"' in source
    assert "coerceAtLeast(0L)" in source
    assert "frameIndexRejectsInvalidAnimationParameters" in tests
