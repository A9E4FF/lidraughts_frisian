package draughtsjs

import draughts.{ Board, DraughtsGame, Move, Pos, Situation }
import draughts.format.{ Forsyth, Uci, UciCharPair }
import draughts.opening.{ FullOpening, FullOpeningDB }
import draughts.variant.Variant
import scalaz.Validation.FlatMap._

import Json._

/**
 * The server's analysis-board answers, computed locally.
 *
 * This is a port of modules/socket/src/main/AnaDests.scala and AnaMove.scala (plus the parts of
 * modules/tree/src/main/tree.scala that write a node as JSON) with play-json swapped for [[Json]].
 * The logic is kept line for line so that the answers are identical; the tests in
 * modules/draughtsjs/src/test compare both against the server classes.
 *
 * Requests are the `d` objects the analysis board sends over the socket; answers are the
 * messages the server pushes back: `{t: "dests", d}`, `{t: "node", d}` or `{t: "stepFailure", d}`.
 */
object Analysis {

  case class DestsRequest(
      variant: Option[String],
      fen: String,
      path: String,
      ch: Option[String] = None,
      puzzle: Option[Boolean] = None,
      fullCapture: Option[Boolean] = None
  )

  case class MoveRequest(
      variant: Option[String],
      fen: String,
      path: String,
      orig: String,
      dest: String,
      ch: Option[String] = None,
      puzzle: Option[Boolean] = None,
      uci: Option[String] = None,
      fullCapture: Option[Boolean] = None
  )

  def message(t: String, d: Json): Obj = obj("t" -> t, "d" -> d)

  // ----- anaDests (AnaDests.scala) -----

  def dests(req: DestsRequest): Obj = message("dests", destsJson(req))

  def destsJson(req: DestsRequest): Obj = {
    val variant = Variant orDefault ~req.variant
    val fen = req.fen
    val path = req.path
    val fullCapture = req.fullCapture
    val lastUci: Option[String] = None // the server never parses it from the request either

    val isInitial = variant.standard && fen == Forsyth.initial && path == ""
    lazy val sit = DraughtsGame(variant.some, fen.some).situation
    val orig =
      (lastUci.exists(_.length >= 4) && sit.ghosts > 0) ?? lastUci.flatMap { uci =>
        variant.boardSize.pos.posAt(uci.substring(uci.length - 2))
      }
    lazy val validMoves = validMovesFrom(sit, orig, ~fullCapture)
    lazy val captureLength: Int = orig.fold(sit.allMovesCaptureLength)(~sit.captureLengthFrom(_))
    val truncatedMoves =
      (!isInitial && ~fullCapture && captureLength > 1) option truncateMoves(validMoves)

    val dests: String =
      if (isInitial) initialDests
      else sit.playable(false) ?? {
        val truncatedDests = truncatedMoves.map { _ mapValues { _ flatMap (uci => variant.boardSize.pos.posAt(uci.takeRight(2))) } }
        val destStr = destString(truncatedDests.getOrElse(validMoves mapValues { _ map (_.dest) }))
        if (captureLength > 0) s"#$captureLength $destStr"
        else destStr
      }
    val destsUci: Option[List[String]] = truncatedMoves.map(_.values.toList.flatten)
    val alternatives: Option[List[(String, String)]] =
      (!isInitial && ~req.puzzle && sit.ghosts == 0 && captureLength > 1) option
        sit.validMovesFinal.values.toList.flatMap(_.map { m =>
          (m.toUci.uci, Forsyth.exportBoard(m.after))
        }).take(100)
    val opening = Variant.openingSensibleVariants(variant) ?? { FullOpeningDB.findByFen(variant, fen) }

    obj("dests" -> dests, "path" -> path)
      .add("opening", opening map openingJson)
      .add("ch", req.ch map fromString)
      .add("alternatives", alternatives map alternativesJson)
      .add("destsUci", destsUci map strings)
  }

  // ----- anaMove (AnaMove.scala) -----

  def move(req: MoveRequest): Obj = moveJson(req) match {
    case scalaz.Success(d) => message("node", d)
    case scalaz.Failure(err) => message("stepFailure", err.toString)
  }

