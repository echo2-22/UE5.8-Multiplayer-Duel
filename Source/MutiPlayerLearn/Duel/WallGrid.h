#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Duel/DuelTypes.h"
#include "WallGrid.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * Brick wall built from an instanced static mesh (ISM) grid. Bricks have no collision; shots are resolved analytically.
 * Uses plain ISM (not HISM): the hierarchical cluster tree rebuilds asynchronously while instances are
 * added in bulk and caused the 6000-brick wall to flicker/disappear.
 * Actor origin = bottom-center of the wall, local +X points from shooter side to hider side.
 *
 * IMPORTANT: never use RemoveInstance() on the ISM (it swaps the last instance into the removed
 * slot and breaks logical indices). Hidden bricks are scaled to zero with UpdateInstanceTransform.
 */
UCLASS()
class MUTIPLAYERLEARN_API AWallGrid : public AActor
{
	GENERATED_BODY()

public:
	AWallGrid();

	UPROPERTY(EditAnywhere, Category = "Duel")
	int32 Cols = DuelConst::WallCols;

	UPROPERTY(EditAnywhere, Category = "Duel")
	int32 Rows = DuelConst::WallRows;

	UPROPERTY(EditAnywhere, Category = "Duel")
	float BrickWidth = DuelConst::BrickWidth;

	UPROPERTY(EditAnywhere, Category = "Duel")
	float BrickHeight = DuelConst::BrickHeight;

	UPROPERTY(EditAnywhere, Category = "Duel")
	float BrickThickness = DuelConst::BrickThickness;

	float GetWallWidth() const { return Cols * BrickWidth; }
	float GetWallHeight() const { return Rows * BrickHeight; }

	int32 GetCols() const { return Cols; }
	int32 GetRows() const { return Rows; }
	int32 GetTotalCells() const { return Cols * Rows; }

	/** Logical cell index = Row * Cols + Col. */
	int32 CellIndex(int32 Row, int32 Col) const { return Row * Cols + Col; }

	/** Convert a world-space point on the wall plane into (Row, Col). Returns false if outside the grid. */
	bool WorldPointToCell(const FVector& WorldPoint, int32& OutRow, int32& OutCol) const;

	/**
	 * Ray vs wall plane (local X = 0). Returns the hit cell plus its 4 orthogonal neighbours
	 * (up / down / left / right), clipped to the grid. Returns false if the ray misses the wall.
	 */
	bool BreakAlongRay(const FVector& RayOrigin, const FVector& RayDir, TArray<int32>& OutCells) const;

	/** Distance along the ray to the wall plane; Fallback if the ray does not hit the plane in front. */
	float GetRayWallDistance(const FVector& RayOrigin, const FVector& RayDir, float Fallback) const;

	/** Cross-shaped cells (center + up/down/left/right) around a wall-local point on the wall plane. */
	bool GetCellsAroundLocalPoint(float LocalY, float LocalZ, TArray<int32>& OutCells) const;

	/** Apply replicated BrokenCells to the HISM instances. Diffs against the last applied state. */
	void RefreshFromCells(const TArray<uint8>& Cells);

	// ---- Arena layout derived from this actor's transform ----
	FVector GetShooterSpot() const;
	FVector GetHiderWaitSpot() const;
	FVector GetHiderSpotAtLocalY(float LocalY) const;
	float GetMaxHiderLocalY() const { return GetWallWidth() * 0.5f - DuelConst::BodyRadius; }
	FRotator GetShooterViewRotation() const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UInstancedStaticMeshComponent> Instances;

	/** Slightly larger black backing cubes so every brick shows a 0.5cm black outline. */
	UPROPERTY(VisibleAnywhere, Category = "Duel")
	TObjectPtr<UInstancedStaticMeshComponent> OutlineInstances;

	void BuildGrid();
	void SetCellHidden(int32 CellIndex, bool bHide);

	TArray<FTransform> VisibleTransforms;
	TArray<FTransform> HiddenTransforms;
	TArray<FTransform> VisibleOutlineTransforms;
	TArray<FTransform> HiddenOutlineTransforms;
	TArray<uint8> AppliedHidden;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BrickMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> OutlineMID;
};