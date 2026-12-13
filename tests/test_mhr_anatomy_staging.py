import sys
import unittest
from pathlib import Path

# Blender's --python launcher does not always put the repository root on sys.path.
REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
if str(REPOSITORY_ROOT) not in sys.path:
    sys.path.insert(0, str(REPOSITORY_ROOT))

from tools.stage_mhr_legacy_anatomy import inventory


class StagingInventoryTests(unittest.TestCase):
    def test_empty_inventory_is_well_formed(self):
        result = inventory([])
        self.assertEqual(result["armatures"], [])
        self.assertEqual(result["meshes"], [])
        self.assertEqual(
            result["anatomy_meshes"],
            {"muscle": [], "tendon": [], "ligament": []},
        )


if __name__ == "__main__":
    unittest.main()
