#include "Duel/DuelGameState.h"
#include "Duel/WallGrid.h"
#include "MutiPlayerLearn.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ADuelGameState::ADuelGameState()
{
	SetNetUpdateFrequency(60.f);
	SetMinNetUpdateFrequency(10.f);
	PrimaryActorTick.bCanEverTick = false;
}

void ADuelGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuelGameState, Phase);
	DOREPLIFETIME(ADuelGameState, CurrentHider);
	DOREPLIFETIME(ADuelGameState, CurrentShooter);
	DOREPLIFETIME(ADuelGameState, BrokenCells);
	DOREPLIFETIME(ADuelGameState, Winner);
	DOREPLIFETIME(ADuelGameState, RoomCode);
	DOREPLIFETIME(ADuelGameState, GridCols);
	DOREPLIFETIME(ADuelGameState, GridRows);
	DOREPLIFETIME(ADuelGameState, ShooterAimDir);
	DOREPLIFETIME(ADuelGameState, ShotCount);
	DOREPLIFETIME(ADuelGameState, HiderStance);
	DOREPLIFETIME(ADuelGameState, PrepCountdown);
	DOREPLIFETIME(ADuelGameState, PrepRemaining);
	DOREPLIFETIME(ADuelGameState, LastShotOutcome);
	DOREPLIFETIME(ADuelGameState, LastShotSerial);
	DOREPLIFETIME(ADuelGameState, TurnSerial);
}

void ADuelGameState::InitAsServer(int32 InCols, int32 InRows, const FString& InRoomCode)
{
	GridCols = InCols;
	GridRows = InRows;
	RoomCode = InRoomCode;
	BrokenCells.SetNumZeroed(FMath::Max(0, GridCols * GridRows));
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("[SERVER] GameState initialized: %dx%d grid, room=%s"),
		GridCols, GridRows, *RoomCode);
	ForceNetUpdate();
}

void ADuelGameState::OnRep_Phase()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Phase -> %s"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), *DuelConst::PhaseToString(Phase));
}

void ADuelGameState::OnRep_BrokenCells()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s BrokenCells replicated: %d / %d broken"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), NumBroken(), BrokenCells.Num());
	RefreshWall();
}

void ADuelGameState::OnRep_ShotCount()
{
	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s ShotCount -> %d"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), ShotCount);
}

void ADuelGameState::Multicast_UpdateAim_Implementation(FVector_NetQuantizeNormal InDir)
{
	ShooterAimDir = InDir;
}

int32 ADuelGameState::NumBroken() const
{
	int32 Count = 0;
	for (uint8 Cell : BrokenCells)
	{
		Count += (Cell != 0) ? 1 : 0;
	}
	return Count;
}

AWallGrid* ADuelGameState::FindWall() const
{
	if (!GetWorld())
	{
		return nullptr;
	}
	for (TActorIterator<AWallGrid> It(GetWorld()); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void ADuelGameState::RefreshWall() const
{
	if (AWallGrid* Wall = FindWall())
	{
		Wall->RefreshFromCells(BrokenCells);
	}
}