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
    Test / resourceDirectory := baseDirectory.value / ".." / ".." / "modules" / "draughts" / "src" / "test" / "resources",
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

// The same rules sources compiled to JavaScript for the local site (Scala.js).
// JVM-only pieces are swapped for the files in modules/draughts/src/main-js:
// draughtsLog (slf4j -> console), a vendored copy of ornicar scalalib (no Scala.js build
// exists), and tiny stand-ins for the joda-time and java.text.DecimalFormat calls.
lazy val rulesJs = taskKey[File]("Build the rules for the browser into public/compiled")

lazy val jvmOnlySources = Set("draughtsLog.scala")

lazy val draughtsJS = (project in file("draughts-js"))
  .enablePlugins(ScalaJSPlugin)
  .settings(
    name := "draughts-js",
    Compile / unmanagedSourceDirectories := Seq(
      baseDirectory.value / ".." / ".." / "modules" / "draughts" / "src" / "main",
      baseDirectory.value / ".." / ".." / "modules" / "draughts" / "src" / "main-js",
      baseDirectory.value / ".." / ".." / "modules" / "draughtsjs" / "src" / "main",
      baseDirectory.value / ".." / ".." / "modules" / "draughtsjs" / "src" / "js"
    ),
    Compile / unmanagedSources / excludeFilter := HiddenFileFilter || new SimpleFileFilter(f => jvmOnlySources(f.getName) && !f.getPath.contains("main-js")),
    scalacOptions ++= Seq("-deprecation", "-unchecked", "-feature", "-language:_"),
    libraryDependencies ++= Seq(
      // 7.2.16 has no Scala.js build; 7.2.35 is the first 7.2.x with one for 2.11 + Scala.js 1.x.
      "org.scalaz" %%% "scalaz-core" % "7.2.35",
      "org.scala-lang.modules" %%% "scala-parser-combinators" % "1.1.2"
    ),
    // A plain script that defines the global `DraughtsRules`: it loads from a local .html
    // (file://), where ES modules are blocked.
    // ES5.1 output so the export is a `var`, i.e. also `window.DraughtsRules`.
    scalaJSLinkerConfig ~= { _.withModuleKind(ModuleKind.NoModule).withESFeatures(_.withESVersion(org.scalajs.linker.interface.ESVersion.ES5_1)) },
    // sbt draughtsJS/rulesJs: optimised build copied to public/compiled/draughts-rules.min.js
    rulesJs := {
      val dir = (Compile / fullLinkJS / scalaJSLinkerOutputDirectory).value
      (Compile / fullLinkJS).value
      val out = baseDirectory.value / ".." / ".." / "public" / "compiled" / "draughts-rules.min.js"
      IO.copyFile(dir / "main.js", out)
      streams.value.log.info(s"wrote ${out.getCanonicalPath}")
      out
    }
  )

// The local analysis code (modules/draughtsjs) on the JVM, tested against the real server
// classes AnaDests / AnaMove / Node, which are compiled unchanged into the tests.
lazy val draughtsjsParity = (project in file("draughtsjs-parity"))
  .dependsOn(draughts)
  .settings(
    name := "draughtsjs-parity",
    Compile / unmanagedSourceDirectories := Seq(
      baseDirectory.value / ".." / ".." / "modules" / "draughtsjs" / "src" / "main"
    ),
    Test / unmanagedSourceDirectories := Seq(
      baseDirectory.value / ".." / ".." / "modules" / "draughtsjs" / "src" / "test"
    ),
    Test / unmanagedSources ++= Seq(
      "socket/src/main/AnaDests.scala",
      "socket/src/main/AnaMove.scala",
      "tree/src/main/tree.scala",
      "tree/src/main/Eval.scala",
      "common/src/main/base/PimpedJsObjects.scala"
    ).map(f => baseDirectory.value / ".." / ".." / "modules" / f),
    scalacOptions ++= Seq("-deprecation", "-unchecked", "-feature", "-language:_"),
    libraryDependencies ++= Seq(
      "com.typesafe.play" %% "play-json" % "2.4.11" % Test,
      "org.specs2" %% "specs2-core" % "4.0.2" % Test
    ),
    Test / javaOptions += s"-Dparity.out=${(baseDirectory.value / ".." / "draughts-js" / "target" / "parity-cases.json").getAbsolutePath}",
    Test / fork := true
  )
