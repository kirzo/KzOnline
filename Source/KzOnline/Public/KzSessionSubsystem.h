// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KzOnlineTypes.h"
#include "KzSessionSubsystem.generated.h"

class UNetDriver;

/** Called once a session request is done, with no error if it went well. */
using FKzSessionCallback = TFunction<void(const FKzOnlineError& Error)>;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzOnlineErrorEvent, const FKzOnlineError&, Error);

/**
 * Hosts, finds, joins and leaves the game's session through the default Online Subsystem, whichever the project's DefaultEngine.ini
 * sets: Null on the LAN, Steam, or EOS. The host plays where it listens. One request at a time; Blueprints run them with the async
 * nodes Host Session, Find Sessions and Join Session.
 *
 * Drop-in: host the game's map and let players join while it runs. Lobby: host a lobby map, then Start Match takes everyone to the game.
 *
 * When the connection fails or a map does not open, the engine takes the player back to the Game Default Map, the menu. This keeps why,
 * for the menu to say (Get Last Error), and drops the session.
 *
 * An invite accepted from the platform's overlay, or a friend's game joined from its friend list, joins that session at once, whatever
 * the player was doing: a request still running gives way.
 */
UCLASS()
class KZONLINE_API UKzSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UKzSessionSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Creates the session and opens its map as a listen server, out of any session it was in. */
	void HostSession(const FKzHostSettings& Settings, FKzSessionCallback OnDone);

	/** Looks for sessions to join. Get Search Results has them once it is done. */
	void FindSessions(bool bLAN, FKzSessionCallback OnDone);

	/** Joins a session a search found and travels to its host, out of any session it was in. */
	void JoinSession(const FKzSessionResult& Session, FKzSessionCallback OnDone);

	/** The host takes everyone to Map, and the session counts as started: from then on it only takes players if it allows join in progress. */
	UFUNCTION(BlueprintCallable, Category = "KzOnline")
	void StartMatch(TSoftObjectPtr<UWorld> Map);

	/** Leaves the session, which a host ends for everyone, and goes back to the Game Default Map. Cancels a request still running. */
	UFUNCTION(BlueprintCallable, Category = "KzOnline")
	void LeaveSession();

	/** What the last Find Sessions found. */
	UFUNCTION(BlueprintPure, Category = "KzOnline")
	const TArray<FKzSessionResult>& GetSearchResults() const { return SearchResults; }

	/** Why the connection or the last travel failed. None if nothing went wrong since Clear Last Error. */
	UFUNCTION(BlueprintPure, Category = "KzOnline")
	FKzOnlineError GetLastError() const { return LastError; }

	UFUNCTION(BlueprintCallable, Category = "KzOnline")
	void ClearLastError() { LastError = FKzOnlineError(); }

	/** What to tell the player about Error, from the KzOnline project settings. Empty for no error, or for one the settings leave out. */
	UFUNCTION(BlueprintPure, Category = "KzOnline", meta = (DisplayName = "Get Online Error Text"))
	static FText GetErrorText(const FKzOnlineError& Error);

	/** A found session as the player reads it, with the formats of the KzOnline project settings. Ping is empty when the subsystem could not measure it, as with Steam lobbies at times. */
	UFUNCTION(BlueprintPure, Category = "KzOnline")
	static void GetSessionTexts(const FKzSessionResult& Session, FText& HostName, FText& Players, FText& Ping);

	/** Opens the platform's overlay to invite friends to the session. False when there is no session, or the platform has no such overlay, as Null. */
	UFUNCTION(BlueprintCallable, Category = "KzOnline")
	bool ShowInviteUI();

	/** Joining from an invite or the friend list failed before travelling, so the player is still where they were. A failure once travelling comes back as Get Last Error in the menu, as with Join Session. */
	UPROPERTY(BlueprintAssignable, Category = "KzOnline")
	FKzOnlineErrorEvent OnInviteJoinFailed;

private:
	enum class EOperation : uint8
	{
		None,
		Host,
		Find,
		Join
	};

	/** The request running, whose PendingDone is still to be called. */
	EOperation Operation = EOperation::None;
	FKzSessionCallback PendingDone;

	FKzHostSettings PendingHost;
	FOnlineSessionSearchResult PendingJoin;
	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FKzSessionResult> SearchResults;
	FKzOnlineError LastError;

	FDelegateHandle CreateHandle;
	FDelegateHandle FindHandle;
	FDelegateHandle JoinHandle;
	FDelegateHandle InviteHandle;

	IOnlineSessionPtr GetSessions() const;
	bool UseLAN(bool bRequested) const;
	int32 GetLocalUserNum() const;

	/** Starts a request, or answers OnDone with why it cannot. */
	bool BeginOperation(EOperation NewOperation, FKzSessionCallback& OnDone);

	/** Ends the request and calls its OnDone, if it is still the one running. */
	void FinishOperation(EOperation Finished, const FKzOnlineError& Error = FKzOnlineError());

	/** Destroys the game session if there is one, then calls Next. */
	void DestroySessionThen(void (UKzSessionSubsystem::*Next)());

	/** Destroys the game session if there is one, without waiting. */
	void DropSession();

	void CreatePendingSession();
	void JoinPendingSession();

	void HandleCreateComplete(FName SessionName, bool bWasSuccessful);
	void HandleFindComplete(bool bWasSuccessful);
	void HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult);
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Failure, const FString& Message);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Message);

	void SetLastError(EKzOnlineErrorType Type, const FString& Message);
};
