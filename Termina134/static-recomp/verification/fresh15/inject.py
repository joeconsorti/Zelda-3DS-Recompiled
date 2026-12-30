"""Build a temporary fault-injection harness. Never modify APK sources."""
import sys
from pathlib import Path
root=Path(sys.argv[1])
for path in Path(".").glob("*.hpp"):
    (root/path.name).write_bytes(path.read_bytes())
def replace(path,old,new):
    source=Path(path).read_text()
    assert source.count(old)==1
    (root/Path(path).name).write_text(source.replace(old,new))
replace('fresh.cpp','if(!b.graphics.handle(b,c,op)){','''if(([&](){ static bool mesh=false,ui=false;
            bool reject=false;
            if(getenv("MM_FAULTS")){
                if(op==EmitMesh && !mesh)reject=mesh=true;
                if(op==DrawUi && !ui)reject=ui=true;
                if(reject)b.graphics.problem="test injection";
            }
            return reject; }()) || !b.graphics.handle(b,c,op)){''')
replace('joker_audio.hpp','if(!prepareScore(host,index))return decline();','''if(getenv("MM_FAULTS") && !host.rejectedAudio)return decline();
            if(!prepareScore(host,index))return decline();''')
replace('verification/check_live.cpp','    return rc!=ok || t.frame!=t.end','''    std::cerr<<"Rejected mesh="<<app->rejectedMeshes<<" ui="<<app->rejectedUi<<" audio="<<app->rejectedAudio<<std::endl;
    if(getenv("MM_FAULTS"))assert(app->rejectedUi && app->rejectedAudio);
    return rc!=ok || t.frame!=t.end''')
s=Path('verification/replay_session.sh').read_text().replace('cd "$(dirname "$0")/.."','true').replace('fresh.cpp verification/check_live.cpp','"$X/fresh.cpp" "$X/check_live.cpp"').replace('-I. -I"$tables"','-I. -Iverification -I"$tables"')
(root/'inject.sh').write_text(s)
