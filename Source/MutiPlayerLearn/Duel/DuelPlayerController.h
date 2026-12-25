#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Engine/NetSerialization.h"
#include "Engine/TimerHandle.h"
#include "Duel/DuelTypes.h"
#include "DuelPlayerController.generated.h"

class ADuelGameState;
class ADuelPlayerState;
class SDuelOverlay;

/**
 * Local input entry point. All client -> server requests go through Server_ RPCs on the player's own PC.
 * Also owns the local Slate overlay (lobby / HUD / result) which only reads replicated state.
 */
UCLASS()
class MUTIPLAYERLEARN_API ADuelPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADuelPlayerController();

	// ---- Server RPCs (called only on the local PC) ----
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetReady(bool bReady);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_StartGame();

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_RestartToLobby();

	UFUNCTION(Server, Unreliable, WithValidation)
	void Server_UpdateAim(FVector_NetQuantizeNormal Dir);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Fire(FVector_NetQuantizeNormal Dir);

	/** Hider stance switch request (Stand / Crouch / LieSideLeft / LieSideRight). */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetStance(EDuelStance NewStance);

	/** Server -> client: reliable hider stance push (renders the same pose on the shooter's view). */
	UFUNCTION(Client, Reliable)
	void Client_SyncHiderStance(EDuelStance NewStance);

	/** Server -> remaining client when the host leaves. */
	UFUNCTION(Client, Reliable)
	void Client_NotifyHostLeft();

	/** Server -> owning client: 20Hz shooter aim direction (Unreliable) for the hider/remote aim beam. */
	UFUNCTION(Client, Unreliable)
	void Client_UpdateAim(FVector_NetQuantizeNormal InDir);

	bool HasClientAim() const { return bClientAimReceived; }
	FVector GetClientShooterAimDir() const { return ClientShooterAimDir; }

	/** Local UI request helpers (Slate overlay calls these). */
	void RequestToggleReady();
	void RequestStartGame();
	void RequestRestartToLobby();
	void RequestSetStance(EDuelStance NewStance);

	/** Console debug (run on host): DuelBreakAt <localY> <localZ> */
	UFUNCTION(Exec)
	void DuelBreakAt(float LocalY, float LocalZ);

	// ---- Read-only helpers for the local overlay (replicated GameState/PlayerState only) ----
	ADuelGameState* GetDuelGS() const;
	ADuelPlayerState* GetDuelPS() const;

	FString GetRoomCodeString() const;
	FString GetLobbyPlayersString() const;
	FString GetReadyButtonString() const;
	FString GetLobbyHintString() const;
	FString GetStatusString() const;
	FString GetAimHintString() const;
	FString GetResolveString() const;
	FString GetWinnerString() const;
	FString GetGameOverHintString() const;
	FString GetHostLeftString() const;

	bool IsLobbyPhase() const;
	bool IsAimingPhase() const;
	bool IsResolvingPhase() const;
	bool IsGameOverPhase() const;
	bool IsInMatchHUD() const;
	bool IsLocalHost() const;
	bool IsLocalHider() const;
	bool IsLocalShooter() const;
	bool CanToggleReady() const;
	bool CanStartGame() const;
	bool CanRestartToLobby() const;
	bool IsCrosshairVisible() const;
	bool IsMoveHintVisible() const;
	bool IsHostLeftNotice() const;
	bool IsShooterBlindPrep() const;
	bool IsHiderPrepCountdown() const;
	FString GetPrepCountdownString() const;
	FString GetHiderPrepString() const;
	float GetPrepBlackAlpha() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason) override;

private:
	TSharedPtr<SDuelOverlay> OverlayWidget;

	// Local view state (never replicated).
	float ScopeFOV = 60.f;
	float ViewYaw = 0.f;
	float ViewPitch = 0.f;
	int32 LastSeenTurnSerial = INDEX_NONE;
	float AimSendAccum = 0.f;
	bool bLocalFireSent = false;
	int32 LastAppliedInputMode = -1;

	// Host-left / kicked notice.
	bool bHostLeftPending = false;
	FString HostLeftReason;
	float HostLeftRemaining = 0.f;
	FTimerHandle ReturnToMenuTimer;

	// Aim direction pushed from the server over this client's own PlayerController connection.
	FVector ClientShooterAimDir = FVector::ForwardVector;
	bool bClientAimReceived = false;

	void UpdateInputMode(bool bWantUI);
	void ResetViewForCurrentRole(ADuelGameState* GS, ADuelPlayerState* PS);
	void ReturnToMainMenu();
	void BeginHostLeftNotice(const FString& Reason);
	FString GetPlayerLabel(const APlayerState* PS) const;
};