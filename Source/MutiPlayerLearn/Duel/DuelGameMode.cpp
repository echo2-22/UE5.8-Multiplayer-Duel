#include "Duel/DuelGameMode.h"
#include "Duel/DuelCharacter.h"
#include "Duel/DuelGameState.h"
#include "Duel/DuelPlayerController.h"
#include "Duel/DuelPlayerState.h"
#include "Duel/WallGrid.h"
#include "OnlineSubSystem/MutiplayerSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "MutiPlayerLearn.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ADuelGameMode::ADuelGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ADuelCharacter::StaticClass();
	PlayerControllerClass = ADuelPlayerController::StaticClass();
	PlayerStateClass = ADuelPlayerState::StaticClass();
	GameStateClass = ADuelGameState::StaticClass();
}

void ADuelGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	// Force our classes even if a Blueprint child (e.g. BP_ThirdPersonGameMode) overrides them.
	DefaultPawnClass = ADuelCharacter::StaticClass();
	PlayerControllerClass = ADuelPlayerController::StaticClass();
	PlayerStateClass = ADuelPlayerState::StaticClass();
	GameStateClass = ADuelGameState::StaticClass();
	Super::InitGame(MapName, Options, ErrorMessage);
}

ADuelGameState* ADuelGameMode::GetGS() const
{
	if (CachedGS)
	{
		return CachedGS;
	}
	return GetGameState<ADuelGameState>();
}

FString ADuelGameMode::BuildRoomCode() const
{
	FString Code;
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UMutiplayerSubsystem* Sub = GI->GetSubsystem<UMutiplayerSubsystem>())
		{
			Code = Sub->GetCurrentRoomCode();
		}
	}
	if (Code.IsEmpty())
	{
		Code = TEXT("LOCAL");
	}
	return Code;
}

void ADuelGameMode::EnsureWall()
{
	if (Wall)
	{
		return;
	}
	for (TActorIterator<AWallGrid> It(GetWorld()); It; ++It)
	{
		Wall = *It;
		break;
	}
	if (!Wall)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Wall = GetWorld()->SpawnActor<AWallGrid>(AWallGrid::StaticClass(), DuelConst::DefaultWallLocation(), FRotator::ZeroRotator, Params);
		if (Wall)
		{
			Wall->SetReplicates(true);
			Wall->SetReplicateMovement(false);
			UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Spawned AWallGrid at %s"), *Wall->GetActorLocation().ToString());
		}
	}
	if (Wall)
	{
		Wall->SetReplicates(true);
		Wall->bAlwaysRelevant = true;
		Wall->SetReplicateMovement(false);
	}
}

void ADuelGameMode::BeginPlay()
{
	Super::BeginPlay();

	CachedGS = GetGameState<ADuelGameState>();
	EnsureWall();

	if (CachedGS)
	{
		const int32 TotalCells = Wall ? Wall->GetTotalCells() : (DuelConst::WallCols * DuelConst::WallRows);
		CachedGS->InitAsServer(Wall ? Wall->GetCols() : DuelConst::WallCols, Wall ? Wall->GetRows() : DuelConst::WallRows, BuildRoomCode());
		CachedGS->Phase = EDuelMatchPhase::Lobby;
		if (Wall)
		{
			Wall->RefreshFromCells(CachedGS->BrokenCells);
		}
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] DuelGameMode BeginPlay, cells=%d, room=%s"), TotalCells, *CachedGS->RoomCode);
	}

	PlacePlayersInStaging();
}

void ADuelGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADuelPlayerState>() : nullptr;
	if (!GS || !PS)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] PostLogin without GS/PS"));
		return;
	}

	const bool bIsLocal = NewPlayer->IsLocalController();
	if (CountPlayers() > DuelConst::MaxPlayers || GS->Phase != EDuelMatchPhase::Lobby)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] PostLogin rejected: players=%d phase=%s"),
			CountPlayers(), *DuelConst::PhaseToString(GS->Phase));
		NewPlayer->ClientReturnToMainMenuWithTextReason(FText::FromString(TEXT("Room is full or the match has already started.")));
		return;
	}

	// Host = the listen server's own local player. Never assume index 0.
	PS->bIsHost = bIsLocal;
	PS->HP = 3;
	PS->bIsReady = false;
	PS->bIsAiming = false;
	PS->AimDir = FVector::ForwardVector;
	PS->ForceNetUpdate();
	GS->ForceNetUpdate();

	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] PostLogin: %s name=%s host=%s players=%d"),
		*GetNameSafe(NewPlayer), *PS->GetPlayerName(), bIsLocal ? TEXT("YES") : TEXT("NO"), CountPlayers());

	if (Wall)
	{
		if (bIsLocal)
		{
			TeleportCharacter(PS, Wall->GetShooterSpot(), Wall->GetShooterViewRotation());
		}
		else
		{
			TeleportCharacter(PS, Wall->GetHiderWaitSpot(), Wall->GetShooterViewRotation() + FRotator(0.f, 180.f, 0.f));
		}
	}
}

void ADuelGameMode::Logout(AController* Exiting)
{
	ADuelPlayerState* ExitingPS = Exiting ? Exiting->GetPlayerState<ADuelPlayerState>() : nullptr;
	const bool bWasHost = ExitingPS && ExitingPS->bIsHost;
	const bool bWasLocal = Exiting && Exiting->IsLocalController();
	const FString ExitingName = ExitingPS ? ExitingPS->GetPlayerName() : FString(TEXT("?"));

	Super::Logout(Exiting);

	ADuelGameState* GS = GetGS();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Logout: %s host=%s"), *ExitingName, (bWasHost || bWasLocal) ? TEXT("YES") : TEXT("NO"));

	if (bWasHost || bWasLocal)
	{
		// Host left: try to tell the remaining clients before the server tears down.
		if (UWorld* World = GetWorld())
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				if (ADuelPlayerController* PC = Cast<ADuelPlayerController>(It->Get()))
				{
					if (PC != Exiting && PC->IsLocalController() == false)
					{
						PC->Client_NotifyHostLeft();
					}
				}
			}
		}
		return;
	}

	// Guest left: back to lobby waiting state, keep the connection alive.
	if (GS && (GS->Phase != EDuelMatchPhase::Lobby))
	{
		ResetMatchState();
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Guest left mid-match, reset to Lobby waiting state"));
	}
}

ADuelPlayerState* ADuelGameMode::GetPSFromController(ADuelPlayerController* Caller) const
{
	return Caller ? Caller->GetPlayerState<ADuelPlayerState>() : nullptr;
}

int32 ADuelGameMode::CountPlayers() const
{
	const ADuelGameState* GS = GetGS();
	return GS ? GS->PlayerArray.Num() : 0;
}

ADuelPlayerState* ADuelGameMode::GetHostPS() const
{
	const ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return nullptr;
	}
	for (APlayerState* PS : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(PS))
		{
			if (DPS->bIsHost)
			{
				return DPS;
			}
		}
	}
	return nullptr;
}

ADuelPlayerState* ADuelGameMode::GetGuestPS() const
{
	const ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return nullptr;
	}
	for (APlayerState* PS : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(PS))
		{
			if (!DPS->bIsHost)
			{
				return DPS;
			}
		}
	}
	return nullptr;
}

ADuelCharacter* ADuelGameMode::GetChar(APlayerState* PS) const
{
	return PS ? Cast<ADuelCharacter>(PS->GetPawn()) : nullptr;
}

void ADuelGameMode::SetPhase(EDuelMatchPhase NewPhase)
{
	if (ADuelGameState* GS = GetGS())
	{
		if (GS->Phase != NewPhase)
		{
			GS->Phase = NewPhase;
			GS->ForceNetUpdate();
			UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Phase -> %s"), *DuelConst::PhaseToString(NewPhase));
		}
	}
}

void ADuelGameMode::ClearAimStateForAll()
{
	ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return;
	}
	for (APlayerState* P : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			DPS->bIsAiming = false;
			DPS->AimDir = FVector::ForwardVector;
			DPS->ForceNetUpdate();
		}
	}
}

