package org.joda.time

// Minimal Scala.js stand-ins for the few joda-time calls made by the rules module
// (PDN clock comments and the UTCDate/UTCTime tag formats). Only what is used is here.

final class Period(val totalSeconds: Long)

final class Duration(millis: Long) {
  def toPeriod: Period = new Period(millis / 1000)
}

object Duration {
  def standardSeconds(seconds: Long): Duration = new Duration(seconds * 1000)
}

final class DateTimeZone private (val id: String)

object DateTimeZone {
  val UTC = new DateTimeZone("UTC")
}
