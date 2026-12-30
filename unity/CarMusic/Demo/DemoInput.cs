using UnityEngine;

namespace SilentCorner.CarMusic.Demo
{
    /// <summary>
    /// Keys and mouse of the demo. Works with the old Input Manager and with the Input System package:
    /// projects made from the Unity 6 templates have only the second one, and UnityEngine.Input throws there.
    /// </summary>
    public static class DemoInput
    {
#if ENABLE_INPUT_SYSTEM && !ENABLE_LEGACY_INPUT_MANAGER
        private static UnityEngine.InputSystem.Keyboard Keys => UnityEngine.InputSystem.Keyboard.current;
        private static UnityEngine.InputSystem.Mouse Mouse => UnityEngine.InputSystem.Mouse.current;

        public static bool Mode(int number) => Keys != null && Keys[UnityEngine.InputSystem.Key.Digit1 + (number - 1)].wasPressedThisFrame;
        public static bool View => Keys != null && Keys.vKey.wasPressedThisFrame;
        public static float Speed => Keys == null ? 0 : (Keys.upArrowKey.isPressed ? 1 : 0) - (Keys.downArrowKey.isPressed ? 1 : 0);
        public static Vector2 Look => Mouse != null && Mouse.rightButton.isPressed ? Mouse.delta.ReadValue() * 0.15f : Vector2.zero;
#else
        public static bool Mode(int number) => Input.GetKeyDown(KeyCode.Alpha0 + number);
        public static bool View => Input.GetKeyDown(KeyCode.V);
        public static float Speed => (Input.GetKey(KeyCode.UpArrow) ? 1 : 0) - (Input.GetKey(KeyCode.DownArrow) ? 1 : 0);
        public static Vector2 Look => Input.GetMouseButton(1) ? new Vector2(Input.GetAxis("Mouse X"), Input.GetAxis("Mouse Y")) * 3 : Vector2.zero;
#endif
    }
}
