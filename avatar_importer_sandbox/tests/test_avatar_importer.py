import json, struct, tempfile, unittest, sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from avatar_importer import MAGIC,JSON_CHUNK,analyze,load_document,inspect_resources
CONTRACT=json.loads((Path(__file__).resolve().parents[1]/"contracts/automindai_morph_contract_v1.json").read_text())
def fixture():
    names=["eyeBlinkLeft","eyeBlinkRight","cheekPuffLeft","cheekPuffRight","jawOpen"]
    nodes=[{"name":n} for n in ["Hips","Spine","Neck","Head","Eye.L","Eye.R"]]
    return {"asset":{"version":"2.0"},"nodes":nodes,"skins":[{"joints":list(range(len(nodes)))}],
      "meshes":[{"extras":{"targetNames":names},"primitives":[{"targets":[{} for _ in names]}]}],
      "animations":[{"channels":[{"target":{"path":"weights"}}]}]}
def write_glb(path,doc):
    data=json.dumps(doc,separators=(",",":")).encode(); data+=b" "*((4-len(data)%4)%4)
    chunk=struct.pack("<II",len(data),JSON_CHUNK)+data
    path.write_bytes(struct.pack("<4sII",MAGIC,2,12+len(chunk))+chunk)
class ImporterTests(unittest.TestCase):
    def test_exactly_18_unique_channels(self):
        names=[x["name"] for x in CONTRACT["channels"]]; self.assertEqual(len(names),18); self.assertEqual(len(set(names)),18)
    def test_cheek_puff_channels_are_independent(self):
        m=analyze(fixture(),CONTRACT)["morph_mapping"]; self.assertEqual(m["cheekPuffLeft"],"cheekPuffLeft"); self.assertEqual(m["cheekPuffRight"],"cheekPuffRight")
    def test_alias_and_skeleton_mapping(self):
        d=fixture(); d["meshes"][0]["extras"]["targetNames"]=["Blink_L","CheekPuff_L","CheekPuff_R"]
        r=analyze(d,CONTRACT); self.assertEqual(r["morph_mapping"]["eyeBlinkLeft"],"Blink_L"); self.assertEqual(r["morph_mapping"]["cheekPuffLeft"],"CheekPuff_L"); self.assertEqual(r["rig_mapping"]["head"],"Head")
    def test_partial_model_not_full_match(self):
        r=analyze(fixture(),CONTRACT); self.assertTrue(r["compatible_for_review"]); self.assertFalse(r["complete_18_channel_match"]); self.assertEqual(r["mapped_channel_count"],5)
    def test_morph_count_mismatch(self):
        d=fixture(); d["meshes"][0]["primitives"][0]["targets"].pop(); self.assertTrue(analyze(d,CONTRACT)["structural_errors"])
    def test_glb_parser(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"a.glb"; write_glb(p,fixture()); self.assertEqual(load_document(p)["asset"]["version"],"2.0")
    def test_rejects_bad_glb(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"bad.glb"; p.write_bytes(b"bad")
            with self.assertRaises(ValueError): load_document(p)
    def test_rejects_traversal_resource(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"a.gltf"; p.write_text("{}")
            self.assertEqual(inspect_resources({"buffers":[{"uri":"../../x.bin"}]},p)[0]["status"],"rejected_unsafe_path")
if __name__=="__main__": unittest.main()