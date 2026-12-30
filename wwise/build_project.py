"""Build the Wwise project of the demo and its banks without opening a window.

Usage: python build_project.py <folder for the project>
WWISEROOT chooses the installation: take the same major version as the integration of your engine (tested with 2023.1).
The project is filled anew every time, own changes in it are lost.
"""
import json
import os
import pathlib
import subprocess
import sys
import time
import urllib.error
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
WWISE = pathlib.Path(os.environ["WWISEROOT"])
CONSOLE = WWISE / "Authoring" / "x64" / "Release" / "bin" / "WwiseConsole.exe"
HTTP, WAMP = 8196, 8195
BANK = "CarMusic"
SOUNDS = ["Music_LRC", "Music_LR_LFE", "Music_Left", "Music_Right", "Music_Sub", "Test_LRC", "Test_LR_LFE", "Test_LRC_Tight"]
RADIUS = 12  # metres, more than any point of the cabin is away from the driver
TIGHT = 3  # metres: the music of a car that must not be heard from the next lane
PLAY, STOP = 1, 2  # ActionType
RANDOM_BANK = "CarMusicRandom"  # random fragments: three containers against one, only for the measurement
RANDOM = [f"{kind}_{speaker}" for kind in ("Part", "Tone") for speaker in ("LRC", "Left", "Right", "Sub")]


def unit(name):
    return f"\\{name}\\Default Work Unit"


class Waapi:
    def __init__(self, project, log):
        self.url = f"http://127.0.0.1:{HTTP}/waapi"
        self.log = open(log, "w", encoding="utf-8", errors="replace")
        self.process = subprocess.Popen([str(CONSOLE), "waapi-server", str(project), "--http-port", str(HTTP), "--wamp-port", str(WAMP)],
                                        stdin=subprocess.DEVNULL, stdout=self.log, stderr=subprocess.STDOUT)

    def __call__(self, uri, args=None, options=None):
        body = json.dumps({"uri": uri, "args": args or {}, "options": options or {}}).encode()
        try:
            with urllib.request.urlopen(urllib.request.Request(self.url, body, {"Content-Type": "application/json"}), timeout=60) as r:
                return json.loads(r.read() or b"{}")
        except urllib.error.HTTPError as e:
            raise RuntimeError(f"{uri}: {e.read().decode(errors='replace')[:1500]}") from None

    def __enter__(self):
        for _ in range(120):
            if self.process.poll() is not None:
                raise RuntimeError(f"WwiseConsole has stopped, see {self.log.name}")
            try:
                self("ak.wwise.core.getInfo")
                return self
            except (urllib.error.URLError, ConnectionError, TimeoutError):
                time.sleep(0.5)
        self.process.terminate()
        raise RuntimeError("WwiseConsole does not answer")

    def __exit__(self, *_):
        self.process.terminate()
        self.process.wait(20)
        self.log.close()


