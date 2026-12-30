using System;
using System.Collections.Generic;
using UnityEngine;

namespace SilentCorner.CarMusic.Demo
{
    /// <summary>
    /// A car on a night road with the music in three points of the cabin. Keys 1-4 change the way the points
    /// are sent to Wwise, key 5 plays three separate events instead, everything else stays the same. The whole scene is built in code.
    /// </summary>
    public class CarMusicDemo : MonoBehaviour
    {
        public enum Mode { Stock = 1, Fixed50 = 2, EveryFrame = 3, Masks = 4, ThreeEvents = 5 }

        private static readonly string[] Titles =
        {
            "Stock AkAmbient, Large Mode",
            "Points 50 times a second (FixedUpdate)",
            "Points every frame, the same mix in each",
            "Points every frame, own channel in each",
            "Three events on three objects",
        };

        private static readonly string[] Notes =
        {
            "AkAmbient sends the points once. Then the car moves, AkGameObj sends a single position, and the speakers are gone: turn the head, and the music turns with it.",
            "The head moves every frame, the speakers 50 times a second: at 180 km/h they fall behind by up to a metre and catch up again.",
            "The points stay in the cabin, but all of them play the whole mix: there is no left and right part.",
            "Left speaker plays the arpeggio, right speaker plays the chords, the subwoofer behind plays the bass. One voice in Wwise.",
            "Sounds the same as mode 4 and needs no code, but Wwise plays three voices instead of one.",
        };

        private const float RoadStep = 20;
        private const int RoadPieces = 30;

        public float Speed = 50; // m/s
        public Mode Current = Mode.Masks;
        public bool TopView;
        public bool AutoStart = true;
        [Tooltip("Suffix of the events: Music_LRC or Test_LRC")]
        public string Sound = "Music_LRC";

        public float Yaw { get => _yaw; set => _yaw = value; }
        public Transform Car { get; private set; }
        public Camera View { get; private set; }

        private readonly Transform[] _speakers = new Transform[3];
        private readonly Transform[] _ghosts = new Transform[3]; // where Wwise has the points
        private readonly List<Transform> _road = new List<Transform>();
        private GameObject _source, _driver;
        private Action _sendGhosts;
        private Material _line, _solid;
        private float _yaw, _pitch;

        private void Start()
        {
            uint bank;
            AKRESULT result = AkSoundEngine.LoadBank("CarMusic", out bank);
            if (result != AKRESULT.AK_Success && result != AKRESULT.AK_BankAlreadyLoaded)
                Problem = $"The CarMusic bank is not loaded ({result}). See step 2 of the README.";
            AkSoundEngine.SetPanningRule(AkPanningRule.AkPanningRule_Headphones);
            BuildWorld();
            if (AutoStart) SetMode(Current);
        }

        public string Problem { get; private set; }

        public void SetMode(Mode mode)
        {
            Current = mode;
            if (_source)
            {
                AkSoundEngine.StopAll(_source);
                foreach (Transform child in _source.transform) AkSoundEngine.StopAll(child.gameObject);
                Destroy(_source);
            }

            _source = new GameObject($"Music, mode {(int)mode}");
            _source.SetActive(false);
            _source.transform.SetParent(Car, false);
            _sendGhosts = GhostsFollow;
            switch (mode)
            {
                case Mode.Stock:
                    var ambient = _source.AddComponent<AkAmbient>();
                    ambient.triggerList = new List<int>(); // played by hand below
                    ambient.multiPositionTypeLabel = MultiPositionTypeLabel.Large_Mode;
                    ambient.LargeModePositions = Array.ConvertAll(_speakers, s => s.GetComponent<AkAmbientLargeModePositioner>());
                    _source.SetActive(true);
                    AkSoundEngine.PostEvent("Play_" + Sound, _source);
                    _sendGhosts = GhostsCollapse;
                    break;
                case Mode.Fixed50:
                    _source.AddComponent<SendInFixedUpdate>().Setup(_speakers, "Play_" + Sound, _ghosts);
                    _sendGhosts = null;
                    _source.SetActive(true);
                    break;
                case Mode.EveryFrame:
                    _source.AddComponent<SendInUpdate>().Setup(_speakers, "Play_" + Sound, null);
                    _source.SetActive(true);
                    break;
                case Mode.Masks:
                    var rig = _source.AddComponent<CarSpeakers>();
                    rig.PlayEvent = "Play_" + Sound;
                    rig.Speakers = new[]
                    {
                        new CarSpeakers.Speaker { Point = _speakers[0], Plays = CarSpeakers.Channels.Left },
                        new CarSpeakers.Speaker { Point = _speakers[1], Plays = CarSpeakers.Channels.Right },
                        new CarSpeakers.Speaker { Point = _speakers[2], Plays = CarSpeakers.Channels.Center },
                    };
                    _source.SetActive(true);
                    break;
                case Mode.ThreeEvents:
                    _source.SetActive(true);
                    string[] parts = { "Left", "Right", "Sub" };
                    for (int k = 0; k < 3; k++)
                    {
                        var part = new GameObject(parts[k]);
                        part.transform.SetParent(_source.transform, false);
                        part.transform.localPosition = _speakers[k].localPosition;
                        AkSoundEngine.PostEvent("Play_Music_" + parts[k], part); // adds AkGameObj, which moves the part with the car
                    }
                    break;
            }
        }

