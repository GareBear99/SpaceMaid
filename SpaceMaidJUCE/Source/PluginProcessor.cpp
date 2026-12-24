#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Factory presets named for Maid chain roles: where SpaceMaid sits relative
// to GlueMaid (glue), FreeEQ8 (tone) and the bass chain (mono-below), so
// the plugins help one another instead of fighting.
namespace
{
struct FactoryPreset
{
    const char* name;
    spacemaid::Params params;
};

spacemaid::Params presetParams (int mode, float dryWet, float decay, float size,
                                float predelayMs, float damping, float diffusion,
                                float earlyLate, int fxType, float fxDepth,
                                float fxRate, bool fxPost, float drive,
                                float eqLow, float eqMid, float eqHigh,
                                float hpFreq, float lpFreq, bool filterPost,
                                float width, float duck, float monoBelow)
{
    spacemaid::Params p;
    p.mode = mode; p.dryWet = dryWet; p.decay = decay; p.size = size;
    p.predelayMs = predelayMs; p.damping = damping; p.diffusion = diffusion;
    p.earlyLate = earlyLate; p.fxType = fxType; p.fxDepth = fxDepth;
    p.fxRate = fxRate; p.fxPost = fxPost; p.drive = drive;
    p.eqLow = eqLow; p.eqMid = eqMid; p.eqHigh = eqHigh;
    p.hpFreq = hpFreq; p.lpFreq = lpFreq; p.filterPost = filterPost;
    p.width = width; p.duck = duck; p.monoBelow = monoBelow;
    return p;
}

constexpr int maxMode()
{
   #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
    return 2; // Lite: Space, Hall Long, Spring
   #else
    return 10;
   #endif
}

const std::vector<FactoryPreset>& factoryPresets()
{
    //        name                    mode dw    decay size pre  damp diff e/l  fx depth rate post drive eqL eqM eqH  hp   lp     fPost width duck mono
    static const std::vector<FactoryPreset> presets = {
        { "Init Space",            presetParams (0, 0.35f, 2.8f, 0.50f, 20,  0.00f, 0.70f, 0.35f, 0, 0.50f, 0.50f, true,  0.00f,  0, 0, 0,   80, 16000, true,  1.0f, 0.30f, 120) },
        { "Vocal Glue Wash",       presetParams (0, 0.28f, 2.2f, 0.45f, 35, -0.25f, 0.75f, 0.25f, 2, 0.35f, 0.40f, true,  0.08f, -2, -1, 1, 120, 12000, true,  0.9f, 0.55f, 160) },
        { "Drum Room Maid",        presetParams (3, 0.30f, 1.1f, 0.40f, 8,   0.10f, 0.55f, 0.65f, 0, 0.50f, 0.50f, true,  0.15f,  1, 0, -1, 90, 14000, false, 1.0f, 0.35f, 100) },
        { "Synth Space Wash",      presetParams (1, 0.45f, 5.5f, 0.75f, 25, -0.15f, 0.85f, 0.20f, 2, 0.55f, 0.25f, true,  0.00f,  0, -2, 2,  60, 16000, true,  1.0f, 0.20f, 120) },
        { "Guitar Spring Maid",    presetParams (2, 0.32f, 2.4f, 0.50f, 5,   0.00f, 0.60f, 0.30f, 1, 0.25f, 0.80f, false, 0.20f,  0, 1, -1, 140, 9000,  true,  0.6f, 0.25f, 180) },
        { "Plate Vocal Maid",      presetParams (5, 0.30f, 1.8f, 0.50f, 30,  0.15f, 0.80f, 0.20f, 0, 0.50f, 0.50f, true,  0.05f, -1, 0, 2, 150, 15000, true,  0.95f, 0.50f, 160) },
        { "Cathedral Chain",       presetParams (6, 0.50f, 6.0f, 0.90f, 60, -0.40f, 0.90f, 0.15f, 4, 0.30f, 0.15f, true,  0.00f,  2, -2, -2, 50, 10000, true,  1.0f, 0.15f, 90) },
        { "Ambience Under Glue",   presetParams (7, 0.22f, 1.4f, 0.35f, 12,  0.00f, 0.65f, 0.75f, 0, 0.50f, 0.50f, true,  0.00f,  0, 0, 0,  100, 14000, true,  0.85f, 0.60f, 140) },
        { "Shimmer Pad Maid",      presetParams (9, 0.55f, 4.5f, 0.70f, 20,  0.20f, 0.85f, 0.15f, 2, 0.40f, 0.30f, true,  0.00f, -3, 0, 3,  200, 16000, true,  1.0f, 0.10f, 200) },
        { "Freeze Hold Maid",      presetParams (10, 0.60f, 8.0f, 0.65f, 15, -0.10f, 0.80f, 0.10f, 2, 0.30f, 0.20f, true, 0.00f,  0, 0, 1,  80, 14000, true,  1.0f, 0.05f, 120) },
    };
   #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
    static const std::vector<FactoryPreset> litePresets = [] {
        std::vector<FactoryPreset> out;
        for (auto& pr : presets)
            if (pr.params.mode <= maxMode())
                out.push_back (pr);
        return out;
    }();
    return litePresets;
   #else
    return presets;
   #endif
}
} // namespace

