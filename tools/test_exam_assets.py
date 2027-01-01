"""Offline audit of all prepared exam entries against their authored timelines."""
import json
from pathlib import Path
import sys
import UnityPy
from prepare_roar_timeline import live_monitor_camera
from exam_profiles import LOCATIONS, NIA_MOVIES, NIA_OUTDOOR, ROOMS, SECOND, COURTS
from prepare_hif_stage_effects import EXAM_STAGE
from native_stage_import import inspect_master, read_master, referenced_tracks, target_name, track_inventory
from prepared_bundle_source import bundle_input
from audit_native_lives import rows_from_catalog


def active_in_scene(component):
    if not component.m_Enabled:
        return False
    transform = component.m_GameObject.read().m_Component[0].component
    while transform.m_PathID:
        node = transform.read()
        if not node.m_GameObject.read().m_IsActive:
            return False
        transform = node.m_Father
    return True


def verify_lighting(scene, original, duration):
    # Mirrors RoarTimeline::BindMaster. A successful actor mount alone is insufficient.
    master = read_master(scene)
    asset = master.m_PlayableAsset.deref()
    roots = [track.read_typetree() for track in referenced_tracks(asset, asset.read_typetree()["m_Tracks"])]
    children = {"Light", "EquipmentController", "Gobo"}
    for name in children | {"BPM"}:
        root, = (r for r in roots if r["m_Name"] == name)
        assert not root["m_Muted"] and root["m_Clips"], name
    actual = inspect_master(master)
    # The source can leave non-lighting controls such as Camera unbound.
    source = read_master(original)
    timeline = source.m_PlayableAsset.deref()
    original_roots = {r.read_typetree()["m_Name"]: r for r in
                      referenced_tracks(timeline, timeline.read_typetree()["m_Tracks"])}
    references = dict(source.m_ExposedReferences.m_References)
    assert set(actual) == children
    for name in children:
        # Some battles have an empty Gobo timeline by design.
        track = original_roots[name]
        clip, = track.read_typetree()["m_Clips"]
        control, = referenced_tracks(track, [clip["m_Asset"]])
        linked = references[control.read_typetree()["directorReference"]["exposedName"]]
        assert target_name(linked) == name and linked.type.name == "PlayableDirector", name
        assert actual[name]["tracks"] == track_inventory(linked.read()), name
        window, = actual[name]["windows"]
        assert abs(window["duration"] - duration) < .001, name
        assert window == {"start": clip["m_Start"], "duration": clip["m_Duration"],
                          "clipIn": clip["m_ClipIn"], "timeScale": clip["m_TimeScale"]}, name

    directors = {target_name(o.read().m_GameObject): o for o in scene.objects
                 if o.type.name == "PlayableDirector"}
    for name in children | {"MasterTimeline"}:
        director = directors[name].read()
        assert active_in_scene(director) and director.m_DirectorUpdateMode == 3, name

    # Follow the actual references used by NativeStageEquipment, including the receiver.
    def local(ref):
        assert not ref["m_FileID"] and ref["m_PathID"]
        return directors["MasterTimeline"].assets_file.objects[ref["m_PathID"]]

    host, = (c.component.deref() for c in master.m_GameObject.read().m_Component
             if c.component.type.name == "MonoBehaviour"
             and c.component.read().m_Script.read().m_ClassName == "CampusLiveTimelineController")
    fields = host.read_typetree()
    assert local(fields["_master"]).path_id == directors["MasterTimeline"].path_id
    controller = local(fields["_equipmentController"])
    receiver = local(fields["_equipmentReceiver"])
    assert active_in_scene(host.read()) and active_in_scene(controller.read()) and active_in_scene(receiver.read())
    assert local(controller.read_typetree()["_director"]).path_id == directors["EquipmentController"].path_id
    fixtures = receiver.read_typetree()["_equipments"]
    assert fixtures and all(local(item) is not None for item in fixtures)
    for item in (controller, receiver):
        assert item.get_raw_data() == source.object_reader.assets_file.objects[item.path_id].get_raw_data()


