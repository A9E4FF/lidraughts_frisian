package draughtsjs

import draughts.{ Color, DraughtsGame }
import draughts.format.Uci
import draughts.variant.Variant

import Json._

/**
 * What the rules parity harness (engine/run/parity, task R7) asks of the site's rules: every
 * complete legal move of a position and how the position stands. The harness plays the moves
 * through `DraughtsRules.move` (the analysis board's own path), so the FEN, with the king-move
 * counters, is the only state that is carried from one ply to the next.
 */
object Parity {

  /**
   * `moves`: one entry per complete legal move (`validMovesFinal`): `orig`, `dest` (field
   * numbers), `taken` (captured fields, ascending), `uci` (with the capture path, as sent to anaMove).
   * `end`: no move is possible or the site calls the game a draw. `winner`: "white", "black" or absent.
   * `autoDraw`: the site's own drawing rules (Frisian king endings) have ended the game.
   */
  def situationJson(variantKey: String, fen: String): Json = {
    val variant = Variant orDefault variantKey
    val sit = DraughtsGame(variant.some, fen.some).situation
    val moves = sit.validMovesFinal.values.toList.flatten.map { m =>
      obj(
        "orig" -> m.orig.fieldNumber,
        "dest" -> m.dest.fieldNumber,
        "taken" -> Arr(~m.taken.map(_.map(_.fieldNumber).sorted) map fromInt),
        "uci" -> Uci(m, true).uci
      )
    }
    obj(
      "moves" -> Arr(moves),
      "turn" -> color(sit.color),
      "end" -> sit.end,
      "checkMate" -> sit.checkMate,
      "autoDraw" -> sit.autoDraw
    ).add("winner", sit.winner.map(c => Str(color(c))))
  }

  private def color(c: Color): String = c.fold("white", "black")
}