//==============================================================================
SpaceMaidAudioProcessor::SpaceMaidAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createParams())
{
    pMode       = apvts.getRawParameterValue (IDs::mode);
    pDryWet     = apvts.getRawParameterValue (IDs::dryWet);
    pDryWetLock = apvts.getRawParameterValue (IDs::dryWetLock);
    pDecay      = apvts.getRawParameterValue (IDs::decay);
    pSize       = apvts.getRawParameterValue (IDs::size);
    pPredelay   = apvts.getRawParameterValue (IDs::predelay);
    pDamping    = apvts.getRawParameterValue (IDs::damping);
    pDiffusion  = apvts.getRawParameterValue (IDs::diffusion);
    pEarlyLate  = apvts.getRawParameterValue (IDs::earlyLate);
    pFxType     = apvts.getRawParameterValue (IDs::fxType);
    pFxDepth    = apvts.getRawParameterValue (IDs::fxDepth);
    pFxRate     = apvts.getRawParameterValue (IDs::fxRate);
    pFxPost     = apvts.getRawParameterValue (IDs::fxPost);
    pDrive      = apvts.getRawParameterValue (IDs::drive);
    pEqLow      = apvts.getRawParameterValue (IDs::eqLow);
    pEqMid      = apvts.getRawParameterValue (IDs::eqMid);
    pEqHigh     = apvts.getRawParameterValue (IDs::eqHigh);
    pHpFreq     = apvts.getRawParameterValue (IDs::hpFreq);
    pLpFreq     = apvts.getRawParameterValue (IDs::lpFreq);
    pFilterPost = apvts.getRawParameterValue (IDs::filterPost);
    pWidth      = apvts.getRawParameterValue (IDs::width);
    pDuck       = apvts.getRawParameterValue (IDs::duck);
    pMonoBelow  = apvts.getRawParameterValue (IDs::monoBelow);
    pHarmonicScale = apvts.getRawParameterValue (IDs::harmonicScale);
    pDuckOn     = apvts.getRawParameterValue (IDs::duckOn);
    pFreezeHold = apvts.getRawParameterValue (IDs::freezeHold);
    pMonoBelowOn = apvts.getRawParameterValue (IDs::monoBelowOn);
    pWidthLock  = apvts.getRawParameterValue (IDs::widthLock);
    pModulationDefeat = apvts.getRawParameterValue (IDs::modulationDefeat);
    pEarlyReflections = apvts.getRawParameterValue (IDs::earlyReflections);
    pTailOnly   = apvts.getRawParameterValue (IDs::tailOnly);
    pAutoBandSpace = apvts.getRawParameterValue (IDs::autoBandSpace);
    pInGain     = apvts.getRawParameterValue (IDs::inGain);
    pOutGain    = apvts.getRawParameterValue (IDs::outGain);
    pRackPost   = apvts.getRawParameterValue (IDs::rackPost);
    for (int i = 0; i < spacemaid::Params::rackModules; ++i)
    {
        pRackOn[i]   = apvts.getRawParameterValue ("rackOn" + juce::String (i));
        pRackAmt[i]  = apvts.getRawParameterValue ("rackAmt" + juce::String (i));
        pRackRate[i] = apvts.getRawParameterValue ("rackRate" + juce::String (i));
    }
    for (int i = 0; i < spacemaid::Params::synthModules; ++i)
    {
        pSynthOn[i]   = apvts.getRawParameterValue ("synthOn" + juce::String (i));
        pSynthAmt[i]  = apvts.getRawParameterValue ("synthAmt" + juce::String (i));
        pSynthRate[i] = apvts.getRawParameterValue ("synthRate" + juce::String (i));
    }
    pFaceCard   = apvts.getRawParameterValue (IDs::faceCard);
    pCardFlip   = apvts.getRawParameterValue (IDs::cardFlip);
}

