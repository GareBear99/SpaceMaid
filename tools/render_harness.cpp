// SpaceMaid measurement harness: renders test signals through the exact
// DSP core the plugin uses (SpaceMaidJUCE/Source/ReverbDSP.h, JUCE-free)
// and writes interleaved float32 audio for tools/measure_spacemaid.py.
//
// Usage: render_harness out.raw key=value ...
//   sr=48000 block=512 channels=2 seconds=4 input=impulse|noise|sine|
//   bursts|songlike|silence|step|loudquiet|file   freq=440 amp=0.5 seed=1
//   loudquiet: sustained noise first half, quietRatio (default 0) second
//   half — ducking bloom protocol. file: interleaved float32 stereo raw
//   at file=<path>, fileOffset=<seconds into file>.
//   plus any spacemaid::Params field (mode, dryWet, decay, size,
//   predelayMs, damping, diffusion, earlyLate, fxType, fxDepth, fxRate,
//   fxPost, drive, eqLow, eqMid, eqHigh, hpFreq, lpFreq, filterPost,
//   width, duck, monoBelow, inGainDb, outGainDb)
//   switchAt=<seconds> switchMode=<mode>  (mode change mid-render)
//   paramsFile=<path>  load a saved parameter set (state-recall null test)
//   saveParams=<path>  write the parameter set used
// Prints one line: render_seconds=<cpu time> samples=<n>
#include "../SpaceMaidJUCE/Source/ReverbDSP.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

static std::map<std::string, std::string> args;

static double getD (const char* k, double dflt)
{
    auto it = args.find (k);
    return it == args.end() ? dflt : std::atof (it->second.c_str());
}
static std::string getS (const char* k, const char* dflt)
{
    auto it = args.find (k);
    return it == args.end() ? std::string (dflt) : it->second;
}

static void applyParams (spacemaid::Params& p)
{
    p.mode = (int) getD ("mode", p.mode);
    p.dryWet = (float) getD ("dryWet", p.dryWet);
    p.decay = (float) getD ("decay", p.decay);
    p.size = (float) getD ("size", p.size);
    p.predelayMs = (float) getD ("predelayMs", p.predelayMs);
    p.damping = (float) getD ("damping", p.damping);
    p.diffusion = (float) getD ("diffusion", p.diffusion);
    p.earlyLate = (float) getD ("earlyLate", p.earlyLate);
    p.fxType = (int) getD ("fxType", p.fxType);
    p.fxDepth = (float) getD ("fxDepth", p.fxDepth);
    p.fxRate = (float) getD ("fxRate", p.fxRate);
    p.fxPost = getD ("fxPost", p.fxPost ? 1 : 0) != 0;
    p.drive = (float) getD ("drive", p.drive);
    p.eqLow = (float) getD ("eqLow", p.eqLow);
    p.eqMid = (float) getD ("eqMid", p.eqMid);
    p.eqHigh = (float) getD ("eqHigh", p.eqHigh);
    p.hpFreq = (float) getD ("hpFreq", p.hpFreq);
    p.lpFreq = (float) getD ("lpFreq", p.lpFreq);
    p.filterPost = getD ("filterPost", p.filterPost ? 1 : 0) != 0;
    p.width = (float) getD ("width", p.width);
    p.duck = (float) getD ("duck", p.duck);
    p.monoBelow = (float) getD ("monoBelow", p.monoBelow);
    p.inGainDb = (float) getD ("inGainDb", p.inGainDb);
    p.outGainDb = (float) getD ("outGainDb", p.outGainDb);
    p.cardRole = (int) getD ("cardRole", p.cardRole);
    p.cardFlip = getD ("cardFlip", p.cardFlip ? 1 : 0) != 0;
    p.harmonicScale = getD ("harmonicScale", p.harmonicScale ? 1 : 0) != 0;
    p.duckOn = getD ("duckOn", p.duckOn ? 1 : 0) != 0;
    p.freezeHold = getD ("freezeHold", p.freezeHold ? 1 : 0) != 0;
    p.monoBelowOn = getD ("monoBelowOn", p.monoBelowOn ? 1 : 0) != 0;
    p.widthLock = getD ("widthLock", p.widthLock ? 1 : 0) != 0;
    p.modulationDefeat = getD ("modulationDefeat", p.modulationDefeat ? 1 : 0) != 0;
    p.earlyReflections = getD ("earlyReflections", p.earlyReflections ? 1 : 0) != 0;
    p.tailOnly = getD ("tailOnly", p.tailOnly ? 1 : 0) != 0;
}

