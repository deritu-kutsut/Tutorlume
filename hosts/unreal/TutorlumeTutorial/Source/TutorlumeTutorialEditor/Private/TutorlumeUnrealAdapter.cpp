#include "TutorlumeUnrealAdapter.h"
#include "TutorlumeExtensions.h"

#include "Components/ActorComponent.h"
#include "Components/SceneComponent.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "Framework/Docking/TabManager.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"
#include "UObject/UObjectIterator.h"

namespace
{
FString Normalize(FString Name)
{
	Name.TrimStartAndEndInline();
	if (Name.EndsWith(TEXT("Component"), ESearchCase::IgnoreCase) && Name.Len() > 9)
	{
		Name.LeftChopInline(9, EAllowShrinking::No);
	}
	return Name.ToLower();
}

bool IsGenericActorType(const FString& Type)
{
	return Type.IsEmpty() || Type.Equals(TEXT("Actor"), ESearchCase::IgnoreCase) || Type.Equals(TEXT("GameObject"), ESearchCase::IgnoreCase);
}

// Finds a concrete class derived from Base by its short name ("PointLight", "APointLight", "PointLightComponent").
UClass* FindClassByName(const FString& Name, UClass* Base)
{
	const FString Wanted = Normalize(Name);
	FString WantedNoPrefix = Wanted;
	if (Wanted.Len() > 1 && (Wanted[0] == TEXT('a') || Wanted[0] == TEXT('u')))
	{
		WantedNoPrefix = Wanted.RightChop(1);
	}
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(Base) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			continue;
		}
		const FString ClassName = Class->GetName();
		if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")))
		{
			continue;
		}
		const FString Candidate = Normalize(ClassName);
		if (Candidate == Wanted || Candidate == WantedNoPrefix)
		{
			return Class;
		}
	}
	return nullptr;
}

TSharedRef<FJsonObject> Fail(const FString& Error)
{
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetBoolField(TEXT("ok"), false);
	Out->SetStringField(TEXT("error"), Error);
	return Out;
}

TSharedRef<FJsonObject> Ok()
{
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetBoolField(TEXT("ok"), true);
	Out->SetStringField(TEXT("error"), TEXT(""));
	return Out;
}

FString StringField(const FJsonObject& Object, const TCHAR* Key)
{
	FString Value;
	Object.TryGetStringField(Key, Value);
	return Value;
}

const FJsonObject* ObjectField(const FJsonObject& Object, const TCHAR* Key)
{
	const TSharedPtr<FJsonObject>* Child = nullptr;
	return Object.TryGetObjectField(Key, Child) && Child ? Child->Get() : nullptr;
}

// Semantic panel ids used by tutorials -> Unreal tab ids.
FName TabFor(const FString& Element)
{
	FString Key = Element;
	Key.RemoveFromStart(TEXT("editor."));
	Key = Key.Left(Key.Find(TEXT("."), ESearchCase::IgnoreCase, ESearchDir::FromStart) == INDEX_NONE ? Key.Len() : Key.Find(TEXT(".")));
	if (Key == TEXT("hierarchy")) return FName("LevelEditorSceneOutliner");
	if (Key == TEXT("inspector")) return FName("LevelEditorSelectionDetails");
	if (Key == TEXT("console")) return FName("OutputLog");
	if (Key == TEXT("project_browser")) return FName("ContentBrowserTab1");
	return NAME_None;
}
} // namespace

UWorld* FTutorlumeUnrealAdapter::EditorWorld()
{
	return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
}

TArray<AActor*> FTutorlumeUnrealAdapter::Matches(const FString& Name, const FString& ObjectType)
{
	TArray<AActor*> Found;
	UWorld* World = EditorWorld();
	if (!World)
	{
		return Found;
	}
	UClass* Required = nullptr;
	if (!IsGenericActorType(ObjectType))
	{
		Required = FindClassByName(ObjectType, AActor::StaticClass());
		if (!Required)
		{
			return Found;
		}
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || Actor->GetActorLabel() != Name || (Required && !Actor->IsA(Required)))
		{
			continue;
		}
		Found.Add(Actor);
	}
	return Found;
}

AActor* FTutorlumeUnrealAdapter::ActorFromHandle(const FString& Handle)
{
	UWorld* World = EditorWorld();
	if (!World || Handle.IsEmpty())
	{
		return nullptr;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (IsValid(*It) && It->GetPathName() == Handle)
		{
			return *It;
		}
	}
	return nullptr;
}

