#include "Duel/DuelPlayerController.h"
#include "Duel/DuelCharacter.h"
#include "Duel/DuelGameMode.h"
#include "Duel/DuelGameState.h"
#include "Duel/DuelHUD.h"
#include "Duel/DuelPlayerState.h"
#include "Duel/WallGrid.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameMapsSettings.h"
#include "MutiPlayerLearn.h"
#include "TimerManager.h"

namespace
{
	constexpr float MouseSensitivity = 0.25f;
	constexpr float DefaultScopeFOV = 35.f;
	constexpr float MinScopeFOV = 12.f;
	constexpr float MaxScopeFOV = 60.f;
	constexpr float ViewPitchLimit = 70.f;
	constexpr float HostLeftNoticeSeconds = 3.0f;
}

ADuelPlayerController::ADuelPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ADuelPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		if (GEngine && GEngine->GameViewport)
		{
			SAssignNew(OverlayWidget, SDuelOverlay).OwnerPC(this);
			if (OverlayWidget.IsValid())
			{
				GEngine->GameViewport->AddViewportWidgetContent(OverlayWidget.ToSharedRef(), 10);
			}
		}
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Local controller BeginPlay: %s"),
			HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), *GetNameSafe(this));
	}
}

void ADuelPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ReturnToMenuTimer.IsValid() && GetWorld())
	{
		GetWorldTimerManager().ClearTimer(ReturnToMenuTimer);
	}
	if (OverlayWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(OverlayWidget.ToSharedRef());
	}
	OverlayWidget.Reset();
	Super::EndPlay(EndPlayReason);
}

