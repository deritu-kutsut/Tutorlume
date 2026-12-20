using System.Collections.Generic;
using System.IO;
using NUnit.Framework;
using Tutorlume.Tutorials.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Tutorlume.Tutorials.Tests
{
    public class HostTests
    {
        TutorialSession _session;

        static string ExampleJson()
        {
            var info = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(TutorialSession).Assembly);
            return File.ReadAllText(Path.Combine(info.resolvedPath, "Editor", "Tutorials", "first-object.tutorial.json"));
        }

        [SetUp]
        public void SetUp()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            TutorialController.ConfirmDialog = _ => true;
            foreach (var key in PrefKeys) EditorPrefs.DeleteKey(key);
            EditorPrefs.SetString("Tutorlume.Tutorial.Language", "default"); // deterministic, whatever the machine language is
        }

        static readonly string[] PrefKeys = { "Tutorlume.Tutorial.Language", "Tutorlume.Tutorial.Level", "Tutorlume.Tutorial.Hints" };

        [TearDown]
        public void TearDown()
        {
            _session?.Dispose();
            TutorialController.Stop();
            EditorPrefs.DeleteKey("Tutorlume.Tutorial.State.first-object");
            foreach (var key in PrefKeys) EditorPrefs.DeleteKey(key);
        }

        TutorialSession Start(string json)
        {
            _session = TutorialSession.Create(json, new UnityEditorAdapter(), out var error);
            Assert.NotNull(_session, error);
            Assert.IsTrue(_session.Start());
            _session.Tick();
            return _session;
        }

        static string Step(TutorialSession s) => (string)s.Snapshot()["step"];
        static string SessionState(TutorialSession s) => (string)s.Snapshot()["session"];
        static bool AlreadyDone(TutorialSession s) => (bool)s.Snapshot()["alreadyDone"];

        [Test]
        public void NativeCoreLoads() => Assert.AreEqual("0.2.0", TutorialSession.CoreVersion);

        [Test]
        public void InvalidTutorialReportsDiagnostics()
        {
            var s = TutorialSession.Create("{\"schemaVersion\":\"1.0\"}", new UnityEditorAdapter(), out var error);
            Assert.IsNull(s);
            StringAssert.Contains("definition.missing_property", error);
        }

        [Test]
        public void FirstObjectTutorialRunsWithDoItForMe()
        {
            var s = Start(ExampleJson());
            Assert.AreEqual("create-object", Step(s));

            Assert.AreEqual(ActionOutcome.Executed, s.DoIt());
            s.Tick();
            var player = GameObject.Find("Player");
            Assert.NotNull(player);
            Assert.AreEqual("select-object", Step(s));

            Assert.AreEqual(ActionOutcome.Executed, s.DoIt());
            s.Tick();
            Assert.AreSame(player, Selection.activeGameObject);
            Assert.AreEqual("add-component", Step(s));

            Assert.AreEqual(ActionOutcome.Executed, s.DoIt());
            s.Tick();
            Assert.NotNull(player.GetComponent<Rigidbody>());
            Assert.AreEqual("set-mass", Step(s));

            Assert.AreEqual(ActionOutcome.NeedsConfirmation, s.DoIt()); // modifying a property is risk 3
            Assert.AreEqual(1f, player.GetComponent<Rigidbody>().mass, "nothing changes before the user agrees");
            Assert.AreEqual(ActionOutcome.Executed, s.ConfirmAction(true));
            s.Tick();
            Assert.AreEqual(2f, player.GetComponent<Rigidbody>().mass);
            Assert.AreEqual("finish", Step(s));

            s.Confirm();
            s.Tick();
            Assert.AreEqual("completed", SessionState(s));
        }

        [Test]
        public void ManualWorkIsDetectedLikeAutomaticWork()
        {
            var s = Start(ExampleJson());
            var player = new GameObject("Player");
            s.Tick();
            Assert.AreEqual("select-object", Step(s));
            Selection.activeGameObject = player;
            s.Tick();
            Assert.AreEqual("add-component", Step(s));
            player.AddComponent<Rigidbody>().mass = 2f;
            s.Tick();
            // The mass was already 2 when set-mass was shown: it waits for Confirm step instead of being skipped unseen.
            Assert.AreEqual("set-mass", Step(s));
            Assert.IsTrue(AlreadyDone(s));
            s.Confirm();
            s.Tick();
            Assert.AreEqual("finish", Step(s));
        }

        [Test]
        public void DecliningTheConfirmationChangesNothing()
        {
            var player = new GameObject("Player");
            player.AddComponent<Rigidbody>();
            Selection.activeGameObject = player;
            var s = Start(ExampleJson());
            for (int i = 0; i < 3; i++) { Assert.IsTrue(AlreadyDone(s)); s.Confirm(); s.Tick(); } // already done in the scene
            Assert.AreEqual("set-mass", Step(s));
            Assert.AreEqual(ActionOutcome.NeedsConfirmation, s.DoIt());
            Assert.AreEqual(ActionOutcome.Denied, s.ConfirmAction(false));
            Assert.AreEqual(1f, player.GetComponent<Rigidbody>().mass);
            Assert.AreEqual("set-mass", Step(s));
        }

        [Test]
        public void TwoObjectsWithTheSameNameAreNeverGuessed()
        {
            new GameObject("Light");
            new GameObject("Light");
            var s = Start("{\"schemaVersion\":\"1.0\",\"id\":\"amb\",\"title\":\"A\",\"steps\":[" +
                          "{\"id\":\"pick\",\"title\":\"Pick\",\"goal\":{\"type\":\"object-exists\",\"object\":{\"name\":\"Light\"}}}," +
                          "{\"id\":\"end\",\"title\":\"End\"}]}");
            Assert.AreEqual("pick", Step(s));
            StringAssert.Contains("runtime.ambiguous_object", s.Diagnostics);
        }

        [Test]
        public void ProgressSurvivesSaveAndRestore()
        {
            var s = Start(ExampleJson());
            s.DoIt(); s.Tick(); s.DoIt(); s.Tick();
            Assert.AreEqual("add-component", Step(s));
            string saved = s.Save();
            s.Dispose();
            _session = TutorialSession.Create(ExampleJson(), new UnityEditorAdapter(), out _);
            Assert.IsTrue(_session.Restore(saved));
            _session.Tick();
            Assert.AreEqual("add-component", Step(_session));
        }

        [Test]
        public void AdapterReadsAndWritesPropertiesWithUndo()
        {
            var go = new GameObject("Crate");
            go.AddComponent<Rigidbody>();
            var adapter = new UnityEditorAdapter();
            var found = (Dictionary<string, object>)MiniJson.Parse(adapter.Handle("{\"op\":\"resolve\",\"object\":{\"name\":\"Crate\",\"objectType\":\"Rigidbody\"}}"));
            Assert.AreEqual("found", found["status"]);
            string handle = (string)found["handle"];
            var set = (Dictionary<string, object>)MiniJson.Parse(adapter.Handle(
                "{\"op\":\"execute\",\"action\":\"editor.set_property\",\"args\":{\"object\":{\"name\":\"Crate\"},\"component\":\"Rigidbody\",\"property\":\"mass\",\"value\":5}}"));
            Assert.AreEqual(true, set["ok"], set["error"] as string);
            var read = (Dictionary<string, object>)MiniJson.Parse(adapter.Handle("{\"op\":\"get_property\",\"handle\":\"" + handle + "\",\"component\":\"Rigidbody\",\"property\":\"mass\"}"));
            Assert.AreEqual(5.0, read["value"]);
            var bad = (Dictionary<string, object>)MiniJson.Parse(adapter.Handle(
                "{\"op\":\"execute\",\"action\":\"editor.create_folder\",\"args\":{\"path\":\"../Outside\"}}"));
            Assert.AreEqual(false, bad["ok"]);
        }

        [Test]
        public void StepAlreadyDoneWaitsWithANoticeForConfirmStep()
        {
            new GameObject("Player");
            Assert.IsTrue(TutorialController.Load(ExampleJson()));
            Assert.AreEqual("Create an object named Player", TutorialController.Current.Title);
            Assert.AreEqual("Already done in your project. Read this step, then press Confirm step to continue.", TutorialController.Current.Notice);
            Assert.IsTrue(TutorialController.Running, "the Confirm step button is enabled while the tutorial runs");
            TutorialController.Pump();
            Assert.AreEqual("Create an object named Player", TutorialController.Current.Title, "it waits");

            // The waiting state survives a reload of the saved progress.
            TutorialController.Stop();
            Assert.IsTrue(TutorialController.Load(ExampleJson()));
            Assert.AreEqual("Create an object named Player", TutorialController.Current.Title);
            StringAssert.StartsWith("Already done", TutorialController.Current.Notice);

            TutorialController.Confirm();
            Assert.AreEqual("Select Player", TutorialController.Current.Title);
            Assert.AreEqual("completed", (string)((Dictionary<string, object>)TutorialController.Session.Snapshot()["steps"])["create-object"]);
        }

        [Test]
        public void ControllerLoadsAppliesCommandsAndResumes()
        {
            Assert.IsTrue(TutorialController.Load(ExampleJson()));
            Assert.AreEqual("Create an object named Player", TutorialController.Current.Title);
            Assert.AreEqual(1, TutorialController.Current.Index);
            TutorialController.DoIt();
            Assert.AreEqual("Select Player", TutorialController.Current.Title);
            Assert.IsFalse(TutorialController.Load("{\"nope\":1}"));
            Assert.IsNotEmpty(TutorialController.LoadError);
        }

        // The pseudo-locale (en-XA) table is a test-only fixture outside the package: English marked with a "[XA] " prefix.
        static string FixtureDir()
        {
            var info = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(TutorialSession).Assembly);
            return Path.GetFullPath(Path.Combine(info.resolvedPath, "..", "..", "..", "tests", "fixtures"));
        }

        // AssetDatabase only lists files inside Assets: copy a fixture there for the length of the test.
        static string AddFixtureTable(string fixture, string folder, string name)
        {
            Directory.CreateDirectory(folder);
            string path = Path.Combine(folder, name);
            File.WriteAllText(path, File.ReadAllText(Path.Combine(FixtureDir(), fixture)));
            AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceSynchronousImport);
            return path;
        }

        static void RemoveFixtureTable(string path)
        {
            File.Delete(path);
            if (File.Exists(path + ".meta")) File.Delete(path + ".meta");
            AssetDatabase.Refresh();
        }

        [Test]
        public void StringTablesAreFoundAndLocalizeTheController()
        {
            Assert.IsEmpty(TutorialController.FindStringTables("first-object"), "no translated table ships with the package");
            string fixtureDir = "Assets/TutorlumeTestTables";
            string table = AddFixtureTable("strings/first-object.en-XA.strings.json", fixtureDir, "first-object.en-XA.strings.json");
            var uiTable = AddFixtureTable("ui/tutorlume.en-XA.ui.json", fixtureDir, "tutorlume.en-XA.ui.json");
            try
            {
                var tables = TutorialController.FindStringTables("first-object");
                Assert.IsTrue(tables.ContainsKey("en-XA"), "the en-XA test table is found");

                TutorialController.Language = "en-XA";
                Assert.IsTrue(TutorialController.Load(ExampleJson()));
                Assert.AreEqual("[XA] Create an object named Player", TutorialController.Current.Title);
                StringAssert.Contains("[XA]", TutorialController.Current.Description);
                StringAssert.Contains("hierarchy", TutorialController.Current.Description);
                Assert.AreEqual("[XA] Create your first object and add a component", TutorialController.TutorialTitle);

                TutorialController.DoIt(); TutorialController.DoIt();
                Assert.AreEqual("[XA] Add a Rigidbody", TutorialController.Current.Title);
                StringAssert.Contains("[XA]", TutorialController.Current.Hint);
                StringAssert.Contains("Tip", TutorialController.Current.Hint);

                // Switching language keeps the progress.
                TutorialController.Language = "default";
                Assert.AreEqual("Add a Rigidbody", TutorialController.Current.Title);
                StringAssert.Contains("Tip", TutorialController.Current.Hint);
                Assert.IsFalse(TutorialController.Current.Hint.Contains("[XA]"));
                Assert.AreEqual(3, TutorialController.Current.Index);
            }
            finally
            {
                TutorialController.Language = "default";
                RemoveFixtureTable(table);
                RemoveFixtureTable(uiTable);
                UiText.Reload();
                if (Directory.Exists(fixtureDir) && Directory.GetFileSystemEntries(fixtureDir).Length == 0) Directory.Delete(fixtureDir);
                AssetDatabase.Refresh();
            }
        }

        [Test]
        public void HintsAndLevelAreAppliedAndRemembered()
        {
            TutorialController.Load(ExampleJson());
            var player = new GameObject("Player");
            Selection.activeGameObject = player;
            TutorialController.Pump();
            Assert.AreEqual("Select Player", TutorialController.Current.Title, "already selected when shown: it waits");
            TutorialController.Confirm();
            Assert.AreEqual("Add a Rigidbody", TutorialController.Current.Title);
            Assert.IsNotEmpty(TutorialController.Current.Hint);

            TutorialController.Hints = false;
            Assert.AreEqual("Add a Rigidbody", TutorialController.Current.Title);
            Assert.IsEmpty(TutorialController.Current.Hint, "hints can be turned off");
            Assert.AreEqual(0, EditorPrefs.GetInt("Tutorlume.Tutorial.Hints", 1));

            TutorialController.Level = "expert"; // ignored
            Assert.AreEqual("beginner", TutorialController.Level);
            TutorialController.Level = "advanced";
            Assert.AreEqual("advanced", EditorPrefs.GetString("Tutorlume.Tutorial.Level"));
        }

        [Test]
        public void LocaleNegotiationAndProfileGoThroughTheNativeCore()
        {
            var have = new List<string> { "en", "en-XA", "pt-BR" };
            Assert.AreEqual("en-XA", TutorialSession.ChooseLocale("en-XA", have, "en"));
            Assert.AreEqual("en-XA", TutorialSession.ChooseLocale("en-xa", have, "en"));
            Assert.AreEqual("pt-BR", TutorialSession.ChooseLocale("pt", have, "en"));
            Assert.AreEqual("en", TutorialSession.ChooseLocale("de", have, "en"));
            var s = Start(ExampleJson());
            Assert.IsTrue(s.SetProfile("advanced", false));
            Assert.IsFalse(s.SetProfile("expert", true));
            Assert.IsFalse(s.Localize("{\"schemaVersion\":\"1.0\",\"kind\":\"strings\",\"tutorialId\":\"other\",\"locale\":\"en-XA\"}"));
        }

        [Test]
        public void PanelLabelsAreTranslatedFromUiTables()
        {
            Assert.AreEqual("Skip", UiText.Get("skip"), "the language is 'default' in these tests: English is built in");
            Assert.AreEqual("Step 2 of 5", UiText.Get("stepOf", 2, 5));
            TutorialController.Language = "en-XA";
            Assert.AreEqual("Skip", UiText.Get("skip"), "no en-XA table in the project: English");
            Assert.AreEqual("unknown.key", UiText.Get("unknown.key"), "a missing key shows the key, never an empty label");
            TutorialController.Language = "de"; // no German table: English
            Assert.AreEqual("Skip", UiText.Get("skip"));

            // The test-only en-XA label table: every key exists in the built-in English labels and is marked "[XA] ".
            var xa = (Dictionary<string, object>)((Dictionary<string, object>)MiniJson.Parse(
                File.ReadAllText(Path.Combine(FixtureDir(), "ui", "tutorlume.en-XA.ui.json"))))["strings"];
            foreach (var pair in xa)
            {
                Assert.IsTrue(UiText.Defaults.ContainsKey(pair.Key), "unknown ui key " + pair.Key);
                StringAssert.StartsWith("[XA] ", (string)pair.Value);
            }
            Assert.AreEqual(xa.Count, UiText.Defaults.Count, "the table translates every label");

            // With the table in the project, the panel labels follow the Language preference and the chosen locale.
            string fixtureDir = "Assets/TutorlumeTestTables";
            string uiTable = AddFixtureTable("ui/tutorlume.en-XA.ui.json", fixtureDir, "tutorlume.en-XA.ui.json");
            try
            {
                UiText.Reload();
                TutorialController.Language = "en-XA";
                Assert.AreEqual("[XA] Skip", UiText.Get("skip"));
                Assert.AreEqual("[XA] Step 2 of 5", UiText.Get("stepOf", 2, 5));
                Assert.AreEqual("unknown.key", UiText.Get("unknown.key"));
                TutorialController.Language = "en-xa"; // locale negotiation ignores case
                Assert.AreEqual("[XA] Skip", UiText.Get("skip"));
                TutorialController.Language = "de"; // no German table: English
                Assert.AreEqual("Skip", UiText.Get("skip"));
                TutorialController.Language = "default";
                Assert.AreEqual("Skip", UiText.Get("skip"));
            }
            finally
            {
                TutorialController.Language = "default";
                RemoveFixtureTable(uiTable);
                UiText.Reload();
                if (Directory.Exists(fixtureDir) && Directory.GetFileSystemEntries(fixtureDir).Length == 0) Directory.Delete(fixtureDir);
                AssetDatabase.Refresh();
            }
        }
    }
}
