#pragma once

#include <string_view>

namespace GakuStage {

struct LiveFocusRepair { std::string_view stage, shot; };

// Cuts verified in the Stage render stack to fall back to 1 m with a rearward focus marker.
inline constexpr LiveFocusRepair liveFocusRepairs[]{
    {"env_3d_live_all003-00-noon", "mot_live_all-003_in_c_007"},
    {"env_3d_live_all003-00-noon", "mot_live_all-003_in_c_066"},
    {"env_3d_live_all005-00-noon", "mot_live_all-005_in_c_017"},
    {"env_3d_live_all007-00-noon", "mot_live_all-007_in_c_026"},
    {"env_3d_live_all013-00-noon", "mot_live_all-013_in_c_023"},
    {"env_3d_live_all013-00-noon", "mot_live_all-013_in_c_032"},
    {"env_3d_live_all015-00-noon", "mot_live_all-015_in_c_017"},
    {"env_3d_live_all015-00-noon", "mot_live_all-015_in_c_030"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_019"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_029"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_035"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_088"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_104"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_106"},
    {"env_3d_live_all016-00-noon", "mot_live_all-016_in_c_109"},
    {"env_3d_live_amao002-00-night", "mot_live_amao-002_in_c_049"},
    {"env_3d_live_amao004-00-noon", "mot_live_amao-004_in_c_059"},
    {"env_3d_live_fktn002-00-noon", "mot_live_fktn-002_in_c_090"},
    {"env_3d_live_fktn002-00-noon", "mot_live_fktn-002_in_c_106"},
    {"env_3d_live_fktn004-00-noon", "mot_live_fktn-004_in_c_073"},
    {"env_3d_live_hrnm004-00-noon", "mot_live_hrnm-004_in_c_035"},
    {"env_3d_live_hrnm004-00-noon", "mot_live_hrnm-004_in_c_048"},
    {"env_3d_live_hrnm004-00-noon", "mot_live_hrnm-004_in_c_053"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_003"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_013"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_043"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_050"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_056"},
    {"env_3d_live_hski004-00-noon", "mot_live_hski-004_in_c_057"},
    {"env_3d_live_jsna001-00-noon", "mot_live_jsna-001_in_c_050"},
    {"env_3d_live_jsna006-00-noon", "mot_live_jsna-006_in_c_039"},
    {"env_3d_live_kcna002-00-noon", "mot_live_kcna-002_in_c_047"},
    {"env_3d_live_kcna004-00-noon", "mot_live_kcna-004_in_c_000"},
    {"env_3d_live_kcna004-00-noon", "mot_live_kcna-004_in_c_017"},
    {"env_3d_live_kllj002-00-night", "mot_live_kllj-002_in_c_068"},
    {"env_3d_live_shro002-00-night", "mot_live_shro-002_in_c_048"},
    {"env_3d_live_shro006-00-noon", "mot_live_shro-006_in_c_047"},
    {"env_3d_live_shro006-00-noon", "mot_live_shro-006_in_c_082"},
    {"env_3d_live_ssmk001-00-noon", "mot_live_ssmk-001_in_c_091"},
    {"env_3d_live_ssmk002-00-night", "mot_live_ssmk-002_in_c_015"},
    {"env_3d_live_unit001-00-night", "mot_live_unit-001_in_c_040"},
    {"env_3d_live_unit001-00-night", "mot_live_unit-001_in_c_059"},
    {"env_3d_live_unit001-00-night", "mot_live_unit-001_in_c_066"},
    {"env_3d_live_unit002-00-night", "mot_live_unit-002_in_c_056"},
    {"env_3d_live_unit002-00-night", "mot_live_unit-002_in_c_079"},
    {"env_3d_live_unit002-00-night", "mot_live_unit-002_in_c_081"},
    {"env_3d_live_unit002-00-night", "mot_live_unit-002_in_c_082"},
    {"env_3d_live_unit002-00-night", "mot_live_unit-002_in_c_095"},
    {"env_3d_live_unit004-00-noon", "mot_live_unit-004_in_c_009"},
    {"env_3d_live_unit004-00-noon", "mot_live_unit-004_in_c_011"},
    {"env_3d_live_unit004-00-noon", "mot_live_unit-004_in_c_013"},
    {"env_3d_live_unit005-00-noon", "mot_live_unit-005_in_c_052"},
};

}
