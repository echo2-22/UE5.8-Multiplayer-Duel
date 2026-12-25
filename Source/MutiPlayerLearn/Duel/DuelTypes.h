#pragma once

#include "CoreMinimal.h"
#include "DuelTypes.generated.h"

UENUM(BlueprintType)
enum class EDuelMatchPhase : uint8
{
	Lobby,
	Hiding,
	Aiming,
	Resolving,
	GameOver
};

UENUM(BlueprintType)
enum class EDuelStance : uint8
{
	Stand,
	Crouch,
	LieSideLeft,
	LieSideRight
};

/** Layout / gameplay constants shared by server and clients (deterministic, no assets). */
namespace DuelConst
{
	constexpr int32 MaxPlayers = 2;
	// Brick wall: 60 x 50 bricks (10cm wide x 4cm high x 4cm thick, no gaps, staggered rows) => 600cm x 200cm wall.
	constexpr int32 WallCols = 60;
	constexpr int32 WallRows = 50;
	constexpr float BrickWidth = 10.f;      // along Y (horizontal brick length)
	constexpr float BrickHeight = 4.f;      // along Z (brick height)
	constexpr float BrickThickness = 4.f;   // along X (brick thickness/depth)
	constexpr float BrickRowStagger = 2.5f; // alternating rows shifted left/right by 2.5cm (brick-wall bond)
	constexpr float CharacterHalfHeight = 60.f;
	constexpr float EyeOffset = 50.f;
	constexpr float ShooterDistance = 450.f;
	constexpr float HiderDistance = 40.f;  // hider capsule centre distance from the wall plane
	constexpr float TraceLength = 3000.f;
	constexpr float AimSendInterval = 0.05f; // 20Hz
	constexpr float HiderStrafeSpeed = 150.f; // cm/s left/right while hiding / aiming
	constexpr float HidePrepDuration = 5.f;  // seconds the shooter stays blind while the hider repositions
	constexpr float ResolveDelay = 1.5f;
	constexpr float HeadRadius = 18.f;
	constexpr float BodyRadius = 35.f;
	constexpr int32 SmallUnlockShots = 6;    // bullet holes (total shots fired) needed to unlock Small
	constexpr int32 LieSideUnlockShots = 12; // bullet holes (total shots fired) needed to unlock LieSide
	constexpr float LieSideMinCenterZ = 30.f;  // lie-side capsule centre local Z range (wall bottom = 0)
	constexpr float LieSideMaxCenterZ = 170.f;
	constexpr float LieSideEdgeMarginY = 90.f; // lie-side body half-length + margin; keeps head/legs hidden behind the wall edges

	inline const FVector& DefaultWallLocation()
	{
		static const FVector Loc(0.f, 0.f, 2000.f);
		return Loc;
	}

	// Display names for the HUD (single source of truth: change the name here, every UI text follows).
	inline const TCHAR* const StanceNameStand = TEXT("Stand");
	inline const TCHAR* const StanceNameSmall = TEXT("Small");
	inline const TCHAR* const StanceNameLieSide = TEXT("LieSide");

	inline FString GetStanceDisplayName(EDuelStance Stance)
	{
		switch (Stance)
		{
		case EDuelStance::Crouch:      return StanceNameSmall;
		case EDuelStance::LieSideLeft: return FString::Printf(TEXT("%sL"), StanceNameLieSide);
		case EDuelStance::LieSideRight:return FString::Printf(TEXT("%sR"), StanceNameLieSide);
		case EDuelStance::Stand:
		default:                       return StanceNameStand;
		}
	}

	inline const FString& PhaseToString(EDuelMatchPhase Phase)
	{
		static const FString Lobby(TEXT("Lobby"));
		static const FString Hiding(TEXT("Hiding"));
		static const FString Aiming(TEXT("Aiming"));
		static const FString Resolving(TEXT("Resolving"));
		static const FString GameOver(TEXT("GameOver"));
		switch (Phase)
		{
		case EDuelMatchPhase::Lobby: return Lobby;
		case EDuelMatchPhase::Hiding: return Hiding;
		case EDuelMatchPhase::Aiming: return Aiming;
		case EDuelMatchPhase::Resolving: return Resolving;
		case EDuelMatchPhase::GameOver: return GameOver;
		default: return Lobby;
		}
	}
}