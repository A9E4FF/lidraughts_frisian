package draughts
package format

import draughts.variant.Frisian12

class Board144Test extends DraughtsTest {

  val P = Pos144

  def field(pos: Option[PosMotion]): Int = pos.fold(-1)(_.fieldNumber)

  // (downLeft, downRight, upLeft, upRight, down, up, left, right), -1 = off the board
  def neighbours(f: Int): List[Int] = {
    val pos = P.posAt(f).get
    List(pos.moveDownLeft, pos.moveDownRight, pos.moveUpLeft, pos.moveUpRight,
      pos.moveDown, pos.moveUp, pos.moveLeft, pos.moveRight) map field
  }

  "Pos144" should {
    "have 72 squares numbered 1..72 row by row from the top" in {
      P.all.map(_.fieldNumber) must_== (1 to 72).toList
      P.posAt(1, 1).map(_.fieldNumber) must_== Some(1)
      P.posAt(6, 1).map(_.fieldNumber) must_== Some(6)
      P.posAt(1, 12).map(_.fieldNumber) must_== Some(67)
      P.posAt(6, 12).map(_.fieldNumber) must_== Some(72)
      P.posAt(0) must beNone
      P.posAt(73) must beNone
      P.posAt("72").map(_.fieldNumber) must_== Some(72)
      P.posAt(7, 1) must beNone
    }
    "know the neighbours of the corners" in {
      neighbours(1) must_== List(7, 8, -1, -1, 13, -1, -1, 2)
      neighbours(6) must_== List(12, -1, -1, -1, 18, -1, 5, -1)
      neighbours(67) must_== List(-1, -1, -1, 61, -1, 55, -1, 68)
      neighbours(72) must_== List(-1, -1, 65, 66, -1, 60, 71, -1)
    }
    "know the neighbours of edge squares" in {
      // left edge, even row (column 0)
      neighbours(7) must_== List(-1, 13, -1, 1, 19, -1, -1, 8)
      // last square of an odd row (column 10)
      neighbours(12) must_== List(17, 18, 5, 6, 24, -1, 11, -1)
      // right edge, even row (column 11)
      neighbours(18) must_== List(24, -1, 12, -1, 30, 6, 17, -1)
      // top row, middle
      neighbours(3) must_== List(9, 10, -1, -1, 15, -1, 2, 4)
      // bottom row, middle
      neighbours(70) must_== List(-1, -1, 63, 64, -1, 58, 69, 71)
      // second-to-last row: no straight move down
      neighbours(61) must_== List(67, 68, 55, 56, -1, 49, -1, 62)
    }
    "know the neighbours of centre squares" in {
      neighbours(33) must_== List(38, 39, 26, 27, 45, 21, 32, 34)
      neighbours(40) must_== List(46, 47, 34, 35, 52, 28, 39, 41)
    }
    "have symmetric neighbours" in {
      P.all.forall { pos =>
        pos.moveDownLeft.forall(_.moveUpRight.contains(pos)) &&
          pos.moveDownRight.forall(_.moveUpLeft.contains(pos)) &&
          pos.moveDown.forall(_.moveUp.contains(pos)) &&
          pos.moveRight.forall(_.moveLeft.contains(pos))
      } must beTrue
    }
    "have 12 long diagonal squares from 67 to 6" in {
      val board = Board(P.all.map(_ -> Piece(White, Man)), Frisian12)
      board.actors.values.filter(_.onLongDiagonal).map(_.pos.fieldNumber).toList.sorted must_==
        List(6, 12, 17, 23, 28, 34, 39, 45, 50, 56, 61, 67)
    }
  }

  "Board.BoardSize" should {
    "have D144 as the largest board" in {
      Board.BoardSize.all must contain(Board.D144)
      Board.BoardSize.max must_== Pos144
      Board.D144.fields must_== 72
      Board.D144.key must_== "144"
    }
  }

  "Piotr" should {
    "have a unique character for each of the 72 squares" in {
      Piotr.all.size must_== 72
      Piotr.all.distinct.size must_== 72
    }
    "keep the 10x10 characters" in {
      Piotr.byField(1) must_== 'a'
      Piotr.byField(50) must_== 'X'
      Pos100.posAt(50).get.piotr must_== 'X'
    }
    "not use digits or reserved characters" in {
      Piotr.all.exists(c => c.isDigit || "#_:,-./\\\"' ".contains(c)) must beFalse
    }
    "round-trip every 12x12 square" in {
      P.all.forall(pos => P.piotr(pos.piotr).contains(pos)) must beTrue
      Piotr.doubleKeyToPiotr("5172") flatMap Piotr.doublePiotrToKey must_== Some("5172")
    }
  }