static void saveParams (const spacemaid::Params& p, const std::string& path)
{
    std::ofstream f (path);
    f << "mode=" << p.mode << "\ndryWet=" << p.dryWet << "\ndecay=" << p.decay
      << "\nsize=" << p.size << "\npredelayMs=" << p.predelayMs
      << "\ndamping=" << p.damping << "\ndiffusion=" << p.diffusion
      << "\nearlyLate=" << p.earlyLate << "\nfxType=" << p.fxType
      << "\nfxDepth=" << p.fxDepth << "\nfxRate=" << p.fxRate
      << "\nfxPost=" << (p.fxPost ? 1 : 0) << "\ndrive=" << p.drive
      << "\neqLow=" << p.eqLow << "\neqMid=" << p.eqMid << "\neqHigh=" << p.eqHigh
      << "\nhpFreq=" << p.hpFreq << "\nlpFreq=" << p.lpFreq
      << "\nfilterPost=" << (p.filterPost ? 1 : 0) << "\nwidth=" << p.width
      << "\nduck=" << p.duck << "\nmonoBelow=" << p.monoBelow
      << "\ninGainDb=" << p.inGainDb << "\noutGainDb=" << p.outGainDb
      << "\ncardRole=" << p.cardRole << "\ncardFlip=" << (p.cardFlip ? 1 : 0)
      << "\nharmonicScale=" << (p.harmonicScale ? 1 : 0)
      << "\nduckOn=" << (p.duckOn ? 1 : 0)
      << "\nfreezeHold=" << (p.freezeHold ? 1 : 0)
      << "\nmonoBelowOn=" << (p.monoBelowOn ? 1 : 0)
      << "\nwidthLock=" << (p.widthLock ? 1 : 0)
      << "\nmodulationDefeat=" << (p.modulationDefeat ? 1 : 0)
      << "\nearlyReflections=" << (p.earlyReflections ? 1 : 0)
      << "\ntailOnly=" << (p.tailOnly ? 1 : 0) << "\n";
}

