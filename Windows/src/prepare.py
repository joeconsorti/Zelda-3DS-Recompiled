# SPDX-License-Identifier: GPL-2.0-or-later
import argparse
import contextlib
import ctypes as ct
import hashlib
import os
from pathlib import Path
import shutil
import struct
import sys
import zipfile
import tempfile
# A GUI-subsystem launcher has no console streams on double-click.
if sys.stdout is None:
    sys.stdout = open(os.devnull,'w')
if sys.stderr is None:
    sys.stderr = open(os.devnull,'w')
import import_game
from session_log import SessionLog

log = None

ROOT = Path(__file__).resolve().parent.parent
EXPECTED = {
    'OOT3D': {
        'initial.bin':'ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020',
        'entries.bin':'27abcbbf6b10a7814059e7b40d0657892fd442691be53fef3ab11daffd5d821b',
        'arm64.bin':'f1f9b95d4beb5c71f70b1188c7533aa8bcf6920f19a55eea038c73967cde7290',
        'assets.pack':'c74b3d654f870a67e5e8207a0fccd35f204bf46d1b94af9bf72db77b2d39b8d7',
    },
    'MM3D': {
        'initial.bin':'6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d',
        'entries.bin':'06a9cd3718e8ca8b3bde2af702480d116e1cf78159d9dd5e73911dfcdfb67bad',
        'arm64.bin':'e1ecb4337624ab4981dc96a25746d3fac81775808e4c6a338cbcb785c76781bc',
        'thumb.txt':'4e7f6b83da3810c903e34360a88ad442b6022b56793e66aaeacd868431046366',
        'pack':'354ad297fde0456af983efa50d1cf1adaec2c87e1477e133e44205dddf97f9fe',
        'scene.bin':'322f575131a77c68b0bd829e13eae72d3d5fd4bdb09319739823bb31ac198363',
    },
}

# Only replace generated modules from a known previous compiler. Every
# source and asset archive still has to pass the current integrity checks.
PREVIOUS = {
    'OOT3D': {
        'arm64.bin': 'b63bd3ad9a31dfc85834156b1b8adf31b0657ee722da502075e68ef397dec65d',
    },
    'MM3D': {
        'entries.bin': '703ba0536a57cc0ca15158fc4c1a9d6ffe62d93f9a0206728f7083f7853d8c77',
        'arm64.bin': 'c95570d69f027ba0aa6f1c7ce98c23b8006001771c09afdd0384b17d12809a3f',
    },
}


def expected(game, folder):
    if game == 'MM3D':
        from mm_import import checks
        return checks(folder, EXPECTED[game])
    return EXPECTED[game]


def check_file(pins, path, previous=None):
    if log: log.stage('Checking '+path.name)
    with path.open('rb') as f:
        actual = hashlib.file_digest(f, 'sha256').hexdigest()
    if actual == previous:
        return True
    if actual != pins[path.name]:
        raise ValueError(f'{path.name} differs from the verified reference ({actual})')
    print('Verified', path.name, flush=True)


def rebuild_code(game, image, lib):
    if game == 'MM3D':
        import_game.compile_native(Path('.'), image, str(lib))
    else:
        build = ct.CDLL(str(lib)).compileOOT
        build.argtypes = [ct.c_char_p, ct.c_size_t]
        build.restype = ct.c_int
        if build(image, len(image)) != 1:
            raise RuntimeError('Reference compilation failed')


