using System.Collections.Generic;
using System.IO;
using NUnit.Framework;
using Ruvyxo.Tutorials.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Ruvyxo.Tutorials.Tests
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
        }

        [TearDown]
        public void TearDown()
        {
            _session?.Dispose();
            TutorialController.Stop();
            EditorPrefs.DeleteKey("Ruvyxo.Tutorial.State.first-object");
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

        [Test]
        public void NativeCoreLoads() => Assert.AreEqual("0.1.0", TutorialSession.CoreVersion);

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
            Assert.AreEqual("finish", Step(s)); // component-exists and property-equals were already true
        }

        [Test]
        public void DecliningTheConfirmationChangesNothing()
        {
            var player = new GameObject("Player");
            player.AddComponent<Rigidbody>();
            Selection.activeGameObject = player;
            var s = Start(ExampleJson());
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
    }
}
