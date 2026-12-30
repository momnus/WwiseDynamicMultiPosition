// Drives a virtual car through the real Wwise sound engine, offline, and measures what the driver hears.
// Usage: car_test <folder with the banks> <folder for WAV and CSV>
//
// The test bank plays one sine per channel: 600 Hz left speaker, 1000 Hz right speaker, 100 Hz subwoofer.
// So the level of every point can be read from the recording separately.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include <AK/AkWwiseSDKVersion.h>
#include <AK/SoundEngine/Common/AkMemoryMgr.h>
#if __has_include(<AK/SoundEngine/Common/AkMemoryMgrModule.h>)
#include <AK/SoundEngine/Common/AkMemoryMgrModule.h>
#else
#include <AK/SoundEngine/Common/AkModule.h>  // up to 2023.1
#endif
#include <AK/SoundEngine/Common/AkSoundEngine.h>
#include <AK/SoundEngine/Common/AkStreamMgrModule.h>
#include <AK/Tools/Common/AkMonitorError.h>

static int gChecks = 0, gFailed = 0;
static void check(bool ok, const char* what) {
    ++gChecks;
    gFailed += !ok;
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
}
static void must(AKRESULT r, const char* what) {
    if (r == AK_Success) return;
    std::printf("FATAL %s: error %d\n", what, int(r));
    std::exit(1);
}
#define MUST(x) must(x, #x)

constexpr AkGameObjectID kDriver = 1, kCar = 2, kLeft = 3, kRight = 4, kSub = 5;
constexpr int kBlock = 256;
constexpr double kTones[3] = {600, 1000, 100};
constexpr const char* kNames[3] = {"left", "right", "sub"};

struct Vec { double x, y, z; };  // metres in the space of the car: x right, y up, z forward; the driver's head is the origin
constexpr Vec kPoints[3] = {{-0.76, -0.4, 0.3}, {0.76, -0.4, 0.3}, {0, -0.2, -1.4}};

static std::vector<float> gOut;
static int gChannels = 0;
static void capture(AkAudioBuffer& b, AkOutputDeviceID, void*) {
    const float* x = static_cast<const float*>(b.GetInterleavedData());
    gChannels = int(b.NumChannels());
    gOut.insert(gOut.end(), x, x + size_t(b.uValidFrames) * gChannels);
}

static AkSoundPosition at(const Vec& p, double carZ) {
    AkSoundPosition s;
    AkVector64 position;
    position.X = p.x, position.Y = p.y, position.Z = p.z + carZ;
    const AkVector front = {0, 0, 1}, top = {0, 1, 0};
    s.Set(position, front, top);
    return s;
}

static std::vector<char> gBanks[3];
static void start(const std::string& folder) {
    AkMemSettings memory;
    AK::MemoryMgr::GetDefaultSettings(memory);
    MUST(AK::MemoryMgr::Init(&memory));
    AkStreamMgrSettings streams;
    AK::StreamMgr::GetDefaultSettings(streams);
    if (!AK::StreamMgr::Create(streams)) must(AK_Fail, "StreamMgr::Create");
    AkInitSettings init;
    AkPlatformInitSettings platform;
    AK::SoundEngine::GetDefaultInitSettings(init);
    AK::SoundEngine::GetDefaultPlatformInitSettings(platform);
    init.uNumSamplesPerFrame = kBlock;
    init.bUseLEngineThread = false;
#if AK_WWISESDK_VERSION_MAJOR >= 2025
    init.bOfflineRendering = true;
#endif
    init.settingsMainOutput.ePanningRule = AkPanningRule_Headphones;
    init.settingsMainOutput.channelConfig.SetStandard(AK_SPEAKER_SETUP_STEREO);
    MUST(AK::SoundEngine::Init(&init, &platform));
#if AK_WWISESDK_VERSION_MAJOR < 2025
    MUST(AK::SoundEngine::SetOfflineRendering(true));
#endif
    MUST(AK::SoundEngine::SetOfflineRenderingFrameTime(0));  // one buffer a call
    MUST(AK::SoundEngine::RenderAudio());
    int k = 0;
    for (const char* name : {"/Init.bnk", "/CarMusic.bnk", "/CarMusicRandom.bnk"}) {
        std::ifstream f(folder + name, std::ios::binary);
        gBanks[k].assign(std::istreambuf_iterator<char>(f), {});
        if (gBanks[k].empty()) must(AK_FileNotFound, name);
        AkBankID id = 0;
        MUST(AK::SoundEngine::LoadBankMemoryCopy(gBanks[k].data(), AkUInt32(gBanks[k].size()), id));
        ++k;
    }
    MUST(AK::SoundEngine::RegisterGameObj(kDriver, "Driver"));
    MUST(AK::SoundEngine::RegisterGameObj(kCar, "Car music"));
    MUST(AK::SoundEngine::RegisterGameObj(kLeft, "Left"));
    MUST(AK::SoundEngine::RegisterGameObj(kRight, "Right"));
    MUST(AK::SoundEngine::RegisterGameObj(kSub, "Sub"));
    MUST(AK::SoundEngine::SetDefaultListeners(&kDriver, 1));
    for (int tries = 0; tries < 200 && !gChannels; ++tries) {  // the output exists only some buffers after the Init bank
        MUST(AK::SoundEngine::RenderAudio());
        AK::SoundEngine::UnregisterCaptureCallback(capture);
        MUST(AK::SoundEngine::RegisterCaptureCallback(capture));
        MUST(AK::SoundEngine::RenderAudio());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!gChannels) must(AK_Fail, "no output to record");
}

