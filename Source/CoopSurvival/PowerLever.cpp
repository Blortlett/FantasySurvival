#include "PowerLever.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "QuestComponent.h"

APowerLever::APowerLever()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;

    LeverRoot = CreateDefaultSubobject<USceneComponent>(TEXT("LeverRoot"));
    SetRootComponent(LeverRoot);

    LeverMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeverMesh"));
    LeverMesh->SetupAttachment(LeverRoot);

    // The interact trace runs on ECC_Visibility, as every trace in this project
    // does, so the mesh has to block it or the player cannot point at the lever.
    LeverMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    LeverMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

    LeverMesh->SetMobility(EComponentMobility::Movable);

    // On the base, so moving the base in the Blueprint carries the handle with
    // it and the two never come apart.
    HandleMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("HandleMesh"));
    HandleMesh->SetupAttachment(LeverMesh);

    // The handle is the part that sticks out, so it is what the player ends up
    // pointing at. Blocking Visibility takes a physics asset on the skeletal
    // mesh — without one the trace passes through to the base behind it.
    HandleMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    HandleMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void APowerLever::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(APowerLever, bIsPulled);
}

void APowerLever::OnInteract_Implementation(AActor* _Instigator)
{
    if (!HasAuthority()) { return; }

    // One shot. Two players pressing in the same second is one throw, and the
    // event is reported once.
    if (bIsPulled) { return; }

    bIsPulled = true;
    ApplyPulledState();

    if (PulledEventTag.IsValid())
    {
        UQuestComponent::ReportQuestEvent(this, PulledEventTag);
    }

    // Reported first, so a chapter waiting on the tag ticks its goal before the
    // line is closed over the top of it
    if (bEndsGameOnPull)
    {
        UQuestComponent::CompleteQuestLine(this);
    }
}

void APowerLever::OnRep_IsPulled()
{
    ApplyPulledState();
}

void APowerLever::ApplyPulledState()
{
    PlayPullAnimation();
    OnLeverPulled();
    OnPulled.Broadcast();
}

void APowerLever::PlayPullAnimation()
{
    // No sequence means the handle is driven by an anim blueprint reading
    // IsPulled(), and playing a single node here would fight it.
    if (!PullAnimation) { return; }

    HandleMesh->PlayAnimation(PullAnimation, false);

    // A client that joins after the lever was thrown receives bIsPulled on the
    // first replication, which lands before BeginPlay. It missed the throw, so
    // the handle skips to the last frame and holds there.
    if (!HasActorBegunPlay())
    {
        HandleMesh->SetPosition(PullAnimation->GetPlayLength(), false);
        HandleMesh->Stop();
    }
}
