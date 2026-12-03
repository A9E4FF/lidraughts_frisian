package org.joda.time.format

import org.joda.time.{ DateTimeZone, Period }

// Prints a Period as H:MM:SS, the only format the rules module builds
// (printZeroAlways, hours with 1 digit min, minutes and seconds with 2).
final class PeriodFormatter {
  def print(p: Period): String = {
    val t = p.totalSeconds
    val h = t / 3600
    val m = (t % 3600) / 60
    val s = t % 60
    f"$h%d:$m%02d:$s%02d"
  }
}

final class PeriodFormatterBuilder {
  def printZeroAlways = this
  def minimumPrintedDigits(n: Int) = this
  def appendHours = this
  def appendMinutes = this
  def appendSeconds = this
  def appendSeparator(s: String) = this
  def toFormatter = new PeriodFormatter
}

// The rules module only declares these formatters; it never formats dates with them.
final class DateTimeFormatter(val pattern: String) {
  def withZone(zone: DateTimeZone) = this
}

object DateTimeFormat {
  def forPattern(pattern: String) = new DateTimeFormatter(pattern)
}
