package draughts

// Scala.js version of draughtsLog: same API as the JVM one (slf4j), writes to the console.
object draughtsLog {

  def apply(name: String): Logger = new Logger(name)

  val boot = apply("boot")

  val sameThread = apply("same-thread")

  final class Logger(name: String) {

    def branch(childName: String) = new Logger(name = s"$name.$childName")

    def debug(message: => String): Unit = ()
    def info(message: => String): Unit = ()
    def warn(message: => String): Unit = Console.err.println(s"[$name] WARN $message")
    def error(message: => String): Unit = Console.err.println(s"[$name] ERROR $message")
  }
}