void ADuelGameMode::BroadcastHiderStance(EDuelStance NewStance)
{
	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ADuelPlayerController* PC = Cast<ADuelPlayerController>(It->Get()))
			{
				if (!PC->IsLocalController())
				{
					PC->Client_SyncHiderStance(NewStance);
				}
			}
		}
	}
}

void ADuelGameMode::TeleportCharacter(APlayerState* PS, const FVector& Location, const FRotator& Rotation)
{
	if (ADuelCharacter* Char = GetChar(PS))
	{
		Char->GetCharacterMovement()->StopMovementImmediately();
		Char->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		Char->SetActorRotation(Rotation);
		Char->ForceNetUpdate();
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Teleported %s to %s"), *GetNameSafe(Char), *Location.ToString());
	}
}

void ADuelGameMode::PlacePlayersInStaging()
{
	if (!Wall)
	{
		return;
	}
	if (ADuelPlayerState* Host = GetHostPS())
	{
		TeleportCharacter(Host, Wall->GetShooterSpot(), Wall->GetShooterViewRotation());
	}
	if (ADuelPlayerState* Guest = GetGuestPS())
	{
		TeleportCharacter(Guest, Wall->GetHiderWaitSpot(), Wall->GetShooterViewRotation() + FRotator(0.f, 180.f, 0.f));
	}
}

void ADuelGameMode::PlaceCharactersForAiming()
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* Shooter = GS ? Cast<ADuelPlayerState>(GS->CurrentShooter) : nullptr;
	ADuelPlayerState* Hider = GS ? Cast<ADuelPlayerState>(GS->CurrentHider) : nullptr;
	if (!Wall || !Shooter || !Hider)
	{
		return;
	}
	// Every turn starts in the default standing stance.
		Shooter->Stance = EDuelStance::Stand;
	Hider->Stance = EDuelStance::Stand;
	GS->HiderStance = EDuelStance::Stand;
	if (ADuelCharacter* ShooterChar = GetChar(Shooter))
	{
		ShooterChar->SetStanceReplicated(EDuelStance::Stand);
	}
	if (ADuelCharacter* HiderChar = GetChar(Hider))
	{
		HiderChar->SetStanceReplicated(EDuelStance::Stand);
	}
	BroadcastHiderStance(EDuelStance::Stand);
	GS->ForceNetUpdate();
	Shooter->ForceNetUpdate();
	Hider->ForceNetUpdate();
	LastValidHiderZ = DuelConst::CharacterHalfHeight;

	TeleportCharacter(Shooter, Wall->GetShooterSpot(), Wall->GetShooterViewRotation());

	// Hider is spawned at a random position behind the wall and may strafe from there.
	const float MaxY = Wall->GetMaxHiderLocalY();
	const float RandomY = FMath::FRandRange(-MaxY, MaxY);
	LastValidHiderY = RandomY;
	TeleportCharacter(Hider, Wall->GetHiderSpotAtLocalY(RandomY), Wall->GetShooterViewRotation() + FRotator(0.f, 180.f, 0.f));
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Hider %s random spawn localY=%.1f (limit +/-%.1f)"),
		*Hider->GetPlayerName(), RandomY, MaxY);
}

void ADuelGameMode::ApplyBrokenCells(const TArray<int32>& Cells, int32& OutNewlyBroken)
{
	OutNewlyBroken = 0;
	ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return;
	}
	for (int32 Cell : Cells)
	{
		if (GS->BrokenCells.IsValidIndex(Cell) && GS->BrokenCells[Cell] == 0)
		{
			GS->BrokenCells[Cell] = 1;
			++OutNewlyBroken;
		}
	}
	if (Wall)
	{
		Wall->RefreshFromCells(GS->BrokenCells);
	}
	if (OutNewlyBroken > 0)
	{
		GS->ForceNetUpdate();
	}
}

// ---------------------------------------------------------------------------------------------
// Lobby / match lifecycle
// ---------------------------------------------------------------------------------------------

