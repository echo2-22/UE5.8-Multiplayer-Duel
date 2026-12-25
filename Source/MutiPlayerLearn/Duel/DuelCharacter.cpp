#include "Duel/DuelCharacter.h"
#include "Duel/DuelGameState.h"
#include "Duel/DuelPlayerController.h"
#include "Duel/DuelPlayerState.h"
#include "Duel/WallGrid.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MutiPlayerLearn.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Net/UnrealNetwork.h"

ADuelCharacter::ADuelCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	// Root capsule is only the movement/camera anchor (no collision); hit volumes are child components
	// reshaped per stance (stand / small / lie-side) so hit detection matches the pose.
	UCapsuleComponent* Body = GetCapsuleComponent();
	Body->InitCapsuleSize(DuelConst::BodyRadius, DuelConst::CharacterHalfHeight);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);

	auto MakeHitCapsule = [this, Body](const FName& PartName) -> UCapsuleComponent*
	{
		UCapsuleComponent* C = CreateDefaultSubobject<UCapsuleComponent>(PartName);
		C->SetupAttachment(Body);
		C->InitCapsuleSize(10.f, 20.f);
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionObjectType(ECC_WorldDynamic);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		C->SetGenerateOverlapEvents(false);
		C->ComponentTags.Add(TEXT("DuelBody"));
		return C;
	};
	HitBody = MakeHitCapsule(TEXT("HitBody"));
	HitPelvis = MakeHitCapsule(TEXT("HitPelvis"));
	HitLegL = MakeHitCapsule(TEXT("HitLegL"));
	HitLegR = MakeHitCapsule(TEXT("HitLegR"));
	HitArmL = MakeHitCapsule(TEXT("HitArmL"));
	HitArmR = MakeHitCapsule(TEXT("HitArmR"));

	HeadSphere = CreateDefaultSubobject<USphereComponent>(TEXT("HeadSphere"));
	HeadSphere->SetupAttachment(Body);
	HeadSphere->SetRelativeLocation(FVector(0.f, 0.f, 76.f));
	HeadSphere->InitSphereRadius(DuelConst::HeadRadius);
	HeadSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadSphere->SetCollisionObjectType(ECC_WorldDynamic);
	HeadSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HeadSphere->SetGenerateOverlapEvents(false);
	HeadSphere->ComponentTags.Add(TEXT("DuelHead"));

	// Characters float in the air: MOVE_Flying gives proper velocity/acceleration for locomotion
	// animations and standard client-predicted / server-authoritative character movement.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	GetCharacterMovement()->GravityScale = 0.f;
	GetCharacterMovement()->DefaultLandMovementMode = MOVE_Flying;
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	GetCharacterMovement()->MaxFlySpeed = DuelConst::HiderStrafeSpeed;
	GetCharacterMovement()->MaxAcceleration = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFlying = 2000.f;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	// CharacterMovement's network smoothing on simulated proxies resets the Mesh relative transform
	// every tick (to BaseTranslationOffset), which would undo our stance pose on the shooter's view.
	GetCharacterMovement()->NetworkSmoothingMode = ENetworkSmoothingMode::Disabled;

	// Third-person template default character: Quinn mannequin + unarmed animation blueprint.
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		static ConstructorHelpers::FObjectFinder<USkeletalMesh> MeshFinder(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
		if (MeshFinder.Succeeded())
		{
			MeshComp->SetSkeletalMesh(MeshFinder.Object);
		}
		static ConstructorHelpers::FClassFinder<UAnimInstance> AnimFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
		if (AnimFinder.Succeeded())
		{
			MeshComp->SetAnimInstanceClass(AnimFinder.Class);
		}
		MeshComp->SetRelativeLocation(FVector(0.f, 0.f, -DuelConst::CharacterHalfHeight));
		MeshComp->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		// Mannequin is ~180cm tall; scale so feet..head roughly fill the capsule from -60 to +94.
		MeshComp->SetRelativeScale3D(FVector(0.85f));
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetGenerateOverlapEvents(false);
	}

	DuelCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DuelCamera"));
	DuelCamera->SetupAttachment(Body);
	DuelCamera->SetRelativeLocation(FVector(0.f, 0.f, DuelConst::EyeOffset));
	DuelCamera->bUsePawnControlRotation = true;
	DuelCamera->SetFieldOfView(85.f);

	// Third-person camera for the hider: spring arm behind the character, following control rotation.
	ThirdPersonBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("ThirdPersonBoom"));
	ThirdPersonBoom->SetupAttachment(Body);
	ThirdPersonBoom->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
	ThirdPersonBoom->TargetArmLength = 320.f;
	ThirdPersonBoom->SocketOffset = FVector::ZeroVector; // directly behind the character
	ThirdPersonBoom->bUsePawnControlRotation = true;
	ThirdPersonBoom->bDoCollisionTest = false;
	ThirdPersonBoom->bInheritPitch = true;
	ThirdPersonBoom->bInheritYaw = true;
	ThirdPersonBoom->bInheritRoll = false;

	ThirdPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ThirdPersonCamera"));
	ThirdPersonCamera->SetupAttachment(ThirdPersonBoom, USpringArmComponent::SocketName);
	ThirdPersonCamera->bUsePawnControlRotation = false;
	ThirdPersonCamera->SetFieldOfView(85.f);
	ThirdPersonCamera->SetActive(false);

	// Aim beam: thin cylinder scaled to TraceLength, local presentation only.
	LaserMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserMesh"));
	LaserMesh->SetupAttachment(Body);
	LaserMesh->SetAbsolute(true, true, true);
	LaserMesh->SetMobility(EComponentMobility::Movable);
	LaserMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LaserMesh->SetGenerateOverlapEvents(false);
	LaserMesh->SetCastShadow(false);
	LaserMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderFinder.Succeeded())
	{
		LaserMesh->SetStaticMesh(CylinderFinder.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmissiveFinder(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	if (EmissiveFinder.Succeeded())
	{
		LaserMesh->SetMaterial(0, EmissiveFinder.Object);
	}
}

void ADuelCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->GravityScale = 0.f;
		Move->SetMovementMode(MOVE_Flying);
		Move->MaxFlySpeed = DuelConst::HiderStrafeSpeed;
		Move->MaxAcceleration = 2000.f;
		Move->BrakingDecelerationFlying = 2000.f;
		Move->bOrientRotationToMovement = false;
	}

	if (UMaterialInterface* BaseMat = LaserMesh ? LaserMesh->GetMaterial(0) : nullptr)
	{
		LaserMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (LaserMID)
		{
			LaserMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.02f, 0.02f, 1.0f));
			LaserMesh->SetMaterial(0, LaserMID);
		}
	}

	// Own mannequin mesh is toggled per local view mode in UpdateLocalView().
}

