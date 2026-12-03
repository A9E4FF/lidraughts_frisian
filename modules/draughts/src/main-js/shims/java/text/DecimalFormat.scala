package java.text

// Minimal Scala.js stand-in for java.text.DecimalFormat, used by draughts.Clock with
// the pattern "#.##" only (up to two decimals, no trailing zeros).
class DecimalFormat(pattern: String) {

  private val decimals = pattern.dropWhile(_ != '.').drop(1).length

  def format(d: Double): String = {
    val factor = math.pow(10, decimals)
    val rounded = math.round(d * factor) / factor
    if (rounded == rounded.toLong) rounded.toLong.toString
    else {
      val s = BigDecimal(rounded).setScale(decimals, BigDecimal.RoundingMode.HALF_EVEN).toString
      s.reverse.dropWhile(_ == '0').reverse
    }
  }
}
