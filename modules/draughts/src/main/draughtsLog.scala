package draughts

object draughtsLog {

  def apply(name: String): Logger = new Logger(name)

  val boot = apply("boot")

  val sameThread = apply("same-thread")

  // Plain slf4j logger, so the rules module does not depend on Play
  // (needed for the standalone build in core/ and for Scala.js later).
  final class Logger(name: String) {

    val logger = org.slf4j.LoggerFactory getLogger name

    def branch(childName: String) = new Logger(name = s"$name.$childName")

    def debug(message: => String): Unit = if (logger.isDebugEnabled) logger.debug(message)
    def info(message: => String): Unit = if (logger.isInfoEnabled) logger.info(message)
    def warn(message: => String): Unit = if (logger.isWarnEnabled) logger.warn(message)
    def error(message: => String): Unit = if (logger.isErrorEnabled) logger.error(message)
  }
}
