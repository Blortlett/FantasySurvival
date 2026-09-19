// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

#include "MagicTypes.generated.h"

/**
 * Which of a casting weapon's two abilities a press was for.
 *
 * A wand or staff grants one offensive ability on the left button and one
 * utility ability on the right, and the weapon decides what each of those is.
 * This names the button, not the spell.
 *
 * It is the one thing a client's cast message carries. That does not break the
 * rule that the server is never told what spell was cast: the server looks the
 * slot up in its own copy of the equipped weapon, so a client naming the wrong
 * slot gets the ability on the other button — which it could have had by
 * pressing that button.
 */
UENUM(BlueprintType)
enum class ECastSlot : uint8
{
	Primary,
	Secondary
};