SpaceMaidAudioProcessor::~SpaceMaidAudioProcessor() = default;

const juce::String SpaceMaidAudioProcessor::getName() const { return "SpaceMaid"; }
bool SpaceMaidAudioProcessor::acceptsMidi() const { return false; }
bool SpaceMaidAudioProcessor::producesMidi() const { return false; }
bool SpaceMaidAudioProcessor::isMidiEffect() const { return false; }
// Tail is the Decay setting (Freeze is effectively infinite; hosts treat
// very large values as "let it ring", so report a generous finite cap).
double SpaceMaidAudioProcessor::getTailLengthSeconds() const
{
    return (pMode->load() > 9.5f || pFreezeHold->load() > 0.5f)
               ? 60.0 : (double) pDecay->load() * 2.5;
}

int SpaceMaidAudioProcessor::getNumPrograms() { return getNumFactoryPresets(); }
int SpaceMaidAudioProcessor::getCurrentProgram() { return currentProgram; }
void SpaceMaidAudioProcessor::setCurrentProgram (int index) { loadFactoryPreset (index); }
const juce::String SpaceMaidAudioProcessor::getProgramName (int index)
{
    return getFactoryPresetName (index);
}
void SpaceMaidAudioProcessor::changeProgramName (int, const juce::String&) {}

int SpaceMaidAudioProcessor::getNumFactoryPresets() const
{
    return (int) factoryPresets().size();
}

juce::String SpaceMaidAudioProcessor::getFactoryPresetName (int index) const
{
    if (juce::isPositiveAndBelow (index, getNumFactoryPresets()))
        return factoryPresets()[(size_t) index].name;
    return {};
}

