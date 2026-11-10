// Fill out your copyright notice in the Description page of Project Settings.

#include "DragonAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Dragon.h"

//
// Proxy
//

void FDragonAnimInstanceProxy::Sample(const FDragonAnimLayer& _Layer, FPoseContext& _Output)
{
	FAnimationPoseData PoseData(_Output);
	_Layer.Anim->GetAnimationPose(PoseData, FAnimExtractContext(static_cast<double>(_Layer.Time), false, FDeltaTimeRecord(), _Layer.bLoop));
}

bool FDragonAnimInstanceProxy::Evaluate(FPoseContext& _Output)
{
	if (!Current.Anim)
	{
		_Output.ResetToRefPose();
		return true;
	}

	if (!Previous.Anim || BlendAlpha >= 1.0f)
	{
		Sample(Current, _Output);
		return true;
	}

	FPoseContext CurrentPose(_Output);
	FPoseContext PreviousPose(_Output);
	Sample(Current, CurrentPose);
	Sample(Previous, PreviousPose);

	FAnimationPoseData CurrentData(CurrentPose);
	FAnimationPoseData PreviousData(PreviousPose);
	FAnimationPoseData OutputData(_Output);
	FAnimationRuntime::BlendTwoPosesTogether(CurrentData, PreviousData, BlendAlpha, OutputData);
	return true;
}

//
// Instance
//

FAnimInstanceProxy* UDragonAnimInstance::CreateAnimInstanceProxy()
{
	return new FDragonAnimInstanceProxy(this);
}

void UDragonAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* _Proxy)
{
	delete _Proxy;
}

void UDragonAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	Dragon = Cast<ADragon>(GetOwningActor());
	if (IsValid(Dragon))
	{
		LastAttackCounter = Dragon->GetAttackCounter();
	}
}

void UDragonAnimInstance::Play(UAnimSequence* _Anim, bool _bLoop)
{
	if (!_Anim)
	{
		return;
	}

	Previous = Current;
	Current.Anim = _Anim;
	Current.Time = 0.0f;
	Current.bLoop = _bLoop;

	const float BlendTime = IsValid(Dragon) ? Dragon->AnimBlendTime : 0.0f;
	BlendAlpha = (Previous.Anim && BlendTime > 0.0f) ? 0.0f : 1.0f;
}

void UDragonAnimInstance::Advance(FDragonAnimLayer& _Layer, float _DeltaSeconds)
{
	if (!_Layer.Anim)
	{
		return;
	}

	const float Length = _Layer.Anim->GetPlayLength();
	_Layer.Time += _DeltaSeconds;
	if (_Layer.bLoop && Length > 0.0f)
	{
		_Layer.Time = FMath::Fmod(_Layer.Time, Length);
	}
	else
	{
		_Layer.Time = FMath::Min(_Layer.Time, Length);
	}
}

bool UDragonAnimInstance::PassedFlapNotify(const UAnimSequence* _PreviousAnim, float _PreviousTime) const
{
	const UAnimSequence* Anim = Current.Anim;
	const FName NotifyName = Dragon->FlapNotifyName;
	if (!Anim || NotifyName.IsNone())
	{
		return false;
	}

	// The stretch of the clip covered this update, as (From, To]. A clip that
	// started this update, or restarted, covers its own start too. A loop that
	// wrapped covers its end and its start.
	const bool bSameClip = Anim == _PreviousAnim;
	const bool bWentBack = bSameClip && Current.Time < _PreviousTime;
	const bool bWrapped = bWentBack && Current.bLoop;
	const bool bFromStart = !bSameClip || (bWentBack && !Current.bLoop);

	const float From = bFromStart ? -1.0f : _PreviousTime;
	const float Length = Anim->GetPlayLength();

	for (const FAnimNotifyEvent& Notify : Anim->Notifies)
	{
		if (Notify.NotifyName != NotifyName)
		{
			continue;
		}

		const float TriggerTime = Notify.GetTriggerTime();
		const bool bPassed = bWrapped
			? (TriggerTime > From && TriggerTime <= Length) || TriggerTime <= Current.Time
			: TriggerTime > From && TriggerTime <= Current.Time;
		if (bPassed)
		{
			return true;
		}
	}
	return false;
}

void UDragonAnimInstance::NativeUpdateAnimation(float _DeltaSeconds)
{
	Super::NativeUpdateAnimation(_DeltaSeconds);

	if (!IsValid(Dragon) || Dragon->IsDead())
	{
		return;
	}

	const UAnimSequence* const PreviousAnim = Current.Anim;
	const float PreviousTime = Current.Time;

	const bool bHovering = Dragon->IsHovering();
	UAnimSequence* Loop = bHovering ? Dragon->HoverLoopAnim : Dragon->FlyLoopAnim;

	const uint8 AttackCounter = Dragon->GetAttackCounter();
	const bool bNewAttack = AttackCounter != LastAttackCounter;
	LastAttackCounter = AttackCounter;

	UAnimSequence* BreathAnim = Dragon->FlyAttackAnim;
	const bool bBreathing = Dragon->IsBreathing() && BreathAnim;
	const bool bBreathStarted = bBreathing && !bWasBreathing;
	bWasBreathing = bBreathing;

	if (bBreathStarted)
	{
		Play(BreathAnim, false);
		Current.Time = FMath::Min(Dragon->GetBreathElapsed(), Dragon->BreathMouthOpenTime);
	}
	else if (bBreathing && Current.Anim == BreathAnim)
	{
		// Held open below
	}
	else if (bNewAttack)
	{
		Play(bHovering ? Dragon->HoverAttackAnim : Dragon->FlyAttackAnim, false);
	}
	else if (!Current.Anim)
	{
		Play(Loop, true);
		BlendAlpha = 1.0f;
	}
	else if (Current.bLoop && Current.Anim != Loop)
	{
		const bool bSlowingIntoHover = bHovering && Current.Anim == Dragon->FlyLoopAnim && Dragon->FlyToHoverAnim;
		if (bSlowingIntoHover)
		{
			Play(Dragon->FlyToHoverAnim, false);
		}
		else
		{
			Play(Loop, true);
		}
	}
	else if (!Current.bLoop && Current.Time >= Current.Anim->GetPlayLength() - Dragon->AnimBlendTime)
	{
		Play(Loop, true);
	}

	Advance(Current, _DeltaSeconds);
	Advance(Previous, _DeltaSeconds);

	if (bBreathing && Current.Anim == BreathAnim)
	{
		Current.Time = FMath::Min(Current.Time, Dragon->BreathMouthOpenTime);
	}

	if (PassedFlapNotify(PreviousAnim, PreviousTime))
	{
		Dragon->PlayWingFlap();
	}

	if (BlendAlpha < 1.0f)
	{
		BlendAlpha = Dragon->AnimBlendTime > 0.0f ? FMath::Min(BlendAlpha + _DeltaSeconds / Dragon->AnimBlendTime, 1.0f) : 1.0f;
	}

	FDragonAnimInstanceProxy& Proxy = GetProxyOnGameThread<FDragonAnimInstanceProxy>();
	Proxy.Current = Current;
	Proxy.Previous = Previous;
	Proxy.BlendAlpha = BlendAlpha;
}
