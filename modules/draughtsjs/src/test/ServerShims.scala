// Test-only stand-ins for the bits of lidraughts' common module that the real server classes
// AnaDests, AnaMove (modules/socket) and Node (modules/tree) use. Those server files are compiled
// unchanged into this test, so the local answers are compared with the real server code.
package lidraughts

import play.api.libs.json.JsObject

package object socket extends draughtsjs.ServerHelpers

package object tree extends draughtsjs.ServerHelpers