FVector ADuelCharacter::GetAimOrigin() const
{
	return GetActorLocation() + FVector(0.f, 0.f, DuelConst::EyeOffset);
}

UCapsuleComponent* ADuelCharacter::GetBodyCapsule() const
{
	return HitBody;
}

USphereComponent* ADuelCharacter::GetHeadSphere() const
{
	return HeadSphere;
}

void ADuelCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateStanceVisual();
	UpdateLocalView();
	UpdateLaser();
}

void ADuelCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuelCharacter, ReplicatedStance);
}

void ADuelCharacter::OnRep_SyncStance()
{
	bStanceApplied = false;
	UpdateStanceVisual();
}

void ADuelCharacter::SetStanceReplicated(EDuelStance NewStance)
{
	if (ReplicatedStance == NewStance)
	{
		return;
	}
	ReplicatedStance = NewStance;
	bStanceApplied = false;
	UpdateStanceVisual();
}

void ADuelCharacter::UpdateStanceVisual()
{
	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp)
	{
		return;
	}
	const EDuelStance Stance = ReplicatedStance;
	if (bStanceApplied && Stance == LastAppliedStance)
	{
		return;
	}
	bStanceApplied = true;
	LastAppliedStance = Stance;

	// Mesh pivot is at the feet; base orientation is the template's Yaw -90.
	const FQuat BaseRot = FRotator(0.f, -90.f, 0.f).Quaternion();
	const float BaseScale = 0.85f;
	const float BodyHalfLen = 76.5f; // half of ~180cm * 0.85, used to centre the lie-side body on the capsule

	// Apply a full set of simple body-part hit shapes for the current stance.
	auto SetCapsulePart = [](UCapsuleComponent* C, const FVector& Loc, const FRotator& Rot, float Radius, float HalfHeight)
	{
		if (C)
		{
			C->SetRelativeLocationAndRotation(Loc, Rot);
			C->SetCapsuleSize(Radius, HalfHeight, false);
		}
	};
	auto SetHead = [this](const FVector& Loc, float Radius)
	{
		if (HeadSphere)
		{
			HeadSphere->SetRelativeLocation(Loc);
			HeadSphere->SetSphereRadius(Radius, false);
		}
	};

	const bool bLieSide = (Stance == EDuelStance::LieSideLeft || Stance == EDuelStance::LieSideRight);
	MeshComp->bPauseAnims = bLieSide; // lie-side stays still, no walk animation

	switch (Stance)
	{
	case EDuelStance::Crouch:
	{
		// Display name "Small": mesh squashed vertically to 50% (pose unchanged), hit parts squashed too.
		MeshComp->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -DuelConst::CharacterHalfHeight), BaseRot);
		MeshComp->SetRelativeScale3D(FVector(BaseScale, BaseScale, BaseScale * 0.50f));
		auto SZ = [](float StandZ) { return -DuelConst::CharacterHalfHeight + (StandZ + DuelConst::CharacterHalfHeight) * 0.5f; };
		SetHead(FVector(0.f, 0.f, SZ(79.f)), 11.f);
		SetCapsulePart(HitBody, FVector(0.f, 0.f, SZ(44.f)), FRotator::ZeroRotator, 18.f, 10.f);
		SetCapsulePart(HitPelvis, FVector(0.f, 0.f, SZ(14.f)), FRotator::ZeroRotator, 16.f, 5.f);
		SetCapsulePart(HitLegL, FVector(0.f, 8.f, SZ(-17.f)), FRotator::ZeroRotator, 7.f, 21.f);
		SetCapsulePart(HitLegR, FVector(0.f, -8.f, SZ(-17.f)), FRotator::ZeroRotator, 7.f, 21.f);
		SetCapsulePart(HitArmL, FVector(0.f, 22.f, SZ(25.f)), FRotator::ZeroRotator, 6.f, 16.f);
		SetCapsulePart(HitArmR, FVector(0.f, -22.f, SZ(25.f)), FRotator::ZeroRotator, 6.f, 16.f);
		break;
	}
	case EDuelStance::LieSideLeft:
	case EDuelStance::LieSideRight:
	{
		// Rotate the standing body +/-90 degrees around the capsule's forward (X) axis so it lies
		// horizontally along the wall. LieSideRight: head toward -Y (screen right from behind camera).
		const float HeadSignY = (Stance == EDuelStance::LieSideRight) ? -1.f : 1.f;
		const float RollDeg = (Stance == EDuelStance::LieSideRight) ? 90.f : -90.f;
		const FQuat RollRot(FVector(1.f, 0.f, 0.f), FMath::DegreesToRadians(RollDeg));
		const FQuat FinalRot = RollRot * BaseRot;
		MeshComp->SetRelativeLocationAndRotation(FVector(0.f, -HeadSignY * BodyHalfLen, 0.f), FinalRot);
		MeshComp->SetRelativeScale3D(FVector(BaseScale, BaseScale, BaseScale));

		// Lie-side hit parts: body axis along local Y (rotated 90 deg), shoulder width mapped to Z.
		const FRotator LieRot(0.f, 0.f, 90.f);
		SetHead(FVector(0.f, HeadSignY * 62.5f, 0.f), 11.f);
		SetCapsulePart(HitBody, FVector(0.f, HeadSignY * 27.5f, 0.f), LieRot, 18.f, 19.f);
		SetCapsulePart(HitPelvis, FVector(0.f, HeadSignY * 8.5f, 0.f), LieRot, 16.f, 10.f);
		SetCapsulePart(HitLegL, FVector(0.f, HeadSignY * -34.f, 8.f), LieRot, 7.f, 42.f);
		SetCapsulePart(HitLegR, FVector(0.f, HeadSignY * -34.f, -8.f), LieRot, 7.f, 42.f);
		SetCapsulePart(HitArmL, FVector(0.f, HeadSignY * 15.f, 21.f), LieRot, 6.f, 32.f);
		SetCapsulePart(HitArmR, FVector(0.f, HeadSignY * 15.f, -21.f), LieRot, 6.f, 32.f);
		break;
	}
	case EDuelStance::Stand:
	default:
		MeshComp->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -DuelConst::CharacterHalfHeight), BaseRot);
		MeshComp->SetRelativeScale3D(FVector(BaseScale));

		// Standing hit parts mapped to the ~153cm mannequin (local Z relative to the capsule centre).
		SetHead(FVector(0.f, 0.f, 79.f), 11.f);
		SetCapsulePart(HitBody, FVector(0.f, 0.f, 44.f), FRotator::ZeroRotator, 18.f, 20.f);
		SetCapsulePart(HitPelvis, FVector(0.f, 0.f, 14.f), FRotator::ZeroRotator, 16.f, 10.f);
		SetCapsulePart(HitLegL, FVector(0.f, 8.f, -17.f), FRotator::ZeroRotator, 7.f, 42.f);
		SetCapsulePart(HitLegR, FVector(0.f, -8.f, -17.f), FRotator::ZeroRotator, 7.f, 42.f);
		SetCapsulePart(HitArmL, FVector(0.f, 22.f, 25.f), FRotator::ZeroRotator, 6.f, 32.f);
		SetCapsulePart(HitArmR, FVector(0.f, -22.f, 25.f), FRotator::ZeroRotator, 6.f, 32.f);
		break;
	}
}