static void send(double carZ, bool masks, const Vec* points = kPoints, AkUInt32 third = AK_SPEAKER_FRONT_CENTER) {
    if (masks) {
        AkChannelEmitter e[3];
        const AkChannelMask mask[3] = {AK_SPEAKER_FRONT_LEFT, AK_SPEAKER_FRONT_RIGHT, third};
        for (int k = 0; k < 3; ++k) e[k].position = at(points[k], carZ), e[k].uInputChannels = mask[k];
        MUST(AK::SoundEngine::SetMultiplePositions(kCar, e, 3, AK::SoundEngine::MultiPositionType_MultiDirections));
    } else {
        AkSoundPosition p[3];
        for (int k = 0; k < 3; ++k) p[k] = at(points[k], carZ);
        MUST(AK::SoundEngine::SetMultiplePositions(kCar, p, 3, AK::SoundEngine::MultiPositionType_MultiSources));
    }
}

// One run. The game asks for a frame every 1/fps, sound is rendered in between like in a real game.
struct Run {
    double fps = 90, speed = 0, seconds = 3;
    std::vector<const char*> events{"Play_Test_LRC"};
    std::vector<AkGameObjectID> objects{kCar};
    std::function<void(double time, int frame, double carZ)> begin, frame;
};
static double gRate = 48000;
static AkUInt32 gVoices = 0;
static void monitor(const AkResourceMonitorDataSummary* d) { gVoices = std::max(gVoices, d->totalVoices); }

static std::vector<float> drive(const Run& r) {
    MUST(AK::SoundEngine::SetPosition(kDriver, at({0, 0, 0}, 0)));
    if (r.begin) r.begin(0, 0, 0);
    MUST(AK::SoundEngine::RenderAudio());
    for (size_t k = 0; k < r.events.size(); ++k)
        if (AK::SoundEngine::PostEvent(r.events[k], r.objects[k]) == AK_INVALID_PLAYING_ID) must(AK_IDNotFound, r.events[k]);
    gOut.clear();
    gVoices = 0;
    int frame = 0;
    const size_t total = size_t(r.seconds * gRate) * gChannels;
    while (gOut.size() < total) {
        const double now = double(gOut.size() / gChannels) / gRate;
        while (frame / r.fps <= now) {
            const double t = frame / r.fps, z = r.speed * t;
            MUST(AK::SoundEngine::SetPosition(kDriver, at({0, 0, 0}, z)));
            if (r.frame) r.frame(t, frame, z);
            ++frame;
        }
        MUST(AK::SoundEngine::RenderAudio());
    }
    std::vector<float> out(gOut.begin(), gOut.begin() + total);
    AK::SoundEngine::StopAll();
    for (int k = 0; k < 40; ++k) MUST(AK::SoundEngine::RenderAudio());
    return out;
}

