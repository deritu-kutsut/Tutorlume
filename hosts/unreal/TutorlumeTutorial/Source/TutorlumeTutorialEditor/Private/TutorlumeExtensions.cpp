#include "TutorlumeExtensions.h"
#include "ITutorlumeHost.h"
#include "Features/IModularFeatures.h"

namespace
{
TMap<FString, TPair<FTutorlumeExtensions::FCheck, FTutorlumeExtensions::FRun>>& Handlers()
{
	static TMap<FString, TPair<FTutorlumeExtensions::FCheck, FTutorlumeExtensions::FRun>> Map;
	return Map;
}

ITutorlumeHost* Feature(const FString& Prefix)
{
	for (ITutorlumeHost* Host : IModularFeatures::Get().GetModularFeatureImplementations<ITutorlumeHost>(ITutorlumeHost::FeatureName()))
	{
		if (Host->Prefix() == Prefix)
		{
			return Host;
		}
	}
	return nullptr;
}
}

void FTutorlumeExtensions::Register(const FString& Prefix, FCheck Check, FRun Run)
{
	Handlers().Add(Prefix, MakeTuple(MoveTemp(Check), MoveTemp(Run)));
}

void FTutorlumeExtensions::Unregister(const FString& Prefix)
{
	Handlers().Remove(Prefix);
}

bool FTutorlumeExtensions::Handles(const FString& Name)
{
	FString Prefix, Rest;
	return Name.Split(TEXT("."), &Prefix, &Rest) && (Handlers().Contains(Prefix) || Feature(Prefix));
}

bool FTutorlumeExtensions::Check(const FString& Name)
{
	FString Prefix, Rest;
	if (!Name.Split(TEXT("."), &Prefix, &Rest))
	{
		return false;
	}
	if (const auto* Found = Handlers().Find(Prefix))
	{
		return Found->Key && Found->Key(Rest);
	}
	ITutorlumeHost* Host = Feature(Prefix);
	return Host && Host->Check(Rest);
}

FString FTutorlumeExtensions::Run(const FString& Name)
{
	FString Prefix, Rest;
	if (Name.Split(TEXT("."), &Prefix, &Rest))
	{
		if (const auto* Found = Handlers().Find(Prefix); Found && Found->Value)
		{
			return Found->Value(Rest);
		}
		if (ITutorlumeHost* Host = Feature(Prefix))
		{
			return Host->Run(Rest);
		}
	}
	return FString::Printf(TEXT("unknown host action '%s'"), *Name);
}
