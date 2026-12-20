#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Actor.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TutorlumeSession.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorlumeFirstActorTest, "Tutorlume.Tutorial.FirstActor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTutorlumeFirstActorTest::RunTest(const FString&)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial"));
	if (!TestNotNull(TEXT("plugin"), Plugin.Get()))
	{
		return false;
	}
	FString Json;
	if (!TestTrue(TEXT("tutorial file"), FFileHelper::LoadFileToString(Json, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials/first-actor.tutorial.json")))))
	{
		return false;
	}
	FString Error;
	TSharedPtr<FTutorlumeSession> Session = FTutorlumeSession::Create(Json, Error);
	if (!TestTrue(FString::Printf(TEXT("session created (%s)"), *Error), Session.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("started"), Session->Start());
	Session->Tick();

	// Let the tutorial do every step. Property edits are risk 3, so they ask for confirmation first.
	FString State;
	for (int32 Guard = 0; Guard < 30; ++Guard)
	{
		State = Session->Snapshot()->GetStringField(TEXT("session"));
		if (State != TEXT("running"))
		{
			break;
		}
		ETutorlumeOutcome Outcome = Session->DoIt();
		if (Outcome == ETutorlumeOutcome::NeedsConfirmation)
		{
			Outcome = Session->ConfirmAction(true);
		}
		Session->Tick();
		if (Outcome == ETutorlumeOutcome::Unsupported)
		{
			Session->ConfirmStep(); // the last step is manual
			Session->Tick();
		}
		else
		{
			TestTrue(TEXT("action executed"), Outcome == ETutorlumeOutcome::Executed);
		}
	}
	TestEqual(TEXT("tutorial completed"), State.IsEmpty() ? Session->Snapshot()->GetStringField(TEXT("session")) : Session->Snapshot()->GetStringField(TEXT("session")), FString(TEXT("completed")));

	// The real editor state must match what the tutorial claims.
	int32 Found = 0;
	if (UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->GetActorLabel() == TEXT("Player"))
			{
				++Found;
				TestTrue(TEXT("has a point light"), It->FindComponentByClass<UPointLightComponent>() != nullptr);
				It->Destroy();
			}
		}
	}
	TestEqual(TEXT("exactly one Player"), Found, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorlumeAlreadyDoneTest, "Tutorlume.Tutorial.AlreadyDone", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// A step whose goal already holds when it is shown is not completed unseen: the core sends the alreadyDone notice and
// the step waits for Confirm step.
bool FTutorlumeAlreadyDoneTest::RunTest(const FString&)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial"));
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestNotNull(TEXT("plugin"), Plugin.Get()) || !TestNotNull(TEXT("editor world"), World))
	{
		return false;
	}
	FString Json, Error;
	if (!TestTrue(TEXT("tutorial file"), FFileHelper::LoadFileToString(Json, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials/first-actor.tutorial.json")))))
	{
		return false;
	}
	AActor* Player = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("actor spawned"), Player))
	{
		return false;
	}
	Player->SetActorLabel(TEXT("Player"));
	TSharedPtr<FTutorlumeSession> Session = FTutorlumeSession::Create(Json, Error);
	if (TestTrue(FString::Printf(TEXT("session created (%s)"), *Error), Session.IsValid()))
	{
		Session->Start();
		FString Notice;
		for (const TSharedPtr<FJsonObject>& Command : Session->Tick())
		{
			FString Kind;
			Command->TryGetStringField(TEXT("kind"), Kind);
			if (Kind == TEXT("notice"))
			{
				Command->TryGetStringField(TEXT("text"), Notice);
			}
		}
		TestEqual(TEXT("notice"), Notice, FString(TEXT("Already done in your project. Read this step, then press Confirm step to continue.")));
		TestEqual(TEXT("waits on the first step"), Session->Snapshot()->GetStringField(TEXT("step")), FString(TEXT("create-actor")));
		TestTrue(TEXT("alreadyDone"), Session->Snapshot()->GetBoolField(TEXT("alreadyDone")));
		Session->Tick();
		TestEqual(TEXT("still waits"), Session->Snapshot()->GetStringField(TEXT("step")), FString(TEXT("create-actor")));
		Session->ConfirmStep();
		Session->Tick();
		TestEqual(TEXT("Confirm step completes it"), Session->Snapshot()->GetObjectField(TEXT("steps"))->GetStringField(TEXT("create-actor")), FString(TEXT("completed")));
	}
	Player->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorlumeLocalizationTest, "Tutorlume.Tutorial.Localization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTutorlumeLocalizationTest::RunTest(const FString&)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial"));
	if (!TestNotNull(TEXT("plugin"), Plugin.Get()))
	{
		return false;
	}
	// The plugin ships no translated table: the test uses the test-only pseudo-locale (en-XA) fixture of the repository,
	// English marked with a "[XA] " prefix. Plugin base: hosts/unreal/TutorlumeTutorial.
	FString Json, Table;
	const FString Dir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials"));
	const FString FixtureDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("../../../tests/fixtures"));
	if (!TestTrue(TEXT("files"), FFileHelper::LoadFileToString(Json, *FPaths::Combine(Dir, TEXT("first-actor.tutorial.json"))) && FFileHelper::LoadFileToString(Table, *FPaths::Combine(FixtureDir, TEXT("strings/first-actor.en-XA.strings.json")))))
	{
		return false;
	}
	FString Error;
	TSharedPtr<FTutorlumeSession> Session = FTutorlumeSession::Create(Json, Error);
	if (!TestTrue(TEXT("session created"), Session.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("profile accepted"), Session->SetProfile(TEXT("advanced"), false));
	TestFalse(TEXT("unknown level refused"), Session->SetProfile(TEXT("expert"), true));
	TestTrue(TEXT("table applied"), Session->Localize(Table));
	TestFalse(TEXT("table of another tutorial refused"), Session->Localize(TEXT("{\"schemaVersion\":\"1.0\",\"kind\":\"strings\",\"tutorialId\":\"nope\",\"locale\":\"en-XA\"}")));
	Session->Start();
	bool bLocalized = false;
	for (const TSharedPtr<FJsonObject>& Command : Session->Tick())
	{
		FString Kind, Text;
		Command->TryGetStringField(TEXT("kind"), Kind);
		Command->TryGetStringField(TEXT("text"), Text);
		bLocalized = bLocalized || (Kind == TEXT("step_shown") && Text == TEXT("[XA] Create an actor named Player"));
	}
	TestTrue(TEXT("first step is shown in the en-XA pseudo-locale"), bLocalized);
	TestEqual(TEXT("en-XA exact match"), FTutorlumeSession::ChooseLocale(TEXT("en-XA"), {TEXT("en"), TEXT("en-XA")}, TEXT("en")), FString(TEXT("en-XA")));
	TestEqual(TEXT("en-xa matches en-XA"), FTutorlumeSession::ChooseLocale(TEXT("en-xa"), {TEXT("en"), TEXT("en-XA")}, TEXT("en")), FString(TEXT("en-XA")));
	TestEqual(TEXT("pt -> pt-BR"), FTutorlumeSession::ChooseLocale(TEXT("pt"), {TEXT("en"), TEXT("pt-BR")}, TEXT("en")), FString(TEXT("pt-BR")));
	TestEqual(TEXT("fallback"), FTutorlumeSession::ChooseLocale(TEXT("de"), {TEXT("en"), TEXT("en-XA")}, TEXT("en")), FString(TEXT("en")));
	return true;
}

#endif
