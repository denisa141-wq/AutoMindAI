#!/usr/bin/env python3
"""Safe GLB/glTF intake and compatibility report; never edits the source model."""
from __future__ import annotations
import argparse, hashlib, json, shutil, struct, sys
from pathlib import Path
from typing import Any
from urllib.parse import unquote, urlparse

MAX_BYTES=1024*1024*1024
MAGIC=b"glTF"
JSON_CHUNK=0x4E4F534A

class ImportErrorSafe(ValueError): pass

def load_document(path: Path) -> dict[str,Any]:
    if not path.is_file(): raise ImportErrorSafe(f"Input does not exist: {path}")
    raw=path.read_bytes()
    if not 20 <= len(raw) <= MAX_BYTES: raise ImportErrorSafe("Asset size outside safe bounds")
    if path.suffix.lower()==".glb":
        magic,version,total=struct.unpack_from("<4sII",raw)
        if magic!=MAGIC or version!=2 or total!=len(raw): raise ImportErrorSafe("Invalid GLB header/version/length")
        off,doc=12,None
        while off<len(raw):
            if off+8>len(raw): raise ImportErrorSafe("Truncated chunk header")
            size,kind=struct.unpack_from("<II",raw,off); off+=8; end=off+size
            if end>len(raw): raise ImportErrorSafe("Chunk exceeds file bounds")
            if kind==JSON_CHUNK:
                if doc is not None: raise ImportErrorSafe("Multiple JSON chunks")
                doc=json.loads(raw[off:end].decode("utf-8").rstrip(" \\t\\r\\n\\0"))
            off=end
        if doc is None: raise ImportErrorSafe("Missing JSON chunk")
    elif path.suffix.lower()==".gltf": doc=json.loads(raw.decode("utf-8"))
    else: raise ImportErrorSafe("Only .glb/.gltf are supported")
    if not isinstance(doc,dict) or doc.get("asset",{}).get("version")!="2.0": raise ImportErrorSafe("Not a glTF 2.0 document")
    return doc

def inspect_resources(doc:dict[str,Any],source:Path)->list[dict[str,Any]]:
    out=[]
    for section in ("buffers","images"):
        for i,item in enumerate(doc.get(section,[]) if isinstance(doc.get(section,[]),list) else []):
            uri=item.get("uri") if isinstance(item,dict) else None
            if not isinstance(uri,str): continue
            parsed=urlparse(uri)
            if parsed.scheme=="data": status="embedded"
            elif parsed.scheme or parsed.netloc: status="external_uri_not_fetched"
            else:
                rel=Path(unquote(parsed.path))
                if rel.is_absolute() or ".." in rel.parts: status="rejected_unsafe_path"
                else:
                    resolved=(source.parent/rel).resolve()
                    try: resolved.relative_to(source.parent.resolve())
                    except ValueError: status="rejected_path_escape"
                    else: status="present" if resolved.is_file() else "missing"
            out.append({"section":section,"index":i,"uri":uri if status!="embedded" else "embedded:data","status":status})
    return out

def analyze(doc:dict[str,Any],contract:dict[str,Any])->dict[str,Any]:
    errors=[]; morphs=set(); nodes=doc.get("nodes",[]); meshes=doc.get("meshes",[])
    if not isinstance(nodes,list) or not isinstance(meshes,list): return {"structural_errors":["nodes/meshes must be arrays"]}
    joints={n["name"] for n in nodes if isinstance(n,dict) and isinstance(n.get("name"),str)}
    for mi,mesh in enumerate(meshes):
        if not isinstance(mesh,dict): errors.append(f"mesh[{mi}] is not an object"); continue
        names=(mesh.get("extras") or {}).get("targetNames",[])
        if not isinstance(names,list) or not all(isinstance(x,str) for x in names): errors.append(f"mesh[{mi}] targetNames malformed"); continue
        morphs.update(names)
        for pi,prim in enumerate(mesh.get("primitives",[])):
            targets=prim.get("targets",[]) if isinstance(prim,dict) else []
            if names and len(targets)!=len(names): errors.append(f"mesh[{mi}] primitive[{pi}] target count mismatch")
    mapping={}
    for channel in contract["channels"]:
        mapping[channel["name"]"]=next((alias for alias in channel["aliases"] if alias in morphs),None)
        if channel.get("required") and mapping[channel["name"]] is None: errors.append("Missing required morph: "+channel["name"])
    rig={role:next((name for name in aliases if name in joints),None) for role,aliases in contract.get("rig_aliases",{}).items()}
    skin_names=set(); skins=doc.get("skins",[])
    for skin in skins if isinstance(skins,list) else []:
        for idx in skin.get("joints",[]) if isinstance(skin,dict) else []:
            if isinstance(idx,int) and 0<=idx<len(nodes) and isinstance(nodes[idx],dict) and isinstance(nodes[idx].get("name"),str): skin_names.add(nodes[idx]["name"])
    mapped=sum(v is not None for v in mapping.values())
    return {"schema_version":1,"format":"glTF 2.0","morph_count":len(morphs),"morph_mapping":mapping,
      "morphs_unmapped":sorted(morphs-{v for v in mapping.values() if v}),
      "mapped_channel_count":mapped,"contract_channel_count":len(mapping),
      "channel_coverage_percent":round(100*mapped/max(1,len(mapping)),1),
      "complete_18_channel_match":mapped==18,"rig_mapping":rig,"joint_count":len(joints),
      "skinned_joint_count":len(skin_names),"skin_count":len(skins) if isinstance(skins,list) else 0,
      "animation_count":len(doc.get("animations",[])) if isinstance(doc.get("animations",[]),list) else 0,
      "structural_errors":errors,"compatible_for_review":not errors and bool(skins),
      "limitations":["Morph presence does not prove correct deformation; visually inspect each target.",
                     "Bone aliases do not prove rest-pose or skin-weight compatibility."]}

def sha256(path:Path)->str:
    h=hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda:f.read(1024*1024),b""): h.update(block)
    return h.hexdigest()

def main(argv=None)->int:
    p=argparse.ArgumentParser(description=__doc__); p.add_argument("asset",type=Path)
    p.add_argument("--contract",type=Path,default=Path(__file__).resolve().parents[1]/"contracts/automindai_morph_contract_v1.json")
    p.add_argument("--report",type=Path); p.add_argument("--copy-to",type=Path); a=p.parse_args(argv)
    try:
        contract=json.loads(a.contract.read_text(encoding="utf-8")); doc=load_document(a.asset)
        result=analyze(doc,contract); result["source_file"]=a.asset.name; result["source_sha256"]=sha256(a.asset)
        result["external_resources"]=inspect_resources(doc,a.asset)
        result["resource_errors"]=[x for x in result["external_resources"] if x["status"] in ("missing","rejected_unsafe_path","rejected_path_escape")]
        if result["resource_errors"]: result["compatible_for_review"]=False
        if a.copy_to and result["compatible_for_review"]:
            a.copy_to.mkdir(parents=True,exist_ok=True); shutil.copy2(a.asset,a.copy_to/a.asset.name)
            result["copied_to"]=str(a.copy_to/a.asset.name)
        payload=json.dumps(result,indent=2,ensure_ascii=False)+"\\n"
        if a.report: a.report.parent.mkdir(parents=True,exist_ok=True); a.report.write_text(payload,encoding="utf-8")
        print(payload); return 0 if not result["structural_errors"] else 2
    except (OSError,ValueError,KeyError,TypeError,json.JSONDecodeError,struct.error) as e:
        print(f"Import analysis failed: {e}",file=sys.stderr); return 2
if __name__=="__main__": raise SystemExit(main())