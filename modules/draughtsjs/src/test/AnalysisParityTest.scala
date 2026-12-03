package draughtsjstest

import java.io.File
import java.nio.file.{ Files, Paths }

import org.specs2.mutable.Specification
import draughtsjs.Analysis
import play.api.libs.json._

import draughts.{ DraughtsGame, Situation }
import draughts.format.Forsyth
import draughts.opening.FrisianOpeningsData
import draughts.Replay
import draughts.variant.Variant
import lidraughts.socket.{ AnaDests, AnaMove }

/**
 * Compares the local answers (Analysis, the code the browser runs) with the real server classes
 * AnaDests / AnaMove for many positions, and writes every request with the server's answer to
 * core/draughts-js/target/parity-cases.json, which test-js.js then replays against the
 * Scala.js build in Node.
 */
class AnalysisParityTest extends Specification {

  sequential

  case class Case(kind: String, req: JsObject, server: JsObject, local: JsObject)

  private def destsCase(d: JsObject): Case = {
    val server = AnaDests.parse(Json.obj("d" -> d)).get
    val local = Analysis.dests(Analysis.DestsRequest(
      variant = (d \ "variant").asOpt[String],
      fen = (d \ "fen").as[String],
      path = (d \ "path").as[String],
      ch = (d \ "ch").asOpt[String],
      puzzle = (d \ "puzzle").asOpt[Boolean],
      fullCapture = (d \ "fullCapture").asOpt[Boolean]
    ))
    Case("anaDests", d, Json.obj("t" -> "dests", "d" -> server.json), Json.parse(local.render).as[JsObject])
  }

  private def moveCase(d: JsObject): Case = {
    val server = AnaMove.parse(Json.obj("d" -> d)).get
    val serverMsg = server.branch match {
      case scalaz.Success(node) => Json.obj("t" -> "node", "d" -> server.json(node))
      case scalaz.Failure(err) => Json.obj("t" -> "stepFailure", "d" -> err.toString)
    }
    val local = Analysis.move(Analysis.MoveRequest(
      variant = (d \ "variant").asOpt[String],
      fen = (d \ "fen").as[String],
      path = (d \ "path").as[String],
      orig = (d \ "orig").as[String],
      dest = (d \ "dest").as[String],
      ch = (d \ "ch").asOpt[String],
      puzzle = (d \ "puzzle").asOpt[Boolean],
      uci = (d \ "uci").asOpt[String],
      fullCapture = (d \ "fullCapture").asOpt[Boolean]
    ))
    Case("anaMove", d, serverMsg, Json.parse(local.render).as[JsObject])
  }

  // Positions with captures, multi-captures and kings (Frisian unless stated).
  private val fixedPositions: List[(String, String)] = List(
    "frisian" -> "W:W31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50:B1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20:H0:F1",
    // white man on 28 can take 23 (and on, through 13) or orthogonally
    "frisian" -> "W:W28,37,44:B13,19,23,26:H0:F10",
    // frisian orthogonal capture 33x13 over 23
    "frisian" -> "W:W33,40:B23,18,9:H0:F12",
    // white king with several long captures
    "frisian" -> "W:WK46,38:B41,32,23,19,14:H0:F20",
    // black to move, capture available
    "frisian" -> "B:W27,28,32,33,38:B18,19,22,23:H0:F15",
    "standard" -> "W:W27,28,32,33,38,43:B12,17,18,19,22,23:H0:F15",
    "russian" -> "W:W21,22,23,24,25,26,27,28,29,30,31,32:B1,2,3,4,5,6,7,8,9,10,11,12:H0:F1",
    "frysk" -> "W:W46,47,48,49,50:B1,2,3,4,5:H0:F1",
    // 12x12: start position, a sideways man capture and king captures on squares past 50
    "frisian12" -> draughts.variant.Frisian12.initialFen,
    "frisian12" -> "W:W40,66:B39,K29:H0:F20",
    "frisian12" -> "B:WK6,K31,34,43,49,51,52,53,55,56,62,63,64,65,66,67,68,69,70,71:B2,3,7,8,9,10,19,20,21,22,25,26:H0:F30",
    "frisian8" -> "W:W21,22,23,24,25,26,27,28,29,30,31,32:B1,2,3,4,5,6,7,8,9,10,11,12:H0:F1",
    // frisian 8x8: man on 26 can take 22 diagonally (to 17) or 18 orthogonally (to 10)
    "frisian8" -> "W:W26,30,K32:B18,22,15,7:H0:F12",
    // frisian 8x8 king captures
    "frisian8" -> "W:WK29,21:B25,18,11,14:H0:F20",
    // maleys: man capture over an empty square, then sideways; king capture across a gap
    "maleys" -> "W:W33:B19,22:H0:F10",
    "maleys" -> "W:WK46:B12,22,32:H0:F20"
  )

