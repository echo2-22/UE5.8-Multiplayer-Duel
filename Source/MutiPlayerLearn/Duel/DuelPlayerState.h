#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Engine/NetSerialization.h"
#include "Duel/DuelTypes.h"
#include "DuelPlayerState.generated.h"

UCLASS()
class MUTIPLAYERLEARN_API ADuelPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ADuelPlayerState();

	/** 3 HP, replicated to both ends. Headshot eliminates regardless of HP. */
	UPROPERTY(ReplicatedUsing = OnRep_HP, BlueprintReadOnly, Category = "Duel")
	int32 HP = 3;

	/** Lobby ready flag (only meaningful for the guest). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	bool bIsReady = false;

	/** True for the listen-server host (set in PostLogin from PC->IsLocalController()). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	bool bIsHost = false;

	/** True while this player is the current shooter during Aiming (drives the aim beam). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	bool bIsAiming = false;

	/** Latest aim direction of this player (valid while bIsAiming). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	FVector_NetQuantizeNormal AimDir = FVector::ForwardVector;

	/** Current hider stance (Stand default; Crouch/LieSide unlocked by cumulative broken bricks). */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Duel")
	EDuelStance Stance = EDuelStance::Stand;

	UFUNCTION()
	void OnRep_HP();

	/** Server -> all clients: push the aim direction at 20Hz (unreliable, called from Server_UpdateAim). */
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_UpdateAim(FVector_NetQuantizeNormal InDir);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};