static double db(double x) { return 20 * std::log10(std::max(x, 1e-6)); }
// Level of one sine in one ear, by projection on sin and cos
static double tone(const std::vector<float>& x, int ear, double hz, double from, double length) {
    double s = 0, c = 0;
    const size_t a = size_t(from * gRate), n = size_t(length * gRate);
    for (size_t i = 0; i < n; ++i) {
        const double v = x[(a + i) * gChannels + ear], w = 2 * 3.14159265358979 * hz * double(a + i) / gRate;
        s += v * std::sin(w), c += v * std::cos(w);
    }
    return 2 * std::sqrt(s * s + c * c) / double(n);
}
struct Ears { double l, r; double sum() const { return std::sqrt(l * l + r * r); } };
static Ears hear(const std::vector<float>& x, int point, double from, double length) {
    return {tone(x, 0, kTones[point], from, length), tone(x, 1, kTones[point], from, length)};
}
static void table(const char* title, const std::vector<float>& x, double from = 1, double length = 1) {
    std::printf("%s\n", title);
    for (int k = 0; k < 3; ++k) {
        const Ears e = hear(x, k, from, length);
        std::printf("    %-6s left ear %7.1f dB, right ear %7.1f dB\n", kNames[k], db(e.l), db(e.r));
    }
}
// How much one point swings while it should stand still, dB peak to peak: its level and its balance between the ears.
// 10 ms windows: whole periods of all three tones, so they do not leak into each other.
struct Swing { double level, balance; };
static Swing swing(const std::vector<float>& x, int point, double from, double to) {
    double low[2] = {1e9, 1e9}, high[2] = {-1e9, -1e9};
    for (double t = from; t + 0.01 <= to; t += 0.0025) {
        const Ears e = hear(x, point, t, 0.01);
        const double v[2] = {db(e.sum()), db(e.l) - db(e.r)};
        for (int k = 0; k < 2; ++k) low[k] = std::min(low[k], v[k]), high[k] = std::max(high[k], v[k]);
    }
    return {high[0] - low[0], high[1] - low[1]};
}

