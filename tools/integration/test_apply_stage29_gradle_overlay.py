from pathlib import Path
import sys

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.integration.apply_stage29_gradle_overlay import transform


BASE = '''plugins {\n    id("com.android.application")\n}\n\nandroid {\n    defaultConfig {\n        versionCode = 2\n        versionName = "0.2.0"\n    }\n}\n\ndependencies {\n    implementation("androidx.documentfile:documentfile:{document_version}")\n}\n'''


@pytest.mark.parametrize("document_version", ["1.0.1", "1.1.0"])
def test_overlay_preserves_existing_documentfile_version(document_version: str) -> None:
    updated = transform(BASE.replace("{document_version}", document_version))
    assert f'androidx.documentfile:documentfile:{document_version}' in updated
    assert 'versionCode = 4' in updated
    assert 'versionName = "0.4.0"' in updated
    assert 'androidx.work:work-runtime:2.12.0' in updated


def test_overlay_is_idempotent() -> None:
    first = transform(BASE.replace("{document_version}", "1.0.1"))
    assert transform(first) == first


def test_overlay_rejects_unexpected_documentfile_version() -> None:
    with pytest.raises(RuntimeError, match="DocumentFile dependency"):
        transform(BASE.replace("{document_version}", "2.0.0"))


def test_overlay_rejects_unexpected_workmanager_version() -> None:
    source = BASE.replace("{document_version}", "1.1.0").replace(
        'implementation("androidx.documentfile:documentfile:1.1.0")',
        'implementation("androidx.documentfile:documentfile:1.1.0")\n'
        '    implementation("androidx.work:work-runtime:2.11.0")'
    )
    with pytest.raises(RuntimeError, match="Unexpected WorkManager"):
        transform(source)
