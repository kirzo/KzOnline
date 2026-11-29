// Copyright 2026 kirzo

#include "KzSessionSubsystem.h"
#include "KzOnlineSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Online/OnlineSessionNames.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include "OnlineSubsystemUtils.h"
#include "UObject/Package.h"

namespace
{
	/** Sessions carry the build they are from, and a search asks for its own: with an AppID many games share, as Steam's 480 while developing, theirs would fill the results before ours. */
	const FName BuildKey(TEXT("KZONLINEBUILD"));

	FKzSessionResult MakeSessionResult(const FOnlineSessionSearchResult& Found)
	{
		FKzSessionResult Result;
		Result.HostName = Found.Session.OwningUserName;
		Result.MaxPlayers = Found.Session.SessionSettings.NumPublicConnections;
		Result.Players = Result.MaxPlayers - Found.Session.NumOpenPublicConnections;
		Result.PingMs = Found.PingInMs;
		Result.Native = Found;
		return Result;
	}
}

UKzSessionSubsystem* UKzSessionSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
	return World ? UGameInstance::GetSubsystem<UKzSessionSubsystem>(World->GetGameInstance()) : nullptr;
}

FText UKzSessionSubsystem::GetErrorText(const FKzOnlineError& Error)
{
	const FText* Text = UKzOnlineSettings::Get()->ErrorTexts.Find(Error.Type);
	return Text ? *Text : FText::GetEmpty();
}

void UKzSessionSubsystem::GetSessionTexts(const FKzSessionResult& Session, FText& HostName, FText& Players, FText& Ping)
{
	const UKzOnlineSettings* Settings = UKzOnlineSettings::Get();
	HostName = FText::FromString(Session.HostName);
	Players = FText::FormatNamed(Settings->PlayersFormat, TEXT("Players"), Session.Players, TEXT("MaxPlayers"), Session.MaxPlayers);

	// A result nobody pinged keeps the subsystem's placeholder
	Ping = Session.PingMs >= MAX_QUERY_PING ? FText::GetEmpty() : FText::FormatNamed(Settings->PingFormat, TEXT("Ping"), Session.PingMs);
}

void UKzSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
	GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);

	// Bound from the start: an invite that launched the game waits for a listener before it fires
	if (IOnlineSessionPtr Sessions = GetSessions())
	{
		InviteHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &ThisClass::HandleInviteAccepted));
	}
}

void UKzSessionSubsystem::Deinitialize()
{
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}

	if (IOnlineSessionPtr Sessions = GetSessions())
	{
		Sessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
	}

	Super::Deinitialize();
}

IOnlineSessionPtr UKzSessionSubsystem::GetSessions() const
{
	// Through the world, so each PIE instance gets its own
	const IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetGameInstance()->GetWorld());
	return OnlineSubsystem ? OnlineSubsystem->GetSessionInterface() : nullptr;
}

bool UKzSessionSubsystem::UseLAN(bool bRequested) const
{
	// Null has nothing but the local network: it only advertises and finds LAN sessions
	const IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetGameInstance()->GetWorld());
	return bRequested || !OnlineSubsystem || OnlineSubsystem->GetSubsystemName() == NULL_SUBSYSTEM;
}

int32 UKzSessionSubsystem::GetLocalUserNum() const
{
	const ULocalPlayer* Player = GetGameInstance()->GetFirstGamePlayer();
	return Player ? Player->GetControllerId() : 0;
}

bool UKzSessionSubsystem::BeginOperation(EOperation NewOperation, FKzSessionCallback& OnDone)
{
	FKzOnlineError Error;
	if (Operation != EOperation::None)
	{
		Error = FKzOnlineError(EKzOnlineErrorType::Busy, TEXT("Another session request is still running."));
	}
	else if (!GetSessions())
	{
		Error = FKzOnlineError(EKzOnlineErrorType::NoOnlineService, TEXT("No online subsystem with sessions is loaded."));
	}

	if (Error.IsError())
	{
		UE_LOG(LogKzOnline, Warning, TEXT("%s"), *Error.Message);
		if (OnDone)
		{
			OnDone(Error);
		}
		return false;
	}

	Operation = NewOperation;
	PendingDone = MoveTemp(OnDone);
	return true;
}

