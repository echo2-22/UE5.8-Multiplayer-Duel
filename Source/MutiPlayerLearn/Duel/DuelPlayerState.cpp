#include "Duel/DuelPlayerState.h"
#include "MutiPlayerLearn.h"
#include "Net/UnrealNetwork.h"

ADuelPlayerState::ADuelPlayerState()
{
	// PlayerState defaults to 1Hz which would make HP / ready / host flags feel laggy.
	SetNetUpdateFrequency(60.f);
	SetMinNetUpdateFrequency(10.f);
}

void ADuelPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuelPlayerState, HP);
	DOREPLIFETIME(ADuelPlayerState, bIsReady);
	DOREPLIFETIME(ADuelPlayerState, bIsHost);
	DOREPLIFETIME(ADuelPlayerState, bIsAiming);
	DOREPLIFETIME(ADuelPlayerState, AimDir);
	DOREPLIFETIME(ADuelPlayerState, Stance);
}

void ADuelPlayerState::OnRep_HP()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s PlayerState HP -> %d (%s)"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), HP, *GetNameSafe(this));
}

void ADuelPlayerState::Multicast_UpdateAim_Implementation(FVector_NetQuantizeNormal InDir)
{
	AimDir = InDir;
}