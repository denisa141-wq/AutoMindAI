#!/usr/bin/env python3
"""Verify Android native theme tokens stay aligned with the Qt Quick design system."""

from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
QML_THEME = ROOT / "qml" / "AutoMindTheme.qml"
ANDROID_COLORS = ROOT / "android" / "app" / "src" / "main" / "res" / "values" / "colors.xml"
ANDROID_MANIFEST = ROOT / "android" / "app" / "src" / "main" / "AndroidManifest.xml"

TOKEN_MAP = {
    "background": "automind_background",
    "surface": "automind_surface",
    "surfaceElevated": "automind_surface_elevated",
    "border": "automind_border",
    "borderStrong": "automind_border_strong",
    "accent": "automind_accent",
    "accentBright": "automind_accent_bright",
    "textPrimary": "automind_text_primary",
    "textSecondary": "automind_text_secondary",
    "textMuted": "automind_text_muted",
    "success": "automind_success",
    "warning": "automind_warning",
    "danger": "automind_danger",
}


def main() -> None:
    qml_text = QML_THEME.read_text(encoding="utf-8")
    qml_tokens = dict(
        re.findall(
            r'readonly\\s+property\\s+color\\s+(\\w+)\\s*:\\s*"(#[0-9A-Fa-f]{6,8})"',
            qml_text,
        )
    )
    android_root = ET.parse(ANDROID_COLORS).getroot()
    android_tokens = {
        item.attrib["name"]: (item.text or "").strip().upper()
        for item in android_root.findall("color")
    }

    errors = []
    for qml_name, android_name in TOKEN_MAP.items():
        qml_value = qml_tokens.get(qml_name)
        android_value = android_tokens.get(android_name)
        if qml_value is None:
            errors.append(f"Missing Qt token: {qml_name}")
        elif android_value is None:
            errors.append(f"Missing Android token: {android_name}")
        elif qml_value.upper() != android_value:
            errors.append(
                f"Token mismatch {qml_name}/{android_name}: "
                f"Qt={qml_value}, Android={android_value}"
            )

    manifest = ET.parse(ANDROID_MANIFEST).getroot()
    application = manifest.find("application")
    if application is None or application.attrib.get(
        "{http://schemas.android.com/apk/res/android}theme"
    ) != "@style/AutoMindTheme":
        errors.append("Android application does not use @style/AutoMindTheme")

    if errors:
        raise SystemExit("\\n".join(errors))
    print(f"Android/Qt theme parity passed: {len(TOKEN_MAP)} color tokens and manifest theme.")


if __name__ == "__main__":
    main()
