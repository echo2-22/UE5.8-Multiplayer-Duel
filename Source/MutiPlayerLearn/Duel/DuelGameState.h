#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Duel/DuelTypes.h"
#include "DuelGameState.generated.h"

class AWallGrid;

/**
 * Replicated match state. Clients only read this (never the GameMode).
 * The hiding spot index is deliberately NOT stored here or in any replicated property.
 */
UCLASS()
class MUTIPLAYERLEARN_API ADuelGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ADuelGameState();

	UPROPERTY(ReplicatedUsing = OnRep_Phase, BlueprintReadOnly, Category = "Duel")
	EDuelMatchPhase Phase = EDuelMatchPhase::Lobby;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	TObjectPtr<APlayerState> CurrentHider = nullptr;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	TObjectPtr<APlayerState> CurrentShooter = nullptr;

	/** One byte per brick (row-major), 1 = broken. Updated on the server, OnRep refreshes the wall on both ends. */
	UPROPERTY(ReplicatedUsing = OnRep_BrokenCells, BlueprintReadOnly, Category = "Duel")
	TArray<uint8> BrokenCells;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	TObjectPtr<APlayerState> Winner = nullptr;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	FString RoomCode;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	int32 GridCols = DuelConst::WallCols;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	int32 GridRows = DuelConst::WallRows;

	/** Authoritative aim direction of the current shooter (drives the remote/hider view aim beam). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	FVector ShooterAimDir = FVector::ForwardVector;

	/** Total shots fired this match (each shot leaves a bullet hole); drives stance unlocks. */
	UPROPERTY(ReplicatedUsing = OnRep_ShotCount, BlueprintReadOnly, Category = "Duel")
	int32 ShotCount = 0;

	/** Current hider stance mirrored on GameState so every client (including the shooter) renders the same pose. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	EDuelStance HiderStance = EDuelStance::Stand;

	/** Countdown shown during the Hiding prep phase (seconds remaining, 0 otherwise). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	int32 PrepCountdown = 0;

	/** Seconds remaining in the hide prep phase (high-res, drives the black screen fade-in). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	float PrepRemaining = 0.f;

	/** 0 = miss, 1 = body, 2 = head (for HUD feedback). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	uint8 LastShotOutcome = 0;

	/** Incremented every shot so the HUD can detect a new result even if the outcome repeats. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	int32 LastShotSerial = 0;

	/** Incremented whenever a new turn starts (match start / role swap / reset) so controllers reset their view. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	int32 TurnSerial = 0;

	UFUNCTION()
	void OnRep_Phase();

	UFUNCTION()
	void OnRep_BrokenCells();

	UFUNCTION()
	void OnRep_ShotCount();

	/** Server -> all clients: push the shooter aim direction at 20Hz (unreliable). */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_UpdateAim(FVector_NetQuantizeNormal InDir);

	/** Server only. */
	void InitAsServer(int32 InCols, int32 InRows, const FString& InRoomCode);

	int32 NumBroken() const;

	AWallGrid* FindWall() const;

	void RefreshWall() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};