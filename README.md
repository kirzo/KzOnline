<p align="center">
  <img src="https://kirzo.dev/content/images/plugins/KzOnline_banner.jpg" alt="KzOnline Banner" width="512">
</p>

<h1 align="center">KzOnline</h1>

<p align="center">
  <em>Online sessions for Unreal Engine: host, find, join and leave over LAN, Steam or EOS, drop-in or from a lobby, from Blueprint or C++.</em>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine-5.9-blue?logo=unrealengine" alt="Unreal Engine 5.9" />
  <img src="https://img.shields.io/badge/language-C%2B%2B20-00599C?logo=c%2B%2B" alt="C++20" />
  <img src="https://img.shields.io/badge/Blueprint-ready-orange" alt="Blueprint ready" />
  <img src="https://img.shields.io/badge/license-MIT-green.svg" alt="MIT License" />
  <img src="https://img.shields.io/github/stars/kirzo/KzOnline?style=social" alt="GitHub stars" />
</p>

---

## Table of Contents

- [Overview](#overview)
- [Requirements](#requirements)
- [Installation](#installation)
  - [Steam](#steam)
- [Quick Start](#quick-start)
- [Remote players on the server](#remote-players-on-the-server)
- [Testing](#testing)
- [Repository Layout](#repository-layout)
- [License](#license)
- [Author](#author)

---

## Overview

KzOnline wraps the engine's Online Subsystem in one game instance subsystem, `UKzSessionSubsystem`, for listen-server games: one player hosts and plays, the others join.

- **Host, find, join, leave.** Blueprint async nodes (Host Session, Find Sessions, Join Session) with success and failure pins, and a C++ API with callbacks.
- **Any backend, no code changes.** It talks to the default Online Subsystem: Null on the LAN while developing, Steam or EOS when shipping. Nothing in it is Steam-specific, so crossplay through EOS is a config change.
- **Drop-in or lobby.** Host the game's map and let players join while it runs, or host a lobby map and call Start Match to take everyone to the game.
- **Errors kept for the menu.** When the connection drops or a map fails to open, the engine sends the player back to the Game Default Map; KzOnline keeps why (`Get Last Error`) and drops the stale session.
- **Texts ready to show.** `Get Online Error Text` gives the player's sentence for any error, and `Get Session Texts` a found session's host, players and ping. In English by default, overridable in the project settings.
- **Invites and the friend list.** An invite accepted in the platform's overlay, or a friend's game joined from its friend list, joins that session, even when it launched the game. **Show Invite UI** opens the overlay to invite friends.
- **Remote players that move evenly on the host.** `FKzRemoteMovePlayback`, for the game's Character Movement Component to host: see [Remote players on the server](#remote-players-on-the-server).
- **Console commands** to test without a menu: `kzonline.Host`, `kzonline.Find`, `kzonline.Join`, `kzonline.Leave`.

---

## Requirements

- **Unreal Engine 5.9** with a C++-enabled project. The `5.7` branch keeps the version for 5.7.
- The **OnlineSubsystem** and **OnlineSubsystemUtils** plugins, which KzOnline enables.

---

## Installation

1. Clone or copy this repository into your project's `Plugins/KzOnline` folder.
2. Pick the online subsystem in `Config/DefaultEngine.ini`. Without one, the engine falls back to Null:

```ini
[OnlineSubsystem]
DefaultPlatformService=Null
```

3. Set the project's **Game Default Map** to your main menu: it is where players go back when they leave or lose the connection.

### Steam

Enable the **OnlineSubsystemSteam** and **SteamSockets** plugins in the project, and in `Config/DefaultEngine.ini`:

```ini
[OnlineSubsystem]
DefaultPlatformService=Steam

[OnlineSubsystemSteam]
bEnabled=true
SteamDevAppId=480
bAllowP2PPacketRelay=true

[/Script/Engine.GameEngine]
!NetDriverDefinitions=ClearArray
+NetDriverDefinitions=(DefName="GameNetDriver",DriverClassName="/Script/SteamSockets.SteamSocketsNetDriver",DriverClassNameFallback="/Script/OnlineSubsystemUtils.IpNetDriver")
+NetDriverDefinitions=(DefName="BeaconNetDriver",DriverClassName="/Script/OnlineSubsystemUtils.IpNetDriver",DriverClassNameFallback="/Script/OnlineSubsystemUtils.IpNetDriver")
+NetDriverDefinitions=(DefName="DemoNetDriver",DriverClassName="/Script/Engine.DemoNetDriver",DriverClassNameFallback="/Script/Engine.DemoNetDriver")
```

- **480** is Spacewar, Valve's test app, until the game has its own AppID. Many projects share it, so KzOnline tags its sessions with the build and searches for its own only.
- **SteamSockets** connects players through Steam's relays, with no ports to open. Without Steam it falls back to the IP driver.
- **Steam only runs outside the editor**: in a packaged game or with `-game`, with the Steam client open. In the editor, and with `-nosteam`, the engine falls back to Null, so LAN testing keeps working.

---

## Quick Start

**Host.** Call **Host Session** with a map and the number of players, the host included. The map opens as a listen server; with no map, the one being played does.

**Join.** Call **Find Sessions**, list the results, and call **Join Session** with the one the player picks. It travels to the host. **Get Session Texts** gives each result's host name, players (`1/4`) and ping (`12 ms`) as texts. The players and ping formats are in **Project Settings → Plugins → KzOnline → Sessions**, and the ping comes out empty when the online subsystem could not measure it.

**Leave.** Call **Leave Session** on the KzOnline subsystem. A host ends the session for everyone.

**Errors.** Every failure pin gives an error, and so does **Get Last Error** when the menu opens. **Get Online Error Text** turns one into the sentence for the player; its `Message` is what the engine said, for the log. Read the last error before calling **Clear Last Error**: the getter is pure, so a use after the clear reads no error.

The sentences live in **Project Settings → Plugins → KzOnline → Error Texts**, one per error type, and a project rewrites them there (`Config/DefaultKzOnline.ini`). A type left out, like `Cancelled`, gives an empty text: nothing to tell the player.

**Invites.** **Show Invite UI** opens the platform's overlay to invite friends, and returns false where there is none, as with Null, or with no session. Accepting an invite, or joining a friend from the friend list, joins at once and cancels a request still running. If that join fails before travelling, the player stays where they were and **On Invite Join Failed** fires with the error, for the game to show it; once travelling, a failure comes back as **Get Last Error**.

**Lobby.** Host a lobby map with `bAllowJoinInProgress` off, and call **Start Match** with the game's map when everyone is ready.

---

## Remote players on the server

On a server, the engine moves the character of a player on another machine only as that player's moves arrive: two in a frame and none in the next with any jitter. A host sees its capsule go by fits, and so does anything that goes by the capsule. The engine smooths the mesh, not the capsule, and poses the mesh once per move, which is not enough for an animation that works in world space.

`FKzRemoteMovePlayback` keeps a little of those moves ahead and plays the player's time back evenly: each move is made when that time reaches it, and in between the capsule is led on to where the next one says the player had the character. On a host it also has the mesh posed once a frame. It costs **Buffer Time** of latency, 0.05 s by default.

The engine only lets moves be held back, and the pose kept off them, from inside a Character Movement Component, so the game's own has to host it. Nothing else in KzOnline needs one.

```cpp
UPROPERTY(EditDefaultsOnly, Category = "Character Movement (Networking)")
FKzRemoteMovePlayback RemoteMoves;
```

```cpp
UMyCharacterMovementComponent::UMyCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	FKzRemoteMovePlayback::SetUp(*this);
}

void UMyCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	RemoteMoves.Tick(*this, DeltaTime, [this](const FCharacterNetworkMoveDataContainer& Moves) { Super::ServerMove_HandleMoveData(Moves); });
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UMyCharacterMovementComponent::ServerMove_HandleMoveData(const FCharacterNetworkMoveDataContainer& MoveDataContainer)
{
	if (!RemoteMoves.KeepMoves(*this, MoveDataContainer))
	{
		Super::ServerMove_HandleMoveData(MoveDataContainer);
	}
}

void UMyCharacterMovementComponent::TickCharacterPose(float DeltaTime)
{
	if (FKzRemoteMovePlayback::PosesByMoves(*this))
	{
		Super::TickCharacterPose(DeltaTime);
	}
}
```

Leading the capsule between moves needs a server that goes by where the player says the character is: `bServerAcceptClientAuthoritativePosition` and `bIgnoreClientMovementErrorChecksAndCorrection` on the component. Without them it only spaces the moves out, whole.

---

## Testing

With Null, two standalone instances on the same machine find each other on the LAN:

```
kzonline.Host                  // the current map, 4 players
kzonline.Host /Game/Maps/Arena 2
kzonline.Find                  // lists the sessions, numbered
kzonline.Join 0
kzonline.Leave
```

With Steam, two machines with two Steam accounts: one account cannot join itself. To test the LAN path on one machine with Steam configured, add `-nosteam` to both instances.

---

## Repository Layout

```
KzOnline/
├── Resources/Icon128.png
├── Source/KzOnline/
│   ├── Public/
│   │   ├── KzSessionSubsystem.h     # host, find, join, leave, invites, last error
│   │   ├── KzSessionAsyncActions.h  # Host / Find / Join Session Blueprint nodes
│   │   ├── KzOnlineSettings.h       # Project Settings → Plugins → KzOnline
│   │   ├── KzOnlineTypes.h          # errors, host settings, session results
│   │   └── KzRemoteMovePlayback.h   # even playback of remote players' moves on a host
│   └── Private/
├── KzOnline.uplugin
├── LICENSE                        # MIT
└── README.md
```

---

## License

KzOnline is released under the **MIT License**. See [LICENSE](LICENSE) for the full text.

You are free to use it in commercial and non-commercial projects.

---

## Author

Built and maintained by **[Kirzo](https://kirzo.dev/)**.

- 🌐 Website: [kirzo.dev](https://kirzo.dev/)
- 🐙 GitHub: [@kirzo](https://github.com/kirzo)

If KzOnline helps your project, consider giving the repository a ⭐. It really helps visibility.
