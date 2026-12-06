"""
Build a high-res replacement (.shb) for a sprite-sheet HUD bitmap from its vector source.

The vector source is laid out the way Halo's bitmap compiler expects (cells separated
by blue lines); each cell becomes one sprite, in order. Halo's compiled tag tells us where
each sprite sits in the sheet, so the high-res sheet copies that layout at N x the size.

Usage:
  python make_hires_sprites.py <tag.bitmap> <source.ai|pdf> <tag path> <out.shb> [scale]
Needs: pdftoppm (poppler), Pillow, numpy.
"""
import struct, subprocess, sys, tempfile, os
import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(__file__))


def parse_bitmap(path):
    d = open(path, 'rb').read(); b = d[64:]
    cp = struct.unpack('>i', b[0x1c:0x20])[0]; pp = struct.unpack('>i', b[0x30:0x34])[0]
    nseq = struct.unpack('>i', b[0x54:0x58])[0]; nbm = struct.unpack('>i', b[0x60:0x64])[0]
    p = 0x6c + cp + pp
    seqs = []
    for i in range(nseq):
        e = b[p + i * 64:p + i * 64 + 64]
        seqs.append(struct.unpack('>i', e[52:56])[0])
    p += 64 * nseq
    sprites = []
    for ns in seqs:
        for _ in range(ns):
            e = b[p:p + 32]; p += 32
            sprites.append((struct.unpack('>h', e[0:2])[0],) + struct.unpack('>4f', e[8:24]))
    bms = []
    for _ in range(nbm):
        e = b[p:p + 48]; p += 48
        bms.append(struct.unpack('>2h', e[4:8]))
    return sprites, bms


def main():
    tag, src, tagpath, out = sys.argv[1:5]
    S = int(sys.argv[5]) if len(sys.argv) > 5 else 8
    sprites, bms = parse_bitmap(tag)
    bw, bh = bms[0]
    with tempfile.TemporaryDirectory() as td:
        subprocess.run(['pdftoppm', '-r', str(72 * S), '-png', '-singlefile', src, os.path.join(td, 'r')], check=True,
                       stderr=subprocess.DEVNULL)
        art = np.asarray(Image.open(os.path.join(td, 'r.png')).convert('RGB')).astype(np.float32)
    # find the 1x grid from the blue lines
    small = art[S // 2::S, S // 2::S]
    blue = (small[:, :, 2] > 150) & (small[:, :, 0] < 90) & (small[:, :, 1] < 90)
    cols = [x for x in range(small.shape[1]) if blue[:, x].sum() >= small.shape[0] - 2]
    rows = [y for y in range(small.shape[0]) if blue[y, :].sum() > small.shape[1] * 0.8]
    cells = [(cols[i] + 1, cols[i + 1]) for i in range(len(cols) - 1)]
    assert len(cells) == len(sprites), (len(cells), len(sprites))
    r0, r1 = rows[0] + 1, rows[-1]
    # coverage = green channel (white art; blue grid has none)
    cov = art[:, :, 1] / 255.0
    sheet = np.zeros((bh * S, bw * S), np.float32)
    for (c0, c1), (bi, l, r, t, btm) in zip(cells, sprites):
        x = int(round(l * bw)) + 1; y = int(round(t * bh)) + 1  # 1px sprite border
        cell = cov[r0 * S:r1 * S, c0 * S:c1 * S]
        h, w = cell.shape
        sheet[y * S:y * S + h, x * S:x * S + w] = cell
    v = np.clip(sheet * 255 + 0.5, 0, 255).astype(np.uint8)
    bgra = np.stack([v, v, v, v], axis=-1)  # same style as the compiled tag: grey = alpha
    hdr = b'SHB1' + struct.pack('<I', 1) + tagpath.encode('ascii').ljust(256, b'\0')[:256]
    hdr += struct.pack('<4i', 0, bw, bh, S) + b'\0' * 8
    assert len(hdr) == 288
    open(out, 'wb').write(hdr + bgra.tobytes())
    Image.fromarray(v).save(out + '.preview.png')
    print('wrote', out, bw * S, 'x', bh * S)


if __name__ == '__main__':
    main()
