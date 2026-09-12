// Fill out your copyright notice in the Description page of Project Settings.


#include "BarrierHighlightManager.h"

#include "Components/BrushComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/BlockingVolume.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/ConstructorHelpers.h"

namespace BarrierParams
{
	// Every one of these has to exist in the collection under exactly this name.
	// A mismatch is silent from the game's side: the wall simply never lights.
	static const FName PlayerLocation(TEXT("PlayerLocation"));
	static const FName BarrierColor(TEXT("BarrierColor"));
	static const FName HighlightRadius(TEXT("HighlightRadius"));
	static const FName MaxOpacity(TEXT("MaxOpacity"));
	static const FName FalloffPower(TEXT("FalloffPower"));
	static const FName EmissiveBoost(TEXT("EmissiveBoost"));
}

ABarrierHighlightManager::ABarrierHighlightManager()
{
	PrimaryActorTick.bCanEverTick = true;

	// After movement and after the camera has been brought up to date, so the
	// point the glow centres on is where the player is now rather than where
	// they were at the top of the frame. Reading it in PrePhysics races the
	// character's own tick and costs a frame of lag against fast strafing.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	// Cosmetic, and driven by whoever is at this machine's keyboard. There is
	// nothing here for the server to tell anyone about.
	bReplicates = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("BarrierRoot"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		BarrierMesh = CubeFinder.Object;
	}
}

void ABarrierHighlightManager::BeginPlay()
{
	Super::BeginPlay();

	// A dedicated server draws nothing and has no view point to centre a glow
	// on, so the boxes would be geometry nobody ever renders.
	if (IsNetMode(NM_DedicatedServer))
	{
		SetActorTickEnabled(false);
		return;
	}

	ValidateSetup();

	BuildBarrierMeshes();

	// The collection starts every parameter at whatever the asset defaults to,
	// and (0,0,0) is a real position that may well be inside the play area. One
	// push before the first frame renders puts the player somewhere harmless.
	PushMaterialParameters(GetLocalViewLocation());
}

void ABarrierHighlightManager::Tick(float _DeltaTime)
{
	Super::Tick(_DeltaTime);

	const FVector ViewLocation = GetLocalViewLocation();

	PushMaterialParameters(ViewLocation);
	UpdateBarrierVisibility(ViewLocation);
}

void ABarrierHighlightManager::BuildBarrierMeshes()
{
	if (!IsValid(BarrierMesh)) { return; }

	int32 VolumeCount = 0;

	for (TActorIterator<ABlockingVolume> It(GetWorld()); It; ++It)
	{
		const ABlockingVolume* Volume = *It;
		if (!IsValid(Volume)) { continue; }

		// An empty tag means "wrap everything", so the common case needs no
		// tagging in the level at all
		if (!VolumeTag.IsNone() && !Volume->ActorHasTag(VolumeTag)) { continue; }

		++VolumeCount;
		AddBarrierMesh(Volume);
	}

	if (VolumeCount == 0)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("BarrierHighlightManager '%s' found no BlockingVolumes to wrap%s. The invisible walls ")
			TEXT("will stay invisible."),
			*GetName(),
			VolumeTag.IsNone() ? TEXT("") : *FString::Printf(TEXT(" carrying the tag '%s'"), *VolumeTag.ToString()));
	}
}

void ABarrierHighlightManager::AddBarrierMesh(const ABlockingVolume* _Volume)
{
	const UBrushComponent* Brush = _Volume->GetBrushComponent();
	if (!IsValid(Brush)) { return; }

	// Measured in the brush's own space, before the actor's transform, so a
	// volume whose pivot was dragged off to one side still gets a box centred on
	// the geometry instead of on the pivot.
	const FBoxSphereBounds LocalBounds = Brush->CalcBounds(FTransform::Identity);
	if (LocalBounds.BoxExtent.IsNearlyZero()) { return; }

	// Worked out from the mesh rather than assuming the engine cube's 100 units,
	// so swapping BarrierMesh for something else still fits.
	const FVector MeshExtent = BarrierMesh->GetBounds().BoxExtent;
	if (MeshExtent.GetMin() <= UE_KINDA_SMALL_NUMBER)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("BarrierHighlightManager '%s': BarrierMesh '%s' is flat on at least one axis, so it ")
			TEXT("cannot be scaled to fit a volume."),
			*GetName(), *GetNameSafe(BarrierMesh));
		return;
	}

	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);

	// Mobility has to be settled before registration — a component that
	// registers Static and is then transformed warns and, in a cooked build,
	// does not move.
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(BarrierMesh);
	Mesh->SetMaterial(0, BarrierMaterial);

	// The volume already blocks. This box exists to be looked at, and giving it
	// collision would put a second surface in front of every interaction trace
	// and every projectile.
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->bReceivesDecals = false;

	Mesh->SetupAttachment(GetRootComponent());
	Mesh->RegisterComponent();
	AddInstanceComponent(Mesh);

	const FTransform VolumeTransform = _Volume->GetActorTransform();

	// TransformPosition already folds in the volume's scale, so the location is
	// complete; the scale below only has to carry the volume's own on top of the
	// mesh-to-brush ratio, because the extent it divides is pre-scale.
	FTransform BoxTransform;
	BoxTransform.SetLocation(VolumeTransform.TransformPosition(LocalBounds.Origin));
	BoxTransform.SetRotation(VolumeTransform.GetRotation());
	BoxTransform.SetScale3D(VolumeTransform.GetScale3D() * (LocalBounds.BoxExtent / MeshExtent));

	Mesh->SetWorldTransform(BoxTransform);

	BarrierMeshes.Add(Mesh);
}

