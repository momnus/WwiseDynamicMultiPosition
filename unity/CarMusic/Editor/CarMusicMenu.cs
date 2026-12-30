using System;
using System.IO;
using SilentCorner.CarMusic.Demo;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace SilentCorner.CarMusic.EditorTools
{
    public static class CarMusicMenu
    {
        private const string ScenePath = "Assets/CarMusic/Demo/CarMusicDemo.unity";

        [MenuItem("Tools/Car Music/Open Demo Scene")]
        public static void OpenDemo()
        {
            if (!EditorSceneManager.SaveCurrentModifiedScenesIfUserWantsTo()) return;
            MakeScene();
        }

        private static void MakeScene()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
            new GameObject("WwiseGlobal").AddComponent<AkInitializer>();
            var demo = new GameObject("Car Music Demo", typeof(CarMusicDemo), typeof(DemoRecorder));
            EditorSceneManager.SaveScene(scene, ScenePath);
            Selection.activeObject = demo;
        }

        // Unity.exe -batchmode -quit -projectPath ... -executeMethod SilentCorner.CarMusic.EditorTools.CarMusicMenu.Build -output D:/out/Demo.exe
        public static void Build()
        {
            string[] all = Environment.GetCommandLineArgs();
            string output = all[Array.IndexOf(all, "-output") + 1];
            MakeScene();
            Directory.CreateDirectory(Path.GetDirectoryName(output));
            BuildReport report = BuildPipeline.BuildPlayer(new[] { ScenePath }, output, BuildTarget.StandaloneWindows64, BuildOptions.None);
            Debug.Log($"[Build] {report.summary.result}, {report.summary.totalErrors} errors");
            if (report.summary.result != BuildResult.Succeeded) EditorApplication.Exit(1);
        }
    }
}
