# Generate test copies without Unity binding and expose fixture fields only in tests.
from pathlib import Path
import sys, subprocess
out=Path(sys.argv[1])
for name in ('NativeStageFog','NativeStageEquipment'):
    path=Path('src',name+'.hpp')
    content=(subprocess.check_output(['git','show',sys.argv[2]+':'+path.as_posix()]).decode('utf-8-sig')
             if len(sys.argv)>2 else path.read_text(encoding='utf-8-sig'))
    content=content[:content.index('    void Bind(')]+content[content.index('    void Apply('):]
    content=content.replace('#include "PhotographyLighting.hpp"','').replace('class '+name+' {','struct '+name+' {')
    (out/path.name).write_text(content,encoding='utf-8')
