package draughtsjs

// A tiny JSON tree with a writer, so the analysis answers can be built the same way on the
// JVM (tests) and in Scala.js (browser), without play-json. Object fields keep their order.
sealed trait Json {
  def render: String = {
    val sb = new StringBuilder
    Json.write(this, sb)
    sb.toString
  }
}

object Json {

  final case class Str(value: String) extends Json
  final case class Num(value: Int) extends Json
  final case class Bool(value: Boolean) extends Json
  final case class Arr(values: List[Json]) extends Json
  final case class Obj(fields: List[(String, Json)]) extends Json {
    def +(field: (String, Json)) = Obj(fields :+ field)
    // like lidraughts' PimpedJsObject.add: only adds the field when there is a value
    def add(key: String, value: Option[Json]): Obj = value.fold(this)(v => this + (key -> v))
    def add(key: String, value: Boolean): Obj = if (value) this + (key -> Bool(true)) else this
  }
  case object Null extends Json

  def obj(fields: (String, Json)*) = Obj(fields.toList)

  implicit def fromString(s: String): Json = Str(s)
  implicit def fromInt(i: Int): Json = Num(i)
  implicit def fromBoolean(b: Boolean): Json = Bool(b)

  private def write(j: Json, sb: StringBuilder): Unit = j match {
    case Str(s) => writeString(s, sb)
    case Num(n) => sb append n
    case Bool(b) => sb append b
    case Null => sb append "null"
    case Arr(vs) =>
      sb append '['
      vs.zipWithIndex foreach { case (v, i) => if (i > 0) sb append ','; write(v, sb) }
      sb append ']'
    case Obj(fs) =>
      sb append '{'
      fs.zipWithIndex foreach {
        case ((k, v), i) =>
          if (i > 0) sb append ','
          writeString(k, sb)
          sb append ':'
          write(v, sb)
      }
      sb append '}'
  }

  private def writeString(s: String, sb: StringBuilder): Unit = {
    sb append '"'
    s foreach {
      case '"' => sb append "\\\""
      case '\\' => sb append "\\\\"
      case '\n' => sb append "\\n"
      case '\r' => sb append "\\r"
      case '\t' => sb append "\\t"
      case c if c < 0x20 || (c >= 0x7f && c <= 0x9f) => sb append "\\u%04x".format(c.toInt)
      case c => sb append c
    }
    sb append '"'
  }
}
