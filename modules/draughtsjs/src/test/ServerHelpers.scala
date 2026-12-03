package draughtsjs

import ornicar.scalalib
import play.api.libs.json.JsObject

trait ServerHelpers
  extends scalalib.Validation
  with scalalib.Zeros
  with scalaz.syntax.std.ToOptionOps
  with scalaz.syntax.std.ToOptionIdOps {

  implicit final class ServerZeroOption[A](private val o: Option[A]) {
    def unary_~(implicit z: scalalib.Zero[A]): A = o getOrElse z.zero
    def ??[B](f: A => B)(implicit z: scalalib.Zero[B]): B = o.fold(z.zero)(f)
  }

  implicit final class ServerBoolean(private val b: Boolean) {
    def ??[A](a: => A)(implicit z: scalalib.Zero[A]): A = if (b) a else z.zero
    def option[A](a: => A): Option[A] = if (b) Some(a) else None
  }

  implicit def toPimpedJsObject(jo: JsObject): lidraughts.base.PimpedJsObject = new lidraughts.base.PimpedJsObject(jo)

  def none[A]: Option[A] = None
}
