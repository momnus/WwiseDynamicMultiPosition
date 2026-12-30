# Dynamic multi-position for Wwise: an AkAmbient that moves (Unity, Unreal Engine)

[Русская версия](README.ru.md)

In Unity the stock `AkAmbient` in Large Mode sends its points to Wwise once, at the start. Then the object moves, `AkGameObj` sends a single position, and all the points are gone. The Wwise integration for Unreal has no Large Mode at all.

The components here send the points again every frame, at the right moment of the frame, and every point can play its own channel of the file. How it works, with measurements and clips: [article on Boosty](https://boosty.to/silentcorner/posts/a0ef74a7-4020-4352-9bfe-3ff26ce406fe).

The example is music in a car. One Wwise event with a three-channel file plays through three speakers of a car: the left one has its own part, the right one has its own part, the subwoofer is behind. The car moves, the driver turns their head, the speakers stay in place. It takes one voice in Wwise.

MIT license, made by Silent Corner. The music of the demo is synthesized by a script from this repository. Tested with Wwise 2023.1, Unity 2022.3 and UE 5.3 on Windows.

## Contents

| Folder | What it is |
|---|---|
| `unity/CarMusic/CarSpeakers.cs` | The component for Unity: an event, a list of speakers, the channels of each speaker |
| `unity/CarMusic/Demo/` | Demo scene built in code. Keys switch between five versions of the music in the car |
| `unreal/CarMusicDemo/Source/CarMusicDemo/CarSpeakersComponent.h/.cpp` | The same component for Unreal Engine |
| `unreal/CarMusicDemo/` | Test project for UE 5.3 without a picture: a standing car and four ways of sending the points on the move, sound recorded to WAV |
| `wwise/build_project.py` | Builds the Wwise 2023.1 project of the demo and its banks from nothing through WAAPI |
| `audio/make_audio.py` | Synthesis of the music and the test tones |
| `host/` | Measurement without an engine: a C++ program runs the Wwise sound engine offline and prints the levels in each ear |

The Wwise integrations are not here, Audiokinetic Launcher installs them.

## Where to get the Wwise project of the demo

You need it only for the demo and the measurements, not for the components. It is not in the repository because of its size. Two ways:

- **Ready, with banks.** Download the free archive from the [Boosty post](https://boosty.to/silentcorner/posts/a0ef74a7-4020-4352-9bfe-3ff26ce406fe) and take the folder `wwise/CarMusic` from it.
- **Build it.** You need Wwise 2023.1 and Python 3 with `numpy`:

```bat
set WWISEROOT=<folder of Wwise 2023.1>
python wwise/build_project.py build
```

The project appears in `build/CarMusic/CarMusic.wproj`, the banks are ready too.

## How to run the Unity demo

You need Unity 2022.3, the Wwise 2023.1 integration and the Wwise project from the section above. You do not have to open Wwise itself.

1. Create a Unity project from the `3D` template and close the editor.
2. In Audiokinetic Launcher open the `Unity` tab, find your project and integrate Wwise 2023.1 into it. In the field with the Wwise project path choose `CarMusic.wproj`.
3. Copy the `unity/CarMusic` folder to `Assets` of your project.
4. Open the project, choose `Tools > Car Music > Open Demo Scene` in the menu and press Play.

You will see a road at night and the inside of a car. The text at the bottom of the screen tells which mode is on and what happens in it. Use headphones: the demo is mixed for them.

| Key | What it does |
|---|---|
| `1` | Stock `AkAmbient` in Large Mode |
| `2` | The points are sent 50 times a second, from `FixedUpdate`. Press `V` to see the spheres shake; it is hard to hear while all speakers play the same mix |
| `3` | The points are sent every frame, all of them play the same mix |
| `4` | The points are sent every frame, each has its own channel |
| `5` | Three separate events on three objects: sounds like mode `4`, but takes three voices |
| `V` | Top view: the coloured spheres show where Wwise has the points |
| Up / Down | Speed of the car, up to 80 m/s |
| Right mouse button | Turn the head |

What to listen for: switch to mode `1` and turn the head. The music turns with it. In mode `4` it stays in the car.

**If there is no sound.** The bottom of the screen says `The CarMusic bank is not loaded`. The integration looks at another Wwise project: open `Edit > Project Settings > Wwise Editor` and set the path to `CarMusic.wproj`.

## How to use it in your Unity project

1. Prepare a file with three channels: left, right, centre. Put the subwoofer part in the centre channel and not in LFE: on a stereo output, and headphones are one, Wwise drops the LFE channel.
2. In Wwise set `3D Spatialization: Position` for the sound and give it an attenuation.
3. Make an empty object inside the car, add `CarSpeakers` to it, type the name of the event, add the speakers and tick their channels.

The object must be separate: the points work for all of its sounds, and an engine on the same object would play from the speakers too.

The component switches off `AkGameObj` on its object. Otherwise `AkGameObj` sends a single position to Wwise on every movement and erases all the points.

## How to use it in your Unreal project

1. Copy `CarSpeakersComponent.h` and `CarSpeakersComponent.cpp` to `Source/<YourModule>/`.
2. Add `"AkAudio"` to `PublicDependencyModuleNames` in `<YourModule>.Build.cs` and rebuild the project.
3. Add the `Car Speakers` component to the car actor, set the event and the speakers: the place of each one relative to the car and its channels.
4. If the attenuations of your Wwise project are in metres, set `Attenuation Scale` to 100: the unit of Unreal is a centimetre.

`AkComponent` sends a single position every time the actor moves and erases the points. That is why the component sends them again at the end of the frame, when everything has moved.

It also moves the Wwise listener to the end of the frame, after the camera update. The stock integration sends the listener earlier, so on the move every sound of the car is one frame ahead of the driver (83 cm at 180 km/h and 60 fps). This works for the whole game; the `Listener After Camera` checkbox switches it off.

If the game is played in headphones, call `Set Panning Rule` with `Headphones` at the start: on PC the integration pans for ordinary speakers by default. In Unity it is `AkSoundEngine.SetPanningRule`.

## How to run the measurement without an engine

You need the Wwise 2023.1 SDK, Visual Studio 2022 and the Wwise project from the section above. Run it in the root of the repository:

```bat
set WWISEROOT=<folder of Wwise 2023.1>
host\build.bat %CD%\build\host
build\host\car_test.exe build\CarMusic\GeneratedSoundBanks\Windows build
```

It prints the levels in each ear for a standing and a moving car: points sent once, every frame, 50 times a second, one frame late.

## How to run the Unreal test

1. Integrate Wwise 2023.1 into `unreal/CarMusicDemo` with Audiokinetic Launcher and build the project. You need UE 5.3 and Visual Studio 2022.
2. Run `UnrealEditor-Cmd.exe <path>/CarMusicDemo.uproject /Engine/Maps/Entry -game -nullrhi -unattended -CarOut=D:/out`.
3. Five WAV files appear in `D:/out`: a standing car and four ways of sending the points at 180 km/h. `python host/measure.py D:/out/*.wav` prints the levels in each ear (it needs `numpy`).

Do not add the `-benchmark` flag: with it the Wwise integration turns the sound off.
