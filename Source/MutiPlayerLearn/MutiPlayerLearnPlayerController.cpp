// Copyright Epic Games, Inc. All Rights Reserved.


#include "MutiPlayerLearnPlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"
#include "MutiPlayerLearn.h"
#include "GameMapsSettings.h"
#include "Widgets/Input/SVirtualJoystick.h"

void AMutiPlayerLearnPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn touch controls on local player controllers
	if (IsLocalPlayerController() && ShouldUseTouchControls())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogMutiPlayerLearn, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void AMutiPlayerLearnPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}
}

bool AMutiPlayerLearnPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}

void AMutiPlayerLearnPlayerController::HostLanGame()
{
	// ServerTravel only runs on the server; make sure we're the authority before hosting.
	if (GetWorld() && GetWorld()->GetAuthGameMode())
	{
		// 必须 travel 到已 cook 进打包的地图(默认地图一定是),否则打包后 ServerTravel 会因找不到地图包而失败
		GetWorld()->ServerTravel(UGameMapsSettings::GetGameDefaultMap() + TEXT("?Listen"));
	}
}

void AMutiPlayerLearnPlayerController::JoinLanGame(const FString& address)
{
	// ClientTravel travels THIS local client to the target server.
	// The PlayerController exists on the client, so this actually runs.
	ClientTravel(address, TRAVEL_Absolute);
}
