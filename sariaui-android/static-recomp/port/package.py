# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify a private preparation, or build the asset-free Android installer."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def verify(folder):
    report = json.loads((folder / 'manifest.json').read_text())
    check(report.get('input') and report.get('assets') and report.get('activity'),
          'full preparation required')
    hashes = {'libsaria_port.so': report['library_sha256'], 'assets.pack': report['assets']['sha256']}
    for name in ('classes.dex', 'AndroidManifest.xml', 'resources.zip'):
        hashes[name] = report['activity'][name]
    for name, value in report['activity'].items():
        if name.startswith('assets/'):
            check(Path(name).parts == ('assets', Path(name).name) and name != 'assets/assets.pack',
                  'invalid interface asset name')
            hashes[name] = value
    for name, expected in report.get('renderer', {}).items():
        check(Path(name).name == name, 'invalid renderer filename')
        hashes['renderer/'+name] = expected
    for name, expected in hashes.items():
        with (folder / name).open('rb') as stream:
            check(hashlib.file_digest(stream, 'sha256').hexdigest() == expected,
                  f'{name} does not match the prepared manifest')


def assemble(folder, args):
    from local_release import native, package
    out = args.output.resolve()
    check(out.suffix == '.apk' and not out.exists() and not out.is_relative_to(ROOT),
          'choose a new private APK path outside the checkout')
    check(0 < args.version_code <= 2100000000, 'invalid version code')
    check(args.keystore.is_file(), 'missing release key store')
    os.umask(0o077)
    with tempfile.TemporaryDirectory(dir=out.parent) as work:
        tmp = Path(work)
        prefix = args.python_prefix.resolve()
        # Never copy the prepared ELF or game pack to a release. Build the
        # importer and Android renderer in a separate empty directory.
        native(folder / 'renderer', prefix, tmp / 'app')
        signed = tmp / 'signed.apk'
        package(tmp / 'app', prefix, signed, args.keystore.resolve(), args.alias,
                args.version_code, args.version_name)
        out.hardlink_to(signed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--output', type=Path, help='omit for verification only')
    parser.add_argument('--keystore', type=Path)
    parser.add_argument('--python-prefix', type=Path, help='Android CPython 3.14 prefix')
    parser.add_argument('--alias')
    parser.add_argument('--version-code', type=int)
    parser.add_argument('--version-name')
    args = parser.parse_args()
    folder = args.folder.resolve()
    verify(folder)
    print('Verified prepared library, activity, manifest and asset pack')
    if args.output:
        if not all((args.keystore, args.alias, args.version_code, args.version_name)):
            parser.error('signing requires an existing key store, alias, version code and version name')
        if not args.python_prefix:
            parser.error('supply --python-prefix with the ARM64 Android CPython runtime')
        assemble(folder, args)


if __name__ == '__main__':
    main()
