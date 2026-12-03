package draughts

import draughts.format.Forsyth
import draughts.variant.Variant
import org.specs2.specification.core.Fragment

/**
 * Perft for every variant of the site, against the reference counts of the rún engine.
 * See `Perft` for what counts as a move.
 *
 * Start position counts are from the README of A9E4FF/run at d2d714c ("Reference node
 * counts"). The mid-game positions were counted with rún's independent Python
 * reference, `rules/frisian_ref.py` (same commit).
 *
 * Variants that are not in `modules/draughts` yet are pending. To switch one on, add
 * its key to `enabled` (F5: frisian8, F6: frisian12, F7: maleys).
 */
class PerftTest extends DraughtsTest {

  /** Variant keys whose counts must match. */
  val enabled: Set[String] = Set("frisian", "frisian8", "frisian12", "maleys")

  /** Site variant key -> (rún variant, start position node counts from depth 1). */
  val startCounts: List[(String, String, List[Long])] = List(
    ("frisian8", "frisian8", List(7L, 49L, 302L, 1318L, 5682L, 22534L)),
    ("frisian", "frisian10", List(9L, 81L, 658L, 3874L, 21265L, 102431L)),
    ("frisian12", "frisian12", List(11L, 121L, 1222L, 9246L, 64093L, 372511L)),
    ("maleys", "maleys10", List(9L, 25L, 128L, 606L, 3091L))
  )

  /**
   * Site variant key -> (FEN, node counts from depth 1). Mid-game positions with kings,
   * king captures, men capturing backwards and sideways, and positions where the side
   * to move runs out of moves.
   */
  val midgameCounts: List[(String, String, List[Long])] = List(
    ("frisian", "B:WK2,36,39,43,44,45,46,47,49,50:B1,3,4,6,7,9,11,13,16,17,20,K48", List(15L, 51L, 383L, 3746L, 25452L)),
    ("frisian", "B:W31,K32,33,36,39,40,41,43,44,45,46,48,49,50:B1,3,4,5,7,9,10,11,15,16,25,35", List(10L, 108L, 996L, 9259L, 78938L)),
    ("frisian", "W:W25,36:B3,4,7,9,10,11,12,K17,19,21,23", List(2L, 2L, 2L, 2L, 0L)),
    ("frisian", "W:WK23:B8,9,10,17,20,28,29,31,38,39,40", List(2L, 4L, 36L, 63L, 703L)),
    ("frisian", "W:W50:B18,22,23,24,27,29,32,33,34,38,40,42,43,44,K49", List(6L, 12L, 20L, 67L, 410L)),
    // 12x12: positions from rún reference playouts (frisian_ref.py playouts 12 30 7), counted with frisian_ref.py perft
    ("frisian12", "B:WK37,43,53,55,61,62,63,66,68,69,70,71:B19,31", List(1L, 1L, 1L, 14L)),
    ("frisian12", "W:W54:B13,19,30,K33,36", List(1L, 1L, 0L, 0L)),
    ("frisian12", "B:W23,44,46,47,48,49,51,54,55,56,57,59,60,61,62,63,64,65,66,67,68,69,70,71,72:B1,2,3,4,5,6,7,8,9,10,11,12,13,15,16,18,19,24,30,31", List(3L, 35L, 410L, 6091L)),
    ("frisian12", "B:W42,43,44,45,46,49,51,55,56,57,58,60,61,62,63,64,65,67,68,69,70,71,72:B1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,18,19,20,22,23,25,27,29,30,32", List(1L, 14L, 140L, 1176L)),
    ("frisian12", "B:W43,55,57,59,61,62,67,72:B1,5,6,8,10,11,12,13,14,15,18,19,23,K70", List(7L, 36L, 702L, 5469L)),
    ("frisian12", "B:WK6,K31,34,43,49,51,52,53,55,56,62,63,64,65,66,67,68,69,70,71:B2,3,7,8,9,10,19,20,21,22,25,26", List(2L, 55L, 687L, 8066L)),
    // Frisian 8x8 (F5): random playout positions with kings, counted with frisian_ref.py on N=8
    ("frisian8", "B:W10,13,21,25,29,30,31:B1,2,5,6,8,12,K32", List(2L, 12L, 57L, 205L, 1118L)),
    ("frisian8", "W:WK1,29:B4,7,8,10,12,K32", List(4L, 23L, 135L, 919L, 5133L)),
    ("frisian8", "W:W21,25,29,32:B1,3,4,5,6,8,11,12,16,K19", List(4L, 51L, 200L, 1509L, 5854L)),
    ("frisian8", "W:WK4,16,21,26,29,30,31:BK32", List(14L, 41L, 279L, 1327L, 8960L))
  )

  private def check(key: String, sit: => Option[Situation], depth: Int, expected: Long): org.specs2.execute.Result =
    if (!enabled(key)) pending(s"variant $key is not implemented yet")
    else sit match {
      case None => ko(s"could not set up the position for $key")
      case Some(s) => (Perft(s, depth) must_== expected).toResult
    }

  startCounts foreach {
    case (key, runKey, counts) =>
      s"$key start position (rún $runKey)" should {
        Fragment.foreach(counts.zipWithIndex) {
          case (expected, i) =>
            s"have $expected nodes at depth ${i + 1}" in {
              check(key, Variant(key).map(v => Situation(v)), i + 1, expected)
            }
        }
      }
  }

  midgameCounts foreach {
    case (key, fen, counts) =>
      s"$key $fen" should {
        Fragment.foreach(counts.zipWithIndex) {
          case (expected, i) =>
            s"have $expected nodes at depth ${i + 1}" in {
              check(key, Variant(key).flatMap(v => Forsyth.<<@(v, fen)), i + 1, expected)
            }
        }
      }
  }

  "Perft.moves" should {
    "merge capture paths that take the same pieces" in {
      // The man on 28 takes 22, 18 and 23 and lands back on 28, clockwise or
      // anticlockwise: two paths in lidraughts, one move in rún.
      val sit = Forsyth.<<@(draughts.variant.Frisian, "W:W28:B18,22,23").get
      Perft.rawMoves(sit).map(_.toFullSan).sorted must_== List("28x17x19x28", "28x19x17x28")
      Perft.moves(sit).size must_== 1
    }
  }
}
