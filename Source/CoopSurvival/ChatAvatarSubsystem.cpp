// Fill out your copyright notice in the Description page of Project Settings.


#include "ChatAvatarSubsystem.h"

#include "ChatSettings.h"

#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "OnlineSubsystemNames.h"

THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

bool UChatAvatarSubsystem::ShouldCreateSubsystem(UObject* _Outer) const
{
	// A dedicated server has no screen to show an avatar on, and no Steam
	// client API to ask for one
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(_Outer);
}

void UChatAvatarSubsystem::Deinitialize()
{
	if (UGameInstance* GameInstance = GetGameInstance())
	{
		GameInstance->GetTimerManager().ClearTimer(PollTimer);
	}

	Super::Deinitialize();
}

bool UChatAvatarSubsystem::GetSteamId64(const FUniqueNetIdRepl& _Id, uint64& _OutSteamId)
{
	if (!_Id.IsValid() || _Id->GetType() != STEAM_SUBSYSTEM || _Id->GetSize() != sizeof(uint64)) { return false; }

	FMemory::Memcpy(&_OutSteamId, _Id->GetBytes(), sizeof(uint64));
	return true;
}

UTexture2D* UChatAvatarSubsystem::FindOrRequestAvatar(const FUniqueNetIdRepl& _Id)
{
	uint64 SteamId = 0;
	if (!GetSteamId64(_Id, SteamId)) { return nullptr; }

	if (TObjectPtr<UTexture2D>* Cached = Avatars.Find(SteamId))
	{
		return *Cached;
	}

	if (GivenUp.Contains(SteamId) || Pending.Contains(SteamId)) { return nullptr; }

	ISteamFriends* Friends = SteamFriends();
	if (Friends == nullptr) { return nullptr; }

	// For anyone who isn't a friend Steam knows nothing until asked. False
	// means it already has what it needs, in which case the avatar may be
	// ready right now.
	Friends->RequestUserInformation(CSteamID(SteamId), /*bRequireNameOnly=*/ false);

	if (UTexture2D* Avatar = TryBuildAvatar(SteamId))
	{
		return Avatar;
	}

	Pending.Add(SteamId, FPlatformTime::Seconds());

	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance != nullptr && !GameInstance->GetTimerManager().IsTimerActive(PollTimer))
	{
		GameInstance->GetTimerManager().SetTimer(PollTimer, this, &UChatAvatarSubsystem::PollPendingAvatars,
			UChatSettings::Get().AvatarPollSeconds, /*bLoop=*/ true);
	}

	return nullptr;
}

FString UChatAvatarSubsystem::FindSteamName(const FUniqueNetIdRepl& _Id) const
{
	uint64 SteamId = 0;
	if (!GetSteamId64(_Id, SteamId)) { return FString(); }

	ISteamFriends* Friends = SteamFriends();
	if (Friends == nullptr) { return FString(); }

	// Steam answers "[unknown]" for a user it has no information on, which is
	// worse than the caller's own fallback
	if (Friends->RequestUserInformation(CSteamID(SteamId), /*bRequireNameOnly=*/ true)) { return FString(); }

	return UTF8_TO_TCHAR(Friends->GetFriendPersonaName(CSteamID(SteamId)));
}

void UChatAvatarSubsystem::PollPendingAvatars()
{
	const double Now = FPlatformTime::Seconds();
	const double GiveUpSeconds = UChatSettings::Get().AvatarGiveUpSeconds;

	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		const uint64 SteamId = It.Key();

		if (UTexture2D* Avatar = TryBuildAvatar(SteamId))
		{
			It.RemoveCurrent();
			OnAvatarReady.Broadcast(SteamId, Avatar);
		}
		else if (Now - It.Value() > GiveUpSeconds)
		{
			It.RemoveCurrent();
			GivenUp.Add(SteamId);
		}
	}

	if (Pending.Num() == 0)
	{
		if (UGameInstance* GameInstance = GetGameInstance())
		{
			GameInstance->GetTimerManager().ClearTimer(PollTimer);
		}
	}
}

UTexture2D* UChatAvatarSubsystem::TryBuildAvatar(uint64 _SteamId)
{
	ISteamFriends* Friends = SteamFriends();
	ISteamUtils* Utils = SteamUtils();
	if (Friends == nullptr || Utils == nullptr) { return nullptr; }

	// -1 while Steam is still downloading it, 0 for no avatar or nothing known
	// about the user yet. Neither is final until the give-up time, since a
	// user's information can arrive after the first ask.
	const int ImageHandle = Friends->GetMediumFriendAvatar(CSteamID(_SteamId));
	if (ImageHandle <= 0) { return nullptr; }

	uint32 Width = 0;
	uint32 Height = 0;
	if (!Utils->GetImageSize(ImageHandle, &Width, &Height) || Width == 0 || Height == 0) { return nullptr; }

	TArray<uint8> Pixels;
	Pixels.SetNumUninitialized(Width * Height * 4);
	if (!Utils->GetImageRGBA(ImageHandle, Pixels.GetData(), Pixels.Num())) { return nullptr; }

	UTexture2D* Avatar = UTexture2D::CreateTransient(Width, Height, PF_R8G8B8A8, NAME_None, Pixels);
	if (!IsValid(Avatar)) { return nullptr; }

	Avatar->SRGB = true;
	Avatar->UpdateResource();

	Avatars.Add(_SteamId, Avatar);
	return Avatar;
}
