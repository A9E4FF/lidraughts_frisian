package draughts

import draughts.variant.Frisian

// Baseline smoke test: legal move counts from the Frisian start position,
// matching the perft reference of the rún engine (depth 1: 9, depth 2: 81).
// The full perft suite for all variants comes with task F4.
class StartPositionTest extends DraughtsTest {

  private def perft(sit: Situation, depth: Int): Int =
    if (depth == 0) 1
    else sit.validMoves.values.flatten.foldLeft(0) { (n, move) =>
      n + perft(move.situationAfter, depth - 1)
    }

  "Frisian start position" should {
    val sit = Situation(Frisian)
    "have 9 legal moves" in {
      perft(sit, 1) must_== 9
    }
    "have 81 positions after two plies" in {
      perft(sit, 2) must_== 81
    }
  }
}
