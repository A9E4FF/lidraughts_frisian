import ornicar.scalalib

// The few lidraughts helpers (`~`, `??`, `option`, `some`, `|`, `toValid`) the ported server
// code uses, with lidraughts' semantics (Zero, not scalaz Monoid).
package object draughtsjs
  extends scalalib.Validation
  with scalalib.Zeros
  with scalaz.syntax.std.ToOptionOps
  with scalaz.syntax.std.ToOptionIdOps {

  implicit final class DraughtsJsZeroOption[A](private val o: Option[A]) extends AnyVal {
    def unary_~(implicit z: scalalib.Zero[A]): A = o getOrElse z.zero
  }

  implicit final class DraughtsJsBoolean(private val b: Boolean) extends AnyVal {
    def ??[A](a: => A)(implicit z: scalalib.Zero[A]): A = if (b) a else z.zero
    def option[A](a: => A): Option[A] = if (b) Some(a) else None
  }

  def none[A]: Option[A] = None

  def failureText(f: Failures): String = f.list.toList mkString "\n"
}
