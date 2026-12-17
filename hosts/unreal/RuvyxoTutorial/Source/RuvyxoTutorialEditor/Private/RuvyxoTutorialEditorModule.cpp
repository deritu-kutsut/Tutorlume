// Ruvyxo Tutorial Engine - Unreal host: module, controller and dockable panel (Window > Ruvyxo Tutorials, or Tools menu).
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RuvyxoNative.h"
#include "RuvyxoSession.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ToolMenus.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

static const FName RuvyxoTabId(TEXT("RuvyxoTutorials"));

namespace
{
FName TabForElement(const FString& Element)
{
	if (Element.StartsWith(TEXT("editor.hierarchy"))) return FName("LevelEditorSceneOutliner");
	if (Element.StartsWith(TEXT("editor.inspector"))) return FName("LevelEditorSelectionDetails");
	if (Element.StartsWith(TEXT("editor.console"))) return FName("OutputLog");
	return NAME_None;
}
} // namespace

/** Owns the running tutorial and the text the panel shows. */
class FRuvyxoController
{
public:
	static FRuvyxoController& Get()
	{
		static FRuvyxoController Instance;
		return Instance;
	}

	TArray<TSharedPtr<FString>> Names;
	TArray<FString> Paths;
	FText Title, Body, Hint, Progress, Notice;
	bool bRunning = false;
	bool bCompleted = false;

	void Refresh()
	{
		Names.Reset();
		Paths.Reset();
		TArray<FString> Roots;
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RuvyxoTutorial")))
		{
			Roots.Add(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials")));
		}
		Roots.Add(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Ruvyxo/Tutorials")));
		for (const FString& Root : Roots)
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *FPaths::Combine(Root, TEXT("*.tutorial.json")), true, false);
			for (const FString& File : Files)
			{
				Paths.Add(FPaths::Combine(Root, File));
				Names.Add(MakeShared<FString>(File.Replace(TEXT(".tutorial.json"), TEXT(""))));
			}
		}
	}

	void StartTutorial(int32 Index)
	{
		Stop();
		if (!Paths.IsValidIndex(Index))
		{
			return;
		}
		FString Json;
		if (!FFileHelper::LoadFileToString(Json, *Paths[Index]))
		{
			Notice = FText::FromString(TEXT("The tutorial file could not be read."));
			return;
		}
		FString Error;
		Session = FRuvyxoSession::Create(Json, Error);
		if (!Session.IsValid())
		{
			Notice = FText::FromString(Error);
			return;
		}
		ReadDescriptions(Json);
		TutorialId = ParseId(Json);
		bCompleted = false;
		bRunning = true;
		Notice = FText::GetEmpty();
		FString Saved;
		if (FFileHelper::LoadFileToString(Saved, *StatePath()) && Session->Restore(Saved))
		{
			// resumed: the core re-checks the goal against the real editor
		}
		else
		{
			Session->Start();
		}
		Pump();
		if (!Ticker.IsValid())
		{
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float) {
				Pump();
				return true;
			}), 0.25f);
		}
	}

	void Stop()
	{
		if (Ticker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
			Ticker.Reset();
		}
		Session.Reset();
		bRunning = false;
	}

	void Restart()
	{
		if (Session.IsValid())
		{
			IFileManager::Get().Delete(*StatePath());
			Session->Restart();
			bCompleted = false;
			bRunning = true;
			Pump();
		}
	}

	void ShowMe() { if (Session.IsValid()) { Report(Session->ShowMe()); Pump(); } }
	void Confirm() { if (Session.IsValid()) { Session->ConfirmStep(); Pump(); } }
	void Skip() { if (Session.IsValid()) { Session->Skip(); Pump(); } }

	void DoIt()
	{
		if (!Session.IsValid())
		{
			return;
		}
		ERuvyxoOutcome Outcome = Session->DoIt();
		if (Outcome == ERuvyxoOutcome::NeedsConfirmation)
		{
			const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(TEXT("This action changes your project. Let the tutorial do it for you?")));
			Outcome = Session->ConfirmAction(Answer == EAppReturnType::Yes);
		}
		Report(Outcome);
		Pump();
	}

