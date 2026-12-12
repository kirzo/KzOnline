// Copyright 2026 kirzo

#include "KzRemoteMovePlayback.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/ScopedMovementUpdate.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace KzRemoteMoves
{
	/** Times the pace of the player's time at which what is kept past twice BufferTime is played back, to catch up. */
	constexpr float CatchUpRate = 1.1f;

	/** cm/s past which a move ends too far from the last for the character to have gone there: it is not led there, it jumps when made. */
	constexpr float TeleportSpeed = 10000.0f;

	/** Whether a server has this character moved by a player on another machine. */
	static bool IsMovedByRemotePlayer(const UCharacterMovementComponent& Movement)
	{
		const ACharacter* Character = Movement.GetCharacterOwner();
		return Character && Character->GetLocalRole() == ROLE_Authority && Character->GetRemoteRole() == ROLE_AutonomousProxy;
	}

	/** Seconds of the player's time from the last move made to that timestamp. */
	static float GetTimeAhead(const UCharacterMovementComponent& Movement, float TimeStamp)
	{
		// The player's clock starts over every few minutes, and a timestamp from after that reads as long before
		const float Ahead = TimeStamp - Movement.GetPredictionData_Server_Character()->CurrentClientTimeStamp;
		return Ahead < -0.5f * Movement.MinTimeBetweenTimeStampResets ? Ahead + Movement.MinTimeBetweenTimeStampResets : Ahead;
	}
}

void FKzRemoteMovePlayback::SetUp(UCharacterMovementComponent& Movement)
{
	// Its capsule led evenly, a remote player's character has nothing for a host to smooth in where its mesh goes: smoothed, the mesh
	// only trails the capsule, and whatever is in its hand with it. How it turns still comes a move at a time.
	Movement.ListenServerNetworkSimulatedSmoothLocationTime = 0.0f;
	Movement.ListenServerNetworkSimulatedSmoothRotationTime = Movement.NetworkSimulatedSmoothRotationTime;
}

void FKzRemoteMovePlayback::Tick(UCharacterMovementComponent& Movement, float DeltaTime, TFunctionRef<void(const FCharacterNetworkMoveDataContainer&)> MakeMoves)
{
	const bool bRemote = KzRemoteMoves::IsMovedByRemotePlayer(Movement);
	ACharacter* Character = Movement.GetCharacterOwner();

	// Ahead of the mesh's own tick, which poses it only if this lets it: possessed by a remote player, the engine leaves that to the moves
	if (USkeletalMeshComponent* Mesh = bRemote && Movement.IsNetMode(NM_ListenServer) ? Character->GetMesh() : nullptr)
	{
		Mesh->bOnlyAllowAutonomousTickPose = Character->IsPlayingRootMotion();
	}

	if (bRemote && Movement.HasValidData())
	{
		Play(Movement, DeltaTime, MakeMoves);
	}
	else
	{
		BufferedMoves.Reset();
		LedOffset = FVector::ZeroVector;
	}
}

bool FKzRemoteMovePlayback::KeepMoves(const UCharacterMovementComponent& Movement, const FCharacterNetworkMoveDataContainer& MoveDataContainer)
{
	// Turned off with some still kept, the ones that come go behind them
	const FCharacterNetworkMoveData* NewMove = MoveDataContainer.GetNewMoveData();
	const UWorld* World = Movement.GetWorld();
	if (!NewMove || !World || (BufferTime <= 0.0f && BufferedMoves.IsEmpty()))
	{
		return false;
	}

	// The bases as weak pointers, or none: the container the moves come in keeps whatever the last ones left in it
	FBufferedMoves& Buffered = BufferedMoves.AddDefaulted_GetRef();
	Buffered.NewMove = *NewMove;
	Buffered.Base = NewMove->MovementBasePhysicsObjectOwner;
	Buffered.bHadBase = NewMove->MovementBasePhysicsObjectOwner != nullptr;
	Buffered.NewMove.MovementBasePhysicsObjectOwner = nullptr;
	if (MoveDataContainer.bHasPendingMove && MoveDataContainer.GetPendingMoveData())
	{
		Buffered.PendingMove = *MoveDataContainer.GetPendingMoveData();
		Buffered.PendingMove.MovementBasePhysicsObjectOwner = nullptr;
		Buffered.bHasPendingMove = true;
	}
	if (MoveDataContainer.bHasOldMove && MoveDataContainer.GetOldMoveData())
	{
		Buffered.OldMove = *MoveDataContainer.GetOldMoveData();
		Buffered.OldMove.MovementBasePhysicsObjectOwner = nullptr;
		Buffered.bHasOldMove = true;
	}
	Buffered.bIsDualHybridRootMotionMove = MoveDataContainer.bIsDualHybridRootMotionMove;
	Buffered.bDisableCombinedScopedMove = MoveDataContainer.bDisableCombinedScopedMove;
	Buffered.Arrival = World->GetTimeSeconds();
	LastBufferedTimeStamp = NewMove->TimeStamp;
	return true;
}

bool FKzRemoteMovePlayback::PosesByMoves(const UCharacterMovementComponent& Movement)
{
	const ACharacter* Character = Movement.GetCharacterOwner();
	return !KzRemoteMoves::IsMovedByRemotePlayer(Movement) || !Movement.IsNetMode(NM_ListenServer) || Character->IsPlayingRootMotion();
}