static void loadParams (spacemaid::Params& p, const std::string& path)
{
    std::ifstream f (path);
    std::string line;
    std::map<std::string, std::string> saved = args;
    args.clear();
    while (std::getline (f, line))
    {
        auto eq = line.find ('=');
        if (eq != std::string::npos) args[line.substr (0, eq)] = line.substr (eq + 1);
    }
    applyParams (p);
    args = saved;
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::fprintf (stderr, "usage: render_harness out.raw key=value...\n"); return 2; }
    const std::string outPath = argv[1];
    for (int i = 2; i < argc; ++i)
    {
        std::string a = argv[i];
        auto eq = a.find ('=');
        if (eq != std::string::npos) args[a.substr (0, eq)] = a.substr (eq + 1);
    }

    const double sr = getD ("sr", 48000);
    const int block = (int) getD ("block", 512);
    const int channels = (int) getD ("channels", 2);
    const double seconds = getD ("seconds", 4);
    const std::string input = getS ("input", "impulse");
    const double freq = getD ("freq", 440);
    const double amp = getD ("amp", 0.5);
    unsigned seed = (unsigned) getD ("seed", 1);

    spacemaid::Params params;
    if (args.count ("paramsFile")) loadParams (params, args["paramsFile"]);
    applyParams (params);
    if (args.count ("saveParams")) saveParams (params, args["saveParams"]);

    const int total = (int) std::lround (sr * seconds);
    std::vector<float> inL ((size_t) total, 0.0f), inR ((size_t) total, 0.0f);
    auto rnd = [&seed] { // deterministic LCG, same noise every run
        seed = seed * 1664525u + 1013904223u;
        return (float) ((seed >> 9) & 0x7fffff) / 4194304.0f - 1.0f;
    };
    for (int n = 0; n < total; ++n)
    {
        const double t = n / sr;
        float l = 0.0f, r = 0.0f;
        if (input == "impulse") { l = r = (n == 0 ? (float) amp : 0.0f); }
        else if (input == "noise") { l = (float) amp * rnd(); r = (float) amp * rnd(); }
        else if (input == "sine")
        {
            l = r = (float) (amp * std::sin (6.283185307179586 * freq * t));
        }
        else if (input == "bursts") // 0.25 s noise bursts, 0.75 s gaps
        {
            if (std::fmod (t, 1.0) < 0.25) { l = (float) amp * rnd(); r = (float) amp * rnd(); }
        }
        else if (input == "songlike") // chord arpeggio + noise hats, deterministic
        {
            static const double notes[4] = { 220.0, 261.63, 329.63, 440.0 };
            const int step = (int) (t * 2.0) % 4;
            const double env = std::exp (-3.0 * std::fmod (t, 0.5));
            l = r = (float) (amp * env * (std::sin (6.283185307179586 * notes[step] * t)
                             + 0.4 * std::sin (6.283185307179586 * notes[step] * 2.0 * t)));
            if (std::fmod (t, 0.25) < 0.03) { l += 0.2f * rnd(); r += 0.2f * rnd(); }
        }
        else if (input == "step") { l = r = (float) amp; }
        else if (input == "loudquiet")
        {
            const double ratio = getD ("quietRatio", 0.0);
            const double a = (t < seconds * 0.5) ? amp : amp * ratio;
            l = (float) a * rnd(); r = (float) a * rnd();
        }
        inL[(size_t) n] = l; inR[(size_t) n] = r;
    }
    if (input == "file")
    {
        std::ifstream f (getS ("file", ""), std::ios::binary | std::ios::ate);
        if (! f) { std::fprintf (stderr, "cannot open file input\n"); return 2; }
        const size_t frames = (size_t) f.tellg() / (2 * sizeof (float));
        std::vector<float> raw (frames * 2);
        f.seekg (0);
        f.read ((char*) raw.data(), (std::streamsize) (frames * 2 * sizeof (float)));
        const size_t offset = (size_t) std::lround (getD ("fileOffset", 0) * sr);
        for (int n = 0; n < total; ++n)
        {
            const size_t idx = offset + (size_t) n;
            if (idx < frames)
            {
                inL[(size_t) n] = (float) amp * raw[idx * 2];
                inR[(size_t) n] = (float) amp * raw[idx * 2 + 1];
            }
        }
    }

    spacemaid::SpaceMaidDSP dsp;
    dsp.setParams (params);
    dsp.prepare (sr, block);
    dsp.setParams (params);

    const double switchAt = getD ("switchAt", -1);
    const double switchCardAt = getD ("switchCardAt", -1);
    const int switchCard = (int) getD ("switchCard", params.cardRole);
    const int switchFlip = (int) getD ("switchFlip", params.cardFlip ? 1 : 0);
    bool cardSwitched = false;
    const int switchMode = (int) getD ("switchMode", params.mode);
    bool switched = false;

    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        if (! switched && switchAt >= 0 && pos / sr >= switchAt)
        {
            spacemaid::Params p2 = params;
            p2.mode = switchMode;
            dsp.setParams (p2);
            switched = true;
        }
        if (! cardSwitched && switchCardAt >= 0 && pos / sr >= switchCardAt)
        {
            spacemaid::Params p2 = params;
            p2.cardRole = switchCard;
            p2.cardFlip = switchFlip != 0;
            dsp.setParams (p2);
            cardSwitched = true;
        }
        dsp.processBlock (inL.data() + pos, inR.data() + pos, n, channels);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double renderSeconds = std::chrono::duration<double> (t1 - t0).count();

    std::ofstream out (outPath, std::ios::binary);
    for (int n = 0; n < total; ++n)
    {
        out.write ((const char*) &inL[(size_t) n], sizeof (float));
        if (channels > 1) out.write ((const char*) &inR[(size_t) n], sizeof (float));
    }
    std::printf ("render_seconds=%.6f samples=%d\n", renderSeconds, total);
    return 0;
}
