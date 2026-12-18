// The contract between Tutorlume and a tool that runs its tutorials on it. It is a modular feature, so the
// tool needs only this header: no module dependency, and it works whether or not Tutorlume is installed.
// Tools ship their own copy of this file; keep it identical.
#pragma once

#include "CoreMinimal.h"
#include "Features/IModularFeature.h"

class ITutorlumeHost : public IModularFeature
{
public:
	static FName FeatureName() { return TEXT("TutorlumeHost"); }

	/** "host" goals, "host.run" actions and element ids that start with "<prefix>." belong to this tool. */
	virtual FString Prefix() const = 0;
	/** Folder with the tool's *.tutorial.json files. */
	virtual FString TutorialDirectory() const = 0;
	virtual bool Check(const FString& Name) = 0;
	/** Returns an empty string on success, or the reason it failed. */
	virtual FString Run(const FString& Name) = 0;
};
