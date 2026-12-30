using System;
using System.Runtime.InteropServices;
using UnityEngine;

namespace SilentCorner.CarMusic
{
    /// <summary>
    /// Plays one multichannel Wwise event through several points of a moving object: a channel per speaker.
    /// One voice, so the parts can never drift apart.
    /// Put it on an object of its own inside the car: the points belong to the object, so other sounds on it would use them too.
    /// </summary>
    /// <remarks>
    /// The execution order is the one of AkGameObj, and this matters. The integration sends the listener in Update with
    /// the order -25, before ordinary scripts move the car. Points sent later in the same frame are a frame ahead of the
    /// listener: at 50 m/s and 90 fps the speakers stand half a metre in front of their places.
    /// </remarks>
    [DefaultExecutionOrder(-25)]
    public class CarSpeakers : MonoBehaviour
    {
        [Flags]
        public enum Channels : uint
        {
            Left = 0x1,
            Right = 0x2,
            Center = 0x4,
            // No LFE here: Wwise drops the LFE channel on a stereo output, and headphones are a stereo output
        }

        [Serializable]
        public struct Speaker
        {
            public Transform Point;
            [Tooltip("Channels of the audio file that this point plays")]
            public Channels Plays;
        }

        [Tooltip("Name of the Wwise event with the multichannel music")]
        public string PlayEvent = "Play_Music_LRC";
        public Speaker[] Speakers = Array.Empty<Speaker>();
        [Tooltip("Fade out when the component is switched off, ms")]
        public int FadeOut = 200;

        // AkChannelEmitter of the SDK. AkChannelEmitterArray of the integration (seen in 2023.1.4) skips the padding:
        // it writes 52 bytes per point, the engine reads 56, and every point after the first one is garbage.
        [StructLayout(LayoutKind.Sequential, Pack = 4)]
        private struct Emitter
        {
            public Vector3 Front, Top;
            public double X, Y, Z;
            public uint Mask, Padding;
        }

        private static readonly int Stride = Marshal.SizeOf<Emitter>();
        private AkChannelEmitterArray _buffer;
        private int _capacity;
        private uint _playingId;

        private void OnEnable()
        {
            // The first event makes the integration add AkGameObj, and it sends a single position every frame.
            // That would replace all our points, so it is switched off: this component is the only one to move the object.
            var single = GetComponent<AkGameObj>();
            if (!single) single = gameObject.AddComponent<AkGameObj>();
            single.Register(); // it may stand below in the inspector and never get to its own OnEnable
            single.enabled = false;

            Send();
            _playingId = AkSoundEngine.PostEvent(PlayEvent, gameObject);
        }

        private void Update()
        {
            Send();
        }

        private void OnDisable()
        {
            if (_playingId != 0) AkSoundEngine.StopPlayingID(_playingId, FadeOut);
            _playingId = 0;
            _buffer?.Dispose();
            _buffer = null;
            _capacity = 0;
        }

        private void Send()
        {
            int count = Speakers.Length;
            if (count == 0) return;
            if (_capacity < count)
            {
                _buffer?.Dispose();
                _buffer = new AkChannelEmitterArray((uint)(count * 2)); // twice is always enough for the padding
                _capacity = count;
            }

            for (int i = 0; i < count; i++)
            {
                Transform point = Speakers[i].Point;
                Vector3 p = point.position;
                var e = new Emitter { Front = point.forward, Top = point.up, X = p.x, Y = p.y, Z = p.z, Mask = (uint)Speakers[i].Plays };
                Marshal.StructureToPtr(e, IntPtr.Add(_buffer.m_Buffer, i * Stride), false);
            }

            AkSoundEngine.SetMultiplePositions(gameObject, _buffer, (ushort)count, AkMultiPositionType.MultiPositionType_MultiDirections);
        }

        private void OnDrawGizmosSelected()
        {
            foreach (Speaker s in Speakers)
            {
                if (!s.Point) continue;
                Gizmos.color = Color.cyan;
                Gizmos.DrawWireSphere(s.Point.position, 0.1f);
                Gizmos.DrawLine(s.Point.position, s.Point.position + s.Point.forward * 0.3f);
            }
        }
    }
}
