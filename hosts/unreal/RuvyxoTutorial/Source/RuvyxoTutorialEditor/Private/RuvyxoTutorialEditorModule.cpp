// Ruvyxo Tutorial Engine - Unreal host: module, controller and dockable panel (Window > Ruvyxo Tutorials, or Tools menu).
#include "Containers/Ticker.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Misc/ConfigCacheIni.h"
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
#include "Widgets/Input/SCheckBox.h"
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

FString LevelLabel(const FString& Level)
{
	return Level == TEXT("advanced") ? TEXT("Advanced") : Level == TEXT("intermediate") ? TEXT("Intermediate") : TEXT("Beginner");
}

FString LanguageLabel(const FString& Code)
{
	static const TMap<FString, FString> Names = {
		{TEXT("auto"), TEXT("Auto")}, {TEXT("default"), TEXT("Tutorial's own text")}, {TEXT("en"), TEXT("English")}, {TEXT("es"), TEXT("Español")},
		{TEXT("pt"), TEXT("Português")}, {TEXT("fr"), TEXT("Français")}, {TEXT("de"), TEXT("Deutsch")}, {TEXT("it"), TEXT("Italiano")},
	};
	const FString* Name = Names.Find(Code);
	return Name ? *Name : Code;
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
	TArray<TSharedPtr<FString>> LanguageOptions;
	TArray<TSharedPtr<FString>> LevelOptions = {MakeShared<FString>(TEXT("beginner")), MakeShared<FString>(TEXT("intermediate")), MakeShared<FString>(TEXT("advanced"))};
	FText Title, Body, Hint, Progress, Notice;
	bool bRunning = false;
	bool bCompleted = false;

	// Learner preferences live in the per-project editor settings and apply to the open tutorial, keeping its progress.
	FString Language() const { return GetPref(TEXT("Language"), TEXT("auto")); }
	FString Level() const
	{
		const FString Value = GetPref(TEXT("Level"), TEXT("beginner"));
		return (Value == TEXT("intermediate") || Value == TEXT("advanced")) ? Value : TEXT("beginner");
	}
	bool Hints() const { return GetPref(TEXT("Hints"), TEXT("1")) != TEXT("0"); }
	void SetLanguage(const FString& Code) { SetPref(TEXT("Language"), Code); Reload(); }
	void SetLevel(const FString& Value) { SetPref(TEXT("Level"), Value); Reload(); }
	void SetHints(bool bOn) { SetPref(TEXT("Hints"), bOn ? TEXT("1") : TEXT("0")); Reload(); }

	/** Language choices for the tutorial at Index (the open one when negative): Auto, the tutorial's own text, and each string table found. */
	void RefreshLanguages(int32 Index)
	{
		LanguageOptions.Reset();
		LanguageOptions.Add(MakeShared<FString>(TEXT("auto")));
		LanguageOptions.Add(MakeShared<FString>(TEXT("default")));
		FString Id = TutorialId;
		FString Json;
		if (Index >= 0 && Paths.IsValidIndex(Index) && FFileHelper::LoadFileToString(Json, *Paths[Index]))
		{
			Id = ParseId(Json);
		}
		TArray<FString> Locales;
		FindTables(Id).GenerateKeyArray(Locales);
		Locales.Sort();
		for (const FString& Locale : Locales)
		{
			LanguageOptions.Add(MakeShared<FString>(Locale));
		}
	}

	void Refresh()
	{
		Names.Reset();
		Paths.Reset();
		const TArray<FString> Roots = TutorialRoots();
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
		CurrentIndex = Index;
		TutorialId = ParseId(Json);
		ReadDescriptions(Json);
		Session->SetProfile(Level(), Hints());
		const TMap<FString, FString> Tables = FindTables(TutorialId);
		const FString Locale = EffectiveLocale(Tables);
		if (!Locale.IsEmpty())
		{
			Session->Localize(Tables.FindRef(Locale));
			OverlayDescriptions(Tables.FindRef(Locale)); // the core localizes titles and hints; descriptions are shown by this host
		}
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

	void Reload()
	{
		if (!Session.IsValid() || bCompleted)
		{
			return;
		}
		Pump(); // saves the progress, which the new session restores
		StartTutorial(CurrentIndex);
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
	int32 CurrentIndex = INDEX_NONE;
	TMap<FString, FString> Descriptions;

	static constexpr const TCHAR* PrefSection = TEXT("Ruvyxo.Tutorial");

	static FString GetPref(const TCHAR* Key, const FString& Default)
	{
		FString Value;
		return GConfig && GConfig->GetString(PrefSection, Key, Value, GEditorPerProjectIni) ? Value : Default;
	}

	static void SetPref(const TCHAR* Key, const FString& Value)
	{
		if (GConfig)
		{
			GConfig->SetString(PrefSection, Key, *Value, GEditorPerProjectIni);
			GConfig->Flush(false, GEditorPerProjectIni);
		}
	}

	static TArray<FString> TutorialRoots()
	{
		TArray<FString> Roots;
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RuvyxoTutorial")))
		{
			Roots.Add(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials")));
		}
		Roots.Add(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Ruvyxo/Tutorials")));
		return Roots;
	}

	/** Locale -> string table JSON for a tutorial id, from every *.strings.json next to the tutorials. */
	static TMap<FString, FString> FindTables(const FString& Id)
	{
		TMap<FString, FString> Found;
		for (const FString& Root : TutorialRoots())
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *FPaths::Combine(Root, TEXT("*.strings.json")), true, false);
			for (const FString& File : Files)
			{
				FString Text, TableId, Locale;
				TSharedPtr<FJsonObject> Doc;
				if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(Root, File)) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) && Doc.IsValid()
					&& Doc->TryGetStringField(TEXT("tutorialId"), TableId) && TableId == Id && Doc->TryGetStringField(TEXT("locale"), Locale) && !Locale.IsEmpty())
				{
					Found.Add(Locale, Text);
				}
			}
		}
		return Found;
	}

	/** The locale whose table applies for the Language preference, or empty for the tutorial's own text. */
	FString EffectiveLocale(const TMap<FString, FString>& Tables) const
	{
		const FString Preference = Language();
		if (Preference == TEXT("default"))
		{
			return FString();
		}
		if (Preference != TEXT("auto"))
		{
			return Tables.Contains(Preference) ? Preference : FString();
		}
		TArray<FString> Available;
		Tables.GenerateKeyArray(Available);
		return FRuvyxoSession::ChooseLocale(FInternationalization::Get().GetCurrentCulture()->GetName(), Available, FString());
	}

	void OverlayDescriptions(const FString& TableJson)
	{
		TSharedPtr<FJsonObject> Doc;
		const TSharedPtr<FJsonObject>* Steps = nullptr;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TableJson), Doc) && Doc.IsValid() && Doc->TryGetObjectField(TEXT("steps"), Steps))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Steps)->Values)
			{
				const TSharedPtr<FJsonObject>* Texts = nullptr;
				FString Description;
				if (Entry.Value->TryGetObject(Texts) && (*Texts)->TryGetStringField(TEXT("description"), Description))
				{
					Descriptions.Add(Entry.Key, Description);
				}
			}
		}
	}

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
		C.RefreshLanguages(C.Names.Num() > 0 ? 0 : INDEX_NONE);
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
					.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
					{
						Selected = Item;
						FRuvyxoController& Ctl = FRuvyxoController::Get();
						Ctl.RefreshLanguages(Ctl.Names.IndexOfByPredicate([this](const TSharedPtr<FString>& N) { return N == Selected; }));
						if (LanguageCombo.IsValid()) { LanguageCombo->RefreshOptions(); }
					})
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
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(STextBlock).Text(FText::FromString(TEXT("Language")))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SAssignNew(LanguageCombo, SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&C.LanguageOptions)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(LanguageLabel(*Item))); })
					.OnSelectionChanged_Lambda([](TSharedPtr<FString> Item, ESelectInfo::Type Info)
					{
						if (Item.IsValid() && Info != ESelectInfo::Direct) { FRuvyxoController::Get().SetLanguage(*Item); }
					})
					[
						SNew(STextBlock).Text_Lambda([]() { return FText::FromString(LanguageLabel(FRuvyxoController::Get().Language())); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(STextBlock).Text(FText::FromString(TEXT("Level")))]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SNew(SComboBox<TSharedPtr<FString>>)
					.OptionsSource(&C.LevelOptions)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Text(FText::FromString(LevelLabel(*Item))); })
					.OnSelectionChanged_Lambda([](TSharedPtr<FString> Item, ESelectInfo::Type Info)
					{
						if (Item.IsValid() && Info != ESelectInfo::Direct) { FRuvyxoController::Get().SetLevel(*Item); }
					})
					[
						SNew(STextBlock).Text_Lambda([]() { return FText::FromString(LevelLabel(FRuvyxoController::Get().Level())); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([]() { return FRuvyxoController::Get().Hints() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([](ECheckBoxState State) { FRuvyxoController::Get().SetHints(State == ECheckBoxState::Checked); })
					[
						SNew(STextBlock).Text(FText::FromString(TEXT("Hints")))
					]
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
	TSharedPtr<SComboBox<TSharedPtr<FString>>> LanguageCombo;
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
