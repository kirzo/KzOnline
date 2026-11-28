// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "KzOnlineTypes.h"
#include "KzOnlineSettings.generated.h"

/** KzOnline's project settings, under Project Settings -> Plugins -> KzOnline. */
UCLASS(Config = KzOnline, DefaultConfig, meta = (DisplayName = "KzOnline"))
class KZONLINE_API UKzOnlineSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UKzOnlineSettings();

	//~ UDeveloperSettings
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzOnlineSettings* Get() { return GetDefault<UKzOnlineSettings>(); }

	/** What the player reads for each error, through Get Online Error Text. A type left out, like Cancelled, has nothing to say. */
	UPROPERTY(Config, EditAnywhere, Category = "Errors")
	TMap<EKzOnlineErrorType, FText> ErrorTexts;
};
