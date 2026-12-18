#include "TutorlumeExtensions.h"

namespace
{
TMap<FString, TPair<FTutorlumeExtensions::FCheck, FTutorlumeExtensions::FRun>>& Handlers()
{
	static TMap<FString, TPair<FTutorlumeExtensions::FCheck, FTutorlumeExtensions::FRun>> Map;
	return Map;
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

bool FTutorlumeExtensions::Check(const FString& Name)
{
	FString Prefix, Rest;
	const auto* Found = Name.Split(TEXT("."), &Prefix, &Rest) ? Handlers().Find(Prefix) : nullptr;
	return Found && Found->Key && Found->Key(Rest);
}

FString FTutorlumeExtensions::Run(const FString& Name)
{
	FString Prefix, Rest;
	const auto* Found = Name.Split(TEXT("."), &Prefix, &Rest) ? Handlers().Find(Prefix) : nullptr;
	return Found && Found->Value ? Found->Value(Rest) : FString::Printf(TEXT("unknown host action '%s'"), *Name);
}
