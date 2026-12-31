# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline launcher release tests with synthetic data only."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'src'))
import release_update as worker


class Reply(BytesIO):
    status = 200


def reject(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('Unexpected acceptance')


def test(game, folder):
    name = f'{game}-Alpha-0.1.10-Windows-x64.zip'
    address = f'https://github.com/{worker.REPO}/releases/download/v0.1.10-alpha/{name}'
    content = b'test archive data'
    asset = dict(name=name, size=len(content), browser_download_url=address, state='uploaded',
                 digest='sha256:'+hashlib.sha256(content).hexdigest())
    release = dict(tag_name='v0.1.10-alpha', draft=False, prerelease=False,
                   assets=[dict(name='unrelated.zip'), asset])
    def select(**changes):
        return worker.select(release | changes, game, '0.1.4')
    assert select()[0] == '0.1.10'
    assert not worker.select(release, game, '0.1.10')
    assert not worker.select(release, game, '0.2.0')
    for changes in (dict(draft=True),dict(prerelease=True),dict(assets=[]),
                    dict(tag_name='v0.1.10-alpha/other'),dict(assets=[asset,asset])):
        reject(lambda: select(**changes))
    for changes in (dict(name='other.zip'),dict(state='new'),dict(size=-1),dict(digest=''),
                    dict(browser_download_url='https://example.org/download')):
        reject(lambda: select(assets=[asset | changes]))
    with patch.object(worker,'fetch',side_effect=lambda _: Reply(json.dumps(release).encode())) as request:
        assert worker.run(game,'0.1.4') == worker.AVAILABLE+1010
        request.assert_called_once_with(worker.ENDPOINT)
        assert worker.run(game,'0.1.4','0.1.8',folder) == worker.AVAILABLE+1010
    for bad in (content[:-1], content+b'x', bytes(len(content))):
        with patch.object(worker,'fetch',return_value=Reply(bad)):
            reject(lambda: worker.download(asset,folder))
            assert not list(folder.iterdir())
    def get(url):
        if url == worker.ENDPOINT:
            return Reply(json.dumps(release).encode())
        assert url == address
        return Reply(content)
    with patch.object(worker,'fetch',side_effect=get):
        (folder/name).write_bytes(b'keep me')
        assert worker.run(game,'0.1.4','0.1.10',folder) == worker.SAVED
        assert (folder/name).read_bytes() == b'keep me'
        assert (folder/(Path(name).stem+' (1).zip')).read_bytes() == content
        assert not list(folder.glob('*.part'))
    print('PASS',game,'Windows update selection, click, integrity, failure and duplicate names')


if __name__ == '__main__':
    for title in ('MM3D','OOT3D'):
        with tempfile.TemporaryDirectory() as d:
            test(title, Path(d))
