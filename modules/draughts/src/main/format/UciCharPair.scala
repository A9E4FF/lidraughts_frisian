package draughts
package format

import scala.collection.breakOut

case class UciCharPair(a: Char, b: Char) {
  override def toString = s"$a$b"
}

object UciCharPair {

  import implementation._

  def apply(uci: Uci): UciCharPair = UciCharPair(toChar(uci.origDest._1), toChar(uci.origDest._2))
  def apply(uci: Uci, ambiguity: Int): UciCharPair = UciCharPair(toChar(uci.origDest._1), ambiguity2charMap.getOrElse(ambiguity, voidChar))
  def apply(orig: Char, ambiguity: Int): UciCharPair = UciCharPair(orig, ambiguity2charMap.getOrElse(ambiguity, voidChar))

  def combine(uci1: Uci, uci2: Uci): UciCharPair = UciCharPair(toChar(uci1.origDest._1), toChar(uci2.origDest._2))

  private[format] object implementation {

    type File = Int

    val charShift = 35 // Start at Char(35) == '#'
    val voidChar = 33.toChar // '!'. We skipped Char(34) == '"'.

    /**
     * Squares 1..50 map to chars 35..84 and ambiguities 1..50 to 86..135, as before
     * (ui/tree relies on this). The 12x12 squares 51..72 come after the ambiguity range,
     * at chars 136..157, so the ids of 8x8 and 10x10 games do not change.
     */
    val legacyFields = 50
    val maxAmbiguity = 50

    private def posChar(pos: Pos): Char =
      if (pos.fieldNumber <= legacyFields) (pos.hashCode + charShift).toChar
      else (charShift + legacyFields + maxAmbiguity + pos.fieldNumber - legacyFields).toChar

    val pos2charMap: Map[Pos, Char] = Board.BoardSize.max.all.map { pos =>
      pos -> posChar(pos)
    }(breakOut)

    def toChar(pos: Pos) = pos2charMap.getOrElse(pos, voidChar)

    /**
     * Allow for 50 ambiguities per destination, should be enough
     */
    val ambiguity2charMap: Map[Int, Char] = (for {
      ambNr <- 1 to maxAmbiguity
    } yield ambNr -> (charShift + legacyFields + ambNr).toChar)(breakOut)

  }
}
