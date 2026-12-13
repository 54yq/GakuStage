from pathlib import Path
import sys
s=Path('src/StagePhotographyPlayback.hpp').read_text(encoding='utf-8-sig')
def part(a,b):
    return s[s.index(a):s.index(b,s.index(a))]
Path(sys.argv[1],'graph_roots.inl').write_text(
    part('    static constexpr int maxGraphRoots','    struct PlayableTime')+
    part('        template<class Visit>','        void RememberTimes')+
    part('        struct SourcePause','        bool Step('),encoding='utf-8')
