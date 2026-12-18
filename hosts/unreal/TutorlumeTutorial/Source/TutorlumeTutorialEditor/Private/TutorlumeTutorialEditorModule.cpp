// Tutorlume - Unreal host: module, controller and dockable panel (Window > Tutorlume Tutorials, or Tools menu).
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
#include "TutorlumeNative.h"
#include "TutorlumeSession.h"
#include "TutorlumeTheme.h"
#include "ITutorlumeHost.h"
#include "Features/IModularFeatures.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ToolMenus.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

static const FName TutorlumeTabId(TEXT("TutorlumeTutorials"));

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
class FTutorlumeController
{
public:
	static FTutorlumeController& Get()
	{
		static FTutorlumeController Instance;
		return Instance;
	}

	TArray<TSharedPtr<FString>> Names;
	TArray<FString> Paths;
	TArray<TSharedPtr<FString>> LanguageOptions;
	TArray<TSharedPtr<FString>> LevelOptions = {MakeShared<FString>(TEXT("beginner")), MakeShared<FString>(TEXT("intermediate")), MakeShared<FString>(TEXT("advanced"))};
	FText Title, Body, Hint, Progress, Notice;
	/** Steps already done, from 0 to 1, for the progress bar. */
	float Fraction = 0.f;
	bool bRunning = false;
	bool bCompleted = false;

	// Learner preferences live in the per-project editor settings and apply to the open tutorial, keeping its progress.
	/** A panel label in the language chosen for the tutorial texts ({0}, {1}... are replaced by Args). English is built in. */
	FString TS(const TCHAR* Key, const TArray<FString>& Args = {}) const
	{
		const TMap<FString, FString>& Ui = CurrentUi();
		const FString* Found = Ui.Find(Key);
		FString Text = Found ? *Found : UiDefaults().FindRef(Key);
		if (Text.IsEmpty()) { Text = Key; }
		for (int32 Index = 0; Index < Args.Num(); ++Index)
		{
			Text.ReplaceInline(*FString::Printf(TEXT("{%d}"), Index), *Args[Index]);
		}
		return Text;
	}
	FText T(const TCHAR* Key, const TArray<FString>& Args = {}) const { return FText::FromString(TS(Key, Args)); }
	FString LevelLabel(const FString& Level) const { return TS(*Level); }
	FString LanguageLabel(const FString& Code) const
	{
		static const TMap<FString, FString> LanguageNames = {
			{TEXT("en"), TEXT("English")}, {TEXT("es"), TEXT("Spanish")}, {TEXT("pt"), TEXT("Português")},
			{TEXT("fr"), TEXT("Français")}, {TEXT("de"), TEXT("Deutsch")}, {TEXT("it"), TEXT("Italiano")},
		};
		if (Code == TEXT("auto")) { return TS(TEXT("languageAuto")); }
		if (Code == TEXT("default")) { return TS(TEXT("languageDefault")); }
		const FString* Name = LanguageNames.Find(Code);
		return Name ? *Name : Code;
	}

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
			Notice = T(TEXT("fileUnreadable"));
			return;
		}
		FString Error;
		Session = FTutorlumeSession::Create(Json, Error);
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
			if (Saved.Contains(TEXT("\"session\":\"completed\"")))
			{
				// A finished tutorial emits no commands, so the completed screen is set here.
				bCompleted = true;
				bRunning = false;
				Title = T(TEXT("completedTitle"));
				Body = Hint = Progress = FText::GetEmpty();
				Fraction = 1.f;
			}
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
		ETutorlumeOutcome Outcome = Session->DoIt();
		if (Outcome == ETutorlumeOutcome::NeedsConfirmation)
		{
			const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNo, T(TEXT("confirmAction")));
			Outcome = Session->ConfirmAction(Answer == EAppReturnType::Yes);
		}
		Report(Outcome);
		Pump();
	}

