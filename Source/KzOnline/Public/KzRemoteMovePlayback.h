// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementReplication.h"
#include "KzRemoteMovePlayback.generated.h"

class UCharacterMovementComponent;
class UPrimitiveComponent;

/**
 * What a server does with the character of a player on another machine, whose moves come by fits with any jitter, two in a frame
 * and none in the next, and the engine makes each as it comes:
 * - It keeps a little of them ahead (BufferTime) and plays the player's time back at the pace it goes by here: each move is made
 *   once that time reaches it, and in between the capsule is led on to where the next one says the player had it. So it goes
 *   evenly along the way the player went, with all that goes by it. That takes a server that goes by where the player says the
 *   character is (bServerAcceptClientAuthoritativePosition): one that does not gets the moves evenly, whole.
 * - On a host it has the mesh posed once a frame, where it is drawn, as a client has everyone else's. The engine poses it once for
 *   each move, with that move's time and ahead of what places the mesh: enough for an animation that only plays, not for one
 *   that goes by where the mesh is in the world.
 *
 * The engine only lets moves be held back, and the pose kept off them, from inside a movement component, so this is for one to
 * host. It keeps one as an EditDefaultsOnly property and passes four calls on to it:
 * - from its constructor, SetUp(*this);
 * - from TickComponent, ahead of Super, Tick(*this, DeltaTime, ...) with a lambda that calls Super::ServerMove_HandleMoveData;
 * - from ServerMove_HandleMoveData, KeepMoves(*this, MoveDataContainer), and Super only if it says false;
 * - from TickCharacterPose, Super only if PosesByMoves(*this).
 */
USTRUCT()
struct KZONLINE_API FKzRemoteMovePlayback
{
	GENERATED_BODY()

	/**
	 * Seconds of a remote player's moves a server keeps ahead of making them. It has that player that much later, so no more than the
	 * jitter it has to cover: run dry, the character stops for this long while it fills again. 0 makes each move as it comes.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Remote Moves", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float BufferTime = 0.05f;

	/** Leaves the engine's own smoothing of a remote player's mesh on a host as this wants it. */
	static void SetUp(UCharacterMovementComponent& Movement);

	/** Plays back as much of the player's time as has gone by. MakeMoves has the engine make the moves of a container, as Super::ServerMove_HandleMoveData does. */
	void Tick(UCharacterMovementComponent& Movement, float DeltaTime, TFunctionRef<void(const FCharacterNetworkMoveDataContainer&)> MakeMoves);

	/** Keeps the moves a ServerMovePacked brought to play them back. False: it keeps none, and the engine is to make them now. */
	bool KeepMoves(const UCharacterMovementComponent& Movement, const FCharacterNetworkMoveDataContainer& MoveDataContainer);

	/** Whether the moves are to pose the mesh, as the engine has them do: not those of a remote player on a host, but for root motion, which is taken from the pose of the move it goes into. */
	static bool PosesByMoves(const UCharacterMovementComponent& Movement);

private:
	/** The moves one ServerMovePacked brought: the newest, the one before it of a dual move and an old one sent again. */
	struct FBufferedMoves
	{
		FCharacterNetworkMoveData NewMove;
		FCharacterNetworkMoveData PendingMove;
		FCharacterNetworkMoveData OldMove;

		/** What the newest move is based on, kept apart: it may be gone by the time the move is made. */
		TWeakObjectPtr<UPrimitiveComponent> Base;

		bool bHadBase = false;
		bool bHasPendingMove = false;
		bool bIsDualHybridRootMotionMove = false;
		bool bHasOldMove = false;
		bool bDisableCombinedScopedMove = false;

		/** World time it came at. */
		double Arrival = 0.0;
	};

	/** Makes the kept moves the player's time has reached and leads the capsule on to the next. */
	void Play(UCharacterMovementComponent& Movement, float DeltaTime, TFunctionRef<void(const FCharacterNetworkMoveDataContainer&)> MakeMoves);

	TArray<FBufferedMoves> BufferedMoves;

	/** Seconds of the player's time played back past the last move made, into the next. */
	float MoveCredit = 0.0f;

	/** Timestamp of the newest move kept. */
	float LastBufferedTimeStamp = 0.0f;

	/** How far the capsule has been led on from where the last move made left it. */
	FVector LedOffset = FVector::ZeroVector;

	/** Run dry, or yet to begin: nothing is played back until BufferTime of moves is kept again. */
	bool bFilling = true;
};