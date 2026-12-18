#include "RuvyxoSession.h"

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

ERuvyxoOutcome ToOutcome(int Code)
{
	switch (Code)
	{
	case 0: return ERuvyxoOutcome::Executed;
	case 1: return ERuvyxoOutcome::NeedsConfirmation;
	case 2: return ERuvyxoOutcome::Denied;
	case 3: return ERuvyxoOutcome::Failed;
	default: return ERuvyxoOutcome::Unsupported;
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

TSharedPtr<FRuvyxoSession> FRuvyxoSession::Create(const FString& TutorialJson, FString& OutError)
{
	FRuvyxoNative& Native = FRuvyxoNative::Get();
	if (!Native.Load())
	{
		OutError = TEXT("The Ruvyxo core library (ruvyxo_tutorial.dll) could not be loaded.");
		return nullptr;
	}
	TSharedPtr<FRuvyxoSession> Session = MakeShareable(new FRuvyxoSession());
	Session->Host.User = Session.Get();
	Session->Host.Name = "unreal";
	Session->Host.Request = &FRuvyxoSession::Trampoline;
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

FRuvyxoSession::~FRuvyxoSession()
{
	UnbindEditorEvents();
	if (Runtime)
	{
		FRuvyxoNative::Get().rte_destroy(Runtime);
		Runtime = nullptr;
	}
}

const char* FRuvyxoSession::Trampoline(void* User, const char* RequestJson)
{
	return static_cast<FRuvyxoSession*>(User)->Answer(RequestJson);
}

const char* FRuvyxoSession::Answer(const char* RequestJson)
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

void FRuvyxoSession::BindEditorEvents()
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

void FRuvyxoSession::UnbindEditorEvents()
{
	USelection::SelectionChangedEvent.Remove(SelectionHandle);
	FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(PropertyHandle);
}

void FRuvyxoSession::QueueEvent(const FString& Type, const TSharedRef<FJsonObject>& Payload)
{
	// Events are never pushed into the core from inside one of its own calls; they wait for the next tick.
	if (PendingEvents.Num() < 512)
	{
		PendingEvents.Emplace(Type, Payload);
	}
}

void FRuvyxoSession::FlushEvents()
{
	for (const TPair<FString, TSharedRef<FJsonObject>>& Event : PendingEvents)
	{
		TSharedRef<FJsonObject> Wrapper = MakeShared<FJsonObject>();
		Wrapper->SetStringField(TEXT("type"), Event.Key);
		Wrapper->SetObjectField(TEXT("payload"), Event.Value);
		FRuvyxoNative::Get().rte_post_event(Runtime, FTCHARToUTF8(*ToJson(Wrapper)).Get());
	}
	PendingEvents.Reset();
}

bool FRuvyxoSession::Localize(const FString& StringsJson)
{
	return FRuvyxoNative::Get().rte_localize(Runtime, FTCHARToUTF8(*StringsJson).Get()) != 0;
}

bool FRuvyxoSession::SetProfile(const FString& Level, bool bShowHints)
{
	return FRuvyxoNative::Get().rte_set_profile(Runtime, FTCHARToUTF8(*FString::Printf(TEXT("{\"level\":\"%s\",\"showHints\":%s}"), *Level, bShowHints ? TEXT("true") : TEXT("false"))).Get()) != 0;
}

FString FRuvyxoSession::ChooseLocale(const FString& Requested, const TArray<FString>& Available, const FString& Fallback)
{
	FRuvyxoNative& Native = FRuvyxoNative::Get();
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

bool FRuvyxoSession::Start()
{
	return FRuvyxoNative::Get().rte_start(Runtime) != 0;
}

void FRuvyxoSession::Restart()
{
	PendingEvents.Reset();
	FRuvyxoNative::Get().rte_restart(Runtime);
}

bool FRuvyxoSession::Restore(const FString& StateJson)
{
	return FRuvyxoNative::Get().rte_restore(Runtime, FTCHARToUTF8(*StateJson).Get()) != 0;
}

FString FRuvyxoSession::Save() const
{
	const char* Text = FRuvyxoNative::Get().rte_save(Runtime);
	return Text ? FString(UTF8_TO_TCHAR(Text)) : FString();
}

TArray<TSharedPtr<FJsonObject>> FRuvyxoSession::Tick()
{
	FlushEvents();
	TArray<TSharedPtr<FJsonObject>> Commands;
	const char* Text = FRuvyxoNative::Get().rte_tick(Runtime);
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

ERuvyxoOutcome FRuvyxoSession::ShowMe()
{
	FlushEvents();
	return ToOutcome(FRuvyxoNative::Get().rte_show_me(Runtime));
}

ERuvyxoOutcome FRuvyxoSession::DoIt()
{
	FlushEvents();
	return ToOutcome(FRuvyxoNative::Get().rte_do_it(Runtime));
}

ERuvyxoOutcome FRuvyxoSession::ConfirmAction(bool bAccept)
{
	return ToOutcome(FRuvyxoNative::Get().rte_confirm_action(Runtime, bAccept ? 1 : 0));
}

void FRuvyxoSession::ConfirmStep()
{
	FRuvyxoNative::Get().rte_post_event(Runtime, "{\"type\":\"step.confirm\",\"payload\":{}}");
}

void FRuvyxoSession::Skip()
{
	FRuvyxoNative::Get().rte_skip(Runtime);
}

TSharedPtr<FJsonObject> FRuvyxoSession::Snapshot() const
{
	const char* Text = FRuvyxoNative::Get().rte_snapshot(Runtime);
	return ParseObject(UTF8_TO_TCHAR(Text ? Text : "{}"));
}
