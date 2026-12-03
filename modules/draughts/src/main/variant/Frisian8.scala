package draughts
package variant

/**
 * Frisian draughts on the 8x8 board: Frisian rules (see `FrisianRules`) with three rows
 * of men per side, 12 each (black on 1..12, white on 21..32), the same set-up as rún's
 * `frisian8`. Squares are numbered 1..32 like rún.
 */
case object Frisian8 extends Variant(
  id = Variant.Reserved.Frisian8.id,
  gameType = Variant.Reserved.Frisian8.gameType,
  key = Variant.Reserved.Frisian8.key,
  name = Variant.Reserved.Frisian8.name,
  shortName = "Frisian 8",
  title = "Frisian draughts on an 8x8 board.",
  standardInitialPosition = false,
  boardSize = Board.D64
) with FrisianRules {

  val pieces = Variant.symmetricThreeRank(Vector(Man, Man, Man, Man), boardSize)
  val initialFen = "W:W21,22,23,24,25,26,27,28,29,30,31,32:B1,2,3,4,5,6,7,8,9,10,11,12:H0:F1"
  val startingPosition = StartingPosition("---", initialFen, "", "Initial position".some)

}
