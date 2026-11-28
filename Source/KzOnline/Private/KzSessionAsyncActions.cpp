// Copyright 2026 kirzo

#include "KzSessionAsyncActions.h"

UKzAsyncAction_Session* UKzAsyncAction_Session::HostSession(UObject* WorldContextObject, const FKzHostSettings& Settings)
{
	return Make(WorldContextObject, [Settings](UKzSessionSubsystem& Sessions, FKzSessionCallback OnDone) { Sessions.HostSession(Settings, MoveTemp(OnDone)); });
}

UKzAsyncAction_Session* UKzAsyncAction_Session::JoinSession(UObject* WorldContextObject, const FKzSessionResult& Session)
{
	return Make(WorldContextObject, [Session](UKzSessionSubsystem& Sessions, FKzSessionCallback OnDone) { Sessions.JoinSession(Session, MoveTemp(OnDone)); });
}

UKzAsyncAction_Session* UKzAsyncAction_Session::Make(UObject* WorldContextObject, TFunction<void(UKzSessionSubsystem&, FKzSessionCallback)>&& InRequest)
{
	UKzAsyncAction_Session* Action = NewObject<UKzAsyncAction_Session>();
	Action->Subsystem = UKzSessionSubsystem::Get(WorldContextObject);
	Action->Request = MoveTemp(InRequest);
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UKzAsyncAction_Session::Activate()
{
	UKzSessionSubsystem* Sessions = Subsystem.Get();
	if (!Sessions)
	{
		Finish(FKzOnlineError(EKzOnlineErrorType::NoOnlineService, TEXT("No game instance to run the session in.")));
		return;
	}

	Request(*Sessions, [WeakThis = TWeakObjectPtr<UKzAsyncAction_Session>(this)](const FKzOnlineError& Error)
	{
		if (UKzAsyncAction_Session* This = WeakThis.Get())
		{
			This->Finish(Error);
		}
	});
}

void UKzAsyncAction_Session::Finish(const FKzOnlineError& Error)
{
	if (Error.IsError())
	{
		OnFailure.Broadcast(Error);
	}
	else
	{
		OnSuccess.Broadcast(Error);
	}

	SetReadyToDestroy();
}

UKzAsyncAction_FindSessions* UKzAsyncAction_FindSessions::FindSessions(UObject* WorldContextObject, bool bLAN)
{
	UKzAsyncAction_FindSessions* Action = NewObject<UKzAsyncAction_FindSessions>();
	Action->Subsystem = UKzSessionSubsystem::Get(WorldContextObject);
	Action->bSearchLAN = bLAN;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UKzAsyncAction_FindSessions::Activate()
{
	UKzSessionSubsystem* Sessions = Subsystem.Get();
	if (!Sessions)
	{
		OnFailure.Broadcast(TArray<FKzSessionResult>(), FKzOnlineError(EKzOnlineErrorType::NoOnlineService, TEXT("No game instance to run the search in.")));
		SetReadyToDestroy();
		return;
	}

	Sessions->FindSessions(bSearchLAN, [WeakThis = TWeakObjectPtr<UKzAsyncAction_FindSessions>(this)](const FKzOnlineError& Error)
	{
		UKzAsyncAction_FindSessions* This = WeakThis.Get();
		UKzSessionSubsystem* Searcher = This ? This->Subsystem.Get() : nullptr;
		if (!Searcher)
		{
			return;
		}

		if (Error.IsError())
		{
			This->OnFailure.Broadcast(TArray<FKzSessionResult>(), Error);
		}
		else
		{
			This->OnSuccess.Broadcast(Searcher->GetSearchResults(), Error);
		}

		This->SetReadyToDestroy();
	});
}