void ADuelPlayerController::UpdateInputMode(bool bWantUI)
{
	const int32 ModeKey = bWantUI ? 1 : 0;
	if (ModeKey == LastAppliedInputMode)
	{
		return;
	}
	LastAppliedInputMode = ModeKey;

	if (bWantUI)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		bShowMouseCursor = true;
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

void ADuelPlayerController::ResetViewForCurrentRole(ADuelGameState* GS, ADuelPlayerState* PS)
{
	float WallYaw = 0.f;
	if (GS)
	{
		if (const AWallGrid* Wall = GS->FindWall())
		{
			WallYaw = Wall->GetActorRotation().Yaw;
		}
	}
	ViewPitch = 0.f;
	ScopeFOV = MaxScopeFOV;
	if (GS && PS && GS->CurrentShooter == PS)
	{
		ViewYaw = WallYaw; // face the wall from the shooter side
	}
	else if (GS && PS && GS->CurrentHider == PS)
	{
		ViewYaw = WallYaw + 180.f; // behind the wall, looking at the inner face
	}
	else
	{
		ViewYaw = (PS && PS->bIsHost) ? WallYaw : (WallYaw + 180.f);
	}
}

void ADuelPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (!IsLocalController())
	{
		return;
	}

	ADuelGameState* GS = GetDuelGS();
	ADuelPlayerState* PS = GetDuelPS();
	if (!GS || !PS)
	{
		UpdateInputMode(true);
		return;
	}

	if (bHostLeftPending)
	{
		UpdateInputMode(true);
		return;
	}

	const EDuelMatchPhase Phase = GS->Phase;
	const bool bLocalShooter = (GS->CurrentShooter == PS);
	const bool bLocalHider = (GS->CurrentHider == PS);
	const bool bWantUI = (Phase == EDuelMatchPhase::Lobby || Phase == EDuelMatchPhase::GameOver);
	UpdateInputMode(bWantUI);

	if (GS->TurnSerial != LastSeenTurnSerial)
	{
		LastSeenTurnSerial = GS->TurnSerial;
		bLocalFireSent = false;
		AimSendAccum = 1.f;
		ResetViewForCurrentRole(GS, PS);
	}

	if (Phase == EDuelMatchPhase::Aiming && bLocalShooter && PS->bIsAiming)
	{
		// Mouse wheel zoom for the scope view (wheel up = zoom in = smaller FOV).
		const float WheelDelta = GetInputAnalogKeyState(EKeys::MouseWheelAxis);
		if (!FMath::IsNearlyZero(WheelDelta))
		{
			ScopeFOV = FMath::Clamp(ScopeFOV - WheelDelta * 3.f, MinScopeFOV, MaxScopeFOV);
		}
		if (ADuelCharacter* MyChar = Cast<ADuelCharacter>(GetPawn()))
		{
			MyChar->SetLocalScopeFOV(ScopeFOV);
		}

		float DX = 0.f;
		float DY = 0.f;
		GetInputMouseDelta(DX, DY);
		// Sensitivity scales with zoom so the crosshair moves consistently across FOVs.
		const float Sensitivity = MouseSensitivity * (ScopeFOV / 85.f);
		ViewYaw += DX * Sensitivity;
		ViewPitch = FMath::Clamp(ViewPitch + DY * Sensitivity, -ViewPitchLimit, ViewPitchLimit);

		const FRotator ViewRot(ViewPitch, ViewYaw, 0.f);
		SetControlRotation(ViewRot);
		const FVector Dir = ViewRot.Vector().GetSafeNormal();

		// 20Hz unreliable aim sync. Local view/laser reacts instantly from ControlRotation.
		AimSendAccum += DeltaTime;
		if (AimSendAccum >= DuelConst::AimSendInterval)
		{
			AimSendAccum = 0.f;
			if (HasAuthority())
			{
				// Host is the listen server: update the authoritative state directly.
				if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
				{
					GM->HandleUpdateAim(this, Dir);
				}
			}
			else
			{
				Server_UpdateAim(Dir);
			}
		}

		if (!bLocalFireSent && WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			bLocalFireSent = true;
			UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Fire pressed, dir=%s"),
				HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), *Dir.ToString());
			Server_Fire(Dir);
		}
	}
	else
	{
		SetControlRotation(FRotator(ViewPitch, ViewYaw, 0.f));

		// Hider: strafe left/right with A/D (or arrow keys) while hiding / aiming.
		// Lie-side can also move up/down with W/S (or Up/Down). Stance keys: 1 Stand, 2 Crouch, 3 LieSideLeft, 4 LieSideRight.
		// Standard CharacterMovement input: client predicts locally, server simulates/clamps in GameMode::Tick.
		if ((Phase == EDuelMatchPhase::Hiding || Phase == EDuelMatchPhase::Aiming) && bLocalHider)
		{
			if (WasInputKeyJustPressed(EKeys::One))
			{
				RequestSetStance(EDuelStance::Stand);
			}
			if (WasInputKeyJustPressed(EKeys::Two) && GS->ShotCount >= DuelConst::SmallUnlockShots)
			{
				RequestSetStance(EDuelStance::Crouch);
			}
			if (WasInputKeyJustPressed(EKeys::Three) && GS->ShotCount >= DuelConst::LieSideUnlockShots)
			{
				RequestSetStance(EDuelStance::LieSideLeft);
			}
			if (WasInputKeyJustPressed(EKeys::Four) && GS->ShotCount >= DuelConst::LieSideUnlockShots)
			{
				RequestSetStance(EDuelStance::LieSideRight);
			}

			float Axis = 0.f;
			if (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right))
			{
				Axis += 1.f;
			}
			if (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left))
			{
				Axis -= 1.f;
			}
			const bool bLieSide = (PS->Stance == EDuelStance::LieSideLeft || PS->Stance == EDuelStance::LieSideRight);
			float VerticalAxis = 0.f;
			if (bLieSide)
			{
				if (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up))
				{
					VerticalAxis += 1.f;
				}
				if (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down))
				{
					VerticalAxis -= 1.f;
				}
			}
			if (ADuelCharacter* MyChar = Cast<ADuelCharacter>(GetPawn()))
			{
				if (Axis != 0.f)
				{
					const FVector RightDir = FRotationMatrix(FRotator(0.f, ViewYaw, 0.f)).GetUnitAxis(EAxis::Y);
					MyChar->AddMovementInput(RightDir, Axis);
				}
				if (VerticalAxis != 0.f)
				{
					MyChar->AddMovementInput(FVector::UpVector, VerticalAxis);
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Server RPC implementations
// ---------------------------------------------------------------------------------------------

bool ADuelPlayerController::Server_SetReady_Validate(bool bReady)
{
	return true;
}

void ADuelPlayerController::Server_SetReady_Implementation(bool bReady)
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleSetReady(this, bReady);
	}
	else
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] Server_SetReady without DuelGameMode"));
	}
}