FVector ABarrierHighlightManager::GetLocalViewLocation() const
{
	// Index 0 is the local controller on a client and the listen server's own on
	// a host, which in both cases is the player whose walls these are
	if (const APlayerController* LocalController = GetWorld()->GetFirstPlayerController())
	{
		FVector ViewLocation = FVector::ZeroVector;
		FRotator ViewRotation = FRotator::ZeroRotator;
		LocalController->GetPlayerViewPoint(ViewLocation, ViewRotation);

		return ViewLocation;
	}

	// Between travel and possession there is nobody to measure from. Somewhere
	// no level reaches leaves every pixel further than HighlightRadius, which
	// the material reads as fully faded out.
	return FVector(0.0f, 0.0f, -1.0e7f);
}

void ABarrierHighlightManager::PushMaterialParameters(const FVector& _ViewLocation)
{
	if (!IsValid(ParameterCollection)) { return; }

	UWorld* World = GetWorld();

	// The tuning values only change when someone drags a slider, but a
	// collection write is a handful of floats into one uniform buffer — cheap
	// enough that pushing the lot every frame is worth not having to catch edits
	UKismetMaterialLibrary::SetVectorParameterValue(World, ParameterCollection, BarrierParams::PlayerLocation,
		FLinearColor(_ViewLocation));
	UKismetMaterialLibrary::SetVectorParameterValue(World, ParameterCollection, BarrierParams::BarrierColor,
		BarrierColor);
	UKismetMaterialLibrary::SetScalarParameterValue(World, ParameterCollection, BarrierParams::HighlightRadius,
		HighlightRadius);
	UKismetMaterialLibrary::SetScalarParameterValue(World, ParameterCollection, BarrierParams::MaxOpacity,
		MaxOpacity);
	UKismetMaterialLibrary::SetScalarParameterValue(World, ParameterCollection, BarrierParams::FalloffPower,
		FalloffPower);
	UKismetMaterialLibrary::SetScalarParameterValue(World, ParameterCollection, BarrierParams::EmissiveBoost,
		EmissiveBoost);
}

void ABarrierHighlightManager::UpdateBarrierVisibility(const FVector& _ViewLocation)
{
	const float CullDistanceSquared = FMath::Square(HighlightRadius + CullPadding);

	for (const TObjectPtr<UStaticMeshComponent>& Mesh : BarrierMeshes)
	{
		if (!IsValid(Mesh)) { continue; }

		// Distance to the box, not to its origin: these walls are long, and the
		// middle of one can be most of the level away while the end the player
		// is pressed against is not.
		const double DistanceSquared = Mesh->Bounds.GetBox().ComputeSquaredDistanceToPoint(_ViewLocation);

		Mesh->SetVisibility(DistanceSquared <= CullDistanceSquared);
	}
}

void ABarrierHighlightManager::ValidateSetup() const
{
	// Each of these ends with walls that are still invisible, which looks
	// exactly like the material being wrong rather than an empty slot

	if (!IsValid(ParameterCollection))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("BarrierHighlightManager '%s' has no ParameterCollection set, so the player's position ")
			TEXT("never reaches the material and the walls cannot light up."),
			*GetName());
	}

	if (!IsValid(BarrierMaterial))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("BarrierHighlightManager '%s' has no BarrierMaterial set. The boxes will be built wearing ")
			TEXT("the default material."),
			*GetName());
	}

	if (!IsValid(BarrierMesh))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("BarrierHighlightManager '%s' has no BarrierMesh set, so there is no shape to cut the ")
			TEXT("walls from and none will be built."),
			*GetName());
	}
}
