#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "DuelTypes.h"
#include "DuelCharacter.generated.h"

class UCameraComponent;
class USphereComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class USpringArmComponent;

/**
 * Duel pawn: capsule body + head sphere for hit detection.
 * Views (all local-only, switched per role):
 *  - Shooter: first-person scope camera with wheel zoom (DuelCamera).
 *  - Hider: third-person camera behind the character (ThirdPersonBoom + ThirdPersonCamera).
 *  - Aim beam: thin red line, local presentation only.
 */
UCLASS()
class MUTIPLAYERLEARN_API ADuelCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ADuelCharacter();

	/** World-space origin of shots / aim beam (eye height above capsule center). */
	FVector GetAimOrigin() const;

	UCapsuleComponent* GetBodyCapsule() const;
	USphereComponent* GetHeadSphere() const;

	/** Local shooter scope zoom FOV, set by the local PlayerController from mouse wheel. */
	void SetLocalScopeFOV(float InFOV) { LocalScopeFOV = InFOV; }

	/** Server-driven stance replicated on the character itself (RepNotify) so every client renders it. */
	UPROPERTY(ReplicatedUsing = OnRep_SyncStance)
	EDuelStance ReplicatedStance = EDuelStance::Stand;

	UFUNCTION()
	void OnRep_SyncStance();

	/** Server only: set stance and apply immediately on the server too. */
	void SetStanceReplicated(EDuelStance NewStance);
	EDuelStance GetReplicatedStance() const { return ReplicatedStance; }

	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	/** Simple multi-part hit volumes (torso/pelvis/limbs + head sphere), reshaped per stance. */
	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitBody;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitPelvis;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitLegL;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitLegR;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitArmL;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCapsuleComponent> HitArmR;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<USphereComponent> HeadSphere;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCameraComponent> DuelCamera;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<USpringArmComponent> ThirdPersonBoom;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UCameraComponent> ThirdPersonCamera;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UStaticMeshComponent> LaserMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> LaserMID;

	void UpdateLaser();
	void UpdateLocalView();
	void UpdateStanceVisual();
	const class ADuelPlayerState* GetDuelPS() const;

	float LocalScopeFOV = 60.f;
	bool bWasLaserShown = false;
	double LastRemoteAimLogTime = -100.0;
	EDuelStance LastAppliedStance = EDuelStance::Stand;
	bool bStanceApplied = false;
};