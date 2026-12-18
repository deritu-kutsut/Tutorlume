#include "TutorlumeSession.h"

#include "Components/ActorComponent.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "GameFramework/Actor.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UObjectGlobals.h"

namespace
{
FString ToJson(const TSharedRef<FJsonObject>& Object)
{
	FString Text;
	TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	FJsonSerializer::Serialize(Object, Writer);
	return Text;
}

TSharedPtr<FJsonObject> ParseObject(const FString& Text)
{
	TSharedPtr<FJsonObject> Object;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	return FJsonSerializer::Deserialize(Reader, Object) ? Object : nullptr;
}

ETutorlumeOutcome ToOutcome(int Code)
{
	switch (Code)
	{
	case 0: return ETutorlumeOutcome::Executed;
	case 1: return ETutorlumeOutcome::NeedsConfirmation;
	case 2: return ETutorlumeOutcome::Denied;
	case 3: return ETutorlumeOutcome::Failed;
	default: return ETutorlumeOutcome::Unsupported;
	}
}

AActor* OwningActor(UObject* Object)
{
	for (UObject* Current = Object; Current; Current = Current->GetOuter())
	{
		if (AActor* Actor = Cast<AActor>(Current))
		{
			return Actor;
		}
	}
	return nullptr;
}
} // namespace

TSharedPtr<FTutorlumeSession> FTutorlumeSession::Create(const FString& TutorialJson, FString& OutError)
{
	FTutorlumeNative& Native = FTutorlumeNative::Get();
	if (!Native.Load())
	{
		OutError = TEXT("The Tutorlume core library (tutorlume_tutorial.dll) could not be loaded.");
		return nullptr;
	}
	TSharedPtr<FTutorlumeSession> Session = MakeShareable(new FTutorlumeSession());
	Session->Host.User = Session.Get();
	Session->Host.Name = "unreal";
	Session->Host.Request = &FTutorlumeSession::Trampoline;
	const FTCHARToUTF8 Utf8(*TutorialJson);
	Session->Runtime = Native.rte_create(Utf8.Get(), &Session->Host);
	if (!Session->Runtime)
	{
		const char* Why = Native.rte_last_error(nullptr);
		OutError = Why ? UTF8_TO_TCHAR(Why) : TEXT("The tutorial is not valid.");
		return nullptr;
	}
	Session->BindEditorEvents();
	return Session;
}

FTutorlumeSession::~FTutorlumeSession()
{
	UnbindEditorEvents();
	if (Runtime)
	{
		FTutorlumeNative::Get().rte_destroy(Runtime);
		Runtime = nullptr;
	}
}

const char* FTutorlumeSession::Trampoline(void* User, const char* RequestJson)
{
	return static_cast<FTutorlumeSession*>(User)->Answer(RequestJson);
}

const char* FTutorlumeSession::Answer(const char* RequestJson)
{
	TSharedRef<FJsonObject> Reply = MakeShared<FJsonObject>();
	if (const TSharedPtr<FJsonObject> Request = ParseObject(UTF8_TO_TCHAR(RequestJson)))
	{
		Reply = Adapter.Handle(*Request);
	}
	const FTCHARToUTF8 Utf8(*ToJson(Reply));
	AnswerBuffer.SetNum(Utf8.Length() + 1);
	FMemory::Memcpy(AnswerBuffer.GetData(), Utf8.Get(), Utf8.Length());
	AnswerBuffer[Utf8.Length()] = 0;
	return AnswerBuffer.GetData();
}

void FTutorlumeSession::BindEditorEvents()
{
	SelectionHandle = USelection::SelectionChangedEvent.AddLambda([this](UObject*) {
		AActor* Selected = GEditor ? GEditor->GetSelectedActors()->GetTop<AActor>() : nullptr;
		TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("object"), Selected ? Selected->GetActorLabel() : FString());
		QueueEvent(TEXT("editor.selection.changed"), Payload);
	});
	PropertyHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddLambda([this](UObject* Object, FPropertyChangedEvent& Event) {
		AActor* Actor = OwningActor(Object);
		if (!Actor || !Event.Property)
		{
			return;
		}
		TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("object"), Actor->GetActorLabel());
		Payload->SetStringField(TEXT("component"), Object == Actor ? FString() : Object->GetClass()->GetName());
		Payload->SetStringField(TEXT("property"), Event.Property->GetName());
		QueueEvent(TEXT("editor.property.changed"), Payload);
	});
}

void FTutorlumeSession::UnbindEditorEvents()
{
	USelection::SelectionChangedEvent.Remove(SelectionHandle);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(PropertyHandle);
}

void FTutorlumeSession::QueueEvent(const FString& Type, const TSharedRef<FJsonObject>& Payload)
{
	// Events are never pushed into the core from inside one of its own calls; they wait for the next tick.
	if (PendingEvents.Num() < 512)
	{
		PendingEvents.Emplace(Type, Payload);
	}
}

