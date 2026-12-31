# SPDX-License-Identifier: GPL-2.0-or-later
"""Isolated launcher worker. Only send the public release request to GitHub."""
from hashlib import sha256
import json
from pathlib import Path
import re
import sys
import tempfile
from urllib.request import build_opener, HTTPRedirectHandler, Request

REPO = 'joeconsorti/Zelda-3DS-Recompiled'
ENDPOINT = f'https://api.github.com/repos/{REPO}/releases/latest'
LIMIT = 512 * 1024 * 1024
# The native window receives a status or a three-component numeric version
# via the child process exit code. No shell, temporary status file or console.
AVAILABLE = 0x40000000
CURRENT, FAILED, SAVED = 0, 1, 0x20000000


class GithubRedirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if req.full_url == ENDPOINT or not newurl.startswith((
                'https://release-assets.githubusercontent.com/',
                'https://objects.githubusercontent.com/')):
            raise ValueError('Unexpected release redirect')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def fetch(url):
    request = Request(url, headers={'User-Agent': 'Zelda-3DS-Recompiled-Launcher',
                                    'Accept': 'application/vnd.github+json' if url == ENDPOINT else 'application/octet-stream'})
    return build_opener(GithubRedirects).open(request, timeout=8 if url == ENDPOINT else 25)


def number(version):
    if not re.fullmatch(r'(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){2}', version):
        raise ValueError('Invalid version')
    major, minor, patch = map(int, version.split('.'))
    return major*1000000 + minor*1000 + patch


def select(release, game, installed):
    if game not in ('MM3D', 'OOT3D') or release['draft'] is not False or release['prerelease'] is not False:
        raise ValueError('Unpublished release')
    tag = release['tag_name']
    version = tag.removeprefix('v').removesuffix('-alpha')
    if tag != f'v{version}-alpha':
        raise ValueError('Unknown release channel')
    if number(version) <= number(installed):
        return None
    filename = f'{game}-Alpha-{version}-Windows-x64.zip'
    url = f'https://github.com/{REPO}/releases/download/{tag}/{filename}'
    asset, = (a for a in release['assets'] if a['name'] == filename)
    if (asset['state'] != 'uploaded' or asset['browser_download_url'] != url
            or not re.fullmatch('sha256:[0-9a-f]{64}', asset['digest'])
            or type(asset['size']) is not int or not 0 < asset['size'] <= LIMIT):
        raise ValueError('Invalid release asset')
    return version, asset


def download(asset, folder):
    target = folder / asset['name']
    expected = asset['digest'][7:]
    if not folder.is_dir():
        raise OSError('No Downloads folder')
    digest = sha256()
    file = tempfile.NamedTemporaryFile(dir=folder, suffix='.part', delete=False)
    path = Path(file.name)
    try:
        with file, fetch(asset['browser_download_url']) as response:
            if response.status != 200:
                raise ValueError('Unexpected HTTP response')
            count = 0
            while chunk := response.read(131072):
                count += len(chunk)
                if count > asset['size']:
                    raise ValueError('Oversized response')
                digest.update(chunk)
                file.write(chunk)
        if count != asset['size'] or digest.hexdigest() != expected:
            raise ValueError('Release digest mismatch')
        # rename never replaces an existing file on Windows.
        for index in range(100):
            dest = target if not index else target.with_name(f'{target.stem} ({index}).zip')
            if dest.exists():
                continue
            try:
                path.rename(dest)
                return SAVED
            except FileExistsError:
                continue
        raise OSError('No free file name')
    finally:
        path.unlink(missing_ok=True)


def run(game, installed, requested=None, folder=None):
    with fetch(ENDPOINT) as response:
        data = response.read(1048577)
        if response.status != 200 or len(data) > 1048576:
            raise ValueError('Invalid response')
    choice = select(json.loads(data), game, installed)
    if not choice:
        return CURRENT
    version, asset = choice
    # If a new release appeared between check and click, show its version
    # and wait for another click before starting that download.
    if requested != version:
        return AVAILABLE + number(version)
    return download(asset, Path(folder))


if __name__ == '__main__':
    try:
        result = run(*sys.argv[1:])
    except Exception:
        result = FAILED
    sys.exit(result)
