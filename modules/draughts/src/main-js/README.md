Sources that replace JVM-only code when `modules/draughts` is compiled with Scala.js
(`core/build.sbt`, project `draughtsJS`). The JVM and server builds never see this folder.

- `draughtsLog.scala`: console version of the slf4j logger in `../main/draughtsLog.scala`.
- `ornicar/scalalib`: ornicar/scalalib 6.7 (MIT, https://github.com/ornicar/scalalib), copied
  unchanged except that `Random.scala` is left out; it has no Scala.js build.
- `shims/`: the few joda-time and `java.text.DecimalFormat` calls the rules module makes.
