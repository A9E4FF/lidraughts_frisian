package draughtsjs

import draughts.DraughtsGame
import draughts.format.Forsyth
import draughts.format.pdn.{ Parser, Reader }
import draughts.variant.Variant

import Json._

// FEN and PDN helpers for the local site (shared by the JVM tests and the Scala.js API).
object Helpers {

  def variantJson(v: Variant): Json = obj(
    "key" -> v.key,
    "id" -> v.id,
    "name" -> v.name,
    "short" -> v.shortName,
    "gameType" -> v.gameType,
    "pdnGameType" -> pdnGameType(v),
    "boardSize" -> v.boardSize.width,
    // same shape as the server's variant JSON (game JsonView boardSizeWriter), read by the analysis board
    "board" -> obj("key" -> v.boardSize.key, "size" -> Arr(v.boardSize.sizes map fromInt)),
    "visible" -> Variant.isVisible(v),
    "initialFen" -> v.initialFen
  )

  /** The GameType tag the site writes for a variant (the official string for 8x8 and 12x12). */
  private def pdnGameType(v: Variant): String =
    if (v.key == Variant.Reserved.Frisian8.key) "40,W,8,8,N2,0"
    else if (v.key == Variant.Reserved.Frisian12.key) "40,W,12,12,N2,0"
    else v.gameType.toString

  def variants: Json = Arr(Variant.all map variantJson)

  /** The ply of a position: the root of its tree on the analysis board (its side to move). */
  def ply(variant: String, fen: String): Int = DraughtsGame((Variant orDefault variant).some, fen.some).turns

  def initialFen(variant: String): String = (Variant orDefault variant).initialFen

  /** The FEN as the server would store it, or None if it is not a valid position. */
  def normalizeFen(variant: String, fen: String): Option[String] =
    Forsyth.<<<@(Variant orDefault variant, fen) map { _ =>
      Forsyth >> DraughtsGame((Variant orDefault variant).some, fen.some)
    }

  /**
   * Reads the main line of a PDN game: tags, variant, start position and every move with the
   * position after it. Stops at the first illegal move and reports it in `error`.
   */
  def importPdn(pdn: String): Json = Parser.full(pdn).fold(
    err => obj("error" -> failureText(err)),
    parsed => {
      val result = Reader.fullWithSans(parsed, identity, iteratedCapts = true)
      val (replay, error) = result match {
        case Reader.Result.Complete(r) => (r, None)
        case Reader.Result.Incomplete(r, err) => (r, Some(failureText(err)))
      }
      val setup = replay.setup
      val moves = replay.chronoMoves.foldLeft((setup, List.empty[Json])) {
        case ((game, acc), move) =>
          val next = game.apply(move, true)
          (next, obj(
            "ply" -> next.turns,
            "uci" -> move.toUci.uci,
            // the first and last field of the move (the uci is the fields written one after another)
            "orig" -> move.toUci.origDest._1.key,
            "dest" -> move.toUci.origDest._2.key,
            "san" -> (next.pdnMoves.lastOption | move.toSan),
            "fen" -> (Forsyth >> next)
          ) :: acc)
      }._2.reverse
      obj(
        "variant" -> setup.board.variant.key,
        "fen" -> (Forsyth >> setup),
        "tags" -> Obj(parsed.tags.value.map(t => t.name.name -> (t.value: Json))),
        "moves" -> Arr(moves)
      ).add("error", error map fromString)
    }
  )
}
