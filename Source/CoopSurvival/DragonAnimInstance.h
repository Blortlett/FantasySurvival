// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"

#include "DragonAnimInstance.generated.h"

class ADragon;
class UAnimSequence;

// One animation being played: which, how far in, and whether it wraps
struct FDragonAnimLayer
{
	TObjectPtr<UAnimSequence> Anim = nullptr;
	float Time = 0.0f;
	bool bLoop = true;
};

// Samples the current animation and, while a crossfade runs, the previous one,
// and blends them. Runs wherever the engine evaluates poses, off a snapshot the
// game thread hands it each update.
struct FDragonAnimInstanceProxy : public FAnimInstanceProxy
{
	FDragonAnimInstanceProxy() = default;
	explicit FDragonAnimInstanceProxy(UAnimInstance* _Instance) : FAnimInstanceProxy(_Instance) {}

	virtual bool Evaluate(FPoseContext& _Output) override;

	FDragonAnimLayer Current;
	FDragonAnimLayer Previous;

	// Weight of Current, 1 once the crossfade is done
	float BlendAlpha = 1.0f;

private:
	static void Sample(const FDragonAnimLayer& _Layer, FPoseContext& _Output);
};

/**
 * The dragon's animation, chosen in code rather than in an Anim Blueprint.
 *
 * The dragon flies a loop or hovers in place, and attacks in either. Which of
 * those it is doing is read off the pawn on every machine: hovering from its
 * speed, attacks from ADragon::GetAttackCounter. Every change crossfades over
 * the dragon's AnimBlendTime. Slowing into a hover plays FlyToHoverAnim first,
 * and an attack plays once before falling back to the loop for the pose the
 * dragon is in.
 *
 * A fire breath (ADragon::IsBreathing) plays FlyAttackAnim up to the dragon's
 * BreathMouthOpenTime and holds it there, mouth open, until the breath ends,
 * then plays the rest. Joining mid-breath starts at however far the breath
 * has got, so the mouth is already open.
 *
 * Each update that carries the current clip past a notify named the dragon's
 * FlapNotifyName plays a wing flap (ADragon::PlayWingFlap). Clips are sampled
 * here rather than by an asset player, so notifies never fire on their own;
 * they are read as markers instead.
 *
 * The clips themselves are set on the dragon's Blueprint.
 */
UCLASS()
class COOPSURVIVAL_API UDragonAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float _DeltaSeconds) override;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* _Proxy) override;

private:
	UPROPERTY()
	TObjectPtr<ADragon> Dragon;

	FDragonAnimLayer Current;
	FDragonAnimLayer Previous;
	float BlendAlpha = 1.0f;

	uint8 LastAttackCounter = 0;
	bool bWasBreathing = false;

	void Play(UAnimSequence* _Anim, bool _bLoop);

	static void Advance(FDragonAnimLayer& _Layer, float _DeltaSeconds);

	// True if the current clip passed a flap notify since it was at
	// _PreviousTime in _PreviousAnim
	bool PassedFlapNotify(const UAnimSequence* _PreviousAnim, float _PreviousTime) const;
};