bool ADuelPlayerController::Server_StartGame_Validate()
{
	return true;
}

void ADuelPlayerController::Server_StartGame_Implementation()
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleStartGame(this);
	}
	else
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] Server_StartGame without DuelGameMode"));
	}
}

bool ADuelPlayerController::Server_RestartToLobby_Validate()
{
	return true;
}

void ADuelPlayerController::Server_RestartToLobby_Implementation()
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleRestartToLobby(this);
	}
	else
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] Server_RestartToLobby without DuelGameMode"));
	}
}

bool ADuelPlayerController::Server_UpdateAim_Validate(FVector_NetQuantizeNormal Dir)
{
	if (Dir.ContainsNaN())
	{
		return false;
	}
	const double LenSq = Dir.SizeSquared();
	return LenSq > 0.01 && LenSq < 100.0;
}

void ADuelPlayerController::Server_UpdateAim_Implementation(FVector_NetQuantizeNormal Dir)
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleUpdateAim(this, Dir);
	}
}

bool ADuelPlayerController::Server_SetStance_Validate(EDuelStance NewStance)
{
	return (uint8)NewStance <= (uint8)EDuelStance::LieSideRight;
}

void ADuelPlayerController::Server_SetStance_Implementation(EDuelStance NewStance)
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleSetStance(this, NewStance);
	}
}

bool ADuelPlayerController::Server_Fire_Validate(FVector_NetQuantizeNormal Dir)
{
	if (Dir.ContainsNaN())
	{
		return false;
	}
	const double LenSq = Dir.SizeSquared();
	return LenSq > 0.25 && LenSq < 4.0;
}

void ADuelPlayerController::Server_Fire_Implementation(FVector_NetQuantizeNormal Dir)
{
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->HandleFire(this, Dir);
	}
	else
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] Server_Fire without DuelGameMode"));
	}
}

void ADuelPlayerController::Client_NotifyHostLeft_Implementation()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[CLIENT] Host left notification received"));
	BeginHostLeftNotice(TEXT("Host left the game.\nReturning to main menu..."));
}

void ADuelPlayerController::Client_SyncHiderStance_Implementation(EDuelStance NewStance)
{
	const ADuelGameState* GS = GetDuelGS();
	const bool bLocalIsHider = GS && GetDuelPS() == GS->CurrentHider;
	if (!GetWorld())
	{
		return;
	}
	for (TActorIterator<ADuelCharacter> It(GetWorld()); It; ++It)
	{
		ADuelCharacter* C = *It;
		if (!C)
		{
			continue;
		}
		const bool bIsLocalPawn = (C == GetPawn());
		const bool bIsHiderChar = bLocalIsHider ? bIsLocalPawn : !bIsLocalPawn;
		C->SetStanceReplicated(bIsHiderChar ? NewStance : EDuelStance::Stand);
	}
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[CLIENT] Client_SyncHiderStance -> %d (localIsHider=%s)"),
		(int32)NewStance, bLocalIsHider ? TEXT("1") : TEXT("0"));
}

void ADuelPlayerController::Client_UpdateAim_Implementation(FVector_NetQuantizeNormal InDir)
{
	ClientShooterAimDir = InDir;
	bClientAimReceived = true;
}

void ADuelPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason)
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[CLIENT] Server requested return to menu: %s"), *ReturnReason.ToString());
	BeginHostLeftNotice(FString::Printf(TEXT("%s\nReturning to main menu..."), *ReturnReason.ToString()));
}

void ADuelPlayerController::BeginHostLeftNotice(const FString& Reason)
{
	if (bHostLeftPending)
	{
		return;
	}
	bHostLeftPending = true;
	HostLeftReason = Reason;
	LastAppliedInputMode = -1;
	UpdateInputMode(true);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ReturnToMenuTimer, this, &ADuelPlayerController::ReturnToMainMenu, HostLeftNoticeSeconds, false);
	}
	else
	{
		ReturnToMainMenu();
	}
}

void ADuelPlayerController::ReturnToMainMenu()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[CLIENT] Travelling back to main menu: %s"), *UGameMapsSettings::GetGameDefaultMap());
	ClientTravel(UGameMapsSettings::GetGameDefaultMap(), TRAVEL_Absolute);
}

