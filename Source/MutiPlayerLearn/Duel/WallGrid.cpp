#include "Duel/WallGrid.h"
#include "Duel/DuelGameState.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MutiPlayerLearn.h"

namespace
{
	// Even rows (starting from the bottom row) shift left (-Y), odd rows shift right (+Y).
	FORCEINLINE float RowStagger(int32 Row)
	{
		return (Row % 2 == 0) ? -DuelConst::BrickRowStagger : DuelConst::BrickRowStagger;
	}
}

AWallGrid::AWallGrid()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);

	Instances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bricks"));
	RootComponent = Instances;
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetGenerateOverlapEvents(false);
	Instances->SetCanEverAffectNavigation(false);
	Instances->SetCastShadow(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		Instances->SetStaticMesh(CubeFinder.Object);
	}

	// Black outline backing: slightly larger in width/height, slightly thinner in depth so brick faces sit in front.
	OutlineInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BrickOutlines"));
	OutlineInstances->SetupAttachment(Instances);
	OutlineInstances->SetMobility(EComponentMobility::Movable);
	OutlineInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OutlineInstances->SetGenerateOverlapEvents(false);
	OutlineInstances->SetCanEverAffectNavigation(false);
	OutlineInstances->SetCastShadow(false);
	if (CubeFinder.Succeeded())
	{
		OutlineInstances->SetStaticMesh(CubeFinder.Object);
	}
}

void AWallGrid::BeginPlay()
{
	Super::BeginPlay();
	BuildGrid();

	if (const ADuelGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuelGameState>() : nullptr)
	{
		RefreshFromCells(GS->BrokenCells);
	}
}

void AWallGrid::BuildGrid()
{
	if (!Instances)
	{
		return;
	}

	Instances->ClearInstances();
	if (OutlineInstances)
	{
		OutlineInstances->ClearInstances();
	}
	VisibleTransforms.Reset();
	HiddenTransforms.Reset();
	VisibleOutlineTransforms.Reset();
	HiddenOutlineTransforms.Reset();
	AppliedHidden.Init(0, Cols * Rows);

	if (UMaterialInterface* ShapeMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		if (!BrickMID)
		{
			BrickMID = UMaterialInstanceDynamic::Create(ShapeMat, this);
			if (BrickMID)
			{
				BrickMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.20f, 0.10f, 1.0f));
				Instances->SetMaterial(0, BrickMID);
			}
		}
		if (!OutlineMID && OutlineInstances)
		{
			OutlineMID = UMaterialInstanceDynamic::Create(ShapeMat, this);
			if (OutlineMID)
			{
				OutlineMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
				OutlineInstances->SetMaterial(0, OutlineMID);
			}
		}
	}

	const float TotalWidth = Cols * BrickWidth;

	// Each brick's visible face is inset 0.5cm on every side; the black backing fills the rest of the cell
	// so each brick gets a 0.5cm black outline. Backing is 0.5cm thinner on each face so the brick face is in front.
	const float Inset = 0.5f;
	const FVector BrickScale(
		FMath::Max(0.01f, BrickThickness / 100.f),
		FMath::Max(0.01f, (BrickWidth - 2.f * Inset) / 100.f),
		FMath::Max(0.01f, (BrickHeight - 2.f * Inset) / 100.f));
	const FVector OutlineScale(
		FMath::Max(0.01f, FMath::Max(0.5f, BrickThickness - 1.0f) / 100.f),
		FMath::Max(0.01f, BrickWidth / 100.f),
		FMath::Max(0.01f, BrickHeight / 100.f));

	TArray<FTransform> AllTransforms;
	TArray<FTransform> AllOutlineTransforms;
	AllTransforms.Reserve(Rows * Cols);
	AllOutlineTransforms.Reserve(Rows * Cols);
	VisibleTransforms.Reserve(Rows * Cols);
	HiddenTransforms.Reserve(Rows * Cols);
	VisibleOutlineTransforms.Reserve(Rows * Cols);
	HiddenOutlineTransforms.Reserve(Rows * Cols);

	for (int32 Row = 0; Row < Rows; ++Row)
	{
		for (int32 Col = 0; Col < Cols; ++Col)
		{
			// Local space: wall bottom-center is the actor origin, plane is X = 0.
			const FVector LocalPos(
				0.f,
				(Col + 0.5f) * BrickWidth - TotalWidth * 0.5f + RowStagger(Row),
				(Row + 0.5f) * BrickHeight);
			FTransform Vis(LocalPos);
			Vis.SetScale3D(BrickScale);

			FTransform Hid = Vis;
			Hid.SetScale3D(FVector::ZeroVector);

			FTransform OutlineVis(LocalPos);
			OutlineVis.SetScale3D(OutlineScale);
			FTransform OutlineHid = OutlineVis;
			OutlineHid.SetScale3D(FVector::ZeroVector);

			VisibleTransforms.Add(Vis);
			HiddenTransforms.Add(Hid);
			VisibleOutlineTransforms.Add(OutlineVis);
			HiddenOutlineTransforms.Add(OutlineHid);
			AllTransforms.Add(Vis);
			AllOutlineTransforms.Add(OutlineVis);
		}
	}

	// One batched add (avoids per-instance render state rebuilds).
	Instances->AddInstances(AllTransforms, false, false, false);
	if (OutlineInstances)
	{
		OutlineInstances->AddInstances(AllOutlineTransforms, false, false, false);
	}

	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s WallGrid built %dx%d bricks (%d instances, with 0.5cm outlines)"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), Cols, Rows, Instances->GetInstanceCount());
}

