package draughts
package variant

/**
 * Maleys draughts (Malay draughts) on 10x10, as implemented by the rún engine
 * (`engine/run/src/gen_malays.cpp`, `engine/run/rules/frisian_ref.py` with `maleys`).
 *
 * Frisian draughts except:
 *  - a man captures only over an opponent piece two steps away with an empty square between
 *    (from A over the empty B and the piece C, landing on the empty D), in all eight directions;
 *  - a king captures only with at least one empty square between it and the piece; it flies and
 *    may land on any empty square beyond;
 *  - kings also move along rows and columns;
 *  - a side that still has pieces but no legal move wins.
 * Everything else (majority capture by value, captured pieces stay until the sequence ends,
 * king-move limit, drawing rules) is Frisian.
 */
case object Maleys extends Variant(
  id = Variant.Reserved.Maleys.id,
  gameType = Variant.Reserved.Maleys.gameType,
  key = Variant.Reserved.Maleys.key,
  name = Variant.Reserved.Maleys.name,
  shortName = "Maleys",
  title = "Frisian rules, but pieces capture only across an empty square, kings also move straight, and a blocked side wins.",
  standardInitialPosition = true,
  boardSize = Board.D100
) {

  def pieces = Standard.pieces
  def initialFen = Standard.initialFen
  def startingPosition = Standard.startingPosition

  def captureDirs = Frisian.captureDirs
  def moveDirsColor = Frisian.moveDirsColor
  // kings move along rows and columns too
  def moveDirsAll = Frisian.captureDirs

  override def manCaptureDistance = 2
  override def kingCaptureMinGap = 1

  override def getCaptureValue(board: Board, taken: List[Pos]) = Frisian.getCaptureValue(board, taken)
  override def getCaptureValue(board: Board, taken: Pos) = Frisian.getCaptureValue(board, taken)

  override def validMoves(situation: Situation, finalSquare: Boolean = false): Map[Pos, List[Move]] = Frisian.validMoves(situation, finalSquare)
  override def finalizeBoard(board: Board, uci: format.Uci.Move, captured: Option[List[Piece]], situationBefore: Situation, finalSquare: Boolean): Board = Frisian.finalizeBoard(board, uci, captured, situationBefore, finalSquare)

  // A blocked side (pieces left, no legal move) wins; a side without pieces loses.
  override def winner(situation: Situation): Option[Color] =
    if (situation.checkMate) Some(if (blocked(situation)) situation.color else !situation.color)
    else None

  def maxDrawingMoves(board: Board): Option[Int] = Frisian.maxDrawingMoves(board)
  def updatePositionHashes(board: Board, move: Move, hash: draughts.PositionHash): PositionHash = Frisian.updatePositionHashes(board, move, hash)
}
