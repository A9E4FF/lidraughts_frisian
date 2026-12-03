import * as cg from './types'
import { field2key, moveTables } from './util'

export default function premove(pieces: cg.Pieces, boardSize: cg.BoardSize, key: cg.Key, variant?: string): cg.Key[] {

  const piece = pieces[key],
    field: number = Number(key);

  if (piece === undefined || isNaN(field)) return new Array<cg.Key>();

  // Maleys: men capture across an empty square (landing three steps away), kings also move straight
  const maleys = variant === "maleys",
    frisianVariant = variant && (variant === "frisian" || variant === "frisian8" || variant === "frisian12" || variant === "frysk" || maleys),
    tables = moveTables(boardSize),
    movesUp = tables.up,
    movesDown = tables.down,
    movesHorizontal = tables.horizontal;

  const dests: cg.Key[] = new Array<cg.Key>();
  switch (piece.role) {

    case 'man':

      if (maleys) {
        const steps: number[][][] = [movesUp, movesDown];
        for (let d = 0; d < 3; d++) {
          for (let i = 0; i < (d < 2 ? 3 : 2); i++) {
            const table = d < 2 ? steps[d] : movesHorizontal,
              forward = i < 2 && (d === 0 ? piece.color === 'white' : d === 1 && piece.color === 'black');
            // gap square: an own piece there can never make way during the opponent's move
            const gap = table[field][i];
            if (gap === -1) continue;
            if (forward) dests.push(field2key(gap));
            const pg = pieces[field2key(gap)];
            if (pg !== undefined && pg.color === piece.color) continue;
            const over = table[gap][i];
            if (over === -1) continue;
            const pc = pieces[field2key(over)];
            if (pc !== undefined && pc.color === piece.color) continue;
            const land = table[over][i];
            if (land !== -1) dests.push(field2key(land));
          }
        }
        break;
      }

      //
      //It is always impossible to premove a capture if the first field in that direction contains a piece of our own color:
      //enemy pieces can never land there because you only take pieces from the board after capture sequence is completed
      //

      for (let i = 0; i < (frisianVariant ? 3 : 2); i++) {
        let f = movesUp[field][i];
        if (f != -1) {

          const key = field2key(f);
          if (piece.color === 'white' && i < 2)
            dests.push(key);

          const pc = pieces[key];
          if (pc === undefined || pc.color !== piece.color) {
            f = movesUp[f][i];
            if (f !== -1)
              dests.push(field2key(f));
          }

        }
      }

      for (let i = 0; i < (frisianVariant ? 3 : 2); i++) {
        let f = movesDown[field][i];
        if (f != -1) {

          const key = field2key(f);
          if (piece.color === 'black' && i < 2)
            dests.push(key);

          const pc = pieces[key];
          if (pc === undefined || pc.color !== piece.color) {
            f = movesDown[f][i];
            if (f !== -1)
              dests.push(field2key(f));
          }

        }
      }

      if (frisianVariant) {
        for (let i = 0; i < 2; i++) {
          let f = movesHorizontal[field][i];
          if (f != -1) {

            const pc = pieces[field2key(f)];
            if (pc === undefined || pc.color !== piece.color) {
              f = movesHorizontal[f][i];
              if (f !== -1)
                dests.push(field2key(f));
            }

          }
        }
      }

      break;

    case 'king':

      //
      //As far as I can tell there is no configuration of pieces that makes any square theoretically impossible to be premovable 
      //

      for (let i = 0; i < (frisianVariant ? 3 : 2); i++) {
        let f = movesUp[field][i], k = 0;
        while (f != -1) {
          if (i < 2 || k > 0 || maleys)
            dests.push(field2key(f));
          f = movesUp[f][i];
          k++;
        }
      }

      for (let i = 0; i < (frisianVariant ? 3 : 2); i++) {
        let f = movesDown[field][i], k = 0;
        while (f != -1) {
          if (i < 2 || k > 0 || maleys)
            dests.push(field2key(f));
          f = movesDown[f][i];
          k++;
        }
      }

      if (frisianVariant) {
        for (let i = 0; i < 2; i++) {
          let f = movesHorizontal[field][i], k = 0;
          while (f != -1) {
            if (k > 0 || maleys)
              dests.push(field2key(f));
            f = movesHorizontal[f][i];
            k++;
          }
        }
      }

      break;

  }

  return dests;
};