void SpaceMaidAudioProcessor::loadFactoryPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumFactoryPresets()))
        return;
    currentProgram = index;
    const spacemaid::Params& p = factoryPresets()[(size_t) index].params;
    const bool lockDryWet = pDryWetLock->load() > 0.5f;

    auto set = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
    };

    set (IDs::mode, (float) p.mode);
    if (! lockDryWet)
        set (IDs::dryWet, p.dryWet);
    set (IDs::decay, p.decay);
    set (IDs::size, p.size);
    set (IDs::predelay, p.predelayMs);
    set (IDs::damping, p.damping);
    set (IDs::diffusion, p.diffusion);
    set (IDs::earlyLate, p.earlyLate);
    set (IDs::fxType, (float) p.fxType);
    set (IDs::fxDepth, p.fxDepth);
    set (IDs::fxRate, p.fxRate);
    set (IDs::fxPost, p.fxPost ? 1.0f : 0.0f);
    set (IDs::drive, p.drive);
    set (IDs::eqLow, p.eqLow);
    set (IDs::eqMid, p.eqMid);
    set (IDs::eqHigh, p.eqHigh);
    set (IDs::hpFreq, p.hpFreq);
    set (IDs::lpFreq, p.lpFreq);
    set (IDs::filterPost, p.filterPost ? 1.0f : 0.0f);
    set (IDs::width, p.width);
    set (IDs::duck, p.duck);
    set (IDs::monoBelow, p.monoBelow);
    set (IDs::harmonicScale, p.harmonicScale ? 1.0f : 0.0f);
    set (IDs::duckOn, p.duckOn ? 1.0f : 0.0f);
    set (IDs::freezeHold, p.freezeHold ? 1.0f : 0.0f);
    set (IDs::monoBelowOn, p.monoBelowOn ? 1.0f : 0.0f);
    set (IDs::widthLock, p.widthLock ? 1.0f : 0.0f);
    set (IDs::modulationDefeat, p.modulationDefeat ? 1.0f : 0.0f);
    set (IDs::earlyReflections, p.earlyReflections ? 1.0f : 0.0f);
    set (IDs::tailOnly, p.tailOnly ? 1.0f : 0.0f);
    set (IDs::autoBandSpace, p.autoBandSpace ? 1.0f : 0.0f);
    set (IDs::rackPost, p.rackPost ? 1.0f : 0.0f);
    for (int i = 0; i < spacemaid::Params::rackModules; ++i)
    {
        set (("rackOn" + juce::String (i)).toRawUTF8(), p.rackOn[i] ? 1.0f : 0.0f);
        set (("rackAmt" + juce::String (i)).toRawUTF8(), p.rackAmt[i]);
        set (("rackRate" + juce::String (i)).toRawUTF8(), p.rackRate[i]);
    }
    // Synth Rack stack mirrors the FX rack stack in preset recall
    // (written from the preset, whose modules default off).
    for (int i = 0; i < spacemaid::Params::synthModules; ++i)
    {
        set (("synthOn" + juce::String (i)).toRawUTF8(), p.synthOn[i] ? 1.0f : 0.0f);
        set (("synthAmt" + juce::String (i)).toRawUTF8(), p.synthAmt[i]);
        set (("synthRate" + juce::String (i)).toRawUTF8(), p.synthRate[i]);
    }
    set (IDs::inGain, p.inGainDb);
    set (IDs::outGain, p.outGainDb);
    // Face card and flip are part of the preset's sound (the sonic
    // role follows the face card), so recall them with the rest;
    // previously a preset loaded over whatever card/flip happened
    // to be showing and did not reproduce its own sound. Set and
    // animation follow the face so the pair lands matched, digital
    // side as the preset states.
    set (IDs::faceCard, (float) p.cardRole);
    set (IDs::setState, (float) p.cardRole);
    set (IDs::animState, (float) p.cardRole);
    set (IDs::cardFlip, p.cardFlip ? 1.0f : 0.0f);
}

bool SpaceMaidAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* SpaceMaidAudioProcessor::createEditor()
{
    return new SpaceMaidAudioProcessorEditor (*this);
}

bool SpaceMaidAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getChannelSet (true, 0);
    const auto out = layouts.getChannelSet (false, 0);
    return in == out
        && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

