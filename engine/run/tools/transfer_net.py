#!/usr/bin/env python3
"""Transfer the 10x10 summed-vector net (scan/data/eval_frisian.net) to the 12x12 layout.

    python3 transfer_net.py OLD.net NEW.net [--shifted zero|center] [--shifted-scale F] [--mirror yes|no]  (default no: measured stronger)

The 10x10 net has 9 overlapping 4x4 windows (3x3 grid, stride 3).  The 12x12 net has
13: a 3x3 grid at stride 4 (same roles as the old ones: 4 corner, 4 edge, 1 centre) and a
2x2 grid shifted by 2.  What is copied or converted:

  * window tables: each tiling window takes the table of the old window with the same
    role.  The old edge windows start on an odd square (r0 + c0 odd), so their dark-square
    pattern is the left-right mirror of the new windows' pattern: for those the squares are
    permuted (swapped in pairs within each row of the window).
  * shifted windows (no old counterpart): zero ("zero"), or a copy of the old centre
    window times --shifted-scale ("center").
  * king table: by relative board position (nearest old dark square).
  * material table: the part of the old table beyond plain material counting is
    carried over at proportionally scaled man counts (30 men -> 20), on top of exact
    material (1 per man, 2 per king).
  * king-restriction table, output layer, bias: copied.
  * men-about-to-promote table: by row (distance from promotion) and relative file.

Square numbering: "view dense" squares, row-major, 0..N*N/2-1, from the side to move.
"""

import sys
import numpy as np

H = 32
OLD = dict(windows=9, king_rows=100, men_max=20, promo=20, board=50, width=10, per_row=5)
NEW = dict(windows=13, king_rows=144, men_max=30, promo=24, board=72, width=12, per_row=6)
CONFIGS = 6561
KING_CAP = 7
WOLF = 16


def mat_size(men_max):
    return (men_max + 1) * (KING_CAP + 1) * (men_max + 1) * (KING_CAP + 1)


def read_old(path):
    raw = open(path, "rb").read()
    assert raw[:8] == b"FNET0001", "not a 10x10 net file"
    dims = np.frombuffer(raw[8:24], dtype=np.int32)
    assert list(dims) == [H, 9, CONFIGS, mat_size(20)], dims
    data = np.frombuffer(raw[24:], dtype=np.float32)
    o = 0

    def take(*shape):
        nonlocal o
        n = int(np.prod(shape))
        a = data[o:o + n].reshape(shape)
        o += n
        return a

    net = dict(
        table=take(9, CONFIGS, H),
        king=take(100, H),
        bias=take(H),
        out=take(H),
        mat=take(mat_size(20)),
        wolf=take(WOLF),
        promo=take(20),
        out_bias=take(1),
    )
    assert o == len(data), (o, len(data))
    return net


def rc(d, per_row):
    """view-dense square -> (row, col)"""
    r = d // per_row
    return r, 2 * (d % per_row) + (1 if r % 2 == 0 else 0)


def dense(r, c, per_row):
    return r * per_row + c // 2


def window_squares(r0, c0, per_row, board):
    out = []
    for d in range(board):
        r, c = rc(d, per_row)
        if r0 <= r <= r0 + 3 and c0 <= c <= c0 + 3:
            out.append(d)
    assert len(out) == 8
    return out


def dark_near(r, cf, width):
    """nearest dark column to float column cf in row r (r + c odd), inside the board"""
    c = int(round(cf))
    c = max(0, min(width - 1, c))
    if (r + c) % 2 == 1:
        return c
    up, down = c + 1, c - 1
    cands = [x for x in (up, down) if 0 <= x < width]
    return min(cands, key=lambda x: abs(x - cf))


def digits_table():
    idx = np.arange(CONFIGS)
    d = np.zeros((CONFIGS, 8), dtype=np.int64)
    for k in range(8):
        d[:, k] = idx % 3
        idx = idx // 3
    return d


POW3 = 3 ** np.arange(8)


def permute_window(table_old, perm):
    """new[k] digit = old[perm[k]] digit; table indexed by state"""
    dn = digits_table()                        # digits of the new state index
    do = np.zeros_like(dn)
    for k in range(8):
        do[:, perm[k]] = dn[:, k]
    old_index = (do * POW3).sum(axis=1)
    return table_old[old_index]


