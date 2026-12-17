"""Bake particle texture references for a prepared Live without embedding assets."""
import UnityPy


def scan(source):
    materials = {}
    objects = list(UnityPy.load(source).objects)
    refs = set()
    for obj in objects:
        if obj.type.name != "ParticleSystemRenderer":
            continue
        for ptr in obj.read().m_Materials:
            if not ptr.path_id:
                continue
            name = (ptr.assetsfile.externals[ptr.file_id-1].path.replace("\\", "/").split("/")[-1]
                    if ptr.file_id else ptr.assetsfile.name)
            refs.add((name.lower(), ptr.path_id))
    for obj in objects:
        if obj.type.name != "Material" or (obj.assets_file.name.lower(), obj.path_id) not in refs:
            continue
        material = obj.read()
        name = material.m_Name
        if not name.startswith("eff_ps_live_mat_") or not name.isascii():
            continue
        slots = {key for key, v in material.m_SavedProperties.m_TexEnvs if v.m_Texture.path_id}
        if slots:
            materials.setdefault(name, set()).update(slots)
    return [dict(name=name, slots=[dict(key=k) for k in sorted(slots)])
            for name, slots in sorted(materials.items())]


def attach(profile, materials):
    profile["warmup"] = dict(version=2, stage=profile["stage"], timeline=profile["timeline"],
                             cameras=profile.get("endingCameraCount") or len(profile.get("cameraShots", [])),
                             materials=materials)


def bake(profile, scene):
    if scene.name != profile["timeline"]:
        raise ValueError("Wrong source timeline for warmup")
    attach(profile, scan(str(scene)))
