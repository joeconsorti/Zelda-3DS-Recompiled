#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Assemble a standalone phone-test APK from verified session and converter outputs.
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
session=$(realpath "${1:?session library directory}")
installer=$(realpath "${2:?importer directory}")
shared=$(realpath "${3:?Saria source tree}")/src/android/app/src/main
store=$(realpath "${4:?signing keystore}")
alias=${5:?signing alias}
dest=$(realpath -m "${6:?output APK}")
version=${7:?numeric test revision}
[[ ! -e $dest ]] || { echo "Output already exists" >&2; exit 1; }
# The map and its HD lettering are release inputs, never user imports.
sha256sum --check --strict verification/atlas.sha256
python3 -B verification/display_program.py preflight "$session" "$installer"
out=$(mktemp -d "${TMPDIR:?}/apk.XXXXXXXX")
tools=${ANDROID_BUILD_TOOLS:?}
mkdir "$out"/{classes,dex,jni}
javac=("${JAVAC:-javac}" -J-XX:-UsePerfData -J-XX:ActiveProcessorCount=2 -J-Xmx160m -source 11 -target 11 -Xlint:-options)
"${javac[@]}" -h "$out/jni" -cp "$ANDROID_JAR" -d "$out/classes" port/android/*.java ../../tools/updates/*.java \
    "$shared/java/org/citra/citra_emu/overlay/SariaTouchArt.java"
java -XX:-UsePerfData -XX:ActiveProcessorCount=2 -Xmx192m -Djava.io.tmpdir="$out" -cp "$tools/lib/d8.jar" \
    com.android.tools.r8.D8 --release --min-api 28 --lib "$ANDROID_JAR" --output "$out/dex" \
    $(find "$out/classes" -name '*.class')
"$tools/aapt2" compile --dir port/android/res -o "$out/resources.zip"
"$tools/aapt2" link -I "$ANDROID_JAR" --manifest port/android/AndroidManifest.xml --version-code "$version" \
    --version-name "Alpha 0.1.4" -o "$out/base.apk" "$out/resources.zip"
python3 -B - "$out" "$session" "$installer" "$shared" <<'PY'
from pathlib import Path
import re,sys,zipfile,subprocess
from port.local.bootstrap import Extensions
out,session,installer,shared=map(Path,sys.argv[1:])
for owner,lib in [('GameActivity',session/'libsaria_port.so'),('GameInstall',installer/'libmmimport.so')]:
    header=(out/'jni'/('org_saria_termina_'+owner+'.h')).read_text()
    symbols=subprocess.check_output(['nm','-D','--defined-only',lib],text=True)
    def names(t):return set(re.findall(r'Java_org_saria_termina_\w+',t))
    if not names(header) or names(header)!=names(symbols):raise ValueError(owner+' JNI mismatch')
    print(owner,len(names(header)),'JNI exports')
libs=[session/'libsaria_port.so']+[installer/f for f in ('libconvert.so','libmmimport.so','libpython3.14.so')]
sys.path.insert(0,str(Path('../../tools/renderer').resolve()))
from archive import compiler
libs.append(compiler())
finder=Extensions('')
for path in sorted(installer.glob('libpy_*.so')):
    if not finder.find_spec(path.stem[6:],None):raise ValueError(path.name)
    libs.append(path)
available={lib.name for lib in libs}|{'libc.so','liblog.so','libz.so','libandroid.so','libaaudio.so','libvulkan.so','libm.so','libdl.so'}
for lib in libs:
    data=subprocess.check_output(['readelf','-Whld',lib],text=True)
    missing=set(re.findall(r'NEEDED.*?\[(.*?)\]',data))-available
    if missing or 'AArch64' not in data or 'TEXTREL' in data:raise ValueError((lib,missing))
    loads=[line.split() for line in data.splitlines() if line.strip().startswith('LOAD ')]
    if not loads or any(int(line[-1],16)<16384 or ('W' in ''.join(line[6:]) and 'E' in ''.join(line[6:])) for line in loads):
        raise ValueError('segment flags/alignment '+str(lib))
print(len(libs),'ARM64 libraries, dependencies and page alignment checked')
with zipfile.ZipFile(installer/'python314.zip') as runtime:
    required={'import_game.py','bootstrap.py','sites.dat','local_thumb.py','thunks.py','dispatch.dat','encodings/__init__.py'}
    if not required.issubset(runtime.namelist()) or runtime.testzip():raise ValueError('incomplete importer')
    for file in runtime.infolist():
        if file.compress_type!=0 or (not file.filename.endswith('.py') and file.filename not in required|{'LICENSE.txt'}):
            raise ValueError(file.filename)
with zipfile.ZipFile(out/'base.apk','a',zipfile.ZIP_DEFLATED) as apk:
    apk.write(out/'dex/classes.dex','classes.dex')
    for lib in libs:apk.write(lib,'lib/arm64-v8a/'+lib.name)
    apk.write(installer/'python314.zip','assets/python314.zip')
    for row in Path('verification/atlas.sha256').read_text().splitlines():
        src=Path(row.split()[1])
        if src.suffix=='.png':apk.write(src,'assets/map/'+src.name)
    apk.write('port/android/map/CREDITS.txt','assets/map/CREDITS.txt')
    apk.write('vendor/dekui/externals/rocknroll-one/latin.ttf','assets/map/latin.ttf')
    apk.write('port/android/grove.webp','assets/grove.webp')
    for name in ("rocknroll-one","mm3d-imgui"):
        apk.write("vendor/dekui/externals/"+name+"/LICENSE.txt","assets/licenses/"+name+".txt")
    apk.write("../../CREDITS-Alpha.txt","assets/licenses/Credits.txt")
    for notice in ("Runtime.txt","ImGui.txt","Compiler.txt"):
        apk.write("../../notices/"+notice,"assets/licenses/"+notice)
    apk.write("vendor/dekui/license.txt","assets/licenses/DekUI.txt")
    for name in ('button_start','button_start_pressed','button_select','button_select_pressed','stick_main',
                 'stick_main_pressed','stick_main_range','stick_c_range','stick_c_pressed'):
        apk.write(shared/'res/drawable-xxxhdpi'/(name+'.png'),'assets/'+name+'.png')
PY
"$tools/zipalign" -f -P 16 4 "$out/base.apk" "$out/aligned.apk"
"$tools/apksigner" sign --ks "$store" --ks-key-alias "$alias" --ks-pass stdin --v4-signing-enabled false \
    --out "$out/signed.apk" "$out/aligned.apk"
"$tools/apksigner" verify --verbose --print-certs "$out/signed.apk"
"$tools/zipalign" -c -P 16 4 "$out/signed.apk"
"$tools/aapt" dump badging "$out/signed.apk" >"$out/badging"
grep -E '^(package:|sdkVersion|targetSdkVersion|launchable-activity:|native-code:)' "$out/badging"
grep -q "launchable-activity: name='org.saria.termina.HomeActivity'" "$out/badging"
unzip -tq "$out/signed.apk"
python3 -B - "$out/signed.apk" <<'PY'
import hashlib,sys,zipfile
from pathlib import Path
with zipfile.ZipFile(sys.argv[1]) as apk:
    for row in Path("verification/atlas.sha256").read_text().splitlines():
        digest,src=row.split()
        data=apk.read("assets/map/"+Path(src).name)
        if hashlib.sha256(data).hexdigest()!=digest:raise ValueError("Wrong map asset: "+src)
    if b"Load map image" in apk.read("classes.dex"):raise ValueError("Unexpected map picker")
print("Verified embedded Termina painting and HD lettering")
PY
cp "$out/signed.apk" "$dest"
sha256sum "$dest"