static void wav(const std::string& path, const std::vector<float>& x) {
    std::ofstream f(path, std::ios::binary);
    const auto u32 = [&](AkUInt32 v) { f.write(reinterpret_cast<char*>(&v), 4); };
    const auto u16 = [&](AkUInt16 v) { f.write(reinterpret_cast<char*>(&v), 2); };
    const AkUInt32 bytes = AkUInt32(x.size() * 2);
    f << "RIFF", u32(36 + bytes), f << "WAVEfmt ", u32(16), u16(1), u16(AkUInt16(gChannels)), u32(AkUInt32(gRate)), u32(AkUInt32(gRate * gChannels * 2)), u16(AkUInt16(gChannels * 2)), u16(16);
    f << "data", u32(bytes);
    for (float v : x) u16(AkUInt16(AkInt16(std::lround(std::clamp(v, -1.f, 1.f) * 32767))));
}

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: car_test <banks> <output folder>"); return 2; }
    start(argv[1]);
    const std::string out = argv[2];
    gRate = AK::SoundEngine::GetSampleRate();
    AK::SoundEngine::RegisterResourceMonitorCallback(monitor);
    std::printf("Wwise %d.%d.%d, %g Hz, %d channels, buffer %d samples (%.1f ms)\n", AK_WWISESDK_VERSION_MAJOR, AK_WWISESDK_VERSION_MINOR, AK_WWISESDK_VERSION_SUBMINOR, gRate, gChannels, kBlock, 1000 * kBlock / gRate);
    std::printf("sizeof(AkChannelEmitter) = %zu, sizeof(AkSoundPosition) = %zu\n\n", sizeof(AkChannelEmitter), sizeof(AkSoundPosition));

    std::puts("1. The car stands still");
    Run still;
    still.begin = [](double, int, double z) { send(z, false); };
    const auto same = drive(still);
    table("  three points without channel masks: every point plays all three channels", same);
    still.begin = [](double, int, double z) { send(z, true); };
    const auto masks = drive(still);
    table("  three points with channel masks: one voice, one channel per point", masks);
    const AkUInt32 oneVoice = gVoices;
    const auto side = [&](const std::vector<float>& x, int k) { const Ears e = hear(x, k, 1, 1); return db(e.l) - db(e.r); };
    check(std::abs(side(same, 0)) < 3 && std::abs(side(same, 1)) < 3, "without masks the left and the right part are not separated");
    check(side(masks, 0) > 6 && side(masks, 1) < -6, "with masks the left part is on the left and the right part is on the right");

    std::puts("\n2. The car drives at 50 m/s, 90 frames a second");
    Run once;
    once.speed = 50;
    once.begin = [](double, int, double z) { send(z, true); };
    const auto stock = drive(once);
    Run every = once;
    every.frame = [](double, int, double z) { send(z, true); };
    const auto fixed = drive(every);
    Run lost = every;  // what an engine integration does: it follows the object with SetPosition
    lost.frame = [](double, int, double z) { MUST(AK::SoundEngine::SetPosition(kCar, at({0, 0, 0}, z))); };
    const auto collapsed = drive(lost);
    Run ahead = every;  // the points of this frame, the listener of the previous one
    ahead.frame = [&](double, int, double z) { send(z, true); MUST(AK::SoundEngine::SetPosition(kDriver, at({0, 0, 0}, z - ahead.speed / ahead.fps))); };
    const auto shifted = drive(ahead);
    table("  points sent once, second 1 to 2", stock);
    table("  points sent every frame", fixed);
    table("  points sent once, then SetPosition of the same object every frame", collapsed);
    table("  points sent every frame, but the listener is one frame late", shifted);
    check(hear(stock, 0, 1, 1).sum() < 1e-3 * hear(fixed, 0, 1, 1).sum(), "sent once: the music stays behind on the road");
    bool likeStill = true;
    for (int k = 0; k < 3; ++k) likeStill &= std::abs(db(hear(fixed, k, 1, 1).sum()) - db(hear(masks, k, 1, 1).sum())) < 0.5;
    check(likeStill, "sent every frame: levels are the same as in the standing car, within 0.5 dB");
    std::printf("  one frame at 50 m/s and 90 fps is %.2f m, the balance of the left speaker changes by %.1f dB\n", 50 / 90., side(shifted, 0) - side(fixed, 0));
    check(std::abs(side(fixed, 0) - side(masks, 0)) < 0.5 && std::abs(side(shifted, 0) - side(masks, 0)) > 1, "one frame between the listener and the points moves the sound");
    check(std::abs(side(collapsed, 0)) < 1 || std::abs(side(collapsed, 0) - side(collapsed, 1)) > 6, "SetPosition replaces the three points");

    std::puts("\n3. How often to send: the head moves every frame, the points every frame or 50 times a second (FixedUpdate)");
    std::ofstream csv(out + "/update_rate.csv");
    csv << "attenuation_radius_m,fps,speed_mps,update,level_swing_db,balance_swing_db,max_lag_m\n";
    Swing worst[2][2] = {};  // [tight attenuation][50 Hz], at 50 m/s
    for (int tight = 0; tight < 2; ++tight)
        for (double fps : {72.0, 90.0})
            for (double speed : {15.0, 30.0, 50.0, 80.0})
                for (int mode = 0; mode < 2; ++mode) {
                    Run r = every;
                    r.events = {tight ? "Play_Test_LRC_Tight" : "Play_Test_LRC"};
                    r.fps = fps, r.speed = speed, r.seconds = 2;
                    double lag = 0, sent = 0;
                    int step = -1;
                    if (mode) r.frame = [&](double t, int, double z) {
                        // Unity runs FixedUpdate before Update: at time t the last finished step is floor(t * 50)
                        const int now = int(std::floor(t * 50 + 1e-9));
                        if (now != step) step = now, sent = speed * now / 50, send(sent, true);
                        lag = std::max(lag, z - sent);
                    };
                    const auto x = drive(r);
                    const Swing a = swing(x, 0, 0.5, 1.9), b = swing(x, 1, 0.5, 1.9);
                    const Swing s = {std::max(a.level, b.level), std::max(a.balance, b.balance)};
                    csv << (tight ? 3 : 12) << ',' << fps << ',' << speed << ',' << (mode ? "fixed50" : "frame") << ',' << s.level << ',' << s.balance << ',' << lag << '\n';
                    std::printf("  attenuation %2d m, %2.0f fps, %2.0f m/s, %-10s level swings by %5.1f dB, balance by %5.1f dB, points lag up to %.2f m\n", tight ? 3 : 12, fps, speed, mode ? "50 Hz" : "each frame", s.level, s.balance, lag);
                    if (speed == 50) worst[tight][mode] = {std::max(worst[tight][mode].level, s.level), std::max(worst[tight][mode].balance, s.balance)};
                }
    check(worst[0][0].level < 0.5 && worst[0][0].balance < 0.5 && worst[1][0].level < 0.5 && worst[1][0].balance < 0.5, "each frame: every point stands still");
    std::printf("  50 Hz at 50 m/s: 12 m attenuation: level %.1f dB, balance %.1f dB; 3 m attenuation: level %.1f dB, balance %.1f dB\n", worst[0][1].level, worst[0][1].balance, worst[1][1].level, worst[1][1].balance);
    check(worst[1][1].level > 1 || worst[1][1].balance > 1, "50 Hz: the points shake at 50 m/s");

    std::puts("\n4. The subwoofer in the LFE channel, stereo output");
    Run lfe = still;
    lfe.events = {"Play_Test_LR_LFE"};
    lfe.begin = [](double, int, double z) { send(z, true, kPoints, AK_SPEAKER_LOW_FREQUENCY); };
    const auto lfeOut = drive(lfe);
    table("  the same music, the subwoofer is the LFE channel", lfeOut);
    std::printf("  subwoofer: %.1f dB in the centre channel, %.1f dB in the LFE channel\n", db(hear(masks, 2, 1, 1).sum()), db(hear(lfeOut, 2, 1, 1).sum()));

    std::puts("\n5. Three events on three objects against one event with masks, music, standing car");
    Run three;
    three.events = {"Play_Music_Left", "Play_Music_Right", "Play_Music_Sub"};
    three.objects = {kLeft, kRight, kSub};
    three.begin = [](double, int, double z) { for (int k = 0; k < 3; ++k) MUST(AK::SoundEngine::SetPosition(kLeft + AkGameObjectID(k), at(kPoints[k], z))); };
    const auto separate = drive(three);
    const AkUInt32 threeVoices = gVoices;
    Run rig = still;
    rig.events = {"Play_Music_LRC"};
    const auto together = drive(rig);
    double difference = 0, energy = 0;
    for (size_t i = 0; i < together.size(); ++i) difference += std::pow(separate[i] - together[i], 2), energy += std::pow(together[i], 2);
    std::printf("  voices: %u for three events, %u for one event with masks\n", threeVoices, oneVoice);
    std::printf("  difference of the two recordings: %.1f dB\n", 10 * std::log10(difference / energy + 1e-12));
    check(threeVoices == 3 && oneVoice == 1, "one voice instead of three");

    Run clip = rig;
    clip.speed = 50, clip.seconds = 8;
    wav(out + "/music_sent_once.wav", drive(clip));
    clip.frame = every.frame;
    wav(out + "/music_every_frame.wav", drive(clip));

    std::puts("\n6. The music is cut into four fragments, a random container plays one after another");
    Run dice = three;
    dice.events = {"Play_Random_Tone_Left", "Play_Random_Tone_Right", "Play_Random_Tone_Sub"};
    dice.seconds = 60;
    const auto diceThree = drive(dice);
    dice.events = {"Play_Random_Tone_LRC"}, dice.objects = {kCar}, dice.begin = still.begin;
    const auto diceOne = drive(dice);
    // A fragment lasts a second, its number is in the frequency of the tone
    const auto together1 = [&](const char* title, const std::vector<float>& x) {
        int same = 0, seconds = int(dice.seconds);
        std::string line[3];
        for (int s = 0; s < seconds; ++s) {
            int fragment[3] = {};
            for (int k = 0; k < 3; ++k) {
                double best = 0;
                for (int v = 0; v < 4; ++v) {
                    const double hz = kTones[k] + 20 * v, level = std::hypot(tone(x, 0, hz, s + 0.25, 0.5), tone(x, 1, hz, s + 0.25, 0.5));
                    if (level > best) best = level, fragment[k] = v;
                }
                if (s < 24) line[k] += char('A' + fragment[k]);
            }
            same += fragment[0] == fragment[1] && fragment[1] == fragment[2];
        }
        std::printf("  %s: all three speakers play the same fragment %d times of %d\n", title, same, seconds);
        for (int k = 0; k < 3; ++k) std::printf("    %-6s %s\n", kNames[k], line[k].c_str());
        return same;
    };
    const int sameThree = together1("three events", diceThree), sameOne = together1("one event with masks", diceOne);
    check(sameThree < 20, "three events choose the fragments independently");
    check(sameOne == int(dice.seconds), "one event chooses one fragment for all speakers");
    Run mess = three;
    mess.events = {"Play_Random_Part_Left", "Play_Random_Part_Right", "Play_Random_Part_Sub"}, mess.seconds = 64;
    wav(out + "/random_three_events.wav", drive(mess));
    mess.events = {"Play_Random_Part_LRC"}, mess.objects = {kCar}, mess.begin = still.begin;
    wav(out + "/random_one_event.wav", drive(mess));

    AK::SoundEngine::Term();
    std::printf("\n%d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
