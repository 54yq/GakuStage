"""Stable public exam identifiers and the underlying photography scenes."""

HIF = "env_3d_prod_hifstage-00-00-noon"
SECOND = HIF + "-exam-final02"
NIA = "env_3d_live_audition-00-00-noon"
NIA_MOVIES = {
    NIA + ("" if level == "normal" else "-exam-" + level):
    "eff_cav_mov_audition_final" + level + "-001"
    for level in ("normal", "easy", "hard", "veryhard")
}
# One layout in these resources can serve several rounds. Do not duplicate it.
COURTS = {
    "env_3d_live_courtyard-00-00-noon": "mid-00",
    "env_3d_live_courtyard-00-00-evening": "fin-00",
    "env_3d_live_courtyard-00-01-noon": "hif-00",
}
ROOMS = [f"env_3d_prod_audition-0{i}-00-noon" for i in range(4)]
# The game's ProduceNiaAuditionFinalCommon / FinalVeryHard scenes use the
# same NiaAuditionBattle timeline. Only the screen depends on difficulty.
NIA_OUTDOOR = {
    ROOMS[2]: NIA,
    ROOMS[2] + "-exam-easy": NIA + "-exam-easy",
    ROOMS[2] + "-exam-hard": NIA + "-exam-hard",
    ROOMS[3]: NIA + "-exam-veryhard",
}
LOCATIONS = {
    **{name: name for name in ROOMS[:2]},
    **{name: name.split("-exam-")[0] for name in NIA_OUTDOOR},
    **{name + "-exam": name for name in COURTS},
    **{name: NIA for name in NIA_MOVIES},
    HIF: HIF, SECOND: HIF,
}


def request_key(profile):
    # A courtyard's base request selects its exam. Album endings use a version.
    return profile.removesuffix("-exam")


def source_name(profile):
    if profile == SECOND:
        return "tln_hif_final-002_battle"
    if profile == HIF:
        return "tln_hif_final-001_battle"
    return "tln_audition_final-001_battle"