UActorComponent* FTutorlumeUnrealAdapter::FindComponent(AActor* Actor, const FString& Name)
{
	const FString Wanted = Normalize(Name);
	for (UActorComponent* Component : Actor->GetComponents())
	{
		if (Component && (Normalize(Component->GetClass()->GetName()) == Wanted || Normalize(Component->GetName()) == Wanted))
		{
			return Component;
		}
	}
	return nullptr;
}

TSharedRef<FJsonObject> FTutorlumeUnrealAdapter::Handle(const FJsonObject& Request)
{
	const FString Op = StringField(Request, TEXT("op"));
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	if (Op == TEXT("capabilities"))
	{
		for (const TCHAR* Id : { TEXT("selection.read"), TEXT("objects.inspect"), TEXT("actions.execute"), TEXT("events.subscribe") })
		{
			Out->SetStringField(Id, TEXT("native"));
		}
		Out->SetStringField(TEXT("ui.highlight"), TEXT("partial"));
	}
	else if (Op == TEXT("resolve"))
	{
		const FJsonObject* Object = ObjectField(Request, TEXT("object"));
		return Object ? Resolve(*Object) : Out;
	}
	else if (Op == TEXT("selection"))
	{
		AActor* Selected = GEditor ? GEditor->GetSelectedActors()->GetTop<AActor>() : nullptr;
		Out->SetStringField(TEXT("handle"), Selected ? Selected->GetPathName() : FString());
	}
	else if (Op == TEXT("has_component"))
	{
		AActor* Actor = ActorFromHandle(StringField(Request, TEXT("handle")));
		Out->SetBoolField(TEXT("result"), Actor && FindComponent(Actor, StringField(Request, TEXT("component"))) != nullptr);
	}
	else if (Op == TEXT("check"))
	{
		Out->SetBoolField(TEXT("result"), FTutorlumeExtensions::Check(StringField(Request, TEXT("name"))));
	}
	else if (Op == TEXT("get_property"))
	{
		return GetProperty(Request);
	}
	else if (Op == TEXT("execute"))
	{
		const FJsonObject* Args = ObjectField(Request, TEXT("args"));
		static const FJsonObject Empty;
		return Execute(StringField(Request, TEXT("action")), Args ? *Args : Empty);
	}
	return Out;
}

TSharedRef<FJsonObject> FTutorlumeUnrealAdapter::Resolve(const FJsonObject& Object)
{
	const FString Name = StringField(Object, TEXT("name"));
	const TArray<AActor*> Found = Matches(Name, StringField(Object, TEXT("objectType")));
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	if (Found.Num() == 0)
	{
		Out->SetStringField(TEXT("status"), TEXT("not_found"));
		Out->SetStringField(TEXT("diagnostic"), FString::Printf(TEXT("no actor labelled '%s'"), *Name));
	}
	else if (Found.Num() > 1)
	{
		Out->SetStringField(TEXT("status"), TEXT("ambiguous"));
		Out->SetStringField(TEXT("diagnostic"), FString::Printf(TEXT("%d actors are labelled '%s'"), Found.Num(), *Name));
	}
	else
	{
		Out->SetStringField(TEXT("status"), TEXT("found"));
		Out->SetStringField(TEXT("handle"), Found[0]->GetPathName());
		Out->SetNumberField(TEXT("confidence"), 1.0);
	}
	return Out;
}

TSharedRef<FJsonObject> FTutorlumeUnrealAdapter::GetProperty(const FJsonObject& Request)
{
	TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetBoolField(TEXT("found"), false);
	AActor* Actor = ActorFromHandle(StringField(Request, TEXT("handle")));
	if (!Actor)
	{
		return Out;
	}
	const FString ComponentName = StringField(Request, TEXT("component"));
	UObject* Target = Actor;
	if (!ComponentName.IsEmpty())
	{
		Target = FindComponent(Actor, ComponentName);
	}
	if (!Target)
	{
		return Out;
	}
	const FString PropertyName = StringField(Request, TEXT("property"));
	FProperty* Property = nullptr;
	for (TFieldIterator<FProperty> It(Target->GetClass()); It; ++It)
	{
		if (It->GetName().Equals(PropertyName, ESearchCase::IgnoreCase))
		{
			Property = *It;
			break;
		}
	}
	if (!Property)
	{
		return Out;
	}
	const void* Value = Property->ContainerPtrToValuePtr<void>(Target);
	Out->SetBoolField(TEXT("found"), true);
	if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
	{
		Out->SetBoolField(TEXT("value"), Bool->GetPropertyValue(Value));
	}
	else if (const FNumericProperty* Number = CastField<FNumericProperty>(Property); Number && !Number->IsEnum())
	{
		Out->SetNumberField(TEXT("value"), Number->IsFloatingPoint() ? Number->GetFloatingPointPropertyValue(Value) : static_cast<double>(Number->GetSignedIntPropertyValue(Value)));
	}
	else
	{
		FString Text;
		Property->ExportTextItem_Direct(Text, Value, nullptr, nullptr, PPF_None);
		Out->SetStringField(TEXT("value"), Text);
	}
	return Out;
}

