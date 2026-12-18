// Tutorlume - Unreal host. One tutorial running in the C++ core, backed by the Unreal Editor.
#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "TutorlumeNative.h"
#include "TutorlumeUnrealAdapter.h"

enum class ETutorlumeOutcome : uint8
{
	Executed,
	NeedsConfirmation,
	Denied,
	Failed,
	Unsupported,
};

class FTutorlumeSession
{
public:
	static TSharedPtr<FTutorlumeSession> Create(const FString& TutorialJson, FString& OutError);
	~FTutorlumeSession();

	/** Applies a string table (docs/LOCALIZATION.md). Call before Start or Restore. */
	bool Localize(const FString& StringsJson);
	/** Level is "beginner", "intermediate" or "advanced". Call before Start or Restore. */
	bool SetProfile(const FString& Level, bool bShowHints);
	/** Best of Available for Requested (exact, same language, any variant), or Fallback. */
	static FString ChooseLocale(const FString& Requested, const TArray<FString>& Available, const FString& Fallback);

	bool Start();
	void Restart();
	bool Restore(const FString& StateJson);
	FString Save() const;

	/** Drains editor events into the core, then returns the UI commands it produced. */
	TArray<TSharedPtr<FJsonObject>> Tick();
	ETutorlumeOutcome ShowMe();
	ETutorlumeOutcome DoIt();
	ETutorlumeOutcome ConfirmAction(bool bAccept);
	void ConfirmStep();
	void Skip();
	TSharedPtr<FJsonObject> Snapshot() const;

private:
	FTutorlumeSession() = default;
	static const char* Trampoline(void* User, const char* RequestJson);
	const char* Answer(const char* RequestJson);
	void BindEditorEvents();
	void UnbindEditorEvents();
	void QueueEvent(const FString& Type, const TSharedRef<FJsonObject>& Payload);
	void FlushEvents();

	void* Runtime = nullptr;
	FTutorlumeNativeHost Host;
	FTutorlumeUnrealAdapter Adapter;
	TArray<ANSICHAR> AnswerBuffer;
	TArray<TPair<FString, TSharedRef<FJsonObject>>> PendingEvents;
	FDelegateHandle SelectionHandle;
	FDelegateHandle PropertyHandle;
};
