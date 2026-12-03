package draughtsjs

import scala.scalajs.js
import scala.scalajs.js.annotation.{ JSExport, JSExportTopLevel }
import scala.scalajs.js.JSON

import Analysis.{ DestsRequest, MoveRequest }

/**
 * The browser API of the rules (Scala.js build of modules/draughts).
 *
 * anaDests / anaMove take the same `d` object the analysis board sends over the socket and
 * return the message the server would push back: `{t: "dests" | "node" | "stepFailure", d}`.
 * Everything returned is a plain JS object (built from JSON), never a Scala object.
 */
@JSExportTopLevel("DraughtsRules")
object DraughtsRules {

  private def str(o: js.Dynamic, key: String): Option[String] =
    o.selectDynamic(key).asInstanceOf[js.UndefOr[Any]].toOption.collect { case s: String => s }

  private def bool(o: js.Dynamic, key: String): Option[Boolean] =
    o.selectDynamic(key).asInstanceOf[js.UndefOr[Any]].toOption.collect { case b: Boolean => b }

  private def toJs(j: Json): js.Any = JSON.parse(j.render)

  @JSExport
  def anaDests(req: js.Dynamic): js.Any = toJs(Analysis.dests(DestsRequest(
    variant = str(req, "variant"),
    fen = str(req, "fen") getOrElse "",
    path = str(req, "path") getOrElse "",
    ch = str(req, "ch"),
    puzzle = bool(req, "puzzle"),
    fullCapture = bool(req, "fullCapture")
  )))

  @JSExport
  def anaMove(req: js.Dynamic): js.Any = toJs(Analysis.move(MoveRequest(
    variant = str(req, "variant"),
    fen = str(req, "fen") getOrElse "",
    path = str(req, "path") getOrElse "",
    orig = str(req, "orig") getOrElse "",
    dest = str(req, "dest") getOrElse "",
    ch = str(req, "ch"),
    puzzle = bool(req, "puzzle"),
    uci = str(req, "uci"),
    fullCapture = bool(req, "fullCapture")
  )))

  /** Shorthand: the `d` of the dests answer for a position. */
  @JSExport
  def dests(variant: String, fen: String, path: String): js.Any =
    toJs(Analysis.destsJson(DestsRequest(Some(variant), fen, path)))

  /** Shorthand: the `d` of the node answer, or `{error}` when the move is not legal. */
  @JSExport
  def move(variant: String, fen: String, orig: String, dest: String, path: String, uci: js.UndefOr[String], fullCapture: js.UndefOr[Boolean]): js.Any =
    toJs(Analysis.moveJson(MoveRequest(Some(variant), fen, path, orig, dest, uci = uci.toOption, fullCapture = fullCapture.toOption)).fold(
      err => Json.obj("error" -> failureText(err)),
      identity
    ))

  /** Every complete legal move and the game status of a position (rules parity harness, R7). */
  @JSExport
  def situation(variant: String, fen: String): js.Any = toJs(Parity.situationJson(variant, fen))

  @JSExport
  def variants(): js.Any = toJs(Helpers.variants)

  @JSExport
  def initialFen(variant: String): String = Helpers.initialFen(variant)

  /** The ply of a position (the root of an analysis tree: odd when black is to move). */
  @JSExport
  def ply(variant: String, fen: String): Int = Helpers.ply(variant, fen)

  /** The FEN as the server would store it, or null if it is not a valid position. */
  @JSExport
  def normalizeFen(variant: String, fen: String): String = Helpers.normalizeFen(variant, fen).orNull

  @JSExport
  def importPdn(pdn: String): js.Any = toJs(Helpers.importPdn(pdn))
}