def verify(base, game):
    UnityPy.config.FALLBACK_UNITY_VERSION = "6000.0.77f1"
    rows = rows_from_catalog()
    catalog = {r["name"]: r for r in rows.values()}
    finals = {
        EXAM_STAGE: ("tln_hif_final-001_battle", "eff_cav_mov_hif_final-001_ingame"),
        SECOND: ("tln_hif_final-002_battle", "eff_cav_mov_hif_final-002_ingame"),
        **{name: ("tln_audition_final-001_battle", movie) for name, movie in NIA_MOVIES.items()},
    }
    # Verify the native scene split independently of the production alias table.
    outdoor = {ROOMS[2]: "normal", ROOMS[2]+"-exam-easy": "easy",
               ROOMS[2]+"-exam-hard": "hard", ROOMS[3]: "veryhard"}
    assert set(NIA_OUTDOOR) == set(outdoor)
    for key, level in outdoor.items():
        finals[key] = ("tln_audition_final-001_battle", "eff_cav_mov_audition_final"+level+"-001")
    assert {p.name.removesuffix(".performance.json") for p in base.glob("*.performance.json")} == set(LOCATIONS)
    for key in LOCATIONS:
        p = json.loads((base / (key + ".performance.json")).read_bytes())
        assert p["stage"] == LOCATIONS[key]
        if p["stage"] in COURTS:
            assert p["environmentPrefab"] == "mdl_env_grp_audition-00_" + COURTS[p["stage"]]
        assert len(p["hifActorMotions"]) == 4
        assert abs(p["hifActorDuration"] - (26.466667 if key == SECOND else 22.033333)) < .001
        assert p["nativeLightingMaster"] is (key in finals), key
        assert p["cameraRenderShadows"] and p["offscreenMonitor"] == (key in finals)
        assert p["warmup"]["timeline"] == p["timeline"]
        assert p["warmup"]["stage"] == p["stage"]
        if key in outdoor:
            stage = ROOMS[3] if outdoor[key] == "veryhard" else ROOMS[2]
            assert p["stage"] == stage and p["venueEffects"]
            assert abs(p["durationSeconds"] - 72.466667) < .001
            assert [[axis[0][-1] for axis in mark[0]] for mark in p["hifActorMarks"]] == [
                [dx, 1.2, 0, 0, 0, 0] for dx in (0, -1.2, 1.2)]
            raw = bundle_input(dict(id=stage, path="", octoMd5=catalog[stage]["md5"]), game)
            venue = UnityPy.load(raw)
            assert sum(o.type.name == "Light" and active_in_scene(o.read()) for o in venue.objects) == 3
            panel = "Geo_panel0" if stage == ROOMS[3] else "Geo_panel2"
            assert any(o.type.name == "GameObject" and o.read().m_Name == panel for o in venue.objects)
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
            assert not read_master(scene).m_PlayableAsset.m_PathID
            stage = p["stage"]
            raw = bundle_input(dict(id=stage, path="", octoMd5=catalog[stage]["md5"]), game)
            assert any(o.type.name == "Light" and active_in_scene(o.read())
                       for o in UnityPy.load(raw).objects), key
            assert not any(k.startswith("eff_cav_mov_") for k in deps)
        else:
            source, movie = finals[key]
            assert {"Light", "EquipmentController", "MasterTimeline", "Effect", "Gobo",
                    "PropPresentation", "Actor", "Monitor"} <= actors
            assert ("Crowd" in actors) == (key in NIA_MOVIES or key in outdoor)
            if key in (EXAM_STAGE, SECOND):
                family = "final02" if key == SECOND else "final01"
                assert p["hifActorMotions"] == [
                    f"mot_aud_chr_cmmn_cmmn-hif-{family}-idle-{label}-001_lp" for label in "abcd"]
                assert all(name + ".bundle" in deps for name in p["hifActorMotions"])
                assert [clip["motionBundle"] for clip in p["actorProps"][0]["clips"]] == p["hifActorMotions"]
            if key == SECOND:
                assert len(p["hifActorMarks"]) == 1 and abs(p["durationSeconds"] - 26.5) < .001
                assert len(p["hifCameras"]) == 4
                assert [axis[0][-1] for axis in p["hifActorMarks"][0][0]] == [0, 2, 0, 0, 0, 0]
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
            raw = bundle_input(dict(id=movie, path="", octoMd5=catalog[movie]["md5"]), game)
            clip, = (o for o in UnityPy.load(raw).objects if o.type.name == "VideoClip")
            ref = player.read().m_VideoClip
            assert ref.m_FileID > 0 and ref.m_PathID == clip.path_id
            assert player.assets_file.externals[ref.m_FileID - 1].path.endswith("/" + clip.assets_file.name)
            assert {k for k in deps if k.startswith("eff_cav_mov_")} == {movie + ".bundle"}
            assert all(rows[i]["name"] + ".bundle" in deps for i in catalog[source]["children"])
            original = UnityPy.load(bundle_input(dict(id=source, path="", octoMd5=catalog[source]["md5"]), game))
            verify_lighting(scene, original, p["durationSeconds"])
            for kind in ("Light", "MeshRenderer", "ParticleSystem", "Transform"):
                def ids(env):
                    return {o.path_id for o in env.objects if o.type.name == kind}
                assert ids(scene) == ids(original), (key, kind)
        print(key, sorted(actors), len(deps))


if __name__ == "__main__":
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