const ADuelPlayerState* ADuelCharacter::GetDuelPS() const
{
	if (const ADuelPlayerState* PS = GetPlayerState<ADuelPlayerState>())
	{
		return PS;
	}
	// Fallback: match by pawn reference in the replicated player list.
	if (const ADuelGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuelGameState>() : nullptr)
	{
		for (APlayerState* P : GS->PlayerArray)
		{
			if (P && P->GetPawn() == this)
			{
				return Cast<ADuelPlayerState>(P);
			}
		}
	}
	return nullptr;
}

void ADuelCharacter::UpdateLocalView()
{
	if (!IsLocallyControlled())
	{
		return;
	}

	const ADuelPlayerState* PS = GetDuelPS();
	const ADuelGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuelGameState>() : nullptr;

	bool bThirdPerson = false;
	bool bScope = false;
	if (GS && PS)
	{
		if (GS->CurrentHider == PS)
		{
			bThirdPerson = true; // hider: third-person behind the character
		}
		else if (GS->CurrentShooter == PS)
		{
			bThirdPerson = false;
			bScope = (GS->Phase == EDuelMatchPhase::Aiming); // shooter aims through the scope
		}
		else
		{
			bThirdPerson = !PS->bIsHost; // lobby staging: host first person, guest third person
		}
	}

	const bool bFirstPerson = !bThirdPerson;
	if (DuelCamera && ThirdPersonCamera)
	{
		if (DuelCamera->IsActive() != bFirstPerson)
		{
			DuelCamera->SetActive(bFirstPerson);
		}
		if (ThirdPersonCamera->IsActive() != bThirdPerson)
		{
			ThirdPersonCamera->SetActive(bThirdPerson);
		}
		if (bFirstPerson)
		{
			DuelCamera->SetFieldOfView(bScope ? LocalScopeFOV : 85.f);
		}
	}
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		// First-person scope hides the local mannequin; third-person hider shows it.
		if (MeshComp->IsVisible() != bThirdPerson)
		{
			MeshComp->SetVisibility(bThirdPerson);
		}
	}
}

