// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MutiPlayerLearnGameMode.generated.h"

/**
 *  Simple GameMode for a third person game
 */
UCLASS(abstract)
class AMutiPlayerLearnGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	
	/** Constructor */
	AMutiPlayerLearnGameMode();
	
protected:
	UFUNCTION(BlueprintCallable,Category="LanGame")
	void HostLanGame();
	
	UFUNCTION(BlueprintCallable,Category="LanGame")
	void JoinLanGame(FString address);
};