juce::AudioProcessorValueTreeState::ParameterLayout SpaceMaidAudioProcessor::createParams()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;
    using Range = juce::NormalisableRange<float>;
    using Attr = juce::AudioParameterFloatAttributes;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::StringArray modeNames { "Space", "Hall Long", "Spring", "Room", "Chamber",
                                  "Plate", "Cathedral", "Ambience", "Gated",
                                  "Shimmer", "Freeze" };
   #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
    modeNames.removeRange (3, modeNames.size() - 3);
   #endif
    layout.add (std::make_unique<C> (
        juce::ParameterID { IDs::mode, 1 }, "Mode", modeNames, 0));
    const juce::StringArray stateNames { "Nekral Catalyst", "Clean Chaos",
                                         "All-State Leylines" };
    layout.add (std::make_unique<C> (juce::ParameterID { IDs::setState, 1 },
                                     "Set State", stateNames, 0));
    layout.add (std::make_unique<C> (juce::ParameterID { IDs::faceCard, 1 },
                                     "Face Card", stateNames, 0));
    layout.add (std::make_unique<C> (juce::ParameterID { IDs::animState, 1 },
                                     "Anim State", stateNames, 0));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::cardFlip, 1 },
                                     "Card Analog Flip", false));

    layout.add (std::make_unique<F> (juce::ParameterID { IDs::dryWet, 1 }, "Dry/Wet",
                                     Range (0.0f, 1.0f, 0.0001f), 0.35f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::dryWetLock, 1 },
                                     "Dry/Wet Lock", false));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::decay, 1 }, "Decay",
                                     Range (0.1f, 30.0f, 0.01f, 0.28f), 2.8f,
                                     Attr().withLabel ("s")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (v, 2) + " s";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::size, 1 }, "Size",
                                     Range (0.0f, 1.0f, 0.0001f), 0.5f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::predelay, 1 }, "Pre-delay",
                                     Range (0.0f, 250.0f, 0.1f, 0.6f), 20.0f,
                                     Attr().withLabel ("ms")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (v, 0) + " ms";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::damping, 1 }, "Damping",
                                     Range (-1.0f, 1.0f, 0.001f), 0.0f,
                                     Attr().withStringFromValueFunction (
                                         [] (float v, int) {
                                             return juce::String (juce::roundToInt (v * 100.0f));
                                         })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::diffusion, 1 }, "Diffusion",
                                     Range (0.0f, 1.0f, 0.0001f), 0.7f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::earlyLate, 1 }, "Early/Late",
                                     Range (0.0f, 1.0f, 0.0001f), 0.35f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<C> (
        juce::ParameterID { IDs::fxType, 1 }, "FX Type",
        juce::StringArray { "Off", "Pitch", "Chorus", "Flanger", "Phaser" }, 0));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::fxDepth, 1 }, "FX Depth",
                                     Range (0.0f, 1.0f, 0.0001f), 0.5f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::fxRate, 1 }, "FX Rate",
                                     Range (0.05f, 8.0f, 0.001f, 0.4f), 0.5f,
                                     Attr().withLabel ("Hz")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (v, 2) + " Hz";
                                             })));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::fxPost, 1 },
                                     "FX Post", true));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::drive, 1 }, "Drive",
                                     Range (0.0f, 1.0f, 0.0001f), 0.0f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    auto eqParam = [] (const char* id, const char* name) {
        return std::make_unique<F> (juce::ParameterID { id, 1 }, name,
                                    Range (-12.0f, 12.0f, 0.01f), 0.0f,
                                    Attr().withLabel ("dB")
                                        .withStringFromValueFunction (
                                            [] (float v, int) {
                                                return juce::String (v, 1) + " dB";
                                            }));
    };
    layout.add (eqParam (IDs::eqLow, "EQ Low"));
    layout.add (eqParam (IDs::eqMid, "EQ Mid"));
    layout.add (eqParam (IDs::eqHigh, "EQ High"));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::hpFreq, 1 }, "HP Freq",
                                     Range (20.0f, 1000.0f, 0.1f, 0.35f), 80.0f,
                                     Attr().withLabel ("Hz")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (v, 0) + " Hz";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::lpFreq, 1 }, "LP Freq",
                                     Range (1000.0f, 20000.0f, 1.0f, 0.45f), 16000.0f,
                                     Attr().withLabel ("Hz")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return v >= 1000.0f
                                                     ? juce::String (v / 1000.0f, 1) + " kHz"
                                                     : juce::String (v, 0) + " Hz";
                                             })));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::filterPost, 1 },
                                     "Filter Post", true));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::width, 1 }, "Width",
                                     Range (0.0f, 1.0f, 0.0001f), 1.0f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::duck, 1 }, "Duck",
                                     Range (0.0f, 1.0f, 0.0001f), 0.3f,
                                     Attr().withLabel ("%")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return juce::String (juce::roundToInt (v * 100.0f)) + " %";
                                             })));
    layout.add (std::make_unique<F> (juce::ParameterID { IDs::monoBelow, 1 }, "Mono Below",
                                     Range (0.0f, 400.0f, 0.1f, 0.6f), 120.0f,
                                     Attr().withLabel ("Hz")
                                         .withStringFromValueFunction (
                                             [] (float v, int) {
                                                 return v < 1.0f ? juce::String ("Off")
                                                                  : juce::String (v, 0) + " Hz";
                                             })));
    auto gainParam = [] (const char* id, const char* name) {
        return std::make_unique<F> (juce::ParameterID { id, 1 }, name,
                                    Range (-24.0f, 24.0f, 0.01f), 0.0f,
                                    Attr().withLabel ("dB")
                                        .withStringFromValueFunction (
                                            [] (float v, int) {
                                                return juce::String (v, 1) + " dB";
                                            }));
    };
    // Feature toggles. Defaults preserve the approved sound: ducking,
    // mono-below and early reflections on, new mechanisms off.
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::harmonicScale, 1 },
                                     "Harmonics Auto Scaler", false));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::duckOn, 1 },
                                     "Ducking", true));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::freezeHold, 1 },
                                     "Freeze Hold", false));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::monoBelowOn, 1 },
                                     "Mono Below On", true));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::widthLock, 1 },
                                     "Width Lock", false));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::modulationDefeat, 1 },
                                     "Modulation Defeat", false));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::earlyReflections, 1 },
                                     "Early Reflections", true));
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::tailOnly, 1 },
                                     "Tail Only", false));
    // Auto Band spacing defaults ON (Gary, 2026-12-23): it only
    // engages when the wet field crowds, so the approved tail at
    // normal levels is untouched.
    layout.add (std::make_unique<B> (juce::ParameterID { IDs::autoBandSpace, 1 },
                                     "Auto Band Space", true));
    // FX rack: eight stackable wet modules, all off by default so
    // existing presets and sessions sound exactly as approved.
    {
        const char* rackNames[spacemaid::Params::rackModules] = {
            "Pitch", "Chorus", "Flanger", "Phaser",
            "Echo", "Tremolo", "Crush", "Ring" };
        const float rackAmtDef[spacemaid::Params::rackModules] = {
            0.5f, 0.5f, 0.5f, 0.5f, 0.35f, 0.5f, 0.5f, 0.35f };
        const float rackRateDef[spacemaid::Params::rackModules] = {
            0.35f, 0.30f, 0.25f, 0.30f, 0.45f, 0.35f, 0.40f, 0.45f };
        auto pct = [] (float v, int) {
            return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        };
        for (int i = 0; i < spacemaid::Params::rackModules; ++i)
        {
            const juce::String n = rackNames[i];
            layout.add (std::make_unique<B> (
                juce::ParameterID { "rackOn" + juce::String (i), 1 },
                "Rack " + n + " On", false));
            layout.add (std::make_unique<F> (
                juce::ParameterID { "rackAmt" + juce::String (i), 1 },
                "Rack " + n + " Amount",
                // Crush Amount is finer than the other rack
                // amounts so its internal Hold can reproduce the
                // approved Hold trajectory exactly behind the
                // one big knob; settled values are unchanged.
                Range (0.0f, 1.0f, i == 6 ? 0.0000001f : 0.0001f),
                rackAmtDef[i], Attr().withLabel ("%")
                                      .withStringFromValueFunction (pct)));
            layout.add (std::make_unique<F> (
                juce::ParameterID { "rackRate" + juce::String (i), 1 },
                "Rack " + n + " Rate", Range (0.0f, 1.0f, 0.0001f),
                rackRateDef[i], Attr().withLabel ("%")
                                       .withStringFromValueFunction (pct)));
        }
        layout.add (std::make_unique<B> (juce::ParameterID { IDs::rackPost, 1 },
                                         "Rack Post", true));
    }
    // Synth Rack: eight stackable wet synth modules, all off by
    // default so existing presets and sessions sound exactly as
    // approved. Always post-reverb; no placement switch.
    {
        const char* synthNames[spacemaid::Params::synthModules] = {
            "Fold", "Drive", "PWM", "Detune",
            "Ring", "Gate", "Sweep", "Octave" };
        const float synthAmtDef[spacemaid::Params::synthModules] = {
            0.5f, 0.5f, 0.5f, 0.5f, 0.35f, 0.5f, 0.5f, 0.5f };
        const float synthRateDef[spacemaid::Params::synthModules] = {
            0.30f, 0.55f, 0.35f, 0.30f, 0.45f, 0.40f, 0.30f, 0.45f };
        auto pct = [] (float v, int) {
            return juce::String (juce::roundToInt (v * 100.0f)) + " %";
        };
        for (int i = 0; i < spacemaid::Params::synthModules; ++i)
        {
            const juce::String n = synthNames[i];
            layout.add (std::make_unique<B> (
                juce::ParameterID { "synthOn" + juce::String (i), 1 },
                "Synth " + n + " On", false));
            layout.add (std::make_unique<F> (
                juce::ParameterID { "synthAmt" + juce::String (i), 1 },
                "Synth " + n + " Amount", Range (0.0f, 1.0f, 0.0001f),
                synthAmtDef[i], Attr().withLabel ("%")
                                       .withStringFromValueFunction (pct)));
            layout.add (std::make_unique<F> (
                juce::ParameterID { "synthRate" + juce::String (i), 1 },
                "Synth " + n + " Rate", Range (0.0f, 1.0f, 0.0001f),
                synthRateDef[i], Attr().withLabel ("%")
                                        .withStringFromValueFunction (pct)));
        }
    }
    layout.add (gainParam (IDs::inGain, "In Gain"));
    layout.add (gainParam (IDs::outGain, "Out Gain"));

    return layout;
}