void ADuelGameMode::HandleSetReady(ADuelPlayerController* Caller, bool bReady)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = GetPSFromController(Caller);
	if (!GS || !PS || GS->Phase != EDuelMatchPhase::Lobby || PS->bIsHost)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] SetReady rejected (host=%s phase=%s)"),
			PS && PS->bIsHost ? TEXT("1") : TEXT("0"), GS ? *DuelConst::PhaseToString(GS->Phase) : TEXT("null"));
		return;
	}
	PS->bIsReady = bReady;
	PS->ForceNetUpdate();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] %s ready=%s"), *PS->GetPlayerName(), bReady ? TEXT("YES") : TEXT("NO"));
}

void ADuelGameMode::HandleStartGame(ADuelPlayerController* Caller)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = GetPSFromController(Caller);
	if (!GS || !PS || !PS->bIsHost)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] StartGame rejected: caller is not host"));
		return;
	}
	if (GS->Phase != EDuelMatchPhase::Lobby)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] StartGame rejected: phase=%s"), *DuelConst::PhaseToString(GS->Phase));
		return;
	}
	ADuelPlayerState* Guest = GetGuestPS();
	if (CountPlayers() != DuelConst::MaxPlayers || !Guest || !Guest->bIsReady)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] StartGame rejected: players=%d guestReady=%s"),
			CountPlayers(), Guest && Guest->bIsReady ? TEXT("1") : TEXT("0"));
		return;
	}
	StartMatch();
}

void ADuelGameMode::HandleRestartToLobby(ADuelPlayerController* Caller)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = GetPSFromController(Caller);
	if (!GS || !PS || !PS->bIsHost)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] RestartToLobby rejected: caller is not host"));
		return;
	}
	if (GS->Phase != EDuelMatchPhase::GameOver)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] RestartToLobby rejected: phase=%s"), *DuelConst::PhaseToString(GS->Phase));
		return;
	}
	ResetMatchState();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] RestartToLobby -> back to Lobby (no travel, session kept)"));
}

void ADuelGameMode::StartMatch()
{
	ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(ResolveTimer);
	PendingShooterPS = nullptr;
	PendingHiderPS = nullptr;
	bPendingEliminated = false;
	LastValidHiderY = 0.f;
	LastValidHiderZ = DuelConst::CharacterHalfHeight;

	ADuelPlayerState* HostPS = GetHostPS();
	ADuelPlayerState* GuestPS = GetGuestPS();

	for (APlayerState* P : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			DPS->HP = 3;
			DPS->bIsReady = false;
			DPS->bIsAiming = false;
			DPS->Stance = EDuelStance::Stand;
			if (ADuelCharacter* C = GetChar(P))
			{
				C->SetStanceReplicated(EDuelStance::Stand);
			}
			DPS->AimDir = FVector::ForwardVector;
			DPS->ForceNetUpdate();
		}
	}

	GS->Winner = nullptr;
	GS->BrokenCells.SetNumZeroed(FMath::Max(0, GS->GridCols * GS->GridRows));
	if (Wall)
	{
		Wall->RefreshFromCells(GS->BrokenCells);
	}
	GS->LastShotOutcome = 0;
	++GS->LastShotSerial;
	GS->ShotCount = 0;

	// Default: host shoots first, guest hides first.
	GS->CurrentShooter = HostPS;
	GS->CurrentHider = GuestPS;
	++GS->TurnSerial;

	ClearAimStateForAll();
	PlaceCharactersForAiming();
	if (Wall)
	{
		GS->ShooterAimDir = Wall->GetShooterViewRotation().Vector();
	}
	PrepEndTime = GetWorld() ? (GetWorld()->GetTimeSeconds() + DuelConst::HidePrepDuration) : 0.0;
	GS->PrepCountdown = FMath::CeilToInt(DuelConst::HidePrepDuration);
	GS->PrepRemaining = DuelConst::HidePrepDuration;
	SetPhase(EDuelMatchPhase::Hiding);
	GS->ForceNetUpdate();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Match started: shooter=%s hider=%s, hide prep %.1fs"),
		HostPS ? *HostPS->GetPlayerName() : TEXT("?"), GuestPS ? *GuestPS->GetPlayerName() : TEXT("?"), DuelConst::HidePrepDuration);
}

