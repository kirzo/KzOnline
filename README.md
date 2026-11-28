<p align="center">
  <img src="https://kirzo.dev/content/images/plugins/KzOnline_banner.jpg" alt="KzOnline Banner" width="512">
</p>

<h1 align="center">KzOnline</h1>

<p align="center">
  <em>Online sessions for Unreal Engine: host, find, join and leave over LAN, Steam or EOS, drop-in or from a lobby, from Blueprint or C++.</em>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine-5.x-blue?logo=unrealengine" alt="Unreal Engine 5.x" />
  <img src="https://img.shields.io/badge/language-C%2B%2B20-00599C?logo=c%2B%2B" alt="C++20" />
  <img src="https://img.shields.io/badge/Blueprint-ready-orange" alt="Blueprint ready" />
  <img src="https://img.shields.io/badge/license-MIT-green.svg" alt="MIT License" />
  <img src="https://img.shields.io/github/stars/kirzo/KzOnline?style=social" alt="GitHub stars" />
</p>

---

## Overview

KzOnline wraps the engine's Online Subsystem in one game instance subsystem, `UKzSessionSubsystem`, for listen-server games: one player hosts and plays, the others join.

- **Host, find, join, leave.** Blueprint async nodes (Host Session, Find Sessions, Join Session) with success and failure pins, and a C++ API with callbacks.
- **Any backend, no code changes.** It talks to the default Online Subsystem: Null on the LAN while developing, Steam or EOS when shipping. Nothing in it is Steam-specific, so crossplay through EOS is a config change.
- **Drop-in or lobby.** Host the game's map and let players join while it runs, or host a lobby map and call Start Match to take everyone to the game.
- **Errors kept for the menu.** When the connection drops or a map fails to open, the engine sends the player back to the Game Default Map; KzOnline keeps why (`Get Last Error`) and drops the stale session.
- **Texts ready to show.** `Get Online Error Text` gives the player's sentence for any error, and `Get Session Texts` a found session's host, players and ping. In English by default, overridable in the project settings.
- **Console commands** to test without a menu: `kzonline.Host`, `kzonline.Find`, `kzonline.Join`, `kzonline.Leave`.

## Requirements

- Unreal Engine 5.7.
- The OnlineSubsystem and OnlineSubsystemUtils plugins, which KzOnline enables.

## Installation

1. Clone or copy this repository into your project's `Plugins/KzOnline` folder.
2. Pick the online subsystem in `Config/DefaultEngine.ini`. Without one, the engine falls back to Null:

```ini
[OnlineSubsystem]
DefaultPlatformService=Null
```

3. Set the project's **Game Default Map** to your main menu: it is where players go back when they leave or lose the connection.

## Quick Start

**Host.** Call **Host Session** with a map and the number of players, the host included. The map opens as a listen server; with no map, the one being played does.

**Join.** Call **Find Sessions**, list the results, and call **Join Session** with the one the player picks. It travels to the host. **Get Session Texts** gives each result's host name, players (`1/4`) and ping (`12 ms`) as texts. The players and ping formats are in **Project Settings → Plugins → KzOnline → Sessions**, and the ping comes out empty when the online subsystem could not measure it.

**Leave.** Call **Leave Session** on the KzOnline subsystem. A host ends the session for everyone.

**Errors.** Every failure pin gives an error, and so does **Get Last Error** when the menu opens. **Get Online Error Text** turns one into the sentence for the player; its `Message` is what the engine said, for the log. Read the last error before calling **Clear Last Error**: the getter is pure, so a use after the clear reads no error.

The sentences live in **Project Settings → Plugins → KzOnline → Error Texts**, one per error type, and a project rewrites them there (`Config/DefaultKzOnline.ini`). A type left out, like `Cancelled`, gives an empty text: nothing to tell the player.

**Lobby.** Host a lobby map with `bAllowJoinInProgress` off, and call **Start Match** with the game's map when everyone is ready.

## Testing

With Null, two standalone instances on the same machine find each other on the LAN:

```
kzonline.Host                  // the current map, 4 players
kzonline.Host /Game/Maps/Arena 2
kzonline.Find                  // lists the sessions, numbered
kzonline.Join 0
kzonline.Leave
```

## License

MIT. See [LICENSE](LICENSE).
