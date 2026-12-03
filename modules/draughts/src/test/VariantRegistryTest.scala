package draughts

import draughts.variant._

// F1: the variant registry of lidraughts_frisian.
class VariantRegistryTest extends DraughtsTest {

  "Variant registry" should {
    "default to Frisian" in {
      Variant.default must_== Frisian
      Variant.orDefault("nope") must_== Frisian
    }
    "only offer the Frisian family" in {
      Variant.visible.head must_== Frisian
      Variant.visible forall (_.frisianVariant) must beTrue
      Variant.visible forall Variant.all.contains must beTrue
      Variant.isVisible(Standard) must beFalse
    }
    "reserve unique ids, gameTypes and keys" in {
      val reserved = Variant.Reserved.all
      reserved.map(_.id) must_== List(13, 14, 15)
      reserved.map(_.key) must_== List("frisian8", "frisian12", "maleys")
      // a reserved slot may only be used by the variant it was reserved for
      reserved forall { r =>
        Variant.all.filter(v => v.id == r.id || v.gameType == r.gameType || v.key == r.key).forall(_.key == r.key)
      } must beTrue
      val ids = Variant.all.map(_.id) ++ reserved.map(_.id)
      val gameTypes = Variant.all.map(_.gameType) ++ reserved.map(_.gameType)
      val keys = Variant.all.map(_.key) ++ reserved.map(_.key)
      val inAll = reserved.count(r => Variant.all.exists(_.key == r.key))
      ids.distinct.size must_== ids.size - inAll
      gameTypes.distinct.size must_== gameTypes.size - inAll
      keys.distinct.size must_== keys.size - inAll
    }
    "keep 10x10 Frisian unchanged" in {
      Frisian.id must_== 10
      Frisian.gameType must_== 40
      Frisian.key must_== "frisian"
      Frisian.frisianVariant must beTrue
      Frisian.frisian8 must beFalse
      Standard.frisianVariant must beFalse
    }
    "offer Frisian 8x8 with its reserved slot" in {
      Variant.isVisible(Frisian8) must beTrue
      Variant("frisian8") must_== Some(Frisian8)
      Variant(13) must_== Some(Frisian8)
      Frisian8.gameType must_== Variant.Reserved.Frisian8.gameType
      Frisian8.name must_== "Frisian 8x8"
      Frisian8.boardSize must_== Board.D64
      Frisian8.frisian8 must beTrue
      Frisian8.frisianVariant must beTrue
      Frisian8.pieces.size must_== 24
      format.Forsyth.<<@(Frisian8, Frisian8.initialFen).map(_.board.pieces) must_== Some(Frisian8.pieces)
    }
  }
}