void ADuelGameMode::ResetMatchState()
{
	ADuelGameState* GS = GetGS();
	if (!GS)
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(ResolveTimer);
	PendingShooterPS = nullptr;
	PendingHiderPS = nullptr;
	bPendingEliminated = false;
	LastValidHiderY = 0.f;
	LastValidHiderZ = DuelConst::CharacterHalfHeight;

	for (APlayerState* P : GS->PlayerArray)
	{
		if (ADuelPlayerState* DPS = Cast<ADuelPlayerState>(P))
		{
			DPS->HP = 3;
			DPS->bIsReady = false;
			DPS->bIsAiming = false;
			DPS->Stance = EDuelStance::Stand;
			if (ADuelCharacter* C = GetChar(P))
			{
				C->SetStanceReplicated(EDuelStance::Stand);
			}
			DPS->AimDir = FVector::ForwardVector;
			DPS->ForceNetUpdate();
		}
	}

	for (uint8& Cell : GS->BrokenCells)
	{
		Cell = 0;
	}
	if (Wall)
	{
		Wall->RefreshFromCells(GS->BrokenCells);
	}
	GS->CurrentShooter = nullptr;
	GS->CurrentHider = nullptr;
	GS->Winner = nullptr;
	GS->ShooterAimDir = FVector::ForwardVector;
	GS->HiderStance = EDuelStance::Stand;
	GS->ShotCount = 0;
	GS->LastShotOutcome = 0;
	++GS->LastShotSerial;
	++GS->TurnSerial;
	GS->PrepCountdown = 0;
	GS->PrepRemaining = 0.f;
	PrepEndTime = 0.0;

	SetPhase(EDuelMatchPhase::Lobby);
	GS->ForceNetUpdate();
	BroadcastHiderStance(EDuelStance::Stand);

	PlacePlayersInStaging();
}

// ---------------------------------------------------------------------------------------------
// Turn state machine
// ---------------------------------------------------------------------------------------------

void ADuelGameMode::BeginAimingFromHiding()
{
	ADuelGameState* GS = GetGS();
	if (!GS || GS->Phase != EDuelMatchPhase::Hiding)
	{
		return;
	}
	ClearAimStateForAll();
	GS->PrepCountdown = 0;
	GS->PrepRemaining = 0.f;
	if (Wall)
	{
		const FVector DefaultDir = Wall->GetShooterViewRotation().Vector();
		GS->ShooterAimDir = DefaultDir;
		if (ADuelPlayerState* Shooter = Cast<ADuelPlayerState>(GS->CurrentShooter))
		{
			Shooter->bIsAiming = true;
			Shooter->AimDir = DefaultDir;
			Shooter->ForceNetUpdate();
		}
	}
	SetPhase(EDuelMatchPhase::Aiming);
	GS->ForceNetUpdate();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Hide prep finished -> Aiming"));
}

void ADuelGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ADuelGameState* GS = GetGS();
	if (!GS || !Wall)
	{
		return;
	}

	// Hide prep countdown: shooter is blind, hider can reposition; then switch to Aiming.
	if (GS->Phase == EDuelMatchPhase::Hiding && GetWorld())
	{
		const double Remaining = PrepEndTime - GetWorld()->GetTimeSeconds();
		const int32 NewCount = FMath::Max(0, FMath::CeilToInt(Remaining));
		GS->PrepCountdown = NewCount;
		GS->PrepRemaining = FMath::Max(0.f, (float)Remaining);
		GS->ForceNetUpdate(); // smooth high-res remaining time for the fade-in
		if (Remaining <= 0.0)
		{
			BeginAimingFromHiding();
		}
	}

	ADuelCharacter* HiderChar = GetChar(GS->CurrentHider);
	if (!HiderChar || !HiderChar->GetCharacterMovement())
	{
		return;
	}

	// Server-side constraint on the hider's (client-predicted) movement:
	// keep the hider at the hiding depth, within the wall width, frozen outside hiding/aiming;
	// Z is locked to standing height except while lie-side (lie-side can move up/down within the wall).
	const FTransform& WallT = Wall->GetActorTransform();
	const FVector Local = WallT.InverseTransformPosition(HiderChar->GetActorLocation());
	const bool bHiderMayMove = (GS->Phase == EDuelMatchPhase::Hiding || GS->Phase == EDuelMatchPhase::Aiming);
	const ADuelPlayerState* HiderPS = Cast<ADuelPlayerState>(GS->CurrentHider);
	const bool bLieSide = HiderPS && (HiderPS->Stance == EDuelStance::LieSideLeft || HiderPS->Stance == EDuelStance::LieSideRight);
	// Standing / Small keep the original range; lie-side is longer horizontally, so shrink its Y range
	// to keep the head and legs behind the wall edges in the shooter's view.
	const float MaxY = bLieSide
		? FMath::Max(0.f, Wall->GetWallWidth() * 0.5f - DuelConst::LieSideEdgeMarginY)
		: Wall->GetMaxHiderLocalY();

	float TargetY = LastValidHiderY;
	float TargetZ = LastValidHiderZ;
	if (bHiderMayMove)
	{
		TargetY = FMath::Clamp(Local.Y, -MaxY, MaxY);
		LastValidHiderY = TargetY;
		if (bLieSide)
		{
			TargetZ = FMath::Clamp(Local.Z, DuelConst::LieSideMinCenterZ, DuelConst::LieSideMaxCenterZ);
		}
		else
		{
			TargetZ = DuelConst::CharacterHalfHeight;
		}
		LastValidHiderZ = TargetZ;
	}
	else
	{
		HiderChar->GetCharacterMovement()->StopMovementImmediately();
	}

	const bool bOutOfBounds =
		FMath::Abs(Local.X - DuelConst::HiderDistance) > 0.5f ||
		FMath::Abs(Local.Z - TargetZ) > 0.5f ||
		FMath::Abs(Local.Y - TargetY) > 0.5f;
	if (bOutOfBounds)
	{
		if (!bHiderMayMove || (!bLieSide && FMath::Abs(Local.Z - TargetZ) > 0.5f))
		{
			HiderChar->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		}
		const FVector FixedWorld = WallT.TransformPosition(FVector(DuelConst::HiderDistance, TargetY, TargetZ));
		HiderChar->SetActorLocation(FixedWorld, false, nullptr, ETeleportType::TeleportPhysics);
		HiderChar->ForceNetUpdate();
	}
}

void ADuelGameMode::HandleSetStance(ADuelPlayerController* Caller, EDuelStance NewStance)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = GetPSFromController(Caller);
	if (!GS || !PS || PS != GS->CurrentHider || (GS->Phase != EDuelMatchPhase::Hiding && GS->Phase != EDuelMatchPhase::Aiming))
	{
		return;
	}
	const int32 Shots = GS->ShotCount;
	if ((NewStance == EDuelStance::Crouch || NewStance == EDuelStance::LieSideLeft || NewStance == EDuelStance::LieSideRight) && Shots < DuelConst::SmallUnlockShots)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] SetStance rejected: %d shots < %d"), Shots, DuelConst::SmallUnlockShots);
		return;
	}
	if ((NewStance == EDuelStance::LieSideLeft || NewStance == EDuelStance::LieSideRight) && Shots < DuelConst::LieSideUnlockShots)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] SetStance rejected: lie-side not unlocked (%d < %d shots)"), Shots, DuelConst::LieSideUnlockShots);
		return;
	}
	if (PS->Stance == NewStance)
	{
		return;
	}
	PS->Stance = NewStance;
	GS->HiderStance = NewStance;
	if (ADuelCharacter* HiderChar = GetChar(PS))
	{
		HiderChar->SetStanceReplicated(NewStance);
		HiderChar->ForceNetUpdate();
	}
	BroadcastHiderStance(NewStance);
	PS->ForceNetUpdate();
	GS->ForceNetUpdate();
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Hider %s stance -> %d (shots=%d)"), *PS->GetPlayerName(), (int32)NewStance, Shots);
}

