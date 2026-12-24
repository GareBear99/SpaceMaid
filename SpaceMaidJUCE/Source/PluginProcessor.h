#pragma once
#include <JuceHeader.h>
#include "LockFree.h"
#include "ReverbDSP.h"

// SpaceMaid — original algorithmic reverb for the Maid chain.
// DSP core lives in ReverbDSP.h (JUCE-independent, measured by
// tools/measure_spacemaid.py); this class is the host wrapper: APVTS
// parameters, state, factory presets and the lock-free visual feed.
class SpaceMaidAudioProcessor final : public juce::AudioProcessor
{
public:
    SpaceMaidAudioProcessor();
    ~SpaceMaidAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    struct IDs
    {
        static constexpr const char* mode        = "mode";
        static constexpr const char* setState    = "setState";
        static constexpr const char* faceCard    = "faceCard";
        static constexpr const char* animState   = "animState";
        static constexpr const char* cardFlip    = "cardFlip";
        static constexpr const char* dryWet      = "dryWet";
        static constexpr const char* dryWetLock  = "dryWetLock";
        static constexpr const char* decay       = "decay";
        static constexpr const char* size        = "size";
        static constexpr const char* predelay    = "predelay";
        static constexpr const char* damping     = "damping";
        static constexpr const char* diffusion   = "diffusion";
        static constexpr const char* earlyLate   = "earlyLate";
        static constexpr const char* fxType      = "fxType";
        static constexpr const char* fxDepth     = "fxDepth";
        static constexpr const char* fxRate      = "fxRate";
        static constexpr const char* fxPost      = "fxPost";
        static constexpr const char* drive       = "drive";
        static constexpr const char* eqLow       = "eqLow";
        static constexpr const char* eqMid       = "eqMid";
        static constexpr const char* eqHigh      = "eqHigh";
        static constexpr const char* hpFreq      = "hpFreq";
        static constexpr const char* lpFreq      = "lpFreq";
        static constexpr const char* filterPost  = "filterPost";
        static constexpr const char* width       = "width";
        static constexpr const char* duck        = "duck";
        static constexpr const char* monoBelow   = "monoBelow";
        static constexpr const char* harmonicScale = "harmonicScale";
        static constexpr const char* duckOn      = "duckOn";
        static constexpr const char* freezeHold  = "freezeHold";
        static constexpr const char* monoBelowOn = "monoBelowOn";
        static constexpr const char* widthLock   = "widthLock";
        static constexpr const char* modulationDefeat = "modulationDefeat";
        static constexpr const char* earlyReflections = "earlyReflections";
        static constexpr const char* tailOnly    = "tailOnly";
        static constexpr const char* autoBandSpace = "autoBandSpace";
        // FX rack module ids are rackOn0..7 / rackAmt0..7 /
        // rackRate0..7 (built by index in the processor).
        static constexpr const char* rackPost    = "rackPost";
        // No rack cards (Gary, 2026-12-23): the racks keep only
        // their colours (FX gold, Synth mint, editor-side). There
        // is no card parameter, so opening either rack can never
        // overwrite the reverb setup while a song plays.
        // Synth Rack module ids are synthOn0..7 / synthAmt0..7 /
        // synthRate0..7 (built by index in the processor).
        static constexpr const char* inGain      = "inGain";
        static constexpr const char* outGain     = "outGain";
    };

    // One coherent visual frame, published by the audio thread through a
    // triple buffer so the editor never reads a torn mix of two blocks and
    // the audio thread never locks, allocates or waits for graphics.
    // dryLevel/wetLevel/tailEnergy are linear envelope levels (0..~1);
    // bands[24] is a log-spaced wet-spectrum energy estimate, bands[0]
    // lowest. seq increments once per published block.
    struct VisualState
    {
        float dryLevel = 0.0f, wetLevel = 0.0f, tailEnergy = 0.0f;
        float bands[24] = {};
        float bandCrowd[8] = {};
        float bandCutDb[8] = {};
        float spaceAmount = 0.0f;
        std::uint64_t seq = 0;
    };

    // Editor thread: fills `out` with the newest frame. Returns true if a
    // new frame was published since the last call; `out` is filled with
    // the latest known frame either way.
    bool getVisualState (VisualState& out) noexcept
    {
        VisualState fresh;
        if (visualBuffer.acquire (fresh))
        {
            lastVisual = fresh;
            out = fresh;
            return true;
        }
        out = lastVisual;
        return false;
    }