spacemaid::Params SpaceMaidAudioProcessor::readParams() const noexcept
{
    spacemaid::Params p;
    p.mode       = juce::jmin (maxMode(), (int) pMode->load()); // Lite gate, also for recalled state
    p.dryWet     = pDryWet->load();
    p.decay      = pDecay->load();
    p.size       = pSize->load();
    p.predelayMs = pPredelay->load();
    p.damping    = pDamping->load();
    p.diffusion  = pDiffusion->load();
    p.earlyLate  = pEarlyLate->load();
    p.fxType     = (int) pFxType->load();
    p.fxDepth    = pFxDepth->load();
    p.fxRate     = pFxRate->load();
    p.fxPost     = pFxPost->load() > 0.5f;
    p.drive      = pDrive->load();
    p.eqLow      = pEqLow->load();
    p.eqMid      = pEqMid->load();
    p.eqHigh     = pEqHigh->load();
    p.hpFreq     = pHpFreq->load();
    p.lpFreq     = pLpFreq->load();
    p.filterPost = pFilterPost->load() > 0.5f;
    p.width      = pWidth->load();
    p.duck       = pDuck->load();
    p.monoBelow  = pMonoBelow->load();
    p.cardRole   = (int) pFaceCard->load(); // sonic role follows face card
    p.cardFlip   = pCardFlip->load() > 0.5f;
    p.harmonicScale = pHarmonicScale->load() > 0.5f;
    p.duckOn     = pDuckOn->load() > 0.5f;
   #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
    p.freezeHold = false; // Freeze is a full-suite mode; Lite gate holds
   #else
    p.freezeHold = pFreezeHold->load() > 0.5f;
   #endif
    p.monoBelowOn = pMonoBelowOn->load() > 0.5f;
    p.widthLock  = pWidthLock->load() > 0.5f;
    p.modulationDefeat = pModulationDefeat->load() > 0.5f;
    p.earlyReflections = pEarlyReflections->load() > 0.5f;
    p.tailOnly   = pTailOnly->load() > 0.5f;
    p.autoBandSpace = pAutoBandSpace->load() > 0.5f;
    p.rackPost   = pRackPost->load() > 0.5f;
    for (int i = 0; i < spacemaid::Params::rackModules; ++i)
    {
        p.rackOn[i]   = pRackOn[i]->load() > 0.5f;
        p.rackAmt[i]  = pRackAmt[i]->load();
        p.rackRate[i] = pRackRate[i]->load();
    }
    for (int i = 0; i < spacemaid::Params::synthModules; ++i)
    {
        p.synthOn[i]   = pSynthOn[i]->load() > 0.5f;
        p.synthAmt[i]  = pSynthAmt[i]->load();
        p.synthRate[i] = pSynthRate[i]->load();
    }
    p.inGainDb   = pInGain->load();
    p.outGainDb  = pOutGain->load();
    return p;
}

