using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using UnityEngine;

namespace SilentCorner.CarMusic.Demo
{
    /// <summary>
    /// Records the demo without a sound card and without a window, frame by frame:
    /// Demo.exe -batchmode -record D:/out -mode 4 -seconds 8 [-speed 50] [-fps 60] [-sound Test_LRC] [-top] [-novideo] [-stockarray] [-yaw 90] [-turn 90]
    /// Does nothing without -record.
    /// </summary>
    [DefaultExecutionOrder(200)]
    public class DemoRecorder : MonoBehaviour
    {
        private const int Width = 1280, Height = 720;

        private CarMusicDemo _demo;
        private string _folder, _name;
        private float _seconds, _turn;
        private int _fps, _frame, _warmup = 30, _frames;
        private bool _video;
        private RenderTexture _target;
        private Texture2D _pixels;
        private readonly List<string> _log = new List<string>();

        private static string Argument(string name, string fallback)
        {
            string[] all = Environment.GetCommandLineArgs();
            int at = Array.IndexOf(all, name);
            return at >= 0 && at + 1 < all.Length ? all[at + 1] : fallback;
        }

        private static bool Flag(string name) => Array.IndexOf(Environment.GetCommandLineArgs(), name) >= 0;
        private static float Number(string name, float fallback) => float.Parse(Argument(name, fallback.ToString(CultureInfo.InvariantCulture)), CultureInfo.InvariantCulture);

        private void Awake()
        {
            _folder = Argument("-record", null);
            _demo = GetComponent<CarMusicDemo>();
            if (_folder == null)
            {
                enabled = false;
                return;
            }

            Directory.CreateDirectory(_folder);
            _demo.Speed = Number("-speed", 50);
            _demo.Sound = Argument("-sound", "Music_LRC");
            _demo.TopView = Flag("-top");
            _demo.Yaw = Number("-yaw", 0);
            _turn = Number("-turn", 0); // the head goes to the left, to the right and back during the clip
            _demo.AutoStart = false;
            _seconds = Number("-seconds", 8);
            _fps = (int)Number("-fps", 60);
            _frames = Mathf.RoundToInt(_seconds * _fps);
            _video = !Flag("-novideo");
            _name = $"{_demo.Sound}_mode{Argument("-mode", "4")}_{_demo.Speed:0}mps_{_fps}fps{(_demo.Yaw != 0 ? $"_yaw{_demo.Yaw:0}" : "")}{(_turn != 0 ? "_turn" : "")}{(Flag("-top") ? "_top" : "")}{(Flag("-stockarray") ? "_stockarray" : "")}";
            Time.captureFramerate = _fps;
            Application.runInBackground = true;
        }

        private void Start()
        {
            Check("SetOfflineRendering", AkSoundEngine.SetOfflineRendering(true));
            Check("SetOfflineRenderingFrameTime", AkSoundEngine.SetOfflineRenderingFrameTime(1f / _fps));
            if (!_video) return;
            _target = new RenderTexture(Width, Height, 24);
            _pixels = new Texture2D(Width, Height, TextureFormat.RGB24, false);
            Directory.CreateDirectory(Path.Combine(_folder, _name));
        }

        private void Check(string what, AKRESULT result)
        {
            Debug.Log($"[Record] {what}: {result}");
            if (result == AKRESULT.AK_Success) return;
            Debug.LogError($"[Record] {what} failed");
            Application.Quit(2);
        }

        private void Update()
        {
            if (_warmup > 0)
            {
                if (--_warmup > 0) return;
                Check("StartOutputCapture", AkSoundEngine.StartOutputCapture(Path.GetFullPath(Path.Combine(_folder, _name + ".wav"))));
                if (Flag("-stockarray")) gameObject.AddComponent<StockArrayProbe>().Setup(_demo);
                else _demo.SetMode((CarMusicDemo.Mode)int.Parse(Argument("-mode", "4")));
                return;
            }

            if (_turn != 0) _demo.Yaw = -_turn * Mathf.Sin(2 * Mathf.PI * _frame / _frames);
            if (_video) Shoot();
            Vector3 head = _demo.Head.position;
            _log.Add(string.Format(CultureInfo.InvariantCulture, "{0},{1:0.0000},{2:0.000}", _frame, _frame / (float)_fps, head.z));
            if (++_frame < _frames) return;
            AkSoundEngine.StopOutputCapture();
            File.WriteAllLines(Path.Combine(_folder, _name + ".csv"), _log);
            Debug.Log($"[Record] done: {_name}, {_frame} frames");
            enabled = false;
            Application.Quit(0);
        }

        private void Shoot()
        {
            RenderTexture before = RenderTexture.active;
            _demo.View.targetTexture = _target;
            _demo.View.Render();
            _demo.View.targetTexture = null;
            RenderTexture.active = _target;
            _pixels.ReadPixels(new Rect(0, 0, Width, Height), 0, 0);
            RenderTexture.active = before;
            File.WriteAllBytes(Path.Combine(_folder, _name, $"{_frame:00000}.jpg"), _pixels.EncodeToJPG(92));
        }
    }

    /// <summary>The same rig as CarSpeakers, but through AkChannelEmitterArray of the integration as it is.</summary>
    [DefaultExecutionOrder(-25)]
    public class StockArrayProbe : MonoBehaviour
    {
        private Transform[] _points;
        private GameObject _source;
        private AkChannelEmitterArray _array;

        public void Setup(CarMusicDemo demo)
        {
            _points = new[] { demo.Car.Find("Left speaker"), demo.Car.Find("Right speaker"), demo.Car.Find("Subwoofer") };
            _source = new GameObject("Stock array probe");
            _source.AddComponent<AkGameObj>().enabled = false;
            _array = new AkChannelEmitterArray(3);
            Update();
            AkSoundEngine.PostEvent("Play_" + demo.Sound, _source);
        }

        private void Update()
        {
            if (_points == null) return;
            _array.Reset();
            for (int k = 0; k < 3; k++) _array.Add(_points[k].position, _points[k].forward, _points[k].up, 1u << k);
            AKRESULT r = AkSoundEngine.SetMultiplePositions(_source, _array, 3, AkMultiPositionType.MultiPositionType_MultiDirections);
            if (r != AKRESULT.AK_Success && Time.frameCount % 60 == 0) Debug.Log($"[Record] stock array: {r}");
        }
    }
}