        private void Update()
        {
            for (int k = 1; k <= 5; k++)
                if (DemoInput.Mode(k)) SetMode((Mode)k);
            if (DemoInput.View) TopView = !TopView;
            Speed = Mathf.Clamp(Speed + DemoInput.Speed * 20 * Time.deltaTime, 0, 80);
            Vector2 look = DemoInput.Look;
            _yaw += look.x;
            _pitch = Mathf.Clamp(_pitch - look.y, -60, 60);

            Drive(Time.deltaTime);
        }

        private void Drive(float dt)
        {
            Car.position += Vector3.forward * (Speed * dt);
            foreach (Transform piece in _road)
                if (piece.position.z < Car.position.z - 4 * RoadStep) piece.position += Vector3.forward * (RoadStep * RoadPieces);
            Head.localRotation = Quaternion.Euler(_pitch, _yaw, 0);
            _driver.SetActive(TopView);
            Transform eye = View.transform;
            if (TopView)
            {
                eye.position = Car.position + new Vector3(0, 4.6f, -0.4f);
                eye.rotation = Quaternion.LookRotation(Vector3.down, Vector3.forward);
            }
            else
            {
                eye.SetPositionAndRotation(Head.position, Head.rotation);
            }

            _sendGhosts?.Invoke();
        }

        /// <summary>The driver's head: the listener lives here, the camera only looks.</summary>
        public Transform Head { get; private set; }

        private void GhostsFollow()
        {
            for (int k = 0; k < 3; k++) _ghosts[k].position = _speakers[k].position;
        }

        private void GhostsCollapse()
        {
            for (int k = 0; k < 3; k++) _ghosts[k].position = Speed > 0 ? _source.transform.position : _speakers[k].position;
        }

