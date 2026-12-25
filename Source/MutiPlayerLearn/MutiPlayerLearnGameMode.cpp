// Copyright Epic Games, Inc. All Rights Reserved.

#include "MutiPlayerLearnGameMode.h"

#include "AITestsCommon.h"

AMutiPlayerLearnGameMode::AMutiPlayerLearnGameMode()
{
    // set default pawn class to our Blueprinted character
    static ConstructorHelpers::FClassFinder<APawn> PlayerPawnBPClass(TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter"));
    if (PlayerPawnBPClass.Class != NULL)
    {
        DefaultPawnClass = PlayerPawnBPClass.Class;
    }
}

void AMutiPlayerLearnGameMode::HostLanGame()
{
    //通过服务器方式进入关卡
    GetWorld()->ServerTravel("/Game/Maps/MainLevel?listen");
}

void AMutiPlayerLearnGameMode::JoinLanGame(FString address)
{
    APlayerController* LocalPlayerController = GetGameInstance()->GetFirstLocalPlayerController();
    if(LocalPlayerController)
    {
        LocalPlayerController->ClientTravel(address, TRAVEL_Absolute);
    }
}
