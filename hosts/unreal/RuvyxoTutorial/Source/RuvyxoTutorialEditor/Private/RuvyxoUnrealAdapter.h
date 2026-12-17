// Ruvyxo Tutorial Engine - Unreal host. Answers the core's editor requests (see ruvyxo_tutorial.h)
// against the real Unreal Editor: actors of the editor world, their components and reflected properties.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class AActor;
class UActorComponent;
class UWorld;

class FRuvyxoUnrealAdapter
{
public:
	TSharedRef<FJsonObject> Handle(const FJsonObject& Request);

private:
	static UWorld* EditorWorld();
	static TArray<AActor*> Matches(const FString& Name, const FString& ObjectType);
	static AActor* ActorFromHandle(const FString& Handle);
	static UActorComponent* FindComponent(AActor* Actor, const FString& Name);

	TSharedRef<FJsonObject> Resolve(const FJsonObject& Object);
	TSharedRef<FJsonObject> GetProperty(const FJsonObject& Request);
	TSharedRef<FJsonObject> Execute(const FString& Action, const FJsonObject& Args);
	bool SetProperty(UObject* Target, const FString& Property, const TSharedPtr<FJsonValue>& Value, FString& Error);
	bool ResolveSingle(const FJsonObject& Args, AActor*& Out, FString& Error);
};
