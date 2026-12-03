package draughts
package variant

/**
 * Test-only 12x12 variant: Frisian rules on the D144 board, so the board core (F2) can be
 * tested before the real Frisian 12x12 variant exists (F6). Not registered in Variant.all.
 */
case object Test144 extends Variant(
  id = 999,
  gameType = 0,
  key = "test144",
  name = "Test 12x12",
  shortName = "Test144",
  title = "12x12 board for tests",
  standardInitialPosition = false,
  boardSize = Board.D144
) {

  def pieces = Map.empty[Pos, Piece]
  def initialFen = "W:W:B:H0:F1"
  def startingPosition = Standard.startingPosition

  def captureDirs = Frisian.captureDirs
  def moveDirsColor = Frisian.moveDirsColor
  def moveDirsAll = Frisian.moveDirsAll

  def maxDrawingMoves(board: Board) = Frisian.maxDrawingMoves(board)
  def updatePositionHashes(board: Board, move: Move, hash: draughts.PositionHash) = Frisian.updatePositionHashes(board, move, hash)
}