        private void BuildWorld()
        {
            _solid = new Material(Resources.Load<Shader>("CarMusicDemo"));
            _line = new Material(Shader.Find("Sprites/Default"));

            for (int i = 0; i < RoadPieces; i++)
            {
                var piece = new GameObject("Road").transform;
                piece.position = new Vector3(0, 0, (i - 3) * RoadStep);
                Box(piece, new Vector3(0, -0.55f, 0), new Vector3(10, 0.1f, RoadStep), new Color(0.13f, 0.13f, 0.16f));
                Box(piece, new Vector3(-1.8f, -0.49f, 0), new Vector3(0.14f, 0.02f, 7), new Color(0.9f, 0.9f, 0.8f));
                Box(piece, new Vector3(1.8f, -0.49f, 0), new Vector3(0.14f, 0.02f, 7), new Color(0.9f, 0.9f, 0.8f));
                for (int side = -1; side <= 1; side += 2)
                {
                    Box(piece, new Vector3(side * 5.4f, 1.5f, 0), new Vector3(0.15f, 4, 0.15f), new Color(0.35f, 0.35f, 0.4f));
                    Glow(piece, new Vector3(side * 5.0f, 3.5f, 0), 0.35f, new Color(1, 0.8f, 0.45f));
                    float height = 4 + (i * 7 + side * 3) % 9;
                    Box(piece, new Vector3(side * 14, height / 2 - 0.5f, 5), new Vector3(8, height, 9), new Color(0.16f, 0.17f, 0.24f));
                }
            }

            Car = new GameObject("Car").transform;
            var paint = new Color(0.75f, 0.12f, 0.16f);
            var trim = new Color(0.10f, 0.10f, 0.12f);
            Box(Car, new Vector3(0, -0.25f, 0.1f), new Vector3(1.8f, 0.1f, 4.2f), trim);              // floor
            Box(Car, new Vector3(0, 0.25f, 1.75f), new Vector3(1.8f, 0.4f, 1.2f), paint);            // bonnet
            Box(Car, new Vector3(0, 0.50f, 1.02f), new Vector3(1.7f, 0.16f, 0.3f), trim);            // dashboard
            Box(Car, new Vector3(0, 0.2f, -1.95f), new Vector3(1.8f, 0.7f, 0.25f), paint);           // boot
            for (int side = -1; side <= 1; side += 2)
            {
                Box(Car, new Vector3(side * 0.88f, 0.12f, -0.4f), new Vector3(0.06f, 0.65f, 3), paint); // door
                Beam(new Vector3(side * 0.82f, 0.5f, 1.1f), new Vector3(side * 0.68f, 1.25f, 0.45f), trim);
                Beam(new Vector3(side * 0.82f, 0.45f, -1.8f), new Vector3(side * 0.68f, 1.25f, -0.9f), trim);
                Beam(new Vector3(side * 0.68f, 1.25f, 0.45f), new Vector3(side * 0.68f, 1.25f, -0.9f), trim);
                Glow(Car, new Vector3(side * 0.6f, 0.3f, 2.37f), 0.2f, Color.white);
            }

            Head = new GameObject("Driver head").transform;
            Head.SetParent(Car, false);
            Head.localPosition = new Vector3(0, 0.85f, -0.3f);
            _driver = new GameObject("Driver, seen from above only");
            _driver.transform.SetParent(Head, false);
            Glow(_driver.transform, Vector3.zero, 0.3f, new Color(1, 0.85f, 0.7f));
            Glow(_driver.transform, new Vector3(0, 0, 0.19f), 0.12f, new Color(1, 0.6f, 0.5f)); // the nose shows where the head looks
            Head.gameObject.AddComponent<AkGameObj>();
            Head.gameObject.AddComponent<AkAudioListener>();

            string[] names = { "Left speaker", "Right speaker", "Subwoofer" };
            Vector3[] places = { new Vector3(-0.76f, 0.45f, 0), new Vector3(0.76f, 0.45f, 0), new Vector3(0, 0.6f, -1.7f) };
            Color[] colors = { new Color(0.2f, 0.85f, 1), new Color(1, 0.75f, 0.2f), new Color(0.75f, 0.45f, 1) };
            for (int k = 0; k < 3; k++)
            {
                Transform s = _speakers[k] = new GameObject(names[k]).transform;
                s.SetParent(Car, false);
                s.localPosition = places[k];
                s.gameObject.AddComponent<AkAmbientLargeModePositioner>();
                Box(s, Vector3.zero, Vector3.one * (k == 2 ? 0.42f : 0.24f), new Color(0.2f, 0.2f, 0.22f));
                _ghosts[k] = Glow(null, places[k], k == 2 ? 0.62f : 0.42f, new Color(colors[k].r, colors[k].g, colors[k].b, 0.55f));
                _ghosts[k].name = names[k] + " in Wwise";
            }

            View = new GameObject("View").AddComponent<Camera>();
            View.nearClipPlane = 0.05f;
            View.farClipPlane = 500;
            View.fieldOfView = 70;
            View.clearFlags = CameraClearFlags.SolidColor;
            View.backgroundColor = new Color(0.03f, 0.04f, 0.09f);
            Drive(0);
        }

