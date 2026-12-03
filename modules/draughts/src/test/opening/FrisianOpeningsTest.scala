package draughts
package opening

import draughts.variant._
import format.Forsyth

// C1: Frisian opening names (frisian_openings.tsv).
class FrisianOpeningsTest extends DraughtsTest {

  private def fenAfter(v: Variant, moves: String): String = {
    val strs = moves.split(' ').toList
    Replay.boards(strs, None, v).toOption.map { bs =>
      Forsyth.exportStandardPositionTurn(bs.last, strs.size)
    }.get
  }

  "Frisian openings" should {
    "have a data file with one source per line, and the generated Scala in sync with it" in {
      val tsv = List("modules", "../modules", "../../modules").map(p => new java.io.File(p, "draughts/src/main/opening/frisian_openings.tsv")).find(_.exists)
      tsv must beSome
      val rows = scala.io.Source.fromFile(tsv.get, "UTF-8").getLines.filterNot(l => l.trim.isEmpty || l.startsWith("#")).map(_.split('\t').toList).toList
      rows forall (r => r.size == 4 && r.forall(_.trim.nonEmpty)) must beTrue
      rows.map { case List(c, n, m, s) => (c, n, m, s) }.toVector must_== FrisianOpeningsData.rows
    }
    "name every listed line, by position" in {
      FrisianOpeningsData.rows.map { case (code, name, moves, _) =>
        FullOpeningDB.findByFen(Frisian, fenAfter(Frisian, moves)).map(o => (o.code, o.name)) must beSome((code, name))
      }
      FullOpeningDB.openings(Frisian).size must_== FrisianOpeningsData.rows.size
    }
    "find the opening when the line goes on, at the right ply" in {
      val line = "31-26 20-25 37-31 14-20 32-27 17x37 41x32 12-17 46-41 16-21".split(' ').toList
      FullOpeningDB.search(Frisian, line).map(a => (a.opening.code, a.ply)) must beSome(("G4", 8))
    }
    "give names to Frisian only" in {
      val (_, _, moves, _) = FrisianOpeningsData.rows.head
      val fen = fenAfter(Frisian, moves)
      FullOpeningDB.findByFen(Standard, fen) must beNone
      FullOpeningDB.findByFen(Frisian8, Frisian8.initialFen) must beNone
      FullOpeningDB.findByFen(Frisian12, Frisian12.initialFen) must beNone
      FullOpeningDB.findByFen(Maleys, Maleys.initialFen) must beNone
      FullOpeningDB.findByFen(Frisian, Frisian.initialFen) must beNone
      FullOpeningDB.search(Maleys, List("31-26")) must beNone
    }
  }
}
