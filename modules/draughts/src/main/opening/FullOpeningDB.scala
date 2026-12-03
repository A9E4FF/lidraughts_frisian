package draughts
package opening

import format.FEN
import variant.Variant

object FullOpeningDB {

  // Opening tables by variant key (not by Variant: the tables are built lazily from the
  // variants' own rules, and Variant's companion must not be touched during its own init).
  // Only Frisian 10x10 has names so far (frisian_openings.tsv); every other variant, including
  // the 8x8, 12x12 and Maleys boards, has an empty table because no names exist for them.
  private def frisianTable: Vector[FullOpening] = FrisianOpeningsData.rows.map {
    case (code, name, moves, _) =>
      val moveStrs = moves.split(' ').toList
      val board = Replay.boards(moveStrs, None, variant.Frisian) match {
        case scalaz.Success(boards) => boards.last
        case scalaz.Failure(err) =>
          throw new IllegalStateException(s"Frisian opening $code ($name): invalid moves '$moves': $err")
      }
      new FullOpening(
        code = code,
        name = name,
        fen = format.Forsyth.exportStandardPositionTurn(board, moveStrs.size),
        source = None
      )
  }

  private lazy val tables: Map[String, collection.Map[String, FullOpening]] = Map(
    variant.Frisian.key -> byFenOf(frisianTable)
  )

  private def byFenOf(all: Vector[FullOpening]): collection.Map[String, FullOpening] =
    all.map { o => o.fen -> o }(scala.collection.breakOut[Vector[_], (String, FullOpening), collection.mutable.AnyRefMap[String, FullOpening]])

  private def table(v: Variant): Option[collection.Map[String, FullOpening]] = tables get v.key

  // all openings of a variant, in file order
  def openings(v: Variant): Vector[FullOpening] = table(v).fold(Vector.empty[FullOpening])(_.values.toVector.sortBy(_.code))

  private def key(fen: String) = fen.split(':').take(3).mkString(":")

  def findByFen(v: Variant, fen: String): Option[FullOpening] = table(v) flatMap (_ get key(fen))

  val SEARCH_MAX_PLIES = 40

  // assumes the variant's standard initial position
  def search(v: Variant, moveStrs: Traversable[String]): Option[FullOpening.AtPly] =
    table(v) flatMap { byFen =>
      draughts.Replay.boards(moveStrs take SEARCH_MAX_PLIES, None, v).toOption.flatMap {
        _.zipWithIndex.drop(1).foldRight(none[FullOpening.AtPly]) {
          case ((board, ply), None) =>
            val fen = format.Forsyth.exportStandardPositionTurn(board, ply)
            byFen get fen map (_ atPly ply)
          case (_, found) => found
        }
      }
    }

  def searchInFens(v: Variant, fens: List[FEN]): Option[FullOpening] =
    table(v) flatMap { byFen =>
      fens.foldRight(none[FullOpening]) {
        case (fen, None) => byFen get key(fen.value)
        case (_, found) => found
      }
    }
}
