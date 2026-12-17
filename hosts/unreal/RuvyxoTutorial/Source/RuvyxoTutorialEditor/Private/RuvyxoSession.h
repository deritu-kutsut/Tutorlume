// Ruvyxo Tutorial Engine - Unreal host. One tutorial running in the C++ core, backed by the Unreal Editor.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "RuvyxoNative.h"
#include "RuvyxoUnrealAdapter.h"

enum class ERuvyxoOutcome : uint8
{
	Executed,
	NeedsConfirmation,
	Denied,
	Failed,
	Unsupported,
};

class FRuvyxoSession
{
public:
	static TSharedPtr<FRuvyxoSession> Create(const FString& TutorialJson, FString& OutError);
	~FRuvyxoSession();

	bool Start();
	void Restart();
	bool Restore(const FString& StateJson);
	FString Save() const;

	/** Drains editor events into the core, then returns the UI commands it produced. */
	TArray<TSharedPtr<FJsonObject>> Tick();
	ERuvyxoOutcome ShowMe();
	ERuvyxoOutcome DoIt();
	ERuvyxoOutcome ConfirmAction(bool bAccept);
	void ConfirmStep();
	void Skip();
	TSharedPtr<FJsonObject> Snapshot() const;

private:
	FRuvyxoSession() = default;
	static const char* Trampoline(void* User, const char* RequestJson);
	const char* Answer(const char* RequestJson);
	void BindEditorEvents();
	void UnbindEditorEvents();
	void QueueEvent(const FString& Type, const TSharedRef<FJsonObject>& Payload);
	void FlushEvents();

	void* Runtime = nullptr;
	FRuvyxoNativeHost Host;
	FRuvyxoUnrealAdapter Adapter;
	TArray<ANSICHAR> AnswerBuffer;
	TArray<TPair<FString, TSharedRef<FJsonObject>>> PendingEvents;
	FDelegateHandle SelectionHandle;
	FDelegateHandle PropertyHandle;
};
