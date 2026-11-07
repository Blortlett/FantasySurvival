// Fill out your copyright notice in the Description page of Project Settings.


#include "SurvivalGameMode.h"

#include "GameFramework/CheatManagerDefines.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool ASurvivalGameMode::AllowCheats(APlayerController* _Player)
{
	if (Super::AllowCheats(_Player)) { return true; }

#if UE_WITH_CHEAT_MANAGER
	// Read from the server's own command line, which no client can reach
	static const bool bAllowDevMode = FParse::Param(FCommandLine::Get(), TEXT("AllowDevMode"));
	return bAllowDevMode;
#else
	return false;
#endif
}
