// Lets another editor tool drive its own tutorials: "host" goals and "host.run" actions are answered by the
// handlers it registers. Names are "prefix.rest", and the handler receives "rest".
#pragma once

#include "CoreMinimal.h"

struct TUTORLUMETUTORIALEDITOR_API FTutorlumeExtensions
{
	using FCheck = TFunction<bool(const FString&)>;
	/** Returns an empty string on success, or the reason it failed. */
	using FRun = TFunction<FString(const FString&)>;

	static void Register(const FString& Prefix, FCheck Check, FRun Run);
	static void Unregister(const FString& Prefix);
	/** True when a registered tool owns this name. */
	static bool Handles(const FString& Name);
	static bool Check(const FString& Name);
	static FString Run(const FString& Name);
};
