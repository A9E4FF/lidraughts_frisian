// Standalone build of the draughts rules module (modules/draughts).
// It needs no Play and no Typesafe/sbt-0.13 repositories, so it runs in CI and is the
// base for the browser (Scala.js) build of the rules used by the local site.
// The full server build (sbt 0.13 + Play 2.4) stays in the repository root.

ThisBuild / scalaVersion := "2.11.12"

ThisBuild / resolvers += "lila-maven" at "https://raw.githubusercontent.com/ornicar/lila-maven/master"

lazy val draughts = (project in file("draughts"))
  .settings(
    name := "draughts-core",
    Compile / scalaSource := baseDirectory.value / ".." / ".." / "modules" / "draughts" / "src" / "main",
    Test / scalaSource := baseDirectory.value / ".." / ".." / "modules" / "draughts" / "src" / "test",
    scalacOptions ++= Seq(
      "-deprecation", "-unchecked", "-feature", "-language:_",
      "-Xfatal-warnings", "-Ywarn-dead-code",
      "-Ybackend:GenBCode", "-Ydelambdafy:method", "-target:jvm-1.8"
    ),
    libraryDependencies ++= Seq(
      "org.scalaz" %% "scalaz-core" % "7.2.16",
      "com.github.ornicar" %% "scalalib" % "6.7",
      "joda-time" % "joda-time" % "2.10.3",
      "org.slf4j" % "slf4j-api" % "1.7.36",
      "org.scala-lang.modules" %% "scala-parser-combinators" % "1.0.6",
      "org.specs2" %% "specs2-core" % "4.0.2" % Test,
      "org.specs2" %% "specs2-scalaz" % "4.0.2" % Test
    ),
    Test / parallelExecution := false
  )