void UKzSessionSubsystem::FinishOperation(EOperation Finished, const FKzOnlineError& Error)
{
	// Some subsystems answer before the call that asked returns, so a request can try to finish twice
	if (Operation != Finished || Operation == EOperation::None)
	{
		return;
	}

	Operation = EOperation::None;
	FKzSessionCallback Done = MoveTemp(PendingDone);
	PendingDone = nullptr;

	if (Error.IsError())
	{
		UE_LOG(LogKzOnline, Warning, TEXT("%s: %s"), *UEnum::GetValueAsString(Error.Type), *Error.Message);
	}

	if (Done)
	{
		Done(Error);
	}
}

void UKzSessionSubsystem::DestroySessionThen(void (UKzSessionSubsystem::*Next)())
{
	// One session at a time: one left over, as after a lost connection, would make the next request fail
	IOnlineSessionPtr Sessions = GetSessions();
	if (!Sessions->GetNamedSession(NAME_GameSession))
	{
		(this->*Next)();
		return;
	}

	// Some subsystems answer before returning and some fail without answering: go on once, either way
	TSharedRef<bool> bWentOn = MakeShared<bool>(false);
	auto GoOn = [this, Next, bWentOn](FName, bool)
	{
		if (!*bWentOn)
		{
			*bWentOn = true;
			(this->*Next)();
		}
	};

	if (!Sessions->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateWeakLambda(this, GoOn)))
	{
		GoOn(NAME_GameSession, false);
	}
}

void UKzSessionSubsystem::DropSession()
{
	IOnlineSessionPtr Sessions = GetSessions();
	if (Sessions && Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->DestroySession(NAME_GameSession);
	}
}

void UKzSessionSubsystem::HostSession(const FKzHostSettings& Settings, FKzSessionCallback OnDone)
{
	if (!BeginOperation(EOperation::Host, OnDone))
	{
		return;
	}

	PendingHost = Settings;
	PendingHost.MaxPlayers = FMath::Max(Settings.MaxPlayers, 1);

	// No map hosts the one being played
	const UWorld* World = GetGameInstance()->GetWorld();
	if (PendingHost.Map.IsNull() && World)
	{
		PendingHost.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(UWorld::RemovePIEPrefix(World->GetPackage()->GetName())));
	}

	if (PendingHost.Map.IsNull())
	{
		FinishOperation(EOperation::Host, FKzOnlineError(EKzOnlineErrorType::HostFailed, TEXT("No map to host.")));
		return;
	}

	DestroySessionThen(&ThisClass::CreatePendingSession);
}

void UKzSessionSubsystem::CreatePendingSession()
{
	if (Operation != EOperation::Host)
	{
		return;
	}

	const bool bLAN = UseLAN(PendingHost.bLAN);

	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = PendingHost.MaxPlayers;
	Settings.bIsLANMatch = bLAN;
	Settings.bAllowJoinInProgress = PendingHost.bAllowJoinInProgress;

	// Advertised whatever the privacy: Steam and EOS make an invite-only session private from the presence flags,
	// and Null only answers LAN searches for advertised sessions
	Settings.bShouldAdvertise = true;
	Settings.bAllowInvites = true;
	Settings.bAllowJoinViaPresence = PendingHost.Privacy != EKzSessionPrivacy::InviteOnly;
	Settings.bAllowJoinViaPresenceFriendsOnly = PendingHost.Privacy == EKzSessionPrivacy::FriendsOnly;

	// Online, a session is the platform's lobby; Steam wants these two equal
	Settings.bUsesPresence = !bLAN;
	Settings.bUseLobbiesIfAvailable = !bLAN;

	Settings.Set(SETTING_MAPNAME, PendingHost.Map.GetLongPackageName(), EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(BuildKey, GetBuildUniqueId(), EOnlineDataAdvertisementType::ViaOnlineService);

	IOnlineSessionPtr Sessions = GetSessions();
	CreateHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleCreateComplete));
	if (!Sessions->CreateSession(GetLocalUserNum(), NAME_GameSession, Settings))
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
		FinishOperation(EOperation::Host, FKzOnlineError(EKzOnlineErrorType::HostFailed, TEXT("The online subsystem would not create the session.")));
	}
}

