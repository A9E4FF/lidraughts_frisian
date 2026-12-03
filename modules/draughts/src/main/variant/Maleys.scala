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
 * Everything else comes from `FrisianRules`: majority capture by value, captured pieces stay until
 * the sequence ends, the king-move limit and the drawing rules.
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
) with FrisianRules {

  def pieces = Standard.pieces
  def initialFen = Standard.initialFen
  def startingPosition = Standard.startingPosition

  // kings move along rows and columns too
  override def moveDirsAll = captureDirs

  override def manCaptureDistance = 2
  override def kingCaptureMinGap = 1

  // A blocked side (pieces left, no legal move) wins; a side without pieces loses.
  override def winner(situation: Situation): Option[Color] =
    if (situation.checkMate) Some(if (blocked(situation)) situation.color else !situation.color)
    else None

}