void ADuelGameMode::HandleUpdateAim(ADuelPlayerController* Caller, const FVector& Dir)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* PS = GetPSFromController(Caller);
	if (!GS || !PS || GS->Phase != EDuelMatchPhase::Aiming || PS != GS->CurrentShooter)
	{
		return;
	}
	const FVector SafeDir = Dir.GetSafeNormal();
	if (SafeDir.IsNearlyZero())
	{
		return;
	}
	// Authoritative direction is mirrored on the always-replicated GameState (property + 20Hz multicast).
	GS->ShooterAimDir = SafeDir;
	GS->ForceNetUpdate();
	GS->Multicast_UpdateAim(SafeDir);
	PS->AimDir = SafeDir;
	PS->ForceNetUpdate();

	// Push directly over each remote client's own PlayerController connection (guaranteed channel).
	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ADuelPlayerController* PC = Cast<ADuelPlayerController>(It->Get()))
			{
				if (!PC->IsLocalController())
				{
					PC->Client_UpdateAim(SafeDir);
				}
			}
		}
	}

}

void ADuelGameMode::HandleFire(ADuelPlayerController* Caller, const FVector& Dir)
{
	ADuelGameState* GS = GetGS();
	ADuelPlayerState* ShooterPS = GetPSFromController(Caller);
	if (!GS || !ShooterPS || GS->Phase != EDuelMatchPhase::Aiming || ShooterPS != GS->CurrentShooter)
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] Fire rejected: phase=%s isShooter=%s"),
			GS ? *DuelConst::PhaseToString(GS->Phase) : TEXT("null"),
			(ShooterPS && GS && ShooterPS == GS->CurrentShooter) ? TEXT("1") : TEXT("0"));
		return;
	}

	ADuelPlayerState* HiderPS = Cast<ADuelPlayerState>(GS->CurrentHider);
	ADuelCharacter* ShooterChar = Cast<ADuelCharacter>(GS->CurrentShooter ? GS->CurrentShooter->GetPawn() : nullptr);
	ADuelCharacter* HiderChar = Cast<ADuelCharacter>(HiderPS ? HiderPS->GetPawn() : nullptr);
	if (!HiderPS || !ShooterChar || !HiderChar)
	{
		UE_LOG(LogMutiPlayerLearn, Error, TEXT("[SERVER] Fire aborted: missing character/state"));
		return;
	}

	const FVector SafeDir = Dir.GetSafeNormal();
	if (SafeDir.IsNearlyZero())
	{
		return;
	}

	// Lock the phase first: any duplicate/rapid Fire RPC in the same turn is rejected above.
	SetPhase(EDuelMatchPhase::Resolving);
	HiderChar->GetCharacterMovement()->StopMovementImmediately();
	ShooterPS->bIsAiming = false;
	ShooterPS->ForceNetUpdate();

	const FVector Origin = ShooterChar->GetAimOrigin();
	const FVector End = Origin + SafeDir * DuelConst::TraceLength;

	// (a) Wall damage: independent of whether a character is hit.
	TArray<int32> Cells;
	int32 NewlyBroken = 0;
	if (Wall && Wall->BreakAlongRay(Origin, SafeDir, Cells))
	{
		ApplyBrokenCells(Cells, NewlyBroken);
	}
	else
	{
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Fire: aim missed the wall"));
	}

	// (b) Character hit: walls have no collision; only our WorldDynamic body/head hit boxes matter.
	FHitResult Hit;
	bool bHitHider = false;
	{
		FCollisionObjectQueryParams ObjectParams(ECC_WorldDynamic);
		FCollisionQueryParams QueryParams(FName(TEXT("DuelFire")), /*bTraceComplex*/ false, ShooterChar);
		for (int32 Attempt = 0; Attempt < 4; ++Attempt)
		{
			const bool bBlocking = GetWorld()->LineTraceSingleByObjectType(Hit, Origin, End, ObjectParams, QueryParams);
			if (!bBlocking)
			{
				break;
			}
			if (Hit.GetActor() == HiderChar)
			{
				bHitHider = true;
				break;
			}
			// Ignore unrelated dynamic actors that happen to sit between the shooter and the hider.
			QueryParams.AddIgnoredActor(Hit.GetActor());
		}
	}

	uint8 Outcome = 0; // 0 miss, 1 body, 2 head
	if (bHitHider)
	{
		const bool bHead = Hit.GetComponent() == HiderChar->GetHeadSphere();
		Outcome = bHead ? 2 : 1;
	}
	GS->LastShotOutcome = Outcome;
	++GS->LastShotSerial;
	//if (NewlyBroken>0){}条件限定：根据墙上破洞数计数。不加的话，不打到墙上也计数
	++GS->ShotCount;

	bool bEliminated = false;
	if (Outcome == 2)
	{
		HiderPS->HP = 0;
		bEliminated = true;
	}
	else if (Outcome == 1)
	{
		HiderPS->HP = FMath::Max(0, HiderPS->HP - 1);
		bEliminated = (HiderPS->HP <= 0);
	}
	HiderPS->ForceNetUpdate();
	GS->ForceNetUpdate();

	PendingShooterPS = ShooterPS;
	PendingHiderPS = HiderPS;
	bPendingEliminated = bEliminated;

	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Fire resolved: outcome=%s hider=%s HP=%d eliminated=%s brokenNow=%d totalBroken=%d"),
		Outcome == 2 ? TEXT("HEAD") : (Outcome == 1 ? TEXT("BODY") : TEXT("MISS")),
		*HiderPS->GetPlayerName(), HiderPS->HP, bEliminated ? TEXT("YES") : TEXT("NO"),
		NewlyBroken, GS->NumBroken());

	GetWorldTimerManager().SetTimer(ResolveTimer, this, &ADuelGameMode::FinishResolve, DuelConst::ResolveDelay, false);
}