void UKzSessionSubsystem::HandleCreateComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionName != NAME_GameSession)
	{
		return;
	}

	GetSessions()->ClearOnCreateSessionCompleteDelegate_Handle(CreateHandle);
	if (Operation != EOperation::Host)
	{
		return;
	}

	if (!bWasSuccessful)
	{
		FinishOperation(EOperation::Host, FKzOnlineError(EKzOnlineErrorType::HostFailed, TEXT("The online subsystem failed to create the session.")));
		return;
	}

	// The host plays where it listens. MaxPlayers is what its game session lets in, whatever the online subsystem counts
	const FString Options = FString::Printf(TEXT("listen?MaxPlayers=%d"), PendingHost.MaxPlayers);
	UGameplayStatics::OpenLevel(GetGameInstance()->GetWorld(), FName(*PendingHost.Map.GetLongPackageName()), true, Options);
	FinishOperation(EOperation::Host);
}

void UKzSessionSubsystem::FindSessions(bool bLAN, FKzSessionCallback OnDone)
{
	if (!BeginOperation(EOperation::Find, OnDone))
	{
		return;
	}

	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = UseLAN(bLAN);
	Search->MaxSearchResults = 100;
	if (!Search->bIsLanQuery)
	{
		// Sessions are hosted as lobbies online, and the platform filters by build before it picks which to return
		Search->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
		Search->QuerySettings.Set(BuildKey, GetBuildUniqueId(), EOnlineComparisonOp::Equals);
	}

	IOnlineSessionPtr Sessions = GetSessions();
	FindHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::HandleFindComplete));
	if (!Sessions->FindSessions(GetLocalUserNum(), Search.ToSharedRef()))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
		FinishOperation(EOperation::Find, FKzOnlineError(EKzOnlineErrorType::SearchFailed, TEXT("The online subsystem would not start the search.")));
	}
}

void UKzSessionSubsystem::HandleFindComplete(bool bWasSuccessful)
{
	GetSessions()->ClearOnFindSessionsCompleteDelegate_Handle(FindHandle);
	if (Operation != EOperation::Find)
	{
		return;
	}

	SearchResults.Reset();
	for (const FOnlineSessionSearchResult& Found : Search->SearchResults)
	{
		if (Found.IsValid())
		{
			SearchResults.Add(MakeSessionResult(Found));
		}
	}

	FinishOperation(EOperation::Find, bWasSuccessful ? FKzOnlineError() : FKzOnlineError(EKzOnlineErrorType::SearchFailed, TEXT("The search failed.")));
}

void UKzSessionSubsystem::JoinSession(const FKzSessionResult& Session, FKzSessionCallback OnDone)
{
	if (!BeginOperation(EOperation::Join, OnDone))
	{
		return;
	}

	if (!Session.Native.IsValid())
	{
		FinishOperation(EOperation::Join, FKzOnlineError(EKzOnlineErrorType::SessionNotFound, TEXT("That is not a session a search found.")));
		return;
	}

	PendingJoin = Session.Native;
	DestroySessionThen(&ThisClass::JoinPendingSession);
}

void UKzSessionSubsystem::JoinPendingSession()
{
	if (Operation != EOperation::Join)
	{
		return;
	}

	IOnlineSessionPtr Sessions = GetSessions();
	JoinHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::HandleJoinComplete));
	if (!Sessions->JoinSession(GetLocalUserNum(), NAME_GameSession, PendingJoin))
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
		FinishOperation(EOperation::Join, FKzOnlineError(EKzOnlineErrorType::JoinFailed, TEXT("The online subsystem would not join the session.")));
	}
}

void UKzSessionSubsystem::HandleJoinComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	if (SessionName != NAME_GameSession)
	{
		return;
	}

	IOnlineSessionPtr Sessions = GetSessions();
	Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinHandle);
	if (Operation != EOperation::Join)
	{
		return;
	}

	FString URL;
	if (Result == EOnJoinSessionCompleteResult::Success && Sessions->GetResolvedConnectString(NAME_GameSession, URL))
	{
		GEngine->SetClientTravel(GetGameInstance()->GetWorld(), *URL, TRAVEL_Absolute);
		FinishOperation(EOperation::Join);
		return;
	}

	EKzOnlineErrorType Type = EKzOnlineErrorType::JoinFailed;
	if (Result == EOnJoinSessionCompleteResult::SessionIsFull)
	{
		Type = EKzOnlineErrorType::SessionFull;
	}
	else if (Result == EOnJoinSessionCompleteResult::SessionDoesNotExist)
	{
		Type = EKzOnlineErrorType::SessionNotFound;
	}

	const FString Message = Result == EOnJoinSessionCompleteResult::Success ? TEXT("No address for the host.") : LexToString(Result);
	FinishOperation(EOperation::Join, FKzOnlineError(Type, Message));
}