void ADuelCharacter::UpdateLaser()
{
	if (!LaserMesh)
	{
		return;
	}

	const ADuelPlayerState* PS = GetDuelPS();
	const ADuelGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuelGameState>() : nullptr;
	const bool bShow = PS && GS && GS->Phase == EDuelMatchPhase::Aiming && PS->bIsAiming;
	if (bShow != bWasLaserShown)
	{
		bWasLaserShown = bShow;
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Laser on %s visible=%s local=%s phase=%s aiming=%s"),
			HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), *GetNameSafe(this),
			bShow ? TEXT("YES") : TEXT("NO"), IsLocallyControlled() ? TEXT("1") : TEXT("0"),
			GS ? *DuelConst::PhaseToString(GS->Phase) : TEXT("null"),
			(PS && PS->bIsAiming) ? TEXT("1") : TEXT("0"));
	}
	if (!bShow)
	{
		LaserMesh->SetVisibility(false);
		return;
	}

	FVector Dir;
	if (IsLocallyControlled() && Controller)
	{
		// Local shooter: instant response from the local camera rotation.
		Dir = Controller->GetControlRotation().Vector();
	}
	else
	{
		// Remote shooter (hider's view): prefer the direction pushed to this client's own PC.
		Dir = GS->ShooterAimDir;
		if (const ADuelPlayerController* LocalPC = GetWorld() ? Cast<ADuelPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr)
		{
			if (LocalPC->HasClientAim())
			{
				Dir = LocalPC->GetClientShooterAimDir();
			}
		}
		}

	Dir = Dir.GetSafeNormal();
	if (Dir.IsNearlyZero())
	{
		Dir = GetActorForwardVector();
	}

	const float ThinRadiusScale = 0.012f; // cylinder radius 50 * 0.012 = 0.6cm -> thin infrared line
	const FVector Origin = GetAimOrigin();

	FVector Start = Origin;
	float Len = DuelConst::TraceLength;

	if (IsLocallyControlled() && Controller)
	{
		// Shooter's own view: beam is exactly on the view axis (aligned with the red reticle).
		// Skip the first 130cm so the tube does not fill the near plane as a fat blob.
		Start = Origin + Dir * 130.f;
		Len = DuelConst::TraceLength - 130.f;
	}

	const FVector Center = Start + Dir * (Len * 0.5f);
	const FRotator Rot = FRotationMatrix::MakeFromZ(Dir).Rotator();

	LaserMesh->SetVisibility(true);
	LaserMesh->SetWorldLocationAndRotation(Center, Rot);
	LaserMesh->SetWorldScale3D(FVector(ThinRadiusScale, ThinRadiusScale, Len / 100.f));
}