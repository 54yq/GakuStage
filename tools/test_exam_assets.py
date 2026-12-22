"""Offline audit of the seven prepared exam entries against their authored timelines."""
import json
from pathlib import Path
import sys
import UnityPy
from prepare_roar_timeline import live_monitor_camera
from prepare_standalone_venues import NIA_MOVIE
from prepare_hif_stage_effects import EXAM_STAGE
from native_stage_import import target_name
from prepared_bundle_source import bundle_input
from audit_native_lives import rows_from_catalog


def verify(base, game):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = rows_from_catalog()
    catalog = {r["name"]: r for r in rows.values()}
    finals = {
        EXAM_STAGE: ("tln_hif_final-001_battle", "eff_cav_mov_hif_final-001_ingame"),
        "env_3d_live_audition-00-00-noon": ("tln_audition_final-001_battle", NIA_MOVIE),
    }
    entries = list(finals) + ["env_3d_live_courtyard-00-00-noon-exam"] + [
        f"env_3d_prod_audition-0{i}-00-noon" for i in range(4)]
    for key in entries:
        p = json.loads((base / (key + ".performance.json")).read_bytes())
        assert p["stage"] == key.removesuffix("-exam")
        assert p["cameraRenderShadows"] and p["offscreenMonitor"] == (key in finals)
        assert p["warmup"]["timeline"] == p["timeline"]
        scene = UnityPy.load(str(base / p["timeline"]))
        actors = set()
        for o in scene.objects:
            if o.type.name != "PlayableDirector":
                continue
            d = o.read()
            if d.m_Enabled:
                assert d.m_GameObject.read().m_IsActive and not d.m_InitialState
                actors.add(target_name(d.m_GameObject))
        deps = set((base / (p["timeline"] + ".deps")).read_text().splitlines())
        assert deps == {x.split()[0] for x in (base / (p["timeline"] + ".octo.tsv")).read_text().splitlines()}
        assert all(name.removesuffix(".bundle") in catalog for name in deps)
        group = p.get("environmentPrefab")
        if group:
            assert group + ".bundle" in deps
            raw = bundle_input(dict(id=group, path="", octoMd5=catalog[group]["md5"]), game)
            bundle, = (o.read() for o in UnityPy.load(raw).objects if o.type.name == "AssetBundle")
            assert any(k == group and v.asset.type.name == "GameObject" for k, v in bundle.m_Container)
            assert all(rows[i]["name"] + ".bundle" in deps for i in catalog[group]["children"])
        assert bool(group) == any(k in key for k in ("courtyard", "prod_audition-00-", "prod_audition-01-"))
        cameras = [o for o in scene.objects if o.type.name == "Camera" and o.read().m_Enabled]
        players = [o for o in scene.objects if o.type.name == "VideoPlayer" and o.read().m_Enabled]
        if key not in finals:
            assert actors == {"Actor"} and not cameras and not players
            assert not any(k.startswith("eff_cav_mov_") for k in deps)
        else:
            source, movie = finals[key]
            assert {"Light", "EquipmentController", "MasterTimeline", "Effect", "Gobo",
                    "PropPresentation", "Actor", "Monitor"} <= actors
            assert ("Crowd" in actors) == (movie == NIA_MOVIE)
            if key == EXAM_STAGE:
                assert len(p["hifActorMarks"]) == 5
                assert all(m[0][1][0][-1] == 2 for m in p["hifActorMarks"])
            canvas, = (o.read() for o in scene.objects if o.type.name == "Canvas" and o.read().m_Enabled)
            cam, = cameras
            assert canvas.m_Camera.m_FileID == 0 and canvas.m_Camera.m_PathID == cam.path_id
            assert canvas.m_GameObject.read().m_IsActive
            assert canvas.m_GameObject.read().m_Component[0].component.read().m_Father.read().m_GameObject.read().m_IsActive
            assert live_monitor_camera(cam, cam.read(), actors)
            player, = players
            clip, = (o for o in UnityPy.load(str(base / (movie + ".bundle"))).objects if o.type.name == "VideoClip")
            ref = player.read().m_VideoClip
            assert ref.m_FileID > 0 and ref.m_PathID == clip.path_id
            assert player.assets_file.externals[ref.m_FileID - 1].path.endswith("/" + clip.assets_file.name)
            assert movie + ".bundle" in deps
            assert all(rows[i]["name"] + ".bundle" in deps for i in catalog[source]["children"])
            original = UnityPy.load(bundle_input(dict(id=source, path="", octoMd5=catalog[source]["md5"]), game))
            for kind in ("Light", "MeshRenderer", "ParticleSystem", "Transform"):
                def ids(env):
                    return {o.path_id for o in env.objects if o.type.name == kind}
                assert ids(scene) == ids(original), (key, kind)
        print(key, sorted(actors), len(deps))


if __name__ == "__main__":
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