        private Transform Box(Transform parent, Vector3 position, Vector3 size, Color color)
        {
            Transform t = GameObject.CreatePrimitive(PrimitiveType.Cube).transform;
            Destroy(t.GetComponent<Collider>());
            t.SetParent(parent, false);
            t.localPosition = position;
            t.localScale = size;
            t.GetComponent<Renderer>().material = new Material(_solid) { color = color };
            return t;
        }

        private void Beam(Vector3 from, Vector3 to, Color color)
        {
            Transform t = Box(Car, (from + to) / 2, new Vector3(0.07f, 0.07f, (to - from).magnitude), color);
            t.localRotation = Quaternion.LookRotation(to - from);
        }

        private Transform Glow(Transform parent, Vector3 position, float size, Color color)
        {
            Transform t = GameObject.CreatePrimitive(PrimitiveType.Sphere).transform;
            Destroy(t.GetComponent<Collider>());
            t.SetParent(parent, false);
            t.localPosition = position;
            t.localScale = Vector3.one * size;
            t.GetComponent<Renderer>().material = new Material(_line) { color = color };
            return t;
        }

        private GUIStyle _big, _small;

        private void OnGUI()
        {
            DrawPanel(Screen.width, Screen.height);
        }

        public void DrawPanel(float width, float height)
        {
            float unit = height / 720;
            _big ??= new GUIStyle(GUI.skin.label) { fontStyle = FontStyle.Bold, wordWrap = true };
            _small ??= new GUIStyle(GUI.skin.label) { wordWrap = true };
            _big.fontSize = Mathf.RoundToInt(22 * unit);
            _small.fontSize = Mathf.RoundToInt(17 * unit);
            GUI.color = new Color(0, 0, 0, 0.72f);
            GUI.DrawTexture(new Rect(0, height - 178 * unit, width, 178 * unit), Texture2D.whiteTexture);
            GUI.color = Color.white;
            var line = new Rect(24 * unit, height - 168 * unit, width - 48 * unit, 32 * unit);
            GUI.Label(line, $"Mode {(int)Current}: {Titles[(int)Current - 1]}", _big);
            line.y += 32 * unit;
            line.height = 50 * unit;
            GUI.Label(line, Problem ?? Notes[(int)Current - 1], _small);
            line.y += 54 * unit;
            line.height = 26 * unit;
            GUI.Label(line, $"Speed {Speed:0} m/s ({Speed * 3.6f:0} km/h).   Coloured spheres: where Wwise has the points.   Grey boxes: the real speakers.", _small);
            line.y += 28 * unit;
            GUI.Label(line, "Keys: 1-5 mode   Up / Down speed   V top view   right mouse button: turn the head", _small);
        }
    }

    /// <summary>The usual fix: the same points again and again, without channel masks.</summary>
    [DefaultExecutionOrder(-25)] // the same as AkGameObj of the listener
    public class SendInUpdate : MonoBehaviour
    {
        protected Transform[] Points;
        private Transform[] _ghosts;
        private string _event;
        private AkPositionArray _array;

        public void Setup(Transform[] points, string playEvent, Transform[] ghosts)
        {
            Points = points;
            _event = playEvent;
            _ghosts = ghosts;
        }

        private void OnEnable()
        {
            if (!TryGetComponent(out AkGameObj single)) single = gameObject.AddComponent<AkGameObj>();
            single.Register();
            single.enabled = false; // it would replace the points with a single one
            _array = new AkPositionArray((uint)Points.Length);
            Send();
            AkSoundEngine.PostEvent(_event, gameObject);
        }

        private void OnDisable()
        {
            _array.Dispose();
        }

        protected virtual void Update()
        {
            Send();
        }

        protected void Send()
        {
            _array.Reset();
            for (int i = 0; i < Points.Length; i++)
            {
                _array.Add(Points[i].position, Points[i].forward, Points[i].up);
                if (_ghosts != null) _ghosts[i].position = Points[i].position;
            }

            AkSoundEngine.SetMultiplePositions(gameObject, _array, (ushort)_array.Count, AkMultiPositionType.MultiPositionType_MultiDirections);
        }
    }

    [DefaultExecutionOrder(-25)]
    public class SendInFixedUpdate : SendInUpdate
    {
        protected override void Update()
        {
        }

        private void FixedUpdate()
        {
            Send();
        }
    }
}