  // Deterministic random games: every position gets anaDests requests (normal, fullCapture,
  // puzzle) and the move played gets anaMove requests (step by step and with the full uci).
  private def randomGames(variant: Variant, games: Int, plies: Int, seed: Long): List[Case] = {
    val rnd = new scala.util.Random(seed)
    (1 to games).toList.flatMap { g =>
      var fen = variant.initialFen
      var path = ""
      val cases = List.newBuilder[Case]
      var ply = 0
      var over = false
      while (ply < plies && !over) {
        val base = Json.obj("variant" -> variant.key, "fen" -> fen, "path" -> path)
        cases += destsCase(base)
        cases += destsCase(base + ("fullCapture" -> JsBoolean(true)))
        cases += destsCase(base + ("puzzle" -> JsBoolean(true)) + ("ch" -> JsString("chap1")))
        val sit = DraughtsGame(Some(variant), Some(fen)).situation
        val moves = sit.validMovesFinal.values.flatten.toList
        if (moves.isEmpty || !sit.playable(false)) over = true
        else {
          val move = moves(rnd.nextInt(moves.size))
          val uci = move.toUci.uci
          val full = base ++ Json.obj("orig" -> move.orig.key, "dest" -> move.dest.key, "uci" -> uci, "fullCapture" -> true)
          val fullCase = moveCase(full)
          cases += fullCase
          // also the first step only, as the board sends it when capturing square by square
          val firstDest = move.capture.flatMap(_.lastOption).getOrElse(move.dest)
          cases += moveCase(base ++ Json.obj("orig" -> move.orig.key, "dest" -> firstDest.key))
          cases += moveCase(base ++ Json.obj("orig" -> move.orig.key, "dest" -> firstDest.key, "puzzle" -> true))
          (fullCase.server \ "d" \ "node" \ "fen").asOpt[String] match {
            case Some(next) =>
              fen = next; path = path + s"$ply."; ply += 1
            case None => over = true
          }
        }
      }
      cases.result()
    }
  }

  private val illegal = List(
    moveCase(Json.obj("variant" -> "frisian", "fen" -> Variant.orDefault("frisian").initialFen, "path" -> "", "orig" -> "31", "dest" -> "22")),
    moveCase(Json.obj("variant" -> "frisian", "fen" -> Variant.orDefault("frisian").initialFen, "path" -> "", "orig" -> "20", "dest" -> "24"))
  )

  private lazy val openingLineCases: List[Case] = FrisianOpeningsData.rows.toList.flatMap { case (_, _, moves, _) =>
    val strs = moves.split(' ').toList
    val before = Replay.boards(strs.init, None, draughts.variant.Frisian).toOption.get.last
    val after = Replay.boards(strs, None, draughts.variant.Frisian).toOption.get.last
    val fen = Forsyth.exportStandardPositionTurn(before, strs.init.size)
    val sit = DraughtsGame(Some(draughts.variant.Frisian), Some(fen)).situation
    sit.validMovesFinal.values.flatten.toList
      .filter(m => Forsyth.exportBoard(m.after) == Forsyth.exportBoard(after))
      .take(1)
      .flatMap { m =>
        val base = Json.obj("variant" -> "frisian", "fen" -> fen, "path" -> "")
        List(
          moveCase(base ++ Json.obj("orig" -> m.orig.key, "dest" -> m.dest.key, "uci" -> m.toUci.uci, "fullCapture" -> true)),
          moveCase(base ++ Json.obj("orig" -> m.orig.key, "dest" -> m.capture.flatMap(_.lastOption).getOrElse(m.dest).key))
        )
      }
  }

