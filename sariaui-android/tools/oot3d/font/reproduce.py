# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce SariaUI's two released dialogue headers with Pillow 13.

Run with the generate.py arguments. The contour editor and generator are
unchanged. A few antialiased edges of the hand-drawn lettering can round
differently on another build host. Apply a reference coverage value only
to a matching full raster. An author editing a curve gets the new raster.
"""
import hashlib
import generate

# Original alpha coverage from the SariaUI v1.0.0 HD lettering.
COVERAGE = {
    (1.45, ','): (
        '9baa8522a8c2cb74c489e46d12fb04974ef1a08fa627f5bbb91a2836e5f6f863',
        {3224: 40, 3225: 243}),
    (1.45, ';'): (
        '86b6a8b77e7f2b2a33536b9591ccb5124a0b28ac06d375b713a3c8af604b9abc',
        {3224: 40, 3225: 243}),
    (1.45, 'y'): (
        '17dac28fd146f40a9ecc17671f0049ffc069b007429bebbdea77490b205dc0b8',
        {1751: 205, 1752: 2, 1816: 67, 1879: 254, 1880: 190}),
    (1.45, 'ý'): (
        'f377c37c2c141d9d9295e4ec6284cc444c5a52b3035d71fcc69679f48c7142af',
        {1751: 205, 1752: 2, 1816: 67, 1879: 254, 1880: 190}),
    (1.45, 'ÿ'): (
        'a121a7f6f10f657751fae94bf8e11919a840c641bbbc5fc422ff09ae86947c6b',
        {1751: 205, 1752: 2, 1816: 67, 1879: 254, 1880: 190}),
    (1.65, ','): (
        '654d1353690c941c372feb143ea9ec7b7dad5f043f02888de70f893e8410e5fc',
        {3224: 176}),
    (1.65, ';'): (
        '0b3d7434efc0442ba4f6d3aa6bb8bfedc5010ed3aa69a481e3b1d9c56858c08e',
        {3224: 176}),
}

draw = generate.draw


def reference_glyph(char, metrics, weight):
    glyph = draw(char, metrics, weight)
    entry = COVERAGE.get((weight, char))
    if entry and hashlib.sha256(glyph.tobytes()).hexdigest() == entry[0]:
        for i, coverage in entry[1].items():
            glyph.putpixel((i % 64, i // 64), coverage)
    return glyph


if __name__ == '__main__':
    generate.draw = reference_glyph
    generate.main()