void SpaceMaidAudioProcessor::requestStartupChime() noexcept
{
    if (chimeDone.load (std::memory_order_relaxed))
        return;
    // SPSC push from the editor thread; dropped if the ring is
    // full, which can only mean the audio thread is not running.
    chimeRequests.push ({ juce::Time::getMillisecondCounterHiRes() });
}

void SpaceMaidAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    dsp.setParams (readParams());
    dsp.prepare (sampleRate, samplesPerBlock);
    dsp.setParams (readParams());
    // Sample-rate changes retime a sounding chime; prepare never
    // triggers or retriggers it (bounce/session-load safety).
    startupChime.prepare (sampleRate);
    // Zero latency by design: no oversampling, no lookahead, no linear
    // phase filtering. Pre-delay is a wet-path feature, not latency.
    setLatencySamples (0);
}

void SpaceMaidAudioProcessor::releaseResources() {}

void SpaceMaidAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    if (numChannels < 1 || numSamples < 1)
        return;

    dsp.setParams (readParams());
    float* left = buffer.getWritePointer (0);
    float* right = numChannels > 1 ? buffer.getWritePointer (1) : left;
    dsp.processBlock (left, right, numSamples, numChannels);

    // Startup chime, summed after the DSP so the reverb tail and
    // every parameter are untouched. Consumed once; an arm older
    // than 2.5 s expires unheard (host was not processing when
    // the panel powered on). Scaled by Out Gain (capped at unity)
    // so a turned-down SpaceMaid stays turned down.
    // Drain the SPSC request ring. Only the first request can ever
    // sound (chimeDone latches), so later queued requests from
    // editor reopens are discarded here without effect.
    ChimeRequest chimeRequest;
    while (chimeRequests.pop (chimeRequest))
    {
        if (chimeDone.load (std::memory_order_relaxed))
            continue;
        const double ageMs = juce::Time::getMillisecondCounterHiRes()
                             - chimeRequest.armMs;
        chimeDone.store (true, std::memory_order_relaxed);
        if (ageMs >= 0.0 && ageMs < 2500.0)
            startupChime.trigger();
    }
    if (startupChime.isPlaying())
    {
        const float gain = juce::jmin (1.0f,
            std::pow (10.0f, pOutGain->load() / 20.0f));
        for (int n = 0; n < numSamples; ++n)
        {
            const float c = gain * startupChime.next();
            left[n] += c;
            if (numChannels > 1)
                right[n] += c;
        }
    }

    // Publish one coherent visual frame per block. Triple-buffered: the
    // audio thread never locks, allocates or waits for the editor.
    const spacemaid::VisualState v = dsp.getVisualState();
    auto& frame = visualBuffer.writeSlot();
    frame.dryLevel = v.dryLevel;
    frame.wetLevel = v.wetLevel;
    frame.tailEnergy = v.tailEnergy;
    for (int i = 0; i < 24; ++i)
        frame.bands[i] = v.bands[i];
    for (int i = 0; i < 8; ++i)
    {
        frame.bandCrowd[i] = v.bandCrowd[i];
        frame.bandCutDb[i] = v.bandCutDb[i];
    }
    frame.spaceAmount = v.spaceAmount;
    frame.seq = v.seq;
    visualBuffer.publish();
}

void SpaceMaidAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("currentProgram", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SpaceMaidAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, juce::jmax (0, getNumFactoryPresets() - 1),
                                           (int) state.getProperty ("currentProgram", 0));
            apvts.replaceState (state);
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SpaceMaidAudioProcessor();
}