void ADuelGameMode::FinishResolve()
{
	ADuelGameState* GS = GetGS();
	if (!GS || GS->Phase != EDuelMatchPhase::Resolving)
	{
		return;
	}
	if (!PendingShooterPS || !PendingHiderPS)
	{
		ResetMatchState();
		return;
	}

	if (bPendingEliminated)
	{
		GS->Winner = PendingShooterPS;
		ClearAimStateForAll();
		++GS->TurnSerial;
		SetPhase(EDuelMatchPhase::GameOver);
		GS->ForceNetUpdate();
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] GameOver: winner=%s"), *PendingShooterPS->GetPlayerName());
		return;
	}

	// Swap roles and jump straight into the next aiming turn.
	ADuelPlayerState* NewShooter = PendingHiderPS;
	ADuelPlayerState* NewHider = PendingShooterPS;
	GS->CurrentShooter = NewShooter;
	GS->CurrentHider = NewHider;
	PendingShooterPS = nullptr;
	PendingHiderPS = nullptr;
	bPendingEliminated = false;

	ClearAimStateForAll();
	++GS->TurnSerial;
	PlaceCharactersForAiming();
	if (Wall)
	{
		GS->ShooterAimDir = Wall->GetShooterViewRotation().Vector();
	}
	PrepEndTime = GetWorld() ? (GetWorld()->GetTimeSeconds() + DuelConst::HidePrepDuration) : 0.0;
	GS->PrepCountdown = FMath::CeilToInt(DuelConst::HidePrepDuration);
	GS->PrepRemaining = DuelConst::HidePrepDuration;
	SetPhase(EDuelMatchPhase::Hiding);
	GS->ForceNetUpdate();

	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] Roles swapped: shooter=%s hider=%s, hide prep %.1fs"),
		*NewShooter->GetPlayerName(), *NewHider->GetPlayerName(), DuelConst::HidePrepDuration);
}

void ADuelGameMode::DebugBreakAtLocal(float LocalY, float LocalZ)
{
	ADuelGameState* GS = GetGS();
	if (!GS || !Wall)
	{
		return;
	}
	TArray<int32> Cells;
	if (!Wall->GetCellsAroundLocalPoint(LocalY, LocalZ, Cells))
	{
		UE_LOG(LogMutiPlayerLearn, Warning, TEXT("[SERVER] DuelBreakAt (%0.1f, %0.1f) outside wall"), LocalY, LocalZ);
		return;
	}
	int32 NewlyBroken = 0;
	ApplyBrokenCells(Cells, NewlyBroken);
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] DebugBreakAt (%0.1f, %0.1f): %d new cells, total %d"),
		LocalY, LocalZ, NewlyBroken, GS->NumBroken());
}