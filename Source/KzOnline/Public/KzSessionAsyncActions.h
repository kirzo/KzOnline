// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "KzSessionSubsystem.h"
#include "KzSessionAsyncActions.generated.h"

// An async node takes its data pins from its first delegate only, so success and failure share one signature: Error is None on success
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzSessionDone, const FKzOnlineError&, Error);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzSessionsFound, const TArray<FKzSessionResult>&, Sessions, const FKzOnlineError&, Error);

/** Host Session and Join Session. Both succeed as the travel starts, to the map or to the host; a failure on the way comes back as Get Last Error in the menu. */
UCLASS()
class KZONLINE_API UKzAsyncAction_Session : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/** Creates a session and opens its map as a listen server. */
	UFUNCTION(BlueprintCallable, Category = "KzOnline", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UKzAsyncAction_Session* HostSession(UObject* WorldContextObject, const FKzHostSettings& Settings);

	/** Joins a session Find Sessions found and travels to its host. */
	UFUNCTION(BlueprintCallable, Category = "KzOnline", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UKzAsyncAction_Session* JoinSession(UObject* WorldContextObject, const FKzSessionResult& Session);

	UPROPERTY(BlueprintAssignable)
	FKzSessionDone OnSuccess;

	UPROPERTY(BlueprintAssignable)
	FKzSessionDone OnFailure;

	virtual void Activate() override;

private:
	TWeakObjectPtr<UKzSessionSubsystem> Subsystem;

	/** The request the node makes, set by the function that made the node. */
	TFunction<void(UKzSessionSubsystem&, FKzSessionCallback)> Request;

	static UKzAsyncAction_Session* Make(UObject* WorldContextObject, TFunction<void(UKzSessionSubsystem&, FKzSessionCallback)>&& InRequest);
	void Finish(const FKzOnlineError& Error);
};

/** Looks for sessions to join. */
UCLASS()
class KZONLINE_API UKzAsyncAction_FindSessions : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "KzOnline", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UKzAsyncAction_FindSessions* FindSessions(UObject* WorldContextObject, bool bLAN = false);

	UPROPERTY(BlueprintAssignable)
	FKzSessionsFound OnSuccess;

	/** Sessions is empty. */
	UPROPERTY(BlueprintAssignable)
	FKzSessionsFound OnFailure;

	virtual void Activate() override;

private:
	TWeakObjectPtr<UKzSessionSubsystem> Subsystem;
	bool bSearchLAN = false;
};