bool AWallGrid::WorldPointToCell(const FVector& WorldPoint, int32& OutRow, int32& OutCol) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldPoint);
	const float TotalWidth = Cols * BrickWidth;
	OutRow = FMath::FloorToInt(Local.Z / BrickHeight);
	if (OutRow < 0 || OutRow >= Rows)
	{
		OutCol = -1;
		return false;
	}
	OutCol = FMath::FloorToInt((Local.Y - RowStagger(OutRow) + TotalWidth * 0.5f) / BrickWidth);
	return OutCol >= 0 && OutCol < Cols && OutRow >= 0 && OutRow < Rows;
}

bool AWallGrid::GetCellsAroundLocalPoint(float LocalY, float LocalZ, TArray<int32>& OutCells) const
{
	OutCells.Reset();
	const float TotalWidth = Cols * BrickWidth;
	const int32 CenterRow = FMath::FloorToInt(LocalZ / BrickHeight);
	if (CenterRow < 0 || CenterRow >= Rows)
	{
		return false;
	}
	const int32 CenterCol = FMath::FloorToInt((LocalY - RowStagger(CenterRow) + TotalWidth * 0.5f) / BrickWidth);
	if (CenterCol < 0 || CenterCol >= Cols || CenterRow < 0 || CenterRow >= Rows)
	{
		return false;
	}

	// Base shape = 3 bricks: the hit brick plus one vertical neighbour and one horizontal neighbour
	// (a T/corner cluster). Then randomly add 0..6 more bricks from the rest of the 3x3 block,
	// so the total hole size is random between 3 (T shape) and 9 (full 3x3 grid).
	auto TryAddCell = [&](int32 Row, int32 Col) -> bool
	{
		if (Row >= 0 && Row < Rows && Col >= 0 && Col < Cols)
		{
			OutCells.AddUnique(CellIndex(Row, Col));
			return true;
		}
		return false;
	};

	TryAddCell(CenterRow, CenterCol);

	// Pick one valid vertical neighbour (up or down) and one valid horizontal neighbour (left or right).
	int32 VertDir = 0;
	{
		int32 Options[2] = { -1, 1 };
		if (FMath::RandBool())
		{
			Swap(Options[0], Options[1]);
		}
		for (int32 i = 0; i < 2; ++i)
		{
			const int32 Row = CenterRow + Options[i];
			if (Row >= 0 && Row < Rows)
			{
				VertDir = Options[i];
				break;
			}
		}
	}
	int32 HorizDir = 0;
	{
		int32 Options[2] = { -1, 1 };
		if (FMath::RandBool())
		{
			Swap(Options[0], Options[1]);
		}
		for (int32 i = 0; i < 2; ++i)
		{
			const int32 Col = CenterCol + Options[i];
			if (Col >= 0 && Col < Cols)
			{
				HorizDir = Options[i];
				break;
			}
		}
	}
	if (VertDir != 0)
	{
		TryAddCell(CenterRow + VertDir, CenterCol);
	}
	if (HorizDir != 0)
	{
		TryAddCell(CenterRow, CenterCol + HorizDir);
	}

	// Grow the hole outward: each extra brick is randomly picked among 3x3 cells that are
	// orthogonally adjacent to an already-broken brick (keeps the hole contiguous).
	const int32 DesiredTotal = FMath::RandRange(3, 9);
	int32 ExtraCount = 0;
	while (OutCells.Num() < DesiredTotal && OutCells.Num() < 9)
	{
		TArray<int32> Frontier;
		static const int32 Adj[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
		for (int32 DR = -1; DR <= 1; ++DR)
		{
			for (int32 DC = -1; DC <= 1; ++DC)
			{
				const int32 Row = CenterRow + DR;
				const int32 Col = CenterCol + DC;
				if (Row < 0 || Row >= Rows || Col < 0 || Col >= Cols)
				{
					continue;
				}
				const int32 Cell = CellIndex(Row, Col);
				if (OutCells.Contains(Cell))
				{
					continue;
				}
				// Adjacent if any of its 4 orthogonal neighbours is already part of the hole.
				bool bAdjacent = false;
				for (const int32* Offset : Adj)
				{
					const int32 NRow = Row + Offset[0];
					const int32 NCol = Col + Offset[1];
					if (NRow >= 0 && NRow < Rows && NCol >= 0 && NCol < Cols && OutCells.Contains(CellIndex(NRow, NCol)))
					{
						bAdjacent = true;
						break;
					}
				}
				if (bAdjacent)
				{
					Frontier.Add(Cell);
				}
			}
		}
		if (Frontier.Num() == 0)
		{
			break;
		}
		const int32 Pick = Frontier[FMath::RandRange(0, Frontier.Num() - 1)];
		OutCells.Add(Pick);
		++ExtraCount;
	}

	UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Wall hit cell (row=%d, col=%d) -> %d cells (base %d + %d random adjacent)"),
		HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), CenterRow, CenterCol, OutCells.Num(), OutCells.Num() - ExtraCount, ExtraCount);
	return true;
}