  def moveJson(req: MoveRequest): Valid[Obj] = {
    val variant = Variant orDefault ~req.variant
    val fullCapture = req.fullCapture
    for {
      orig <- variant.boardSize.pos.posAt(req.orig) toValid s"Invalid orig ${req.orig}"
      dest <- variant.boardSize.pos.posAt(req.dest) toValid s"Invalid dest ${req.dest}"
      fullCaptureFields = req.uci.flatMap(Uci.Move.apply).flatMap(_.capture)
      gameAndMove <- DraughtsGame(variant.some, req.fen.some).apply(
        orig = orig,
        dest = dest,
        finalSquare = fullCaptureFields.isDefined,
        captures = fullCaptureFields,
        partialCaptures = ~fullCapture
      )
      (game, move) = gameAndMove
      san <- game.pdnMoves.lastOption toValid "Moved but no last move!"
    } yield {
      val uci = Uci(move, fullCaptureFields.isDefined)
      val movable = game.situation playable false
      val fen = Forsyth >> game
      val sit = game.situation
      val captLen = if (sit.ghosts > 0) sit.captureLengthFrom(dest) else sit.allMovesCaptureLength.some
      val validMoves = validMovesFrom(sit, game.situation.ghosts > 0 option dest, ~fullCapture)
      val truncatedMoves = (~fullCapture && ~captLen > 1) option truncateMoves(validMoves)
      val truncatedDests = truncatedMoves.map { _ mapValues { _ flatMap (uci => variant.boardSize.pos.posAt(uci.takeRight(2))) } }
      val dests = truncatedDests.getOrElse(validMoves mapValues { _ map (_.dest) })
      val destsUci = truncatedMoves.map(_.values.toList.flatten)
      val alternatives = (~req.puzzle && sit.ghosts == 0 && ~captLen > 1) option {
        game.situation.validMovesFinal.values.toList.flatMap(_.map { m =>
          (m.toUci.uci, Forsyth.exportBoard(m.after))
        }).take(100)
      }
      val opening = (game.turns <= 30 && Variant.openingSensibleVariants(variant)) ?? { FullOpeningDB.findByFen(variant, fen) }
      val drops = if (movable) game.situation.drops else Some(Nil)
      val captureLength = movable ?? captLen

      // Node.fullUciNodeJsonWriter for a fresh Branch (no eval, comments, glyphs, shapes, clock, children)
      val node = obj("ply" -> game.turns, "fen" -> fen)
        .add("id", Some(UciCharPair(uci).toString: Json))
        .add("uci", Some(uci.uci: Json))
        .add("san", Some(san: Json))
        .add("opening", opening map openingJson)
        .add("dests", (movable option dests).map { dst =>
          captureLength match {
            case Some(capts) => "#" + capts.toString + " " + destString(dst): Json
            case _ => destString(dst): Json
          }
        })
        .add("destsUci", (movable ?? destsUci) map strings)
        .add("captLen", captureLength map fromInt)
        .add("drops", drops.map { d => d.map(_.key).mkString: Json })
        .add("alternatives", alternatives map alternativesJson)
        .add("children", Some(Arr(Nil)))
        .add("draw", Some(game.situation.autoDraw: Json))

      obj("node" -> node, "path" -> req.path).add("ch", req.ch map fromString)
    }
  }

  // ----- shared helpers (AnaDests object, tree.scala) -----

  private val initialDests = "HCD GBC ID FAB EzA"

  private type BoardWithUci = (Option[Board], String)

  private def openingJson(o: FullOpening): Json = obj("code" -> o.code, "name" -> o.name)

  private def strings(l: List[String]): Json = Arr(l map fromString)

  private def alternativesJson(l: List[(String, String)]): Json =
    Arr(l map { case (uci, fen) => obj("uci" -> uci, "fen" -> fen) })

  def destString(dests: Map[Pos, List[Pos]]): String = {
    val sb = new java.lang.StringBuilder(80)
    var first = true
    dests foreach {
      case (orig, dests) =>
        if (first) first = false
        else sb append " "
        sb append orig.piotr
        dests foreach { sb append _.piotr }
    }
    sb.toString
  }

  private def uniqueUci(otherUcis: List[BoardWithUci], uci: BoardWithUci) = {
    var i = 2
    var unique = uci._2.slice(0, i)
    while (i + 2 <= uci._2.length && otherUcis.exists(_._2.startsWith(unique))) {
      i += 2
      unique = uci._2.slice(0, i)
    }
    if (i == uci._2.length) uci
    else if (i == 2) (none, uci._2.slice(0, 4))
    else (none, unique)
  }

  def validMovesFrom(sit: Situation, from: Option[Pos], fullCapture: Boolean) =
    from.fold(if (fullCapture) sit.validMovesFinal else sit.validMoves) { pos =>
      Map(pos -> sit.movesFrom(pos, fullCapture))
    }

  def truncateMoves(validMoves: Map[Pos, List[Move]]) = {
    var truncated = false
    val truncatedMoves = validMoves map {
      case (pos, moves) =>
        if (moves.size <= 1) pos -> moves.map(m => (m.after.some, m.toUci.uci))
        else pos -> moves.foldLeft(List[BoardWithUci]()) { (acc, move) =>
          val sameDestUcis = moves.filter(m => m != move && m.dest == move.dest && (m.orig == m.dest || m.after != move.after)).map(m => (m.after.some, m.toUci.uci))
          val uci = (move.after.some, move.toUci.uci)
          val newUci = if (sameDestUcis.isEmpty && move.orig != move.dest) uci else uniqueUci(sameDestUcis, uci)
          if (!acc.contains(newUci)) {
            if (newUci._2.length != uci._2.length) truncated = true
            newUci :: acc
          } else {
            truncated = true
            acc
          }
        }
    }
    (if (truncated) truncateUcis(truncatedMoves) else truncatedMoves) mapValues { _ map { _._2 } }
  }

  @scala.annotation.tailrec
  private def truncateUcis(validUcis: Map[Pos, List[BoardWithUci]]): Map[Pos, List[BoardWithUci]] = {
    var truncated = false
    val truncatedUcis = validUcis map {
      case (pos, uciList) =>
        if (uciList.size <= 1) pos -> uciList
        else pos -> uciList.foldLeft(List[BoardWithUci]()) { (acc, uci) =>
          val dest = uci._2.takeRight(2)
          val sameDestUcis = uciList.filter(u => u != uci && u._2.takeRight(2) == dest && (u._2.startsWith(dest) || (u._1.isEmpty && uci._1.isEmpty) || u._1 != uci._1))
          val newUci = if (sameDestUcis.isEmpty) uci else uniqueUci(sameDestUcis, uci)
          if (!acc.contains(newUci)) {
            if (newUci._2.length != uci._2.length) truncated = true
            newUci :: acc
          } else {
            truncated = true
            acc
          }
        }
    }
    if (truncated) truncateUcis(truncatedUcis)
    else truncatedUcis
  }
}