// ---------------------------------------------------------------------------------------------
// Local UI requests
// ---------------------------------------------------------------------------------------------

void ADuelPlayerController::RequestToggleReady()
{
	if (ADuelPlayerState* PS = GetDuelPS())
	{
		if (!PS->bIsHost)
		{
			Server_SetReady(!PS->bIsReady);
		}
	}
}

void ADuelPlayerController::RequestStartGame()
{
	Server_StartGame();
}

void ADuelPlayerController::RequestRestartToLobby()
{
	Server_RestartToLobby();
}

void ADuelPlayerController::RequestSetStance(EDuelStance NewStance)
{
	if (HasAuthority())
	{
		if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
		{
			GM->HandleSetStance(this, NewStance);
		}
	}
	else
	{
		Server_SetStance(NewStance);
	}
}

void ADuelPlayerController::DuelBreakAt(float LocalY, float LocalZ)
{
	if (!HasAuthority())
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[CLIENT] DuelBreakAt must be executed on the host/server window"));
		return;
	}
	if (ADuelGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuelGameMode>() : nullptr)
	{
		GM->DebugBreakAtLocal(LocalY, LocalZ);
	}
}

// ---------------------------------------------------------------------------------------------
// State read helpers for the overlay (only GameState / PlayerState / local PC state)
// ---------------------------------------------------------------------------------------------

ADuelGameState* ADuelPlayerController::GetDuelGS() const
{
	return GetWorld() ? GetWorld()->GetGameState<ADuelGameState>() : nullptr;
}

ADuelPlayerState* ADuelPlayerController::GetDuelPS() const
{
	return GetPlayerState<ADuelPlayerState>();
}

bool ADuelPlayerController::IsLobbyPhase() const
{
	const ADuelGameState* GS = GetDuelGS();
	return GS && GS->Phase == EDuelMatchPhase::Lobby;
}

bool ADuelPlayerController::IsAimingPhase() const
{
	const ADuelGameState* GS = GetDuelGS();
	return GS && GS->Phase == EDuelMatchPhase::Aiming;
}

bool ADuelPlayerController::IsResolvingPhase() const
{
	const ADuelGameState* GS = GetDuelGS();
	return GS && GS->Phase == EDuelMatchPhase::Resolving;
}

bool ADuelPlayerController::IsGameOverPhase() const
{
	const ADuelGameState* GS = GetDuelGS();
	return GS && GS->Phase == EDuelMatchPhase::GameOver;
}

bool ADuelPlayerController::IsInMatchHUD() const
{
	const ADuelGameState* GS = GetDuelGS();
	return GS && (GS->Phase == EDuelMatchPhase::Aiming || GS->Phase == EDuelMatchPhase::Resolving);
}

bool ADuelPlayerController::IsLocalHost() const
{
	const ADuelPlayerState* PS = GetDuelPS();
	return PS && PS->bIsHost;
}

bool ADuelPlayerController::IsLocalHider() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->CurrentHider == PS;
}

bool ADuelPlayerController::IsLocalShooter() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->CurrentShooter == PS;
}

bool ADuelPlayerController::CanToggleReady() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->Phase == EDuelMatchPhase::Lobby && !PS->bIsHost;
}

bool ADuelPlayerController::CanStartGame() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	if (!GS || !PS || GS->Phase != EDuelMatchPhase::Lobby || !PS->bIsHost || GS->PlayerArray.Num() != DuelConst::MaxPlayers)
	{
		return false;
	}
	const ADuelPlayerState* Guest = nullptr;
	for (APlayerState* P : GS->PlayerArray)
	{
		if (const ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			if (!DPS->bIsHost)
			{
				Guest = DPS;
				break;
			}
		}
	}
	return Guest && Guest->bIsReady;
}

bool ADuelPlayerController::CanRestartToLobby() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->Phase == EDuelMatchPhase::GameOver && PS->bIsHost;
}

bool ADuelPlayerController::IsCrosshairVisible() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->Phase == EDuelMatchPhase::Aiming && GS->CurrentShooter == PS && PS->bIsAiming;
}

