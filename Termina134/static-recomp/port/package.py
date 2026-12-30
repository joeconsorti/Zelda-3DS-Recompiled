# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify a private prepared game, or assemble it with an existing release key."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(folder):
    report = json.loads((folder / 'manifest.json').read_text())
    check(report.get('input') and report.get('assets') and report.get('activity'),
          'full preparation required')
    names = {'classes.dex': 'classes.dex', 'libsaria_port.so': 'lib/arm64-v8a/libsaria_port.so',
             'assets.pack': 'assets/assets.pack'}
    hashes = {'libsaria_port.so': report['library_sha256'], 'assets.pack': report['assets']['sha256']}
    for name in ('classes.dex', 'AndroidManifest.xml', 'resources.zip'):
        hashes[name] = report['activity'][name]
    for name, value in report['activity'].items():
        if name.startswith('assets/'):
            check(Path(name).parts == ('assets', Path(name).name) and name != 'assets/assets.pack',
                  'invalid interface asset name')
            hashes[name] = value
            names[name] = name
    for name, expected in hashes.items():
        with (folder / name).open('rb') as stream:
            check(hashlib.file_digest(stream, 'sha256').hexdigest() == expected,
                  f'{name} does not match the prepared manifest')
    return names


def assemble(folder, names, args):
    tools = Path(os.environ['ANDROID_BUILD_TOOLS']).resolve()
    jar = Path(os.environ['ANDROID_JAR']).resolve()
    out = args.output.resolve()
    check(out.suffix == '.apk' and not out.exists() and not out.is_relative_to(ROOT),
          'choose a new private APK path outside the checkout')
    check(0 < args.version_code <= 2100000000, 'invalid version code')
    check(args.keystore.is_file(), 'missing release key store')
    os.umask(0o077)
    with tempfile.TemporaryDirectory(dir=out.parent) as work:
        tmp = Path(work)
        base, aligned, signed = (tmp / name for name in ('app.apk', 'aligned.apk', 'signed.apk'))
        subprocess.run([tools / 'aapt2', 'link', '-I', jar, '--manifest', folder / 'AndroidManifest.xml',
                        '--version-code', str(args.version_code), '--version-name', args.version_name,
                        '-o', base, folder / 'resources.zip'], check=True)
        with zipfile.ZipFile(base, 'a', compression=zipfile.ZIP_STORED) as archive:
            for name, destination in names.items():
                archive.write(folder / name, destination)
        # Preserve the pack's internal 16-byte alignment for direct private
        # mappings into the two native asset pools. Shared objects still use
        # 16 KiB page alignment on recent Android releases.
        subprocess.run([tools / 'zipalign', '-P', '16', '16', base, aligned], check=True)
        # Let apksigner obtain credentials from its own prompt. Never generate a key.
        subprocess.run([tools / 'apksigner', 'sign', '--ks', args.keystore, '--ks-key-alias',
                        args.alias, '--alignment-preserved', 'true', '--out', signed, aligned], check=True)
        subprocess.run([tools / 'apksigner', 'verify', '--verbose', signed], check=True)
        subprocess.run([tools / 'zipalign', '-c', '-v', '-P', '16', '16', signed], check=True)
        with zipfile.ZipFile(signed) as archive:
            for name, destination in names.items():
                entry = archive.getinfo(destination)
                check(entry.compress_type == zipfile.ZIP_STORED, f'compressed entry {name}')
                with archive.open(entry) as packaged, (folder / name).open('rb') as source:
                    check(hashlib.file_digest(packaged, 'sha256').digest() ==
                          hashlib.file_digest(source, 'sha256').digest(), f'changed entry {name}')
        out.hardlink_to(signed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--output', type=Path, help='omit for verification only')
    parser.add_argument('--keystore', type=Path)
    parser.add_argument('--alias')
    parser.add_argument('--version-code', type=int)
    parser.add_argument('--version-name')
    args = parser.parse_args()
    folder = args.folder.resolve()
    names = verify(folder)
    print('Verified prepared library, activity, manifest and asset pack')
    if args.output:
        if not all((args.keystore, args.alias, args.version_code, args.version_name)):
            parser.error('signing requires an existing key store, alias, version code and version name')
        assemble(folder, names, args)


if __name__ == '__main__':
    main()
