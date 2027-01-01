"""Every emitter of a Cascade effect, module by module, with its curves. Disabled modules are marked OFF.

    extractor json /Game/.../An_Effect > effect.json; python tools/study/effect.py effect.json [part of an emitter's name]
"""
import json
import sys

text = open(sys.argv[1], encoding="utf-8", errors="ignore").read()
only = sys.argv[2].lower() if len(sys.argv) > 2 else ""
decoder, objects, at = json.JSONDecoder(), [], text.find("{")
while at >= 0:
    try:
        found, end = decoder.raw_decode(text, at)
    except ValueError:
        break
    objects.append(found)
    at = text.find("{", end)


def pointed(reference):
    path = reference.get("ObjectPath", "") if isinstance(reference, dict) else ""
    number = path.rsplit(".", 1)[-1]
    return objects[int(number)] if number.isdigit() else None


def short(value):
    if not isinstance(value, dict):
        return value
    if "ObjectName" in value:
        return value["ObjectName"]
    if "Table" in value:
        return {k: v for k, v in (value["Table"] or {}).items() if k in ("Values", "TimeScale", "TimeBias", "Op", "EntryStride")}
    return {k: short(v) for k, v in value.items()}


for emitter in (o for o in objects if o["Type"].endswith("SpriteEmitter") and "Properties" in o):
    its = emitter["Properties"]
    if only not in str(its.get("EmitterName", "")).lower():
        continue
    print("\nEMITTER", its.get("EmitterName"))
    level = pointed(its["LODLevels"][0])["Properties"]
    for reference in [level.get("RequiredModule"), level.get("SpawnModule"), level.get("TypeDataModule"), *level.get("Modules", [])]:
        module = pointed(reference)
        if not module:
            continue
        fields = module.get("Properties") or {}
        off = " OFF" if fields.get("bEnabled") is False else ""
        shown = {k: short(v) for k, v in fields.items() if k not in ("ModuleEditorColor", "LODValidity", "bEnabled")}
        print("  " + module["Type"].replace("ParticleModule", "") + off, json.dumps(shown)[:900])
