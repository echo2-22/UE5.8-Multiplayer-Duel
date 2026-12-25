#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Duel/DuelTypes.h"
#include "DuelGameMode.generated.h"

class ADuelGameState;
class ADuelPlayerState;
class ADuelPlayerController;
class ADuelCharacter;
class AWallGrid;

/**
 * Server-only authority for the duel: lobby, turn state machine, shot resolution, wall damage, resets.
 * Never replicated; clients read ADuelGameState / ADuelPlayerState and send input through their own PC.
 */
UCLASS()
class MUTIPLAYERLEARN_API ADuelGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADuelGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaTime) override;
	virtual void BeginPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	// ---- Called by ADuelPlayerController Server_ RPC implementations ----
	void HandleSetReady(ADuelPlayerController* Caller, bool bReady);
	void HandleStartGame(ADuelPlayerController* Caller);
	void HandleRestartToLobby(ADuelPlayerController* Caller);
	void HandleUpdateAim(ADuelPlayerController* Caller, const FVector& Dir);
	void HandleSetStance(ADuelPlayerController* Caller, EDuelStance NewStance);
	void HandleFire(ADuelPlayerController* Caller, const FVector& Dir);

	/** Console debug helper (host only): break the cross around a wall-local point (Y, Z). */
	void DebugBreakAtLocal(float LocalY, float LocalZ);

private:
	UPROPERTY()
	TObjectPtr<ADuelGameState> CachedGS;

	UPROPERTY()
	TObjectPtr<AWallGrid> Wall;

	// ---- Server-private turn data: never placed in a replicated property / RPC ----
	float LastValidHiderY = 0.f;
	float LastValidHiderZ = DuelConst::CharacterHalfHeight;
	double PrepEndTime = 0.0;
	bool bPendingEliminated = false;

	UPROPERTY()
	TObjectPtr<ADuelPlayerState> PendingShooterPS;

	UPROPERTY()
	TObjectPtr<ADuelPlayerState> PendingHiderPS;

	FTimerHandle ResolveTimer;
	double LastAimLogTime = -100.0;

	ADuelGameState* GetGS() const;
	ADuelPlayerState* GetPSFromController(ADuelPlayerController* Caller) const;
	ADuelPlayerState* GetHostPS() const;
	ADuelPlayerState* GetGuestPS() const;
	ADuelCharacter* GetChar(APlayerState* PS) const;
	int32 CountPlayers() const;

	void EnsureWall();
	void SetPhase(EDuelMatchPhase NewPhase);
	void ClearAimStateForAll();
	void TeleportCharacter(APlayerState* PS, const FVector& Location, const FRotator& Rotation);
	void BroadcastHiderStance(EDuelStance NewStance);
	void PlacePlayersInStaging();
	void PlaceCharactersForAiming();
	void StartMatch();
	void BeginAimingFromHiding();
	void FinishResolve();
	void ResetMatchState();
	void ApplyBrokenCells(const TArray<int32>& Cells, int32& OutNewlyBroken);
	FString BuildRoomCode() const;
};