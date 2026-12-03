package draughts
package variant

import draughts.format.Forsyth

/**
 * Maleys (F7) against rún's Python reference, `engine/run/rules/frisian_ref.py` with the
 * `maleys` flag. The expected move lists below were printed by that reference; moves are
 * written like the reference does: `orig>dest` and the captured squares in brackets.
 *
 * `resources/maleys/playouts.tsv` holds every position of 15 random Maleys games, each with
 * its full legal move list, written by
 *   python3 engine/run/rules/frisian_ref.py playouts 10 15 5 <file> maleys
 * The games are replayed here with lidraughts' own history (king-move counters included).
 */
class MaleysTest extends DraughtsTest {

  private def sit(fen: String) = Forsyth.<<@(Maleys, fen).get

  private def canonical(m: Move) =
    s"${m.orig.fieldNumber}>${m.dest.fieldNumber}" +
      m.taken.filter(_.nonEmpty).fold("")(t => t.map(_.fieldNumber).sorted.mkString("(", ",", ")"))

  private def moves(s: Situation): List[String] = Perft.moves(s).map(canonical).sorted

  private def ref(list: String): List[String] = list.split(';').filter(_.nonEmpty).toList.sorted

  "Maleys registry" should {
    "use the reserved id, gameType and key" in {
      Maleys.id must_== 15
      Maleys.gameType must_== 93
      Maleys.key must_== "maleys"
      Maleys.boardSize must_== Board.D100
      Variant("maleys") must_== Some(Maleys)
      Maleys.maleys must beTrue
      Maleys.frisianVariant must beTrue
      Frisian.maleys must beFalse
      Variant.isVisible(Maleys) must beTrue
    }
    "start from the Frisian position" in {
      Maleys.initialFen must_== Frisian.initialFen
    }
  }

  "Maleys man captures" should {
    "jump an empty square and the piece, then continue sideways" in {
      moves(sit("W:W33:B19,22")) must_== ref("33>20(19,22)")
    }
    "not capture an adjacent piece" in {
      moves(sit("W:W33:B28")) must_== ref("33>29")
      moves(sit("W:W31:B32")) must_== ref("31>26;31>27")
    }
    "capture along a row" in {
      moves(sit("W:W31:B33")) must_== ref("31>34(33)")
    }
    "capture along a column and promote at the end" in {
      val s = sit("W:W33:B13")
      moves(s) must_== ref("33>3(13)")
      Perft.moves(s).head.situationAfter(true).board(Pos100.posAt(3).get) must_== Some(White.king)
    }
    "capture backwards" in {
      moves(sit("W:W23:B14,34,45")) must_== ref("23>10(14);23>40(34)")
    }
  }

  "Maleys king moves" should {
    "not capture a piece on the first square of the ray" in {
      moves(sit("W:WK28:B23")) must_== ref("28>11;28>17;28>18;28>22;28>26;28>27;28>29;28>30;28>32;28>33;28>37;28>38;28>39;28>41;28>44;28>46;28>48;28>50;28>6;28>8")
    }
    "capture with an empty square in between and fly beyond" in {
      moves(sit("W:WK28:B17")) must_== ref("28>11(17);28>6(17)")
      moves(sit("W:WK46:B37")) must_== ref("46>10(37);46>14(37);46>19(37);46>23(37);46>28(37);46>32(37);46>5(37)")
    }
    "not continue over a piece next to the landing square" in {
      moves(sit("W:WK46:B22,32")) must_== ref("46>10(32);46>14(32);46>19(32);46>23(32);46>28(32);46>5(32)")
      moves(sit("W:WK46:B12,32")) must_== ref("46>1(12,32);46>11(12,32);46>7(12,32)")
      moves(sit("W:WK46:B12,22,32")) must_== ref("46>28(12,22,32);46>33(12,22,32);46>39(12,22,32);46>44(12,22,32);46>50(12,22,32)")
    }
    "prefer the king capture at equal value" in {
      moves(sit("W:W23,K28:B12,17")) must_== ref("28>11(17);28>6(17)")
    }
    "move along rows and columns" in {
      moves(sit("W:WK28:B1")) must_== ref("28>10;28>11;28>14;28>17;28>18;28>19;28>22;28>23;28>26;28>27;28>29;28>30;28>32;28>33;28>37;28>38;28>39;28>41;28>44;28>46;28>48;28>5;28>50;28>6;28>8")
    }
    "keep the Frisian king-move limit" in {
      // white king on 28 has made three quiet moves in a row and white still has a man
      moves(sit("W:W46,K28:B1:+0+328")) must_== ref("46>41")
      moves(sit("W:W46,K27,K28:B1:+0+328")) must_== ref("27>13;27>16;27>17;27>18;27>21;27>22;27>26;27>31;27>32;27>36;27>37;27>38;27>4;27>43;27>47;27>49;27>7;27>9;46>41")
    }
  }

  "Maleys result" should {
    "give the win to a blocked side that still has pieces" in {
      val s = sit("W:W6:B1")
      s.validMoves must beEmpty
      s.status must_== Some(Status.Mate)
      s.winner must_== Some(White)
      sit("B:W50:B45").winner must_== Some(Black)
    }
    "give the win to the opponent of a side without pieces" in {
      sit("B:W33:B").winner must_== Some(White)
    }
    "have no winner while moves are left" in {
      Situation(Maleys).winner must_== None
    }
    "leave other variants unchanged" in {
      Forsyth.<<@(Frisian, "W:W6:B1").get.winner must_== Some(Black)
    }
  }

  "Maleys random games" should {
    val lines = scala.io.Source.fromInputStream(getClass.getResourceAsStream("/maleys/playouts.tsv")).getLines.toList

    def field(line: String, name: String) =
      line.split('\t').find(_.startsWith(name + "=")).get.drop(name.length + 1)

    def pieces(s: Situation): String =
      s.board.pieces.toList.sortBy(_._1.fieldNumber).map {
        case (p, piece) => s"${piece.color.fold("w", "b")}${if (piece.role == King) "k" else "m"}${p.fieldNumber}"
      }.mkString(",")

    val start = Situation(Maleys)

    "have the reference move list in every position" in {
      lines.size must be_>(1000)
      // replay the games: each line follows from the previous one, or starts a new game
      val (_, mismatches) = lines.foldLeft((Option.empty[Situation], List.empty[String])) {
        case ((prev, errors), line) =>
          val expectedPieces = field(line, "pieces")
          val side = if (field(line, "side") == "w") White else Black
          val current = prev.flatMap { p =>
            Perft.moves(p).map(_.situationAfter(true)).find(s => pieces(s) == expectedPieces && s.color == side)
          } orElse {
            if (expectedPieces == pieces(start) && side == White) Some(start) else None
          }
          current match {
            case None => (None, s"position not reached: $line" :: errors)
            case Some(s) =>
              val got = moves(s)
              val expected = ref(field(line, "moves"))
              (Some(s), if (got == expected) errors else s"$line\n  lidraughts: ${got.mkString(";")}" :: errors)
          }
      }
      mismatches.reverse.take(5) must_== Nil
    }
  }
}
