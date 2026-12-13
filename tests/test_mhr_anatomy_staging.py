import unittest
from tools.stage_mhr_legacy_anatomy import inventory

class StagingInventoryTests(unittest.TestCase):
    def test_empty_inventory_is_well_formed(self):
        result=inventory([])
        self.assertEqual(result["armatures"],[])
        self.assertEqual(result["meshes"],[])
        self.assertEqual(result["anatomy_meshes"],{"muscle":[],"tendon":[],"ligament":[]})

if __name__=="__main__":
    unittest.main()