def main():
    folder = pathlib.Path(sys.argv[1]).resolve()
    project = folder / "CarMusic" / "CarMusic.wproj"  # the folder must have the name of the project
    audio = folder / "audio"
    subprocess.run([sys.executable, str(HERE.parent / "audio" / "make_audio.py"), str(audio)], check=True)
    if not project.exists():
        project.parent.parent.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([str(CONSOLE), "create-new-project", str(project), "--platform", "Windows"], stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace")
        if not project.exists():
            sys.exit(r.stdout + r.stderr)

    with Waapi(project, folder / "waapi.log") as call:
        def put(parent, children):
            return call("ak.wwise.core.object.set", {"objects": [{"object": parent, "children": children}], "onNameConflict": "replace"})

        for name in ("Actor-Mixer Hierarchy", "Events", "Attenuations"):
            for old in call("ak.wwise.core.object.get", {"waql": f'$ "{unit(name)}" select children'}, {"return": ["id"]})["return"]:
                call("ak.wwise.core.object.delete", {"object": old["id"]})

        # Full level within a metre, silence at RADIUS
        curves = {"Car_Speakers": RADIUS, "Car_Speakers_Tight": TIGHT}
        put(unit("Attenuations"), [{"type": "Attenuation", "name": n, "@RadiusMax": r} for n, r in curves.items()])
        for n, r in curves.items():
            call("ak.wwise.core.object.setAttenuationCurve", {
                "object": f'{unit("Attenuations")}\\{n}', "curveType": "VolumeDryUsage", "use": "Custom",
                "points": [{"x": 0, "y": 0, "shape": "Linear"}, {"x": 1, "y": 0, "shape": "Linear"}, {"x": r, "y": -200, "shape": "Linear"}]})

        put(unit("Actor-Mixer Hierarchy"), [{
            "type": "ActorMixer", "name": "Car Music",
            "@ListenerRelativeRouting": True, "@3DSpatialization": 1, "@3DPosition": 0,  # position, taken from the emitter
            "@Attenuation": f'{unit("Attenuations")}\\Car_Speakers'}])
        mixer = f'{unit("Actor-Mixer Hierarchy")}\\Car Music'
        call("ak.wwise.core.audio.import", {"importOperation": "replaceExisting", "default": {"importLanguage": "SFX"}, "imports": [
            {"audioFile": str(audio / f"{s.removesuffix('_Tight')}.wav"), "objectPath": f"{mixer}\\<Sound SFX>{s}"} for s in SOUNDS]})
        for s in SOUNDS:
            call("ak.wwise.core.object.setProperty", {"object": f"{mixer}\\{s}", "property": "IsLoopingEnabled", "value": True})
        tight = f"{mixer}\\Test_LRC_Tight"
        for p, v in (("OverridePositioning", True), ("ListenerRelativeRouting", True), ("3DSpatialization", 1), ("3DPosition", 0)):
            call("ak.wwise.core.object.setProperty", {"object": tight, "property": p, "value": v})
        call("ak.wwise.core.object.setReference", {"object": tight, "reference": "Attenuation", "value": f'{unit("Attenuations")}\\Car_Speakers_Tight'})

        put(mixer, [{"type": "RandomSequenceContainer", "name": f"Random_{r}", "@RandomOrSequence": 1, "@PlayMechanismStepOrContinuous": 0,
                     "@PlayMechanismLoop": True, "@PlayMechanismInfiniteOrNumberOfLoops": 1,
                     "@PlayMechanismSpecialTransitions": True, "@PlayMechanismSpecialTransitionsType": 2} for r in RANDOM])  # 2 is sample accurate
        call("ak.wwise.core.audio.import", {"importOperation": "replaceExisting", "default": {"importLanguage": "SFX"}, "imports": [
            {"audioFile": str(audio / f"{r.replace('_', f'{k}_')}.wav"), "objectPath": f"{mixer}\\Random_{r}\\<Sound SFX>{r.replace('_', f'{k}_')}"}
            for r in RANDOM for k in range(4)]})

        put(unit("Events"), [{"type": "Event", "name": f"Play_{s}", "children": [
            {"type": "Action", "name": "", "@ActionType": PLAY, "@Target": f"{mixer}\\{s}"}]} for s in SOUNDS]
            + [{"type": "Folder", "name": "Random", "children": [{"type": "Event", "name": f"Play_Random_{r}", "children": [
                {"type": "Action", "name": "", "@ActionType": PLAY, "@Target": f"{mixer}\\Random_{r}"}]} for r in RANDOM]}]
            + [{"type": "Event", "name": "Stop_Car_Music", "children": [{"type": "Action", "name": "", "@ActionType": STOP, "@Target": mixer}]}])
        put(unit("SoundBanks"), [{"type": "SoundBank", "name": b} for b in (BANK, RANDOM_BANK)])
        events = [f'{unit("Events")}\\Play_{s}' for s in SOUNDS] + [f'{unit("Events")}\\Stop_Car_Music']
        for bank, objects in ((BANK, events), (RANDOM_BANK, [f'{unit("Events")}\\Random'])):
            call("ak.wwise.core.soundbank.setInclusions", {"soundbank": f'{unit("SoundBanks")}\\{bank}', "operation": "replace",
                                                           "inclusions": [{"object": o, "filter": ["events", "structures", "media"]} for o in objects]})
        for p in ("GenerateSoundBankJSON", "GenerateSoundBankXML",  # Unreal reads JSON, Unity reads XML
                  "SoundBankGeneratePrintGUID", "SoundBankGeneratePrintPath", "SoundBankGenerateMaxAttenuationInfo", "SoundBankGenerateEstimatedDuration"):
            try:
                call("ak.wwise.core.object.setProperty", {"object": "\\", "property": p, "value": True})
            except RuntimeError as e:
                print("project setting", p, "->", str(e)[:200])
        call("ak.wwise.core.project.save")
        for s in call("ak.wwise.core.object.get", {"waql": "$ from type sound"}, {"return": ["name", "@IsLoopingEnabled", "parent.@3DSpatialization", "parent.@Attenuation"]})["return"]:
            print(s)
        r = call("ak.wwise.core.soundbank.generate", {"soundbanks": [{"name": BANK}, {"name": RANDOM_BANK}], "platforms": ["Windows"], "writeToDisk": True, "clearAudioFileCache": False})
        for m in r.get("logs", []):
            if m.get("severity") in ("Error", "Fatal Error", "Warning"):
                print(m["severity"], m.get("message"))
    made = sorted((project.parent / "GeneratedSoundBanks").rglob("*.*"))
    print(*(f"{p.relative_to(project.parent)} {p.stat().st_size}" for p in made if p.is_file()), sep="\n")
    if not any(p.name == f"{BANK}.bnk" for p in made):
        sys.exit("the bank was not made")


if __name__ == "__main__":
    main()