def transfer(old, shifted, shifted_scale, mirror=True):
    new = {}

    # ---- windows --------------------------------------------------------
    table = np.zeros((13, CONFIGS, H), dtype=np.float32)
    for wr in range(3):
        for wc in range(3):
            w_new = wr * 3 + wc
            w_old = wr * 3 + wc                      # same role
            old_r0, old_c0 = 3 * wr, 3 * wc
            old_type_b = (old_r0 + old_c0) % 2 == 1  # r0 + c0 odd: mirrored pattern
            new_r0, new_c0 = 4 * wr, 4 * wc
            assert (new_r0 + new_c0) % 2 == 0
            if old_type_b and mirror:
                perm = [k ^ 1 for k in range(8)]     # swap the two squares of every row
                table[w_new] = permute_window(old["table"][w_old], perm)
            else:
                table[w_new] = old["table"][w_old]
    # check the geometric claim behind the permutation: mirrored squares match
    for wr in range(3):
        for wc in range(3):
            old_sq = window_squares(3 * wr, 3 * wc, OLD["per_row"], OLD["board"])
            new_sq = window_squares(4 * wr, 4 * wc, NEW["per_row"], NEW["board"])
            for k in range(8):
                ro, co = rc(old_sq[k], OLD["per_row"])
                rn, cn = rc(new_sq[k], NEW["per_row"])
                ro0, co0 = 3 * wr, 3 * wc
                rn0, cn0 = 4 * wr, 4 * wc
                if (ro0 + co0) % 2 == 0:
                    assert (ro - ro0, co - co0) == (rn - rn0, cn - cn0)
                else:
                    # mirrored: same row inside the window, column c -> 3 - c, and sorted order swaps pairs
                    kk = k ^ 1
                    rn2, cn2 = rc(new_sq[kk], NEW["per_row"])
                    assert (ro - ro0, 3 - (co - co0)) == (rn2 - rn0, cn2 - cn0), (wr, wc, k)

    if shifted == "center":
        for w in range(9, 13):
            table[w] = old["table"][4] * shifted_scale
    new["table"] = table

    # ---- kings ------------------------------------------------------------
    king = np.zeros((144, H), dtype=np.float32)
    for d in range(72):
        r, c = rc(d, NEW["per_row"])
        r_old = int(round(r * 9 / 11))
        c_old = dark_near(r_old, c * 9 / 11, OLD["width"])
        d_old = dense(r_old, c_old, OLD["per_row"])
        king[d] = old["king"][d_old]
        king[72 + d] = old["king"][50 + d_old]
    new["king"] = king

    # ---- copied ----------------------------------------------------------
    new["bias"] = old["bias"].copy()
    new["out"] = old["out"].copy()
    new["out_bias"] = old["out_bias"].copy()
    new["wolf"] = old["wolf"].copy()

    # ---- material --------------------------------------------------------
    n_old = OLD["men_max"] + 1
    n_new = NEW["men_max"] + 1
    k_n = KING_CAP + 1
    mat_old = old["mat"].reshape(n_old, k_n, n_old, k_n)
    mat_new = np.zeros((n_new, k_n, n_new, k_n), dtype=np.float32)
    for om in range(n_new):
        for pm in range(n_new):
            oo = min(n_old - 1, int(round(om * 20 / 30)))
            po = min(n_old - 1, int(round(pm * 20 / 30)))
            for ok in range(k_n):
                for pk in range(k_n):
                    base_old = (oo - po) + 2.0 * (ok - pk)
                    corr = mat_old[oo, ok, po, pk] - base_old
                    mat_new[om, ok, pm, pk] = (om - pm) + 2.0 * (ok - pk) + corr
    new["mat"] = mat_new.reshape(-1)

    # ---- men about to promote -------------------------------------------
    promo = np.zeros(24, dtype=np.float32)
    for view in range(6, 18):                      # own men, rows 1 and 2 of the view
        r, c = rc(view, NEW["per_row"])
        c_old = dark_near(r, c * 9 / 11, OLD["width"])
        promo[view - 6] = old["promo"][dense(r, c_old, OLD["per_row"]) - 5]
    for view in range(54, 66):                     # opponent men, rows 9 and 10 (old rows 7 and 8)
        r, c = rc(view, NEW["per_row"])
        r_old = r - 2
        c_old = dark_near(r_old, c * 9 / 11, OLD["width"])
        promo[12 + (view - 54)] = old["promo"][10 + dense(r_old, c_old, OLD["per_row"]) - 35]
    new["promo"] = promo
    return new


def write_new(new, path):
    with open(path, "wb") as f:
        f.write(b"FNET1201")
        f.write(np.array([H, 13, CONFIGS, mat_size(30)], dtype=np.int32).tobytes())
        for key in ("table", "king", "bias", "out", "mat", "wolf", "promo", "out_bias"):
            f.write(np.ascontiguousarray(new[key], dtype=np.float32).tobytes())


def main(argv):
    args = [a for a in argv[1:] if not a.startswith("--")]
    opts = {}
    it = iter(argv[1:])
    for a in it:
        if a.startswith("--"):
            opts[a[2:]] = next(it)
    if len(args) < 2:
        print(__doc__)
        return 2
    shifted = opts.get("shifted", "zero")
    scale = float(opts.get("shifted-scale", "0.5"))
    old = read_old(args[0])
    new = transfer(old, shifted, scale, mirror=opts.get("mirror", "no") == "yes")
    write_new(new, args[1])
    print("wrote %s (shifted windows: %s, scale %.2f)" % (args[1], shifted, scale if shifted == "center" else 0.0))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