bool ADuelPlayerController::IsMoveHintVisible() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	if (!GS || !PS)
	{
		return false;
	}
	if (GS->Phase == EDuelMatchPhase::Aiming)
	{
		return true;
	}
	return GS->Phase == EDuelMatchPhase::Hiding && GS->CurrentHider == PS;
}

bool ADuelPlayerController::IsHostLeftNotice() const
{
	return bHostLeftPending;
}

bool ADuelPlayerController::IsShooterBlindPrep() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->Phase == EDuelMatchPhase::Hiding && GS->CurrentShooter == PS;
}

bool ADuelPlayerController::IsHiderPrepCountdown() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	return GS && PS && GS->Phase == EDuelMatchPhase::Hiding && GS->CurrentHider == PS;
}

FString ADuelPlayerController::GetPrepCountdownString() const
{
	const ADuelGameState* GS = GetDuelGS();
	const int32 Seconds = GS ? FMath::Max(0, GS->PrepCountdown) : 0;
	return FString::Printf(TEXT("%d"), Seconds);
}

FString ADuelPlayerController::GetHiderPrepString() const
{
	const ADuelGameState* GS = GetDuelGS();
	const int32 Seconds = GS ? FMath::Max(0, GS->PrepCountdown) : 0;
	return FString::Printf(TEXT("HIDE!  %d"), Seconds);
}

float ADuelPlayerController::GetPrepBlackAlpha() const
{
	const ADuelGameState* GS = GetDuelGS();
	if (!GS)
	{
		return 1.f;
	}
	// Fade from transparent to full black during the first second of the hide prep countdown.
	const float Elapsed = DuelConst::HidePrepDuration - GS->PrepRemaining;
	return FMath::Clamp(Elapsed, 0.f, 1.f);
}

FString ADuelPlayerController::GetPlayerLabel(const APlayerState* PS) const
{
	if (!PS)
	{
		return TEXT("?");
	}
	const ADuelPlayerState* DPS = Cast<ADuelPlayerState>(PS);
	const TCHAR* RoleText = (DPS && DPS->bIsHost) ? TEXT("HOST") : TEXT("GUEST");
	FString Label = FString::Printf(TEXT("%s (%s)"), *PS->GetPlayerName(), RoleText);
	if (PS == GetDuelPS())
	{
		Label += TEXT(" <YOU>");
	}
	return Label;
}

FString ADuelPlayerController::GetRoomCodeString() const
{
	const ADuelGameState* GS = GetDuelGS();
	const FString Code = GS && !GS->RoomCode.IsEmpty() ? GS->RoomCode : FString(TEXT("..."));
	return FString::Printf(TEXT("ROOM CODE: %s"), *Code);
}

FString ADuelPlayerController::GetLobbyPlayersString() const
{
	const ADuelGameState* GS = GetDuelGS();
	if (!GS)
	{
		return FString();
	}
	TArray<FString> Lines;
	const ADuelPlayerState* Host = nullptr;
	const ADuelPlayerState* Guest = nullptr;
	for (APlayerState* P : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			if (DPS->bIsHost)
			{
				Host = DPS;
			}
			else
			{
				Guest = DPS;
			}
		}
	}
	if (Host)
	{
		Lines.Add(FString::Printf(TEXT("%s   [HOST]"), *GetPlayerLabel(Host)));
	}
	if (Guest)
	{
		Lines.Add(FString::Printf(TEXT("%s   [%s]"), *GetPlayerLabel(Guest), Guest->bIsReady ? TEXT("READY") : TEXT("NOT READY")));
	}
	if (!Guest)
	{
		Lines.Add(TEXT("Waiting for guest to join..."));
	}
	return FString::Join(Lines, TEXT("\n"));
}

FString ADuelPlayerController::GetReadyButtonString() const
{
	const ADuelPlayerState* PS = GetDuelPS();
	return (PS && PS->bIsReady) ? TEXT("CANCEL READY") : TEXT("READY");
}