    // Startup light-on chime (Gary, 2026-12-23). The editor calls
    // this when the panel powers on; the audio thread sounds the
    // one-shot once per processor instance, synchronised with the
    // gentle illumination. Arming from the editor (not from
    // prepareToPlay or state restore) is deliberate: session load,
    // preset/state recall, host bypass and offline bounce never
    // sound it, and an arm the host does not consume within 2.5 s
    // (transport stopped, plugin suspended) expires silently
    // instead of blasting into a later recording. Editor reopen
    // replays the lights but not the chime.
    void requestStartupChime() noexcept;

    // Factory presets, named for Maid chain roles. Loading respects the
    // Dry/Wet lock: when locked, the current dryWet survives the load.
    int getNumFactoryPresets() const;
    juce::String getFactoryPresetName (int index) const;
    void loadFactoryPreset (int index);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParams();
    spacemaid::Params readParams() const noexcept;

    spacemaid::SpaceMaidDSP dsp;
    spacemaid::StartupChime startupChime;
    // Editor -> audio events travel through a bounded lock-free SPSC
    // ring (single producer: editor/message thread; single consumer:
    // audio thread). The request carries its own arm timestamp, so
    // the 2.5 s expiry is measured from the editor's request, never
    // from a second atomic the audio thread must pair with a flag.
    // A full ring drops the request: the chime is presentation, and
    // audio never waits for it. chimeDone stays a plain atomic
    // because it is a one-way latch read by the editor and written
    // once by the audio thread, not an event stream.
    struct ChimeRequest { double armMs = 0.0; };
    spacemaid::SpscRing<ChimeRequest, 8> chimeRequests;
    std::atomic<bool> chimeDone { false };
    // Audio -> editor visual frames travel through the triple
    // buffer: one coherent frame, never torn, never blocking.
    spacemaid::TripleBuffer<VisualState> visualBuffer;
    VisualState lastVisual;
    int currentProgram = 0;

    // Raw parameter pointers cached once at construction, so the audio
    // thread never does APVTS string-hash lookups per block.
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pDryWet = nullptr;
    std::atomic<float>* pDryWetLock = nullptr;
    std::atomic<float>* pDecay = nullptr;
    std::atomic<float>* pSize = nullptr;
    std::atomic<float>* pPredelay = nullptr;
    std::atomic<float>* pDamping = nullptr;
    std::atomic<float>* pDiffusion = nullptr;
    std::atomic<float>* pEarlyLate = nullptr;
    std::atomic<float>* pFxType = nullptr;
    std::atomic<float>* pFxDepth = nullptr;
    std::atomic<float>* pFxRate = nullptr;
    std::atomic<float>* pFxPost = nullptr;
    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pEqLow = nullptr;
    std::atomic<float>* pEqMid = nullptr;
    std::atomic<float>* pEqHigh = nullptr;
    std::atomic<float>* pHpFreq = nullptr;
    std::atomic<float>* pLpFreq = nullptr;
    std::atomic<float>* pFilterPost = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pDuck = nullptr;
    std::atomic<float>* pMonoBelow = nullptr;
    std::atomic<float>* pHarmonicScale = nullptr;
    std::atomic<float>* pDuckOn = nullptr;
    std::atomic<float>* pFreezeHold = nullptr;
    std::atomic<float>* pMonoBelowOn = nullptr;
    std::atomic<float>* pWidthLock = nullptr;
    std::atomic<float>* pModulationDefeat = nullptr;
    std::atomic<float>* pEarlyReflections = nullptr;
    std::atomic<float>* pTailOnly = nullptr;
    std::atomic<float>* pAutoBandSpace = nullptr;
    std::atomic<float>* pInGain = nullptr;
    std::atomic<float>* pOutGain = nullptr;
    std::atomic<float>* pRackPost = nullptr;
    std::atomic<float>* pRackOn[spacemaid::Params::rackModules] = {};
    std::atomic<float>* pRackAmt[spacemaid::Params::rackModules] = {};
    std::atomic<float>* pRackRate[spacemaid::Params::rackModules] = {};
    std::atomic<float>* pSynthOn[spacemaid::Params::synthModules] = {};
    std::atomic<float>* pSynthAmt[spacemaid::Params::synthModules] = {};
    std::atomic<float>* pSynthRate[spacemaid::Params::synthModules] = {};
    std::atomic<float>* pFaceCard = nullptr;
    std::atomic<float>* pCardFlip = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceMaidAudioProcessor)
};
