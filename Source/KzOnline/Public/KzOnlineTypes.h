// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "OnlineSessionSettings.h"
#include "KzOnlineTypes.generated.h"

class UWorld;

KZONLINE_API DECLARE_LOG_CATEGORY_EXTERN(LogKzOnline, Log, All);

/** What went wrong with a session request, or with the connection while in a session. */
UENUM(BlueprintType)
enum class EKzOnlineErrorType : uint8
{
	None,

	/** No online subsystem with sessions is loaded. */
	NoOnlineService,

	/** Another request is still running. */
	Busy,

	/** The player left before the request finished. */
	Cancelled,

	HostFailed,
	SearchFailed,
	JoinFailed,
	SessionFull,

	/** The session is gone, or never was. */
	SessionNotFound,

	/** The host could not be reached. */
	ConnectionFailed,

	/** The connection to the host dropped, as when the host leaves. */
	ConnectionLost,

	/** The host turned the player away: full, kicked, or another version of the game. */
	Rejected,

	/** Anything else from the net driver, such as the host failing to listen. */
	NetworkError,

	/** A map did not open. */
	TravelFailed
};

/** An error, and what the online subsystem or the engine said about it. Get Online Error Text words it for the player. */
USTRUCT(BlueprintType)
struct FKzOnlineError
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	EKzOnlineErrorType Type = EKzOnlineErrorType::None;

	/** For the log, not for the player: it comes from the subsystem or the engine, in English. */
	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	FString Message;

	FKzOnlineError() = default;
	FKzOnlineError(EKzOnlineErrorType InType, const FString& InMessage) : Type(InType), Message(InMessage) {}

	bool IsError() const { return Type != EKzOnlineErrorType::None; }
};

/** Who can join a session besides those invited. */
UENUM(BlueprintType)
enum class EKzSessionPrivacy : uint8
{
	/** Anyone, through a search too. */
	Public,

	/** Friends of the host, through the platform's friend list. */
	FriendsOnly,

	/** Only those invited. */
	InviteOnly
};

/** How to host a session. */
USTRUCT(BlueprintType)
struct FKzHostSettings
{
	GENERATED_BODY()

	/** The map the host opens as a listen server: the game's for drop-in, a lobby's to gather first. Empty, the map being played. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KzOnline")
	TSoftObjectPtr<UWorld> Map;

	/** Players, the host included. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KzOnline", meta = (ClampMin = 1))
	int32 MaxPlayers = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KzOnline")
	EKzSessionPrivacy Privacy = EKzSessionPrivacy::Public;

	/** Whether players can still join after Start Match. Drop-in never starts the match, so it does not care; a lobby that closes as the game starts turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KzOnline")
	bool bAllowJoinInProgress = true;

	/** Only on the local network. Always so with the Null subsystem, which has nothing else. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "KzOnline")
	bool bLAN = false;
};

/** A session a search found, to list and to join. */
USTRUCT(BlueprintType)
struct FKzSessionResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	FString HostName;

	/** Players in it, the host included. */
	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	int32 Players = 0;

	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "KzOnline")
	int32 PingMs = 0;

	/** What the online subsystem found, which is what it joins. */
	FOnlineSessionSearchResult Native;
};
