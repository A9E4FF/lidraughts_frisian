package draughts
package variant

case object Frisian extends Variant(
  id = 10,
  gameType = 40,
  key = "frisian",
  name = "Frisian",
  shortName = "Frisian",
  title = "Pieces can also capture horizontally and vertically.",
  standardInitialPosition = true,
  boardSize = Board.D100
) with FrisianRules {

  def pieces = Standard.pieces
  def initialFen = Standard.initialFen
  def startingPosition = Standard.startingPosition

}
