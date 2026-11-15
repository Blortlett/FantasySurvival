// Shared weather types used by the replicated game state and player visuals.

#pragma once

#include "CoreMinimal.h"
#include "WeatherTypes.generated.h"

UENUM(BlueprintType)
enum class EWeatherType : uint8
{
	Clear,
	Rain,
	Snow
};
