package draughts

import draughts.format.pdn.{ Tag, Tags }
import draughts.variant._

// L3: the PDN GameType strings of the variants (10x10 "40", its 8x8 and 12x12 forms written by
// the site, and the internal numbers of the others) map back to the right variant on import.
class PdnGameTypeTest extends DraughtsTest {

  private def variantOf(gameType: String): Option[Variant] =
    Tags(List(Tag(Tag.GameType, gameType))).variant

  "PDN GameType" should {
    "read 10x10 Frisian from 40" in {
      variantOf("40") must_== Some(Frisian)
    }
    "read Frisian 8x8 and 12x12 from the board size fields" in {
      variantOf("40,W,8,8,N2,0") must_== Some(Frisian8)
      variantOf("40,W,12,12,N2,0") must_== Some(Frisian12)
      variantOf("40,W,10,10,N2,0") must_== Some(Frisian)
    }
    "read the internal numbers of the other variants" in {
      variantOf(Variant.Reserved.Maleys.gameType.toString) must_== Some(Maleys)
      variantOf(Variant.Reserved.Frisian12.gameType.toString) must_== Some(Frisian12)
    }
    "read nothing it does not know" in {
      variantOf("123") must beNone
    }
  }
}