bool AWallGrid::BreakAlongRay(const FVector& RayOrigin, const FVector& RayDir, TArray<int32>& OutCells) const
{
	OutCells.Reset();
	const FTransform& T = GetActorTransform();
	const FVector LocalOrigin = T.InverseTransformPosition(RayOrigin);
	const FVector LocalDir = T.InverseTransformVectorNoScale(RayDir);

	if (FMath::Abs(LocalDir.X) < 1e-4f)
	{
		return false;
	}

	const float TParam = -LocalOrigin.X / LocalDir.X;
	if (TParam <= 0.f)
	{
		return false;
	}

	const FVector HitLocal = LocalOrigin + LocalDir * TParam;
	return GetCellsAroundLocalPoint(HitLocal.Y, HitLocal.Z, OutCells);
}

float AWallGrid::GetRayWallDistance(const FVector& RayOrigin, const FVector& RayDir, float Fallback) const
{
	const FTransform& T = GetActorTransform();
	const FVector LocalOrigin = T.InverseTransformPosition(RayOrigin);
	const FVector LocalDir = T.InverseTransformVectorNoScale(RayDir);
	if (FMath::Abs(LocalDir.X) < 1e-4f)
	{
		return Fallback;
	}
	// The plane is at local X = 0.
	const float TParam = -LocalOrigin.X / LocalDir.X;
	return TParam > 0.f ? TParam : Fallback;
}

void AWallGrid::RefreshFromCells(const TArray<uint8>& Cells)
{
	const int32 Total = Cols * Rows;
	if (AppliedHidden.Num() != Total || VisibleTransforms.Num() != Total)
	{
		// Not built yet (should not normally happen, BeginPlay builds it).
		return;
	}

	int32 Changed = 0;
	int32 HiddenCount = 0;
	for (int32 Index = 0; Index < Total; ++Index)
	{
		const bool bShouldHide = Cells.IsValidIndex(Index) && Cells[Index] != 0;
		if (bShouldHide)
		{
			++HiddenCount;
		}
		if ((AppliedHidden[Index] != 0) != bShouldHide)
		{
			AppliedHidden[Index] = bShouldHide ? 1 : 0;
			SetCellHidden(Index, bShouldHide);
			++Changed;
		}
	}

	if (Changed > 0)
	{
		UE_LOG(LogMutiPlayerLearn, Log, TEXT("%s Wall refresh: hidden %d/%d cells (%d updated)"),
			HasAuthority() ? TEXT("[SERVER]") : TEXT("[CLIENT]"), HiddenCount, Total, Changed);
	}
}

void AWallGrid::SetCellHidden(int32 Index, bool bHide)
{
	if (!Instances || !VisibleTransforms.IsValidIndex(Index) || !HiddenTransforms.IsValidIndex(Index))
	{
		return;
	}

	const FTransform& NewTransform = bHide ? HiddenTransforms[Index] : VisibleTransforms[Index];
	Instances->UpdateInstanceTransform(Index, NewTransform, /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);

	if (OutlineInstances && VisibleOutlineTransforms.IsValidIndex(Index) && HiddenOutlineTransforms.IsValidIndex(Index))
	{
		const FTransform& NewOutline = bHide ? HiddenOutlineTransforms[Index] : VisibleOutlineTransforms[Index];
		OutlineInstances->UpdateInstanceTransform(Index, NewOutline, false, true, true);
	}
}

FVector AWallGrid::GetShooterSpot() const
{
	return GetActorTransform().TransformPosition(FVector(-DuelConst::ShooterDistance, 0.f, DuelConst::CharacterHalfHeight));
}

FVector AWallGrid::GetHiderWaitSpot() const
{
	return GetActorTransform().TransformPosition(FVector(DuelConst::HiderDistance, 0.f, DuelConst::CharacterHalfHeight));
}

FVector AWallGrid::GetHiderSpotAtLocalY(float LocalY) const
{
	return GetActorTransform().TransformPosition(FVector(DuelConst::HiderDistance, LocalY, DuelConst::CharacterHalfHeight));
}

FRotator AWallGrid::GetShooterViewRotation() const
{
	return FRotator(0.f, GetActorRotation().Yaw, 0.f);
}