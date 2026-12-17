"""Safety contract tests for the Visible Human skull staging script.

These tests inspect the script without importing Blender, so they run in normal
Python CI environments as well as Blender-enabled jobs.
"""
import ast
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "stage_visible_human_skull.py"


def _tree():
    return ast.parse(SCRIPT.read_text(encoding="utf-8"))


def _function(tree, name):
    return next(
        node for node in tree.body
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        and node.name == name
    )


def test_staging_script_does_not_delete_existing_scene_objects():
    source = SCRIPT.read_text(encoding="utf-8")
    assert "bpy.ops.object.delete" not in source
    assert "bpy.ops.object.select_all" not in source
    assert "def reset_scene" not in source


def test_staging_scene_supports_window_and_background_without_destroying_original():
    tree = _tree()
    function = _function(tree, "create_staging_scene")
    calls = [
        node for node in ast.walk(function)
        if isinstance(node, ast.Call)
    ]
    assert any(
        isinstance(call.func, ast.Attribute)
        and call.func.attr == "new"
        and isinstance(call.func.value, ast.Attribute)
        and call.func.value.attr == "scenes"
        for call in calls
    )
    source = ast.unparse(function)
    assert "window.scene = staging_scene" in source
    assert "window is None" in source
    assert "bpy.context.scene" in source
    assert "BACKGROUND_NON_DESTRUCTIVE_COLLECTIONS" in source
    assert "original_scene.name" in source


def test_main_uses_the_isolated_staging_scene():
    tree = _tree()
    main = _function(tree, "main")
    calls = [
        node for node in ast.walk(main)
        if isinstance(node, ast.Call)
        and isinstance(node.func, ast.Name)
    ]
    assert any(call.func.id == "create_staging_scene" for call in calls)
