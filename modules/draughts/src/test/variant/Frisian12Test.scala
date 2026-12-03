package draughts
package variant

import draughts.format.Forsyth

// F6: Frisian on the 12x12 board.
class Frisian12Test extends DraughtsTest {

  val startFen = "W:W" + (43 to 72).mkString(",") + ":B" + (1 to 30).mkString(",") + ":H0:F1"

  "Frisian 12x12" should {
    "use the reserved id, gameType and key" in {
      Frisian12.id must_== 14
      Frisian12.gameType must_== 94
      Frisian12.key must_== "frisian12"
      Frisian12.name must_== "Frisian 12x12"
      Frisian12.boardSize must_== Board.D144
      Frisian12.boardSize.key must_== "144"
      Variant("frisian12") must_== Some(Frisian12)
      Variant(14) must_== Some(Frisian12)
      Variant.isVisible(Frisian12) must beTrue
    }
    "be a Frisian-family variant" in {
      Frisian12.frisian12 must beTrue
      Frisian12.frisianVariant must beTrue
      Frisian12.frisian must beFalse
      Frisian.frisian12 must beFalse
    }
    "start with 5 rows of men per side" in {
      Frisian12.initialFen must_== startFen
      Frisian12.shortInitialFen must_== startFen.split(":").take(3).mkString(":")
      Frisian12.pieces.size must_== 60
      Frisian12.pieces.count(_._2 == Piece(Black, Man)) must_== 30
      Frisian12.pieces.collect { case (p, Piece(White, Man)) => p.fieldNumber }.toList.sorted must_== (43 to 72).toList
      Forsyth >> Situation(Frisian12) must_== startFen + ":+0+0"
      Forsyth.<<@(Frisian12, startFen).map(_.board.pieces) must_== Some(Frisian12.pieces)
    }
    "accept a full start position as valid" in {
      Situation(Frisian12).board.valid(strict = true) must beTrue
    }
    "capture sideways" in {
      // 39 is the next dark square left of 40 in the same row, 38 the one after it
      val sit = Forsyth.<<@(Frisian12, "W:W40:B39").get
      sit.validMoves.values.flatten.map(_.toUci.uci).toList must_== List("4038")
    }
    "take the king when a man and a king are worth the same count" in {
      // a man (100) diagonally or a king (199) sideways: Frisian majority by value takes the king
      Forsyth.<<@(Frisian12, "W:W40:B35").get.validMoves.values.flatten.map(_.toUci.uci).toList must_== List("4029")
      val sit = Forsyth.<<@(Frisian12, "W:W40:B35,K39").get
      val moves = sit.validMoves.values.flatten.toList
      moves.map(_.dest.fieldNumber) must_== List(38)
    }
    "count king moves in the position hash" in {
      val plain = Forsyth.<<@(Frisian12, "W:WK72,40:B1:H0:F1").get
      val twoKingMoves = Forsyth.<<@(Frisian12, "W:WK72,40:B1:H0:F1:+0+272").get
      twoKingMoves.history.kingMoves.white must_== 2
      Hash(plain) must_!= Hash(twoKingMoves)
    }
  }
}
