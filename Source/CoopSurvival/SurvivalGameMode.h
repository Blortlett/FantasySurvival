// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SurvivalGameMode.generated.h"

/**
 * The in-game game mode.
 *
 * AllowCheats is the server's single answer to "may this player use dev
 * tools" (Docs/DevModePlan.md). The engine allows them in the editor and in
 * standalone; on top of that, a packaged server allows them only when it was
 * launched with -AllowDevMode. Shipping builds compile the dev tools out
 * entirely, so this never matters there.
 */
UCLASS()
class COOPSURVIVAL_API ASurvivalGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	virtual bool AllowCheats(APlayerController* _Player) override;
};