def verify(game, folder, report=None):
    # Stage the complete upgrade and check all hashes before publishing.
    missing = []
    upgrade = set()
    pins = expected(game, folder)
    for name in pins:
        path = folder/name
        if not path.exists() and report is not None and name in (
                'arm64.bin', 'entries.bin', 'thumb.txt', 'scene.bin'):
            missing.append(name)
            report.append(('missing', name))
        else:
            try:
                previous = PREVIOUS[game].get(name) if report is not None else None
                if check_file(pins, path, previous):
                    missing.append(name)
                    upgrade.add(name)
            except (ValueError, OSError):
                if report is not None:
                    report.append(('verification failed', name))
                raise
    if not missing:
        return
    lib = ROOT/'converter.dll'
    with tempfile.TemporaryDirectory(dir=folder) as scratch:
        stage = Path(scratch)
        with contextlib.chdir(stage):
            if any(name != 'scene.bin' for name in missing):
                rebuild_code(game, (folder/'initial.bin').read_bytes(), lib)
            if 'scene.bin' in missing:
                import_game.compile_scene(folder/'pack', Path('.'), str(lib))
        for name in missing:
            check_file(pins, stage/name)
        for name in missing:
            if name in upgrade:
                check_file(PREVIOUS[game], folder/name)
                (stage/name).replace(folder/name)
                report.append(('upgraded', name))
                continue
            # Windows rename fails if a concurrent recovery won the race.
            (stage/name).rename(folder/name)
            report.append(('regenerated', name))


def install(game, source, target, report):
    if target.exists():
        raise FileExistsError('Destination already exists. Use --verify to check it.')
    if not source.is_file() or source.stat().st_size > 4*1024**3:
        raise ValueError('Expected a local uncompressed cartridge file.')
    target.parent.mkdir(parents=True, exist_ok=True)
    lib = ROOT/'converter.dll'
    with tempfile.TemporaryDirectory(dir=target.parent) as scratch:
        stage = Path(scratch)/'import'
        stage.mkdir()
        # Keep relative ASCII paths inside the compiler; user paths stay Unicode.
        with contextlib.chdir(stage):
            print('Preparing local data. This may take several minutes.', flush=True)
            log.stage('Staging local input')
            shutil.copyfile(source, 'source.cci')
            log.stage('Converting game data')
            if game == 'MM3D':
                from mm_import import prepare
                prepare(Path('source.cci'), lib, EXPECTED[game], report)
            else:
                import_game.prepare('.', str(lib))
            Path('source.cci').unlink()
            if game == 'OOT3D':
                rebuild_code(game, Path('initial.bin').read_bytes(), lib)
            verify(game, Path('.'))
            graphics(game, stage)
        stage.rename(target)

def graphics(game, folder):
    from local_cache import ensure
    log.stage('Checking local graphics')
    ensure(folder, ROOT, 'mm' if game=='MM3D' else 'oot-win')