void UKzSessionSubsystem::HandleInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult)
{
	if (!bWasSuccessful || !InviteResult.IsValid())
	{
		const FKzOnlineError Error(EKzOnlineErrorType::JoinFailed, TEXT("The online subsystem could not find the invite's session."));
		UE_LOG(LogKzOnline, Warning, TEXT("%s"), *Error.Message);
		OnInviteJoinFailed.Broadcast(Error);
		return;
	}

	// The player chose to go: a request still running gives way
	if (Operation != EOperation::None)
	{
		FinishOperation(Operation, FKzOnlineError(EKzOnlineErrorType::Cancelled, TEXT("An invite was accepted.")));
	}

	// Cancelled means the player left, or accepted another invite, before it went through: nothing to tell
	JoinSession(MakeSessionResult(InviteResult), [this](const FKzOnlineError& Error)
	{
		if (Error.IsError() && Error.Type != EKzOnlineErrorType::Cancelled)
		{
			OnInviteJoinFailed.Broadcast(Error);
		}
	});
}

bool UKzSessionSubsystem::ShowInviteUI()
{
	const IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetGameInstance()->GetWorld());
	const IOnlineExternalUIPtr ExternalUI = OnlineSubsystem ? OnlineSubsystem->GetExternalUIInterface() : nullptr;
	const IOnlineSessionPtr Sessions = GetSessions();
	return ExternalUI && Sessions && Sessions->GetNamedSession(NAME_GameSession) && ExternalUI->ShowInviteUI(GetLocalUserNum(), NAME_GameSession);
}

void UKzSessionSubsystem::StartMatch(TSoftObjectPtr<UWorld> Map)
{
	UWorld* World = GetGameInstance()->GetWorld();
	if (!World || World->GetNetMode() == NM_Client || Map.IsNull())
	{
		UE_LOG(LogKzOnline, Warning, TEXT("Only the host starts the match, and it needs a map."));
		return;
	}

	IOnlineSessionPtr Sessions = GetSessions();
	if (Sessions && Sessions->GetNamedSession(NAME_GameSession))
	{
		Sessions->StartSession(NAME_GameSession);
	}

	// Everyone goes along, seamlessly if the game mode travels that way
	World->ServerTravel(Map.GetLongPackageName());
}

void UKzSessionSubsystem::LeaveSession()
{
	if (Operation != EOperation::None)
	{
		FinishOperation(Operation, FKzOnlineError(EKzOnlineErrorType::Cancelled, TEXT("Left before the request finished.")));
	}

	DropSession();

	// The engine closes the connection, which ends the game for a host's clients, and opens the Game Default Map
	GetGameInstance()->ReturnToMainMenu();
}

void UKzSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type Failure, const FString& Message)
{
	// Another game instance's, as with several players in one PIE process
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// A host hears about every client it loses and stays where it is: only its own driver failing is its error
	const bool bOwnDriverFailed = Failure == ENetworkFailure::NetDriverAlreadyExists || Failure == ENetworkFailure::NetDriverCreateFailure || Failure == ENetworkFailure::NetDriverListenFailure;
	const bool bGameDriver = NetDriver && (NetDriver->NetDriverName == NAME_GameNetDriver || NetDriver->NetDriverName == NAME_PendingNetDriver);
	if (!bOwnDriverFailed && !(bGameDriver && NetDriver->GetNetMode() == NM_Client))
	{
		return;
	}

	EKzOnlineErrorType Type = EKzOnlineErrorType::NetworkError;
	switch (Failure)
	{
	case ENetworkFailure::PendingConnectionFailure:
		Type = EKzOnlineErrorType::ConnectionFailed;
		break;
	case ENetworkFailure::ConnectionLost:
	case ENetworkFailure::ConnectionTimeout:
		Type = EKzOnlineErrorType::ConnectionLost;
		break;
	case ENetworkFailure::FailureReceived:
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		Type = EKzOnlineErrorType::Rejected;
		break;
	default:
		break;
	}

	SetLastError(Type, FString::Printf(TEXT("%s: %s"), ENetworkFailure::ToString(Failure), *Message));

	// The engine takes the player back to the menu; the session goes too, so the next one starts clean
	DropSession();
}

void UKzSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type Failure, const FString& Message)
{
	if (World && World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	SetLastError(EKzOnlineErrorType::TravelFailed, FString::Printf(TEXT("%s: %s"), ETravelFailure::ToString(Failure), *Message));
	DropSession();
}

void UKzSessionSubsystem::SetLastError(EKzOnlineErrorType Type, const FString& Message)
{
	LastError = FKzOnlineError(Type, Message);
	UE_LOG(LogKzOnline, Warning, TEXT("%s: %s"), *UEnum::GetValueAsString(Type), *Message);
}

#if !UE_BUILD_SHIPPING
namespace
{
	UKzSessionSubsystem* GetForConsole(const UWorld* World)
	{
		UKzSessionSubsystem* Sessions = World ? UGameInstance::GetSubsystem<UKzSessionSubsystem>(World->GetGameInstance()) : nullptr;
		if (!Sessions)
		{
			UE_LOG(LogKzOnline, Warning, TEXT("No game instance here to run sessions in."));
		}
		return Sessions;
	}

	// Errors are logged by the subsystem
	void LogDone(const TCHAR* Request, const FKzOnlineError& Error)
	{
		if (!Error.IsError())
		{
			UE_LOG(LogKzOnline, Display, TEXT("%s: done."), Request);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs HostCommand(
		TEXT("kzonline.Host"),
		TEXT("Hosts a session and opens its map as a listen server. Arguments: [map package path, the current map if none] [max players, 4 if none]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UKzSessionSubsystem* Sessions = GetForConsole(World))
			{
				FKzHostSettings Settings;
				if (Args.IsValidIndex(0))
				{
					Settings.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(Args[0]));
				}
				if (Args.IsValidIndex(1))
				{
					Settings.MaxPlayers = FCString::Atoi(*Args[1]);
				}
				Sessions->HostSession(Settings, [](const FKzOnlineError& Error) { LogDone(TEXT("Host"), Error); });
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs FindCommand(
		TEXT("kzonline.Find"),
		TEXT("Looks for sessions and lists them, numbered for kzonline.Join. Argument: [1 for LAN only]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UKzSessionSubsystem* Sessions = GetForConsole(World))
			{
				const bool bLAN = Args.IsValidIndex(0) && FCString::Atoi(*Args[0]) != 0;
				Sessions->FindSessions(bLAN, [Sessions](const FKzOnlineError& Error)
				{
					if (Error.IsError())
					{
						return;
					}

					const TArray<FKzSessionResult>& Results = Sessions->GetSearchResults();
					UE_LOG(LogKzOnline, Display, TEXT("Found %d sessions."), Results.Num());
					for (int32 Index = 0; Index < Results.Num(); ++Index)
					{
						const FKzSessionResult& Result = Results[Index];
						UE_LOG(LogKzOnline, Display, TEXT("[%d] %s, %d/%d players, %d ms"), Index, *Result.HostName, Result.Players, Result.MaxPlayers, Result.PingMs);
					}
				});
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs JoinCommand(
		TEXT("kzonline.Join"),
		TEXT("Joins a session the last kzonline.Find listed. Argument: [its number, 0 if none]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UKzSessionSubsystem* Sessions = GetForConsole(World))
			{
				const int32 Index = Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 0;
				const TArray<FKzSessionResult>& Results = Sessions->GetSearchResults();
				if (!Results.IsValidIndex(Index))
				{
					UE_LOG(LogKzOnline, Warning, TEXT("No session %d: the last kzonline.Find listed %d."), Index, Results.Num());
					return;
				}
				Sessions->JoinSession(Results[Index], [](const FKzOnlineError& Error) { LogDone(TEXT("Join"), Error); });
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs LeaveCommand(
		TEXT("kzonline.Leave"),
		TEXT("Leaves the session and goes back to the Game Default Map."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UKzSessionSubsystem* Sessions = GetForConsole(World))
			{
				Sessions->LeaveSession();
			}
		}));
}
#endif