bool FTutorlumeUnrealAdapter::SetProperty(UObject* Target, const FString& PropertyName, const TSharedPtr<FJsonValue>& Value, FString& Error)
{
	FProperty* Property = nullptr;
	for (TFieldIterator<FProperty> It(Target->GetClass()); It; ++It)
	{
		if (It->GetName().Equals(PropertyName, ESearchCase::IgnoreCase))
		{
			Property = *It;
			break;
		}
	}
	if (!Property || !Value.IsValid())
	{
		Error = FString::Printf(TEXT("property '%s' not found"), *PropertyName);
		return false;
	}
	void* Address = Property->ContainerPtrToValuePtr<void>(Target);
	Target->PreEditChange(Property);
	Target->Modify();
	bool bOk = true;
	if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property); Bool && Value->Type == EJson::Boolean)
	{
		Bool->SetPropertyValue(Address, Value->AsBool());
	}
	else if (const FNumericProperty* Number = CastField<FNumericProperty>(Property); Number && !Number->IsEnum() && Value->Type == EJson::Number)
	{
		if (Number->IsFloatingPoint())
		{
			Number->SetFloatingPointPropertyValue(Address, Value->AsNumber());
		}
		else
		{
			Number->SetIntPropertyValue(Address, static_cast<int64>(Value->AsNumber()));
		}
	}
	else
	{
		FString Text = Value->Type == EJson::String ? Value->AsString() : (Value->Type == EJson::Boolean ? (Value->AsBool() ? TEXT("True") : TEXT("False")) : FString::SanitizeFloat(Value->AsNumber()));
		bOk = Property->ImportText_Direct(*Text, Address, Target, PPF_None) != nullptr;
		if (!bOk)
		{
			Error = FString::Printf(TEXT("could not convert the value for '%s'"), *PropertyName);
		}
	}
	FPropertyChangedEvent Event(Property);
	Target->PostEditChangeProperty(Event);
	return bOk;
}

bool FTutorlumeUnrealAdapter::ResolveSingle(const FJsonObject& Args, AActor*& Out, FString& Error)
{
	const FJsonObject* Reference = ObjectField(Args, TEXT("object"));
	if (!Reference)
	{
		Error = TEXT("missing object argument");
		return false;
	}
	const FString Name = StringField(*Reference, TEXT("name"));
	const TArray<AActor*> Found = Matches(Name, StringField(*Reference, TEXT("objectType")));
	if (Found.Num() > 1)
	{
		Error = FString::Printf(TEXT("the object reference is ambiguous: %s"), *Name);
		return false;
	}
	if (Found.Num() == 0)
	{
		Error = FString::Printf(TEXT("object not found: %s"), *Name);
		return false;
	}
	Out = Found[0];
	return true;
}