def check_startup(game, folder, rows, play=False, seed=0):
    pins = expected(game, folder)
    def read_verified(name):
        data = (folder/name).read_bytes()
        if hashlib.sha256(data).hexdigest() != pins[name]:
            raise ValueError('Unexpected '+name)
        return data

    image = read_verified('initial.bin')
    graphics(game, folder)
    if game == 'MM3D':
        with zipfile.ZipFile(import_game.__loader__.archive) as z:
            from local_thumb import compile_thumb
            text = compile_thumb(image, z.read('dispatch.dat'), z.read('sites.dat'))
        if hashlib.sha256(text).hexdigest() != 'dd7371468003becf50d0128c5381452af0ae83550a7875ff794efbb442820103':
            raise ValueError('Unexpected compiler input')
        text = bytes(text)
        mapping = read_verified('thumb.txt')
    else:
        text = image[:3971496]
        mapping = b''
    if play:
        if not 0<=seed<=999999999:
            raise ValueError("Invalid randomizer seed")
        saves=folder.parent/(f'random-{seed}' if seed else 'saves')
        saves.mkdir(exist_ok=True)
        log.stage('Loading play.dll')
        try:
            dll=ct.CDLL(str(ROOT/'play.dll'))
        except OSError as error:
            raise RuntimeError('Cannot load play.dll. Extract the full ZIP and ensure your graphics driver includes Vulkan 1.1 or newer.') from error
        dll.installRenderer.argtypes=[ct.c_char_p,ct.c_size_t]
        dll.installRenderer.restype=ct.c_int
        renderer=(folder/'renderer.bin').read_bytes()
        if not dll.installRenderer(renderer,len(renderer)):
            raise RuntimeError('Renderer data does not match this version of play.dll. Extract the complete update.')
        del renderer
        if game == 'MM3D':
            log.stage('Loading inventory panels')
            dll.panel.argtypes=[ct.c_uint32, ct.c_char_p, ct.c_size_t]
            dll.panel.restype=ct.c_int
            with zipfile.ZipFile(ROOT/'runtime'/'plates.zip') as plates:
                for page in (1, 2, 3, 4, 11):
                    info = plates.getinfo(str(page))
                    if info.file_size != 2048*1200*4:
                        raise RuntimeError('Invalid menu layout')
                    pixels = plates.read(info)
                    if not dll.panel(page, pixels, len(pixels)):
                        raise RuntimeError('Menu layout initialization failed')
                    del pixels
        launch=dll.play
        launch.argtypes=[ct.c_char_p, ct.c_size_t, ct.c_char_p, ct.c_size_t, ct.c_char_p]
        launch.argtypes.append(ct.c_char_p)
        digests = b''.join(bytes.fromhex(pins[n]) for n in ('entries.bin','arm64.bin','initial.bin','thumb.txt')) if game=='MM3D' else b''
        launch.restype=ct.c_int
        log.attach(dll)
        log.stage('Entering native session')
        with contextlib.chdir(saves):
            try:
                result=launch(image,len(image),text,len(text),mapping,digests)
            except OSError as error:
                detail=str(error) if str(error).startswith('exception:') else f'Windows error {error.winerror}'
                raise RuntimeError('Native session fault. '+detail[:160]) from error
        dll.report.restype = ct.c_char_p
        report = dll.report().decode('ascii','replace').splitlines()
        rows.extend(report[1:])
        print(report[0], flush=True)
        if not result:
            raise RuntimeError(report[0])
        return report[0]
    dll = ct.CDLL(str(ROOT/'probe.dll'))
    probe = dll.probe
    probe.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_char_p, ct.c_size_t, ct.c_char_p]
    probe.restype = ct.c_int
    passed = probe(image, len(image), text, len(text), mapping)
    dump = dll.recoveryReport
    dump.argtypes = [ct.c_void_p, ct.c_size_t]
    dump.restype = ct.c_size_t
    buf = ct.create_string_buffer(65536)
    if dump(buf, len(buf)):
        rows.extend(buf.value.decode('ascii').splitlines())
    if passed != 1:
        raise RuntimeError('Startup diagnostic failed')
    print('Startup checks passed. Run normally to play.')

def main():
    global log
    game = sys.argv.pop(1)
    parser = argparse.ArgumentParser(prog=game+'.exe', description='Windows x64 game and import utility')
    parser.add_argument('source', nargs='?', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--seed', type=int, default=0)
    parser.add_argument('--play', action='store_true', help='Launch after import or verification')
    parser.add_argument('--verify', action='store_true')
    parser.add_argument('--show-error', action='store_true', help=argparse.SUPPRESS)
    args = parser.parse_args()
    target = (args.output or Path(os.environ['LOCALAPPDATA'])/'Recompiled'/game/'data').resolve()
    if args.verify and args.source:
        parser.error('Use --verify without a source file.')
    changes, rows = [], []
    log = SessionLog(ROOT,game,changes,rows,args.show_error)
    summary = ""
    success = False
    phase = 'verification' if args.verify else 'import'
    try:
        log.stage(phase)
        if args.verify:
            verify(game, target, changes)
        elif args.source:
            install(game, args.source.resolve(strict=True), target, changes)
        else:
            parser.error('A local game file or --verify is required.')
        phase = 'game session' if args.play else 'startup'
        log.stage(phase)
        summary = check_startup(game, target, rows, args.play, args.seed) or ""
        success = True
    except Exception as error:
        # Report internal statuses, never the user's ROM location.
        reason = str(error) if isinstance(error, (ValueError, RuntimeError)) and not isinstance(error, UnicodeError) else type(error).__name__
        summary = reason[:400]
        changes.append(('Error', summary))
        raise
    finally:
        log.finish(success,summary)
        if args.show_error and not success:
            location = f'\n\nReport saved to\n{log.path}' if log.path else ''
            ct.windll.user32.MessageBoxW(None, summary+location, f'{game} {phase} failed', 0x10)

if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print('Session failed:', error, file=sys.stderr)
        if os.getenv('PORT_DEBUG'):
            raise
        sys.exit(1)