void FTutorlumeSession::FlushEvents()
{
	for (const TPair<FString, TSharedRef<FJsonObject>>& Event : PendingEvents)
	{
		TSharedRef<FJsonObject> Wrapper = MakeShared<FJsonObject>();
		Wrapper->SetStringField(TEXT("type"), Event.Key);
		Wrapper->SetObjectField(TEXT("payload"), Event.Value);
		FTutorlumeNative::Get().rte_post_event(Runtime, FTCHARToUTF8(*ToJson(Wrapper)).Get());
	}
	PendingEvents.Reset();
}

bool FTutorlumeSession::Localize(const FString& StringsJson)
{
	return FTutorlumeNative::Get().rte_localize(Runtime, FTCHARToUTF8(*StringsJson).Get()) != 0;
}

bool FTutorlumeSession::SetProfile(const FString& Level, bool bShowHints)
{
	return FTutorlumeNative::Get().rte_set_profile(Runtime, FTCHARToUTF8(*FString::Printf(TEXT("{\"level\":\"%s\",\"showHints\":%s}"), *Level, bShowHints ? TEXT("true") : TEXT("false"))).Get()) != 0;
}

FString FTutorlumeSession::ChooseLocale(const FString& Requested, const TArray<FString>& Available, const FString& Fallback)
{
	FTutorlumeNative& Native = FTutorlumeNative::Get();
	if (!Native.Load())
	{
		return Fallback;
	}
	FString List = TEXT("[");
	for (int32 Index = 0; Index < Available.Num(); ++Index)
	{
		List += FString::Printf(TEXT("%s\"%s\""), Index ? TEXT(",") : TEXT(""), *Available[Index]);
	}
	List += TEXT("]");
	const char* Result = Native.rte_choose_locale(nullptr, FTCHARToUTF8(*Requested).Get(), FTCHARToUTF8(*List).Get(), FTCHARToUTF8(*Fallback).Get());
	return Result ? FString(UTF8_TO_TCHAR(Result)) : Fallback;
}

bool FTutorlumeSession::Start()
{
	return FTutorlumeNative::Get().rte_start(Runtime) != 0;
}

void FTutorlumeSession::Restart()
{
	PendingEvents.Reset();
	FTutorlumeNative::Get().rte_restart(Runtime);
}

bool FTutorlumeSession::Restore(const FString& StateJson)
{
	return FTutorlumeNative::Get().rte_restore(Runtime, FTCHARToUTF8(*StateJson).Get()) != 0;
}

FString FTutorlumeSession::Save() const
{
	const char* Text = FTutorlumeNative::Get().rte_save(Runtime);
	return Text ? FString(UTF8_TO_TCHAR(Text)) : FString();
}

TArray<TSharedPtr<FJsonObject>> FTutorlumeSession::Tick()
{
	FlushEvents();
	TArray<TSharedPtr<FJsonObject>> Commands;
	const char* Text = FTutorlumeNative::Get().rte_tick(Runtime);
	TArray<TSharedPtr<FJsonValue>> Values;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FString(UTF8_TO_TCHAR(Text ? Text : "[]")));
	if (FJsonSerializer::Deserialize(Reader, Values))
	{
		for (const TSharedPtr<FJsonValue>& Value : Values)
		{
			if (const TSharedPtr<FJsonObject>* Object = nullptr; Value->TryGetObject(Object) && Object)
			{
				Commands.Add(*Object);
			}
		}
	}
	return Commands;
}

ETutorlumeOutcome FTutorlumeSession::ShowMe()
{
	FlushEvents();
	return ToOutcome(FTutorlumeNative::Get().rte_show_me(Runtime));
}

ETutorlumeOutcome FTutorlumeSession::DoIt()
{
	FlushEvents();
	return ToOutcome(FTutorlumeNative::Get().rte_do_it(Runtime));
}

ETutorlumeOutcome FTutorlumeSession::ConfirmAction(bool bAccept)
{
	return ToOutcome(FTutorlumeNative::Get().rte_confirm_action(Runtime, bAccept ? 1 : 0));
}

void FTutorlumeSession::ConfirmStep()
{
	FTutorlumeNative::Get().rte_post_event(Runtime, "{\"type\":\"step.confirm\",\"payload\":{}}");
}

void FTutorlumeSession::Skip()
{
	FTutorlumeNative::Get().rte_skip(Runtime);
}

TSharedPtr<FJsonObject> FTutorlumeSession::Snapshot() const
{
	const char* Text = FTutorlumeNative::Get().rte_snapshot(Runtime);
	return ParseObject(UTF8_TO_TCHAR(Text ? Text : "{}"));
}