private:
	TSharedPtr<FRuvyxoSession> Session;
	FTSTicker::FDelegateHandle Ticker;
	FString TutorialId;
	TMap<FString, FString> Descriptions;

	FString StatePath() const { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Ruvyxo"), TutorialId + TEXT(".state.json")); }

	static FString ParseId(const FString& Json)
	{
		TSharedPtr<FJsonObject> Doc;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		FString Id = TEXT("tutorial");
		if (FJsonSerializer::Deserialize(Reader, Doc) && Doc.IsValid())
		{
			Doc->TryGetStringField(TEXT("id"), Id);
		}
		return Id;
	}

	void ReadDescriptions(const FString& Json)
	{
		Descriptions.Reset();
		TSharedPtr<FJsonObject> Doc;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		const TArray<TSharedPtr<FJsonValue>>* Steps = nullptr;
		if (FJsonSerializer::Deserialize(Reader, Doc) && Doc.IsValid() && Doc->TryGetArrayField(TEXT("steps"), Steps))
		{
			for (const TSharedPtr<FJsonValue>& Step : *Steps)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				FString Id, Description;
				if (Step->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("id"), Id))
				{
					(*Object)->TryGetStringField(TEXT("description"), Description);
					Descriptions.Add(Id, Description);
				}
			}
		}
	}

	void Report(ERuvyxoOutcome Outcome)
	{
		if (Outcome == ERuvyxoOutcome::Unsupported)
		{
			Notice = FText::FromString(TEXT("This step has to be done by hand."));
		}
		else if (Outcome == ERuvyxoOutcome::Failed)
		{
			Notice = FText::FromString(TEXT("The automatic action failed. Do this step by hand."));
		}
	}

	void Pump()
	{
		if (!Session.IsValid())
		{
			return;
		}
		bool bChanged = false;
		for (const TSharedPtr<FJsonObject>& Command : Session->Tick())
		{
			bChanged = true;
			FString Kind, Text, Element, Step;
			double Index = 0, Total = 0;
			Command->TryGetStringField(TEXT("kind"), Kind);
			Command->TryGetStringField(TEXT("text"), Text);
			Command->TryGetStringField(TEXT("element"), Element);
			Command->TryGetStringField(TEXT("step"), Step);
			Command->TryGetNumberField(TEXT("index"), Index);
			Command->TryGetNumberField(TEXT("total"), Total);
			if (Kind == TEXT("step_shown"))
			{
				Title = FText::FromString(Text);
				Body = FText::FromString(Descriptions.FindRef(Step));
				Hint = FText::GetEmpty();
				Notice = FText::GetEmpty();
				Progress = FText::FromString(FString::Printf(TEXT("Step %d of %d"), static_cast<int32>(Index), static_cast<int32>(Total)));
			}
			else if (Kind == TEXT("hint"))
			{
				Hint = FText::FromString(Text);
			}
			else if (Kind == TEXT("notice"))
			{
				Notice = FText::FromString(Text);
			}
			else if (Kind == TEXT("highlight"))
			{
				const FName Tab = TabForElement(Element);
				if (!Tab.IsNone())
				{
					FGlobalTabmanager::Get()->TryInvokeTab(FTabId(Tab));
				}
			}
			else if (Kind == TEXT("tutorial_completed"))
			{
				bCompleted = true;
				bRunning = false;
				Title = FText::FromString(TEXT("Tutorial completed!"));
				Body = FText::GetEmpty();
				Hint = FText::GetEmpty();
			}
			else if (Kind == TEXT("tutorial_failed"))
			{
				bRunning = false;
				Notice = FText::FromString(Text);
			}
		}
		if (bChanged)
		{
			const FString State = Session->Save();
			if (!State.IsEmpty())
			{
				FFileHelper::SaveStringToFile(State, *StatePath());
			}
		}
	}
};

class SRuvyxoPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRuvyxoPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		FRuvyxoController& C = FRuvyxoController::Get();
		C.Refresh();
		auto Label = [](const TCHAR* Text) { return FText::FromString(Text); };
		auto Action = [](const TCHAR* Text, TFunction<void()> Fn) {
			return SNew(SButton).Text(FText::FromString(Text)).OnClicked_Lambda([Fn]() { Fn(); return FReply::Handled(); });
		};
		ChildSlot
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SAssignNew(Combo, SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&C.Names)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(*Item)); })
					.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type) { Selected = Item; })
					[
						SNew(STextBlock).Text_Lambda([this]() { return Selected.IsValid() ? FText::FromString(*Selected) : FText::FromString(TEXT("Choose a tutorial")); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Action(TEXT("Start"), [this]() {
						FRuvyxoController& Ctl = FRuvyxoController::Get();
						Ctl.StartTutorial(Ctl.Names.IndexOfByPredicate([this](const TSharedPtr<FString>& N) { return N == Selected; }));
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
			[
				SNew(STextBlock).Text_Lambda([]() { return FRuvyxoController::Get().Progress; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(STextBlock).Text_Lambda([]() { return FRuvyxoController::Get().Title; }).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(STextBlock).AutoWrapText(true).Text_Lambda([]() { return FRuvyxoController::Get().Body; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text_Lambda([]() { return FRuvyxoController::Get().Hint; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f, 0.7f, 0.2f)).Text_Lambda([]() { return FRuvyxoController::Get().Notice; })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(TEXT("Show me"), []() { FRuvyxoController::Get().ShowMe(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(TEXT("Do it for me"), []() { FRuvyxoController::Get().DoIt(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(TEXT("Confirm step"), []() { FRuvyxoController::Get().Confirm(); })]
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[Action(TEXT("Skip"), []() { FRuvyxoController::Get().Skip(); })]
				+ SHorizontalBox::Slot().AutoWidth()[Action(TEXT("Restart"), []() { FRuvyxoController::Get().Restart(); })]
			]
		];
		(void)Label;
	}

private:
	TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TSharedPtr<FString> Selected;
};

class FRuvyxoTutorialEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FRuvyxoNative::Get().Load();
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(RuvyxoTabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) {
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SRuvyxoPanel)];
		})).SetDisplayName(FText::FromString(TEXT("Ruvyxo Tutorials"))).SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([]() {
			UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
			FToolMenuSection& Section = Menu->AddSection("RuvyxoTutorials", FText::FromString(TEXT("Ruvyxo")));
			Section.AddMenuEntry(
				"OpenRuvyxoTutorials",
				FText::FromString(TEXT("Ruvyxo Tutorials")),
				FText::FromString(TEXT("Open the interactive tutorials panel")),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(RuvyxoTabId); })));
		}));
	}

	virtual void ShutdownModule() override
	{
		FRuvyxoController::Get().Stop();
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(RuvyxoTabId);
		}
		UToolMenus::UnRegisterStartupCallback(this);
		FRuvyxoNative::Get().Unload();
	}
};

IMPLEMENT_MODULE(FRuvyxoTutorialEditorModule, RuvyxoTutorialEditor)
