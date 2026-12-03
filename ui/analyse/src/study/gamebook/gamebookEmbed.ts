import { piotr } from 'draughts'
import { read } from 'draughtsground/fen';
import { Key } from 'draughtsground/types'
import { field2key, moveTables, opposite } from 'draughtsground/util'

function key2piotr(key: Key) {
  for (let p in piotr) {
    if (piotr[p] == key)
      return p;
  }
  return '';
}

// same as UciCharPair on the server: squares 1..50 -> chars 35..84 (86..135 are ambiguities), squares 51..72 -> chars 136..157
export function key2id(key: Key) {
  const f = parseInt(key);
  return String.fromCharCode(f <= 50 ? 35 + f - 1 : 136 + f - 51);
}

export function calcDests(fen: string, variant: Variant): string {

  const pieces = read(fen),
    turnColor: Color = fen.substr(0, 1).toUpperCase() === 'W' ? 'white' : 'black',
    whitePlays = turnColor === 'white',
    piecesKeys: Key[] = Object.keys(pieces) as Key[];

  // Maleys: men capture across an empty square, kings only with a gap and also move straight
  const maleys = variant.key === 'maleys',
    frisianVariant = variant.key === 'frisian' || variant.key === 'frisian8' || variant.key === 'frisian12' || variant.key === 'frysk' || maleys,
    tables = moveTables(variant.board.size),
    movesUp = tables.up,
    movesDown = tables.down,
    movesHorizontal = tables.horizontal;

  let allDests = '', captures = false;
  for (const key of piecesKeys) {
    const piece = pieces[key];
    if (piece && piece.color === turnColor) {

      let dests = '';
      const field = Number(key);
      if (piece.role === 'man') {
        for (let d = 0; d < (frisianVariant ? 3 : 2); d++) {
          const direction = d == 0 ? movesUp : (d == 2 ? movesHorizontal : movesDown);
          for (let i = 0; i < ((d != 2 && frisianVariant) ? 3 : 2); i++) {
            const f0 = direction[field][i];
            if (f0 !== -1) {
              let fkey = field2key(f0),
                fpiece = pieces[fkey];
              if (!captures && !fpiece && i < 2 && d < 2 && (d == 0) == whitePlays)
                dests += key2piotr(fkey);
              // the square of the piece to capture: next to the man, or (Maleys) one empty square further
              const f = !maleys ? f0 : (fpiece ? -1 : direction[f0][i]);
              const vpiece = !maleys ? fpiece : (f !== -1 ? pieces[field2key(f)] : undefined);
              if (f !== -1 && vpiece && (vpiece.role === 'man' || vpiece.role === 'king') && vpiece.color === opposite(turnColor)) {
                const f2 = direction[f][i];
                if (f2 !== -1) {
                  fkey = field2key(f2);
                  fpiece = pieces[fkey];
                  if (!fpiece) {
                    if (!captures) {
                      dests = '';
                      allDests = '';
                    }
                    dests += key2piotr(fkey);
                    captures = true;
                  }
                }
              }
            }
          }
        }
      } else if (piece.role === 'king') {
        for (let d = 0; d < (frisianVariant ? 3 : 2); d++) {
          const direction = d == 0 ? movesUp : (d == 2 ? movesHorizontal : movesDown);
          for (let i = 0; i < ((d != 2 && frisianVariant) ? 3 : 2); i++) {
            let f = direction[field][i], k = 0;
            while (f !== -1) {
              let fkey = field2key(f),
                fpiece = pieces[fkey];
              if (!captures && !fpiece && ((i < 2 && d < 2) || maleys))
                dests += key2piotr(fkey);
              else if (fpiece && maleys && k === 0)
                break;
              else if (fpiece && (fpiece.role === 'man' || fpiece.role === 'king') && fpiece.color === opposite(turnColor)) {
                let f2 = direction[f][i];
                while (f2 !== -1) {
                  fkey = field2key(f2);
                  fpiece = pieces[fkey];
                  if (!fpiece) {
                    if (!captures) {
                      dests = '';
                      allDests = '';
                    }
                    dests += key2piotr(fkey);
                    captures = true;
                  } else
                    break;
                  f2 = direction[f2][i];
                }
                break;
              } else if (fpiece)
                break;
              f = direction[f][i];
              k++;
            }
          }
        }
      }

      if (dests.length != 0) {
        if (allDests.length != 0) allDests += ' ';
        allDests += key2piotr(key) + dests;
      }

    }
  }

  return captures ? ('#1 ' + allDests) : allDests;

}