TSharedRef<FJsonObject> FTutorlumeUnrealAdapter::Execute(const FString& Action, const FJsonObject& Args)
{
	if (Action == TEXT("host.run"))
	{
		const FString Problem = FTutorlumeExtensions::Run(StringField(Args, TEXT("name")));
		return Problem.IsEmpty() ? Ok() : Fail(*Problem);
	}
	// A registered tool shows its own elements.
	if (Action == TEXT("editor.focus_element") && FTutorlumeExtensions::Handles(StringField(Args, TEXT("element"))))
	{
		const FString Problem = FTutorlumeExtensions::Run(StringField(Args, TEXT("element")));
		return Problem.IsEmpty() ? Ok() : Fail(*Problem);
	}
	UWorld* World = EditorWorld();
	if (!World || !GEditor)
	{
		return Fail(TEXT("no editor world is open"));
	}
	if (Action == TEXT("editor.open_panel") || Action == TEXT("editor.focus_element"))
	{
		const FName Tab = TabFor(StringField(Args, Action == TEXT("editor.open_panel") ? TEXT("panel") : TEXT("element")));
		if (Tab.IsNone())
		{
			return Fail(TEXT("this editor cannot show that panel"));
		}
		FGlobalTabmanager::Get()->TryInvokeTab(FTabId(Tab));
		return Ok();
	}
	if (Action == TEXT("editor.create_folder"))
	{
		const FString Path = StringField(Args, TEXT("path")).Replace(TEXT("\\"), TEXT("/"));
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("/"));
		if (Path.StartsWith(TEXT("/")) || Path.Contains(TEXT(":")) || Parts.Contains(TEXT("..")) || Parts.Num() == 0)
		{
			return Fail(TEXT("invalid folder path"));
		}
		return IFileManager::Get().MakeDirectory(*FPaths::Combine(FPaths::ProjectContentDir(), Path), true) ? Ok() : Fail(TEXT("could not create the folder"));
	}
	if (Action == TEXT("editor.import_asset"))
	{
		return Fail(TEXT("import_asset is not supported by the Unreal host yet"));
	}
	if (Action == TEXT("editor.create_object"))
	{
		const FString Type = StringField(Args, TEXT("objectType"));
		UClass* Class = IsGenericActorType(Type) ? AActor::StaticClass() : FindClassByName(Type, AActor::StaticClass());
		if (!Class)
		{
			return Fail(FString::Printf(TEXT("unknown actor class '%s'"), *Type));
		}
		const FScopedTransaction Transaction(FText::FromString(TEXT("Tutorlume: create actor")));
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transactional;
		AActor* Actor = World->SpawnActor<AActor>(Class, FTransform::Identity, Params);
		if (!Actor)
		{
			return Fail(TEXT("the actor could not be spawned"));
		}
		if (!Actor->GetRootComponent())
		{
			USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("DefaultSceneRoot"), RF_Transactional);
			Actor->SetRootComponent(Root);
			Actor->AddInstanceComponent(Root);
			Root->RegisterComponent();
		}
		Actor->SetActorLabel(StringField(Args, TEXT("name")));
		return Ok();
	}

	AActor* Actor = nullptr;
	FString Error;
	if (!ResolveSingle(Args, Actor, Error))
	{
		return Fail(Error);
	}
	if (Action == TEXT("editor.select_object"))
	{
		GEditor->SelectNone(false, true, false);
		GEditor->SelectActor(Actor, true, true);
		return Ok();
	}
	if (Action == TEXT("editor.add_component"))
	{
		const FString Name = StringField(Args, TEXT("component"));
		if (FindComponent(Actor, Name))
		{
			return Ok();
		}
		UClass* Class = FindClassByName(Name, UActorComponent::StaticClass());
		if (!Class)
		{
			return Fail(FString::Printf(TEXT("unknown component '%s'"), *Name));
		}
		const FScopedTransaction Transaction(FText::FromString(TEXT("Tutorlume: add component")));
		Actor->Modify();
		UActorComponent* Component = NewObject<UActorComponent>(Actor, Class, NAME_None, RF_Transactional);
		Actor->AddInstanceComponent(Component);
		if (USceneComponent* Scene = Cast<USceneComponent>(Component); Scene && Actor->GetRootComponent())
		{
			Scene->AttachToComponent(Actor->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
		}
		Component->RegisterComponent();
		GEditor->NoteSelectionChange();
		return Ok();
	}
	if (Action == TEXT("editor.set_property"))
	{
		UObject* Target = Actor;
		const FString ComponentName = StringField(Args, TEXT("component"));
		if (!ComponentName.IsEmpty())
		{
			Target = FindComponent(Actor, ComponentName);
			if (!Target)
			{
				return Fail(FString::Printf(TEXT("component '%s' not found"), *ComponentName));
			}
		}
		const FScopedTransaction Transaction(FText::FromString(TEXT("Tutorlume: set property")));
		return SetProperty(Target, StringField(Args, TEXT("property")), Args.TryGetField(TEXT("value")), Error) ? Ok() : Fail(Error);
	}
	return Fail(FString::Printf(TEXT("%s is not supported by the Unreal host"), *Action));
}
