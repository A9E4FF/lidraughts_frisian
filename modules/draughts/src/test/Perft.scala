package draughts

/**
 * Perft: the number of leaf positions of the legal move tree, used to check move
 * generation against the rún engine (A9E4FF/run, `engine/tools/perft`).
 *
 * What counts as one move, so that the numbers compare with rún:
 *  - Only complete moves. With `finalSquare = false` lidraughts returns a multi-capture
 *    as its first jump (the board still holds "ghost" pieces and the same side moves
 *    again), which is what the UI plays step by step. Here we use `validMovesFinal`,
 *    which gives each capture sequence once, landing on its final square with the
 *    captured pieces removed, and continue from `situationAfter(finalSquare = true)`.
 *  - Duplicates are merged: two capture sequences with the same start square, the same
 *    end square and the same set of captured pieces are one move (they only differ in
 *    the order of the jumps). rún (Scan's move list) and its Python reference
 *    `rules/frisian_ref.py` count moves this way; lidraughts keeps both paths because
 *    the UI lets the player pick the route.
 *  - Game end (draw rules, threefold repetition) is ignored, as in rún: a position
 *    with no legal moves simply has no children.
 */
object Perft {

  /** The complete, de-duplicated legal moves of a position. */
  def moves(sit: Situation): List[Move] = {
    val seen = scala.collection.mutable.HashSet.empty[(Pos, Pos, Set[Pos])]
    sit.validMovesFinal.values.flatten.toList.filter { m =>
      seen.add((m.orig, m.dest, m.taken.fold(Set.empty[Pos])(_.toSet)))
    }
  }

  /** All complete legal moves, without merging duplicate capture paths. */
  def rawMoves(sit: Situation): List[Move] = sit.validMovesFinal.values.flatten.toList

  def apply(sit: Situation, depth: Int): Long =
    if (depth == 0) 1L
    else {
      val ms = moves(sit)
      if (depth == 1) ms.size.toLong
      else ms.foldLeft(0L) { (n, m) => n + apply(m.situationAfter(true), depth - 1) }
    }
}