  lazy val cases: List[Case] = {
    val fixed = fixedPositions.flatMap {
      case (v, fen) =>
        val base = Json.obj("variant" -> v, "fen" -> fen, "path" -> "")
        val sit = DraughtsGame(Variant(v), Some(fen)).situation
        val moveCases = sit.validMovesFinal.values.flatten.toList.flatMap { m =>
          List(
            moveCase(base ++ Json.obj("orig" -> m.orig.key, "dest" -> m.dest.key, "uci" -> m.toUci.uci, "fullCapture" -> true)),
            moveCase(base ++ Json.obj("orig" -> m.orig.key, "dest" -> m.capture.flatMap(_.lastOption).getOrElse(m.dest).key))
          )
        }
        destsCase(base) :: destsCase(base + ("fullCapture" -> JsBoolean(true))) :: destsCase(base + ("puzzle" -> JsBoolean(true))) :: moveCases
    }
    // C1: the last move of every listed Frisian opening, from the position before it: the answer must carry the name
    fixed ++ openingLineCases ++ illegal ++
      randomGames(draughts.variant.Frisian, games = 12, plies = 80, seed = 1) ++
      randomGames(draughts.variant.Standard, games = 3, plies = 60, seed = 2) ++
      randomGames(draughts.variant.Russian, games = 3, plies = 60, seed = 3) ++
      randomGames(draughts.variant.Brazilian, games = 2, plies = 60, seed = 4) ++
      randomGames(draughts.variant.Antidraughts, games = 2, plies = 60, seed = 5) ++
      randomGames(draughts.variant.Frysk, games = 2, plies = 60, seed = 6) ++
      randomGames(draughts.variant.Frisian12, games = 4, plies = 100, seed = 9) ++
      randomGames(draughts.variant.Frisian8, games = 8, plies = 80, seed = 7) ++
      randomGames(draughts.variant.Maleys, games = 6, plies = 80, seed = 8)
  }

  "the local analysis answers" should {

    "cover captures and failures" in {
      cases.count(c => (c.server \ "d" \ "node" \ "captLen").asOpt[Int].exists(_ > 0)) must be_>(20)
      cases.count(c => (c.server \ "t").as[String] == "stepFailure") must be_>=(2)
      cases.count(c => (c.server \ "d" \ "destsUci").toOption.isDefined || (c.server \ "d" \ "node" \ "destsUci").toOption.isDefined) must be_>(0)
    }

    "match the server's AnaDests and AnaMove for every case" in {
      val diffs = cases.filter(c => c.server != c.local)
      diffs.take(3) foreach { c =>
        println(s"DIFF ${c.kind} ${c.req}\n server ${c.server}\n local  ${c.local}")
      }
      diffs.size must_== 0
    }

    "name the listed Frisian openings in the answers" in {
      val missing = FrisianOpeningsData.rows.toList.filterNot { case (_, name, _, _) =>
        cases.exists(c => c.server.toString.contains(s""""name":"$name""""))
      }
      missing.isEmpty must beTrue
    }

    "write the cases for the Scala.js comparison" in {
      val out = Paths.get(sys.props.getOrElse("parity.out", "draughts-js/target/parity-cases.json"))
      Files.createDirectories(out.getParent)
      val json = JsArray(cases.map(c => Json.obj("kind" -> c.kind, "req" -> c.req, "expected" -> c.server)))
      Files.write(out, Json.stringify(json).getBytes("UTF-8"))
      println(s"wrote ${cases.size} cases to ${out.toAbsolutePath}")
      new File(out.toString).exists must beTrue
    }
  }
}
