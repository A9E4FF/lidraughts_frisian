package draughts
package variant

/**
 * Frisian draughts on a 12x12 board (squares 1..72, numbered like 10x10 and rún).
 * Frisian rules (see `FrisianRules`); each side starts with 5 rows of men (30 pieces).
 */
case object Frisian12 extends Variant(
  id = Variant.Reserved.Frisian12.id,
  gameType = Variant.Reserved.Frisian12.gameType,
  key = Variant.Reserved.Frisian12.key,
  name = Variant.Reserved.Frisian12.name,
  shortName = "Frisian 12",
  title = "Frisian draughts on a 12x12 board.",
  standardInitialPosition = false,
  boardSize = Board.D144
) with FrisianRules {

  val pieces = Variant.symmetricRanks(5, boardSize)
  val initialFen = Variant.initialFenFor(pieces)
  val startingPosition = StartingPosition("---", initialFen, "", "Initial position".some)

  override protected def validSide(board: Board, strict: Boolean)(color: Color) = {
    val roles = board rolesOf color
    (roles.count(_ == Man) > 0 || roles.count(_ == King) > 0) &&
      (!strict || roles.size <= 30) &&
      (!menOnPromotionRank(board, color) || board.ghosts != 0)
  }

}