void FKzRemoteMovePlayback::Play(UCharacterMovementComponent& Movement, float DeltaTime, TFunctionRef<void(const FCharacterNetworkMoveDataContainer&)> MakeMoves)
{
	if (BufferedMoves.IsEmpty())
	{
		// Run dry: the next to come are kept their while before any is made, or it would run dry at every gap
		bFilling = true;
		MoveCredit = 0.0f;
		return;
	}

	// Full enough, or what there is has waited as long: a player standing still sends too little to ever fill it
	const float Kept = KzRemoteMoves::GetTimeAhead(Movement, LastBufferedTimeStamp) - MoveCredit;
	if (bFilling && Kept < BufferTime && Movement.GetWorld()->GetTimeSeconds() - BufferedMoves[0].Arrival < BufferTime)
	{
		return;
	}
	bFilling = false;

	// One change of place for all this does to the capsule, with what overlaps it where it ends
	USceneComponent* Capsule = Movement.UpdatedComponent;
	FScopedMovementUpdate ScopedUpdate(Capsule, EScopedUpdate::DeferredUpdates);

	// The engine makes a move from where the last one left the character, not from where this led it on since
	if (!LedOffset.IsZero())
	{
		Capsule->SetWorldLocation(Capsule->GetComponentLocation() - LedOffset, false);
		LedOffset = FVector::ZeroVector;
	}

	// As much of the player's time as has gone by here, however its moves came. With more kept than it takes, as after a hitch, the
	// player is only later for it: a little faster until it is not.
	MoveCredit += DeltaTime * (Kept > 2.0f * BufferTime + DeltaTime ? KzRemoteMoves::CatchUpRate : 1.0f);

	// The moves that time has reached. One further off than a move may take is the first, or what follows a silence: the engine
	// makes it short and goes on from its end, and so does this.
	const float MaxDuration = Movement.GetPredictionData_Server_Character()->MaxMoveDeltaTime;
	while (!BufferedMoves.IsEmpty())
	{
		const float Ahead = KzRemoteMoves::GetTimeAhead(Movement, BufferedMoves[0].NewMove.TimeStamp);
		const bool bGap = Ahead > MaxDuration;
		if (!bGap && MoveCredit < Ahead)
		{
			break;
		}

		const FBufferedMoves Moves = BufferedMoves[0];
		BufferedMoves.RemoveAt(0);
		MoveCredit = bGap ? 0.0f : MoveCredit - FMath::Max(Ahead, 0.0f);

		// Its place was told from a base that is gone: read from the world it would send the character anywhere
		if (!Moves.bHadBase || Moves.Base.IsValid())
		{
			FCharacterNetworkMoveDataContainer Container;
			*Container.GetNewMoveData() = Moves.NewMove;
			Container.GetNewMoveData()->MovementBasePhysicsObjectOwner = Moves.Base.Get();
			if (Moves.bHasPendingMove)
			{
				*Container.GetPendingMoveData() = Moves.PendingMove;
			}
			if (Moves.bHasOldMove)
			{
				*Container.GetOldMoveData() = Moves.OldMove;
			}
			Container.bHasPendingMove = Moves.bHasPendingMove;
			Container.bIsDualHybridRootMotionMove = Moves.bIsDualHybridRootMotionMove;
			Container.bHasOldMove = Moves.bHasOldMove;
			Container.bDisableCombinedScopedMove = Moves.bDisableCombinedScopedMove;
			MakeMoves(Container);
		}

		// A move can end the character
		if (!Movement.HasValidData())
		{
			return;
		}
	}

	// And on to the next, as far along it as the time left over: where the player had the character then, which is what the server
	// goes by, so the capsule goes the way the player went and at its speed, not by whole moves, which never last what a frame does.
	if (BufferedMoves.IsEmpty() || MoveCredit <= 0.0f || !Movement.bServerAcceptClientAuthoritativePosition)
	{
		return;
	}

	// As the engine reads it: from what it stands on if that moves, from the world if not
	const FBufferedMoves& Next = BufferedMoves[0];
	const FMovementBaseInterfaceData Base = MovementBaseUtility::GetMovementBaseDataFromPhysicsOwner(Next.Base.Get());
	FVector To = FRepMovement::RebaseOntoLocalOrigin(Next.NewMove.Location, &Movement);
	if ((Next.bHadBase && !Next.Base.IsValid()) || (MovementBaseUtility::UseRelativeLocation(&Base) && !MovementBaseUtility::TransformLocationToWorld(&Base, Next.NewMove.MovementBaseBoneName, Next.NewMove.Location, To)))
	{
		return;
	}

	const float Ahead = KzRemoteMoves::GetTimeAhead(Movement, Next.NewMove.TimeStamp);
	const FVector From = Capsule->GetComponentLocation();
	const FVector Way = To - From;
	if (Ahead > UE_KINDA_SMALL_NUMBER && Way.SizeSquared() < FMath::Square(KzRemoteMoves::TeleportSpeed * Ahead))
	{
		LedOffset = Way * FMath::Min(MoveCredit / Ahead, 1.0f);
		Capsule->SetWorldLocation(From + LedOffset, false);

		// How fast the player really has it go: held back by something the engine does not move it by, the engine, which only knows
		// the input, had it running on the spot
		Movement.Velocity = Way / Ahead;
	}
}