# SPDX-License-Identifier: GPL-2.0-or-later
"""Expose already validated compiler decisions in a build-only copy."""
import sys
from pathlib import Path

src, dst = map(Path, sys.argv[1:])
code = (src / 'phone/compiler.cpp').read_text()
for anchor, statement in [
    ('void call(Helper h,U arg,bool dynamic=false) {','win64::helper(h,arg);'),
    ('start[i]=pos();\n            auto mark=links.size();','win64::begin();'),
    ('mod.offsets[i]=start[i]*4;', 'win64::accepted(i,w,binding);')
]:
    if code.count(anchor) != 1:
        raise SystemExit('Unsupported compiler revision: ' + anchor)
    code = code.replace(anchor,anchor+'\n                '+statement)
dst.write_text('#include "decisions.hpp"\n' + code)

# Keep early host code identical to the release projects. Extract only
# self-contained boundaries, requiring unique markers and complete functions.
def section(text, first, end):
    if text.count(first)!=1:
        raise ValueError('Unexpected host source: '+first)
    i=text.index(first)
    return text[i:text.index(end,i)]

if (src/'fresh.cpp').is_file():
    host=(src/'fresh.cpp').read_text()
    startup=section(host,'        if(status==timeslice && c.svc==port::constructors','        if(status!=kernel_call)break;')
    startup=startup.replace('return 3;', 'return bad_memory;')
    service=section(host,'        case 2:\n            if(r[2]<0xe000000','        }break;\n    }\n#ifdef TERMINA_SESSION')
    service=service.replace('return 4;', 'return host_failure;')
    (dst.parent/'mm_constructors.inc').write_text(startup)
    (dst.parent/'mm_services.inc').write_text(service)
else:
    host=(src/'port/platform.cpp').read_text()
    startup=section(host,'bool Platform::startArenas(Context& c){','bool Platform::releaseReservation(')
    (dst.parent/'oot_arenas.inc').write_text(startup.replace('Platform::startArenas','startArenas'))