FString ADuelPlayerController::GetLobbyHintString() const
{
	const ADuelGameState* GS = GetDuelGS();
	const ADuelPlayerState* PS = GetDuelPS();
	if (!GS || !PS)
	{
		return FString();
	}
	if (!PS->bIsHost)
	{
		return TEXT("Press READY when you are set. The host will start the match.");
	}
	const ADuelPlayerState* Guest = nullptr;
	for (APlayerState* P : GS->PlayerArray)
	{
		if (const ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			if (!DPS->bIsHost)
			{
				Guest = DPS;
				break;
			}
		}
	}
	if (!Guest)
	{
		return TEXT("Waiting for a guest to join...");
	}
	return Guest->bIsReady ? TEXT("Guest is ready. Press START GAME.") : TEXT("Waiting for the guest to READY...");
}

FString ADuelPlayerController::GetStatusString() const
{
	const ADuelGameState* GS = GetDuelGS();
	if (!GS)
	{
		return FString();
	}
	const TCHAR* RoleText = IsLocalShooter() ? TEXT("SHOOTER") : (IsLocalHider() ? TEXT("HIDER") : TEXT("-"));
	int32 HostHP = -1;
	int32 GuestHP = -1;
	for (APlayerState* P : GS->PlayerArray)
	{
		if (const ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			if (DPS->bIsHost)
			{
				HostHP = DPS->HP;
			}
			else
			{
				GuestHP = DPS->HP;
			}
		}
	}
	const TCHAR* GuestName = TEXT("GUEST");
	return FString::Printf(TEXT("Phase: %s   |   You: %s   |   HOST HP: %d   |   %s HP: %d"),
		*DuelConst::PhaseToString(GS->Phase), RoleText, HostHP, GuestName, GuestHP);
}

FString ADuelPlayerController::GetAimHintString() const
{
	if (IsLocalShooter())
	{
		return TEXT("AIM WITH MOUSE   |   LEFT CLICK TO FIRE");
	}
	const ADuelPlayerState* PS = GetDuelPS();
	const ADuelGameState* GS = GetDuelGS();
	const ADuelCharacter* MyDuelChar = Cast<ADuelCharacter>(GetPawn());
	const EDuelStance Stance = MyDuelChar ? MyDuelChar->GetReplicatedStance() : (PS ? PS->Stance : EDuelStance::Stand);
	const FString StanceName = DuelConst::GetStanceDisplayName(Stance);
	const int32 Shots = GS ? GS->ShotCount : 0;
	const bool bLieSide = (Stance == EDuelStance::LieSideLeft || Stance == EDuelStance::LieSideRight);
	return FString::Printf(TEXT("HIDER [%s]  A/D Move%s  |  1 %s  |  2 %s: %d bullet holes to unlock  |  3/4 %s: %d bullet holes to unlock  |  Bullet holes: %d"),
		*StanceName, bLieSide ? TEXT("  W/S Up-Down") : TEXT(""),
		DuelConst::StanceNameStand, DuelConst::StanceNameSmall, DuelConst::SmallUnlockShots,
		DuelConst::StanceNameLieSide, DuelConst::LieSideUnlockShots, Shots);
}

FString ADuelPlayerController::GetResolveString() const
{
	const ADuelGameState* GS = GetDuelGS();
	if (!GS)
	{
		return FString();
	}
	const bool bLocalShot = IsLocalShooter();
	const uint8 Outcome = GS->LastShotOutcome;
	if (bLocalShot)
	{
		switch (Outcome)
		{
		case 2: return TEXT("HEADSHOT! Target eliminated.");
		case 1: return TEXT("BODY HIT! Target loses 1 HP.");
		default: return TEXT("MISS. No damage.");
		}
	}
	switch (Outcome)
	{
	case 2: return TEXT("You were HEADSHOT!");
	case 1: return TEXT("You were hit in the body (-1 HP).");
	default: return TEXT("Opponent missed you.");
	}
}

FString ADuelPlayerController::GetWinnerString() const
{
	const ADuelGameState* GS = GetDuelGS();
	if (!GS || !GS->Winner)
	{
		return TEXT("WINNER: ?");
	}
	return FString::Printf(TEXT("WINNER: %s"), *GetPlayerLabel(GS->Winner));
}

FString ADuelPlayerController::GetGameOverHintString() const
{
	return IsLocalHost() ? TEXT("Play again resets the wall, HP and roles without leaving the map.") : TEXT("Waiting for the host to restart...");
}

FString ADuelPlayerController::GetHostLeftString() const
{
	return HostLeftReason;
}