  "UciCharPair" should {
    import UciCharPair.implementation._
    "keep the 10x10 characters" in {
      toChar(Pos100.posAt(1).get) must_== '#'
      toChar(Pos100.posAt(50).get) must_== (35 + 49).toChar
      ambiguity2charMap(1) must_== (35 + 50 + 1).toChar
      ambiguity2charMap(50) must_== (35 + 50 + 50).toChar
    }
    "give every square and ambiguity a distinct character" in {
      val chars = pos2charMap.values.toList ++ ambiguity2charMap.values.toList
      pos2charMap.size must_== 72
      chars.distinct.size must_== 72 + 50
      chars.contains(voidChar) must beFalse
      chars.contains('"') must beFalse
    }
  }

  "Uci" should {
    "parse moves on squares 51..72" in {
      Uci("5157").map(_.origDest) must_== Some(P.posAt(51).get -> P.posAt(57).get)
      Uci("7260").map(_.uci) must_== Some("7260")
      Uci("724834").map(_.uci) must_== Some("724834")
      Uci.piotr(s"${P.posAt(72).get.piotr}${P.posAt(66).get.piotr}").map(_.uci) must_== Some("7266")
    }
    "reject squares past 72" in {
      Uci("7380") must beNone
    }
  }

  "Forsyth on 12x12" should {
    val fen = "W:W43,61,67,72,K55:B1,6,12,K30,G33,P38"
    "round-trip a position" in {
      val sit = Forsyth.<<@(Frisian12, fen).get
      sit.board.pieces.size must_== 11
      sit.board(72) must_== Some(Piece(White, Man))
      sit.board(55) must_== Some(Piece(White, King))
      sit.board(33) must_== Some(Piece(Black, GhostMan))
      Forsyth.exportBoard(sit.board) must_== "W43,K55,61,67,72:B1,6,12,K30,G33,P38"
      Forsyth.<<@(Frisian12, "W:" + Forsyth.exportBoard(sit.board)).map(_.board.pieces) must_== Some(sit.board.pieces)
    }
    "round-trip the full 5-row start position" in {
      val start = "W:W" + (43 to 72).mkString(",") + ":B" + (1 to 30).mkString(",")
      val sit = Forsyth.<<@(Frisian12, start).get
      sit.board.pieces.size must_== 60
      "W:" + Forsyth.exportBoard(sit.board) must_== start
      // the 12x12 men move up one step diagonally: 6 men on row 8 with 11 moves in total
      sit.validMoves.values.flatten.size must_== 11
    }
    "ignore squares past 72" in {
      Forsyth.<<@(Frisian12, "W:W73,72:B1").map(_.board.pieces.size) must_== Some(2)
    }
    "export the scan position with 72 squares" in {
      Forsyth.exportScanPosition(Forsyth.<<@(Frisian12, fen)).length must_== 73
    }
  }

  "Moves on 12x12" should {
    "go diagonally forward from a centre square" in {
      val sit = Forsyth.<<@(Frisian12, "W:W33:B1").get
      sit.validMoves.get(P.posAt(33).get).map(_.map(_.dest.fieldNumber).sorted) must_== Some(List(26, 27))
    }
    "capture orthogonally across squares 51..72" in {
      val sit = Forsyth.<<@(Frisian12, "W:W70:B58,1").get
      val moves = sit.validMoves.values.flatten.toList
      moves.map(m => m.orig.fieldNumber -> m.dest.fieldNumber) must_== List(70 -> 46)
    }
    "play a move from Uci" in {
      val sit = Forsyth.<<@(Frisian12, "W:W61:B1").get
      Uci("6155").flatMap(_.apply(sit).toOption).map(m => Forsyth.exportBoard(m.after)) must_== Some("W55:B1")
    }
  }

  "PDN move parser" should {
    "accept squares 51..72 on 12x12" in {
      pdn.Parser.MoveParser("61-55", Frisian12) must beSuccess
      pdn.Parser.MoveParser("70x46", Frisian12) must beSuccess
      pdn.Parser.MoveParser("72x60x48", Frisian12) must beSuccess
    }
    "reject squares the board does not have" in {
      pdn.Parser.MoveParser("51-46", draughts.variant.Frisian) must beFailure
      pdn.Parser.MoveParser("73-67", Frisian12) must beFailure
    }
    "still parse 10x10 moves" in {
      pdn.Parser.MoveParser("32-28", draughts.variant.Frisian) must beSuccess
      pdn.Parser.MoveParser("50-44", draughts.variant.Frisian) must beSuccess
    }
  }

  "Hash" should {
    "tell apart squares 65..72 from squares 1..8" in {
      // with a 64-square stride a black man on 65 and a white man on 1 shared a Zobrist mask
      val a = Forsyth.<<@(Frisian12, "W:W72:B65").get
      val b = Forsyth.<<@(Frisian12, "W:W72,1:B").get
      Hash(a).toList must_!= Hash(b).toList
    }
    "still hash 10x10 positions" in {
      val sit = Forsyth.<<@(draughts.variant.Frisian, Forsyth.initial).get
      Hash(sit).length must_== 3
    }
  }
}