private:
	TSharedPtr<FTutorlumeSession> Session;
	FTSTicker::FDelegateHandle Ticker;
	FString TutorialId;
	int32 CurrentIndex = INDEX_NONE;
	TMap<FString, FString> Descriptions;

	mutable FString UiKey;
	mutable bool bUiReady = false;
	mutable TMap<FString, FString> UiCache;

	static const TMap<FString, FString>& UiDefaults()
	{
		static const TMap<FString, FString> Defaults = {
		{TEXT("stepOf"), TEXT("Step {0} of {1}")},
		{TEXT("showMe"), TEXT("Show me")},
		{TEXT("doItForMe"), TEXT("Do it for me")},
		{TEXT("confirmStep"), TEXT("Confirm step")},
		{TEXT("skip"), TEXT("Skip")},
		{TEXT("restart"), TEXT("Restart")},
		{TEXT("allTutorials"), TEXT("All tutorials")},
		{TEXT("start"), TEXT("Start")},
		{TEXT("chooseTutorial"), TEXT("Choose a tutorial")},
		{TEXT("openFile"), TEXT("Open file…")},
		{TEXT("noTutorials"), TEXT("No *.tutorial.json found")},
		{TEXT("pickAndStart"), TEXT("Pick a tutorial and press Start.")},
		{TEXT("fileUnreadable"), TEXT("The tutorial file could not be read.")},
		{TEXT("invalidTutorial"), TEXT("The tutorial is not valid:")},
		{TEXT("language"), TEXT("Language")},
		{TEXT("level"), TEXT("Level")},
		{TEXT("hints"), TEXT("Hints")},
		{TEXT("languageAuto"), TEXT("Auto")},
		{TEXT("languageDefault"), TEXT("Tutorial's own text")},
		{TEXT("beginner"), TEXT("Beginner")},
		{TEXT("intermediate"), TEXT("Intermediate")},
		{TEXT("advanced"), TEXT("Advanced")},
		{TEXT("completedTitle"), TEXT("Tutorial completed!")},
		{TEXT("completedBody"), TEXT("Nice work. You can restart it or pick another tutorial.")},
		{TEXT("tutorialStopped"), TEXT("The tutorial stopped.")},
		{TEXT("confirmAction"), TEXT("This action changes your project. Let the tutorial do it for you?")},
		{TEXT("confirmYes"), TEXT("Yes, do it")},
		{TEXT("confirmNo"), TEXT("No")},
		{TEXT("actionFailed"), TEXT("The automatic action failed. Do this step by hand.")},
		{TEXT("handOnly"), TEXT("This step has to be done by hand.")},
		{TEXT("lookAt"), TEXT("Look at: {0}")},
		{TEXT("windowExplorer"), TEXT("the Explorer window")},
		{TEXT("windowProperties"), TEXT("the Properties window")},
		{TEXT("windowOutput"), TEXT("the Output window")},
		{TEXT("commandsHelp"), TEXT("Commands: [s]how me  [d]o it for me  [c]onfirm step  s[k]ip  [q]uit. Press Enter to refresh.")},
		{TEXT("terminalStep"), TEXT("Step {0}/{1}: {2}")},
		{TEXT("terminalConfirm"), TEXT("Run '{0}' for you? It changes your project.")},
		{TEXT("terminalCompleted"), TEXT("Tutorial completed!")},
		{TEXT("terminalStopped"), TEXT("Tutorial stopped: {0}")},
		{TEXT("terminalYesNo"), TEXT("[y/N]")},
		};
		return Defaults;
	}

	/** Labels for the Language preference: the *.ui.json table that fits ("auto" follows the editor language), or empty for English. */
	const TMap<FString, FString>& CurrentUi() const
	{
		const FString Preference = Language();
		const FString Requested = Preference == TEXT("auto") ? FInternationalization::Get().GetCurrentCulture()->GetName() : Preference;
		if (bUiReady && UiKey == Requested)
		{
			return UiCache;
		}
		UiKey = Requested;
		bUiReady = true;
		UiCache.Reset();
		if (Preference == TEXT("default"))
		{
			return UiCache;
		}
		TMap<FString, TSharedPtr<FJsonObject>> Tables;
		for (const FString& Root : TutorialRoots())
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *FPaths::Combine(Root, TEXT("*.ui.json")), true, false);
			for (const FString& File : Files)
			{
				FString Text, Kind, Locale;
				TSharedPtr<FJsonObject> Doc;
				const TSharedPtr<FJsonObject>* Strings = nullptr;
				if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(Root, File)) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Doc) && Doc.IsValid()
					&& Doc->TryGetStringField(TEXT("kind"), Kind) && Kind == TEXT("ui") && Doc->TryGetStringField(TEXT("locale"), Locale) && Doc->TryGetObjectField(TEXT("strings"), Strings))
				{
					Tables.Add(Locale, *Strings);
				}
			}
		}
		TArray<FString> Available;
		Tables.GenerateKeyArray(Available);
		const FString Chosen = Requested.IsEmpty() ? FString() : FTutorlumeSession::ChooseLocale(Requested, Available, FString());
		if (const TSharedPtr<FJsonObject>* Table = Tables.Find(Chosen))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Table)->Values)
			{
				FString Label;
				if (Entry.Value->TryGetString(Label)) { UiCache.Add(Entry.Key, Label); }
			}
		}
		return UiCache;
	}

	static constexpr const TCHAR* PrefSection = TEXT("Tutorlume.Tutorial");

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
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("TutorlumeTutorial")))
		{
			Roots.Add(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Tutorials")));
		}
		Roots.Add(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tutorlume/Tutorials")));
		for (ITutorlumeHost* Host : IModularFeatures::Get().GetModularFeatureImplementations<ITutorlumeHost>(ITutorlumeHost::FeatureName()))
		{
			Roots.Add(Host->TutorialDirectory());
		}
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
		return FTutorlumeSession::ChooseLocale(FInternationalization::Get().GetCurrentCulture()->GetName(), Available, FString());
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

	FString StatePath() const { return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tutorlume"), TutorialId + TEXT(".state.json")); }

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

	void Report(ETutorlumeOutcome Outcome)
	{
		if (Outcome == ETutorlumeOutcome::Unsupported)
		{
			Notice = T(TEXT("handOnly"));
		}
		else if (Outcome == ETutorlumeOutcome::Failed)
		{
			Notice = T(TEXT("actionFailed"));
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
				Fraction = Total > 0 ? static_cast<float>((Index - 1) / Total) : 0.f;
				Progress = T(TEXT("stepOf"), {FString::FromInt(static_cast<int32>(Index)), FString::FromInt(static_cast<int32>(Total))});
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
				Title = T(TEXT("completedTitle"));
				Fraction = 1.f;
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

class STutorlumePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STutorlumePanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&)
	{
		FTutorlumeController& C = FTutorlumeController::Get();
		C.Refresh();
		C.RefreshLanguages(C.Names.Num() > 0 ? 0 : INDEX_NONE);
		const TutorlumeTheme::FStyle& Theme = TutorlumeTheme::FStyle::Get();
		// A chunky button: the style on top of a darker strip that shows below it.
		auto Action = [&Theme](const TCHAR* Key, TFunction<void()> Fn, bool bPrimary) {
			return SNew(SBorder)
				.BorderImage(bPrimary ? &Theme.AccentShadow : &Theme.BorderShadow)
				.Padding(FMargin(0.f, 0.f, 0.f, 3.f))
				[
					SNew(SButton)
					.ButtonStyle(bPrimary ? &Theme.Primary : &Theme.Secondary)
					.HAlign(HAlign_Center)
					.OnClicked_Lambda([Fn]() { Fn(); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Font(TutorlumeTheme::Font(TEXT("ExtraBold"), 10))
						.ColorAndOpacity(bPrimary ? Theme.OnAccent : Theme.Text)
						.Text_Lambda([Key]() { return FTutorlumeController::Get().T(Key).ToUpper(); })
					]
				];
		};
		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(&Theme.Window)
			.ForegroundColor(Theme.Text)
			.Padding(4.f)
			[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SAssignNew(Combo, SComboBox<TSharedPtr<FString>>)
					.ButtonStyle(&Theme.Field)
					.OptionsSource(&C.Names)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Regular"), 10)).Text(FText::FromString(*Item)); })
					.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Item, ESelectInfo::Type)
					{
						Selected = Item;
						FTutorlumeController& Ctl = FTutorlumeController::Get();
						Ctl.RefreshLanguages(Ctl.Names.IndexOfByPredicate([this](const TSharedPtr<FString>& N) { return N == Selected; }));
						if (LanguageCombo.IsValid()) { LanguageCombo->RefreshOptions(); }
					})
					[
						SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).Text_Lambda([this]() { return Selected.IsValid() ? FText::FromString(*Selected) : FTutorlumeController::Get().T(TEXT("chooseTutorial")); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Action(TEXT("start"), [this]() {
						FTutorlumeController& Ctl = FTutorlumeController::Get();
						Ctl.StartTutorial(Ctl.Names.IndexOfByPredicate([this](const TSharedPtr<FString>& N) { return N == Selected; }));
					}, true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).ColorAndOpacity(Theme.Muted).Text_Lambda([]() { return FTutorlumeController::Get().T(TEXT("language")); })]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SAssignNew(LanguageCombo, SComboBox<TSharedPtr<FString>>)
					.ButtonStyle(&Theme.Field)
					.OptionsSource(&C.LanguageOptions)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Regular"), 10)).Text(FText::FromString(FTutorlumeController::Get().LanguageLabel(*Item))); })
					.OnSelectionChanged_Lambda([](TSharedPtr<FString> Item, ESelectInfo::Type Info)
					{
						if (Item.IsValid() && Info != ESelectInfo::Direct) { FTutorlumeController::Get().SetLanguage(*Item); }
					})
					[
						SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).Text_Lambda([]() { return FText::FromString(FTutorlumeController::Get().LanguageLabel(FTutorlumeController::Get().Language())); })
					]
				]
			]
			// Translated names do not fit beside the language in a narrow tab, so the level has its own row.
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)[SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).ColorAndOpacity(Theme.Muted).Text_Lambda([]() { return FTutorlumeController::Get().T(TEXT("level")); })]
				+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0, 0, 8, 0)
				[
					SNew(SComboBox<TSharedPtr<FString>>)
					.ButtonStyle(&Theme.Field)
					.OptionsSource(&C.LevelOptions)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) { return SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Regular"), 10)).Text(FText::FromString(FTutorlumeController::Get().LevelLabel(*Item))); })
					.OnSelectionChanged_Lambda([](TSharedPtr<FString> Item, ESelectInfo::Type Info)
					{
						if (Item.IsValid() && Info != ESelectInfo::Direct) { FTutorlumeController::Get().SetLevel(*Item); }
					})
					[
						SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).Text_Lambda([]() { return FText::FromString(FTutorlumeController::Get().LevelLabel(FTutorlumeController::Get().Level())); })
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([]() { return FTutorlumeController::Get().Hints() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([](ECheckBoxState State) { FTutorlumeController::Get().SetHints(State == ECheckBoxState::Checked); })
					[
						SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).ColorAndOpacity(Theme.Muted).Text_Lambda([]() { return FTutorlumeController::Get().T(TEXT("hints")); })
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 8, 8, 2).HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(TutorlumeTheme::Font(TEXT("Bold"), 9)).ColorAndOpacity(Theme.Muted)
				.Text_Lambda([]() { return FTutorlumeController::Get().Progress.ToUpper(); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
			[
				SNew(SBox).HeightOverride(7.f)
				[
					SNew(SProgressBar)
					.Style(&Theme.Bar)
					.BorderPadding(FVector2D::ZeroVector)
					.Percent_Lambda([]() { return TOptional<float>(FTutorlumeController::Get().Fraction); })
					.FillColorAndOpacity(Theme.Accent)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				SNew(SBorder).BorderImage(&Theme.Card).Padding(14.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).AutoWrapText(true).Font(TutorlumeTheme::Font(TEXT("ExtraBold"), 14))
						.Text_Lambda([]() { return FTutorlumeController::Get().Title; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
					[
						SNew(STextBlock).AutoWrapText(true).Font(TutorlumeTheme::Font(TEXT("Regular"), 10))
						.Text_Lambda([]() { return FTutorlumeController::Get().Body; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
					[
						SNew(SBorder).BorderImage(&Theme.HintCard).Padding(0.f)
						.Visibility_Lambda([]() { return FTutorlumeController::Get().Hint.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()
							[
								SNew(SBox).WidthOverride(3.f)[SNew(SBorder).BorderImage(&Theme.HintBar)]
							]
							+ SHorizontalBox::Slot().FillWidth(1.f).Padding(10, 8)
							[
								SNew(STextBlock).AutoWrapText(true).Font(TutorlumeTheme::Font(TEXT("Regular"), 10))
								.Text_Lambda([]() { return FTutorlumeController::Get().Hint; })
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).AutoWrapText(true).Font(TutorlumeTheme::Font(TEXT("Bold"), 10)).ColorAndOpacity(Theme.Accent)
						.Text_Lambda([]() { return FTutorlumeController::Get().Notice; })
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8)
			[
				// Wraps onto more rows when translated labels do not fit.
				SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4, 4))
				+ SWrapBox::Slot()[Action(TEXT("showMe"), []() { FTutorlumeController::Get().ShowMe(); }, false)]
				+ SWrapBox::Slot()[Action(TEXT("doItForMe"), []() { FTutorlumeController::Get().DoIt(); }, true)]
				+ SWrapBox::Slot()[Action(TEXT("confirmStep"), []() { FTutorlumeController::Get().Confirm(); }, true)]
				+ SWrapBox::Slot()[Action(TEXT("skip"), []() { FTutorlumeController::Get().Skip(); }, false)]
				+ SWrapBox::Slot()[Action(TEXT("restart"), []() { FTutorlumeController::Get().Restart(); }, false)]
			]
			]
		];
	}

private:
	TSharedPtr<SComboBox<TSharedPtr<FString>>> Combo;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> LanguageCombo;
	TSharedPtr<FString> Selected;
};

class FTutorlumeTutorialEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FTutorlumeNative::Get().Load();
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TutorlumeTabId, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&) {
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(STutorlumePanel)];
		})).SetDisplayName(FText::FromString(TEXT("Tutorlume Tutorials"))).SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([]() {
			UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
			FToolMenuSection& Section = Menu->AddSection("TutorlumeTutorials", FText::FromString(TEXT("Tutorlume")));
			Section.AddMenuEntry(
				"OpenTutorlumeTutorials",
				FText::FromString(TEXT("Tutorlume Tutorials")),
				FText::FromString(TEXT("Open the interactive tutorials panel")),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(TutorlumeTabId); })));
		}));
	}

	virtual void ShutdownModule() override
	{
		FTutorlumeController::Get().Stop();
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TutorlumeTabId);
		}
		UToolMenus::UnRegisterStartupCallback(this);
		FTutorlumeNative::Get().Unload();
	}
};

IMPLEMENT_MODULE(FTutorlumeTutorialEditorModule, TutorlumeTutorialEditor)
