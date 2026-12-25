#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// SpaceMaid editor: the live animation is the whole screen and the
// controls float on it in premium dark panels. Three states --
// 13 Nekral Catalyst, 14 Clean Chaos, 15 All-State Leylines -- each
// own a set: a face card (the hero card panel) paired with a
// full-screen procedural animation. The cartoon arrows switch sets
// and reset the pair (face card and animation both return to the
// set's own state) as a safeguard; afterwards the face card and the
// animation can be mixed freely with the small selectors, and an
// unpaired indicator shows whenever either differs from the set.
// Dials are dark glossy hardware knobs ringed by a segmented LED
// arc that lights up to the value in the state accent, with a
// reflective rim and a bright specular reflection arc sweeping the
// face as the knob turns; a numeric readout sits under every dial.
// The preset browser lists factory presets with a right-aligned
// category per preset and step arrows beside it. Presentation
// only: every control binds to the processor's parameters through
// attachments.

namespace spacemaid
{

//==============================================================================
// Deca swap: the animation-state publication mechanism (Gary gate,
// 2026-12-25: "make sure it is before release" / "how have you
// ensured it wont halt playback").
//
// This is NOT the audio->editor VisualState triple buffer in
// LockFree.h, and it is not a rename of it. The two mechanisms are
// separate and carry different data in different directions:
//
//   * VisualState triple buffer (LockFree.h, processor): audio
//     thread publishes one coherent level/band frame per block;
//     the editor timer acquires it. Audio never waits for it.
//   * Deca swap (here, editor only): the editor timer prepares a
//     complete animation frame (phase, boot progress, smoothed
//     levels/bands, crossfade/flip/chaos/rack-blend, accent) in a
//     decoupled slot and publishes it by one atomic index swap
//     (the deca pointer). Painting acquires the newest published
//     frame and reads ONLY that snapshot for animation state; it
//     never reads the timer's live producer fields mid-update, so
//     a paint can never observe a half-advanced animation state,
//     and a slow or stalled paint simply leaves newer frames to
//     overwrite older ones in the slots.
//
// The audio thread is not a party to the deca swap at all: it
// never reads, writes, locks or allocates for it, and nothing in
// processBlock can wait on an animation frame. The only audio<->
// editor crossings remain the VisualState triple buffer
// (audio -> editor, overwrite, never block) and the SPSC chime
// ring (editor -> audio, drop when full, never block).
//
// Three slots rotate between writer (timer), published (the deca
// pointer) and reader (paint), so writer and reader never touch
// the same slot: publish() atomically exchanges the write slot
// with the published slot; acquire() atomically swaps the
// reader's stale slot for the published one only when a fresh
// frame exists. Neither side locks, allocates or waits.
struct AnimationFrame
{
    std::uint64_t seq = 0;      // frame sequence, writer-assigned
    double phase = 0.0;         // animation clock, seconds
    float bootProgress = 1.0f;  // power-on progress 0..1
    float drySmooth = 0.0f, wetSmooth = 0.0f, tailSmooth = 0.0f;
    float spaceSmooth = 0.0f;
    std::array<float, 24> bands {};
    std::array<float, 8> crowd {};
    std::array<float, 8> cut {};
    float animFade = 1.0f;
    float flipPhase = 0.0f;
    float chaosProgress = 0.0f;
    float rackBlend = 0.0f;
    int displayedAnim = 0;
    int previousAnim = 0;
    juce::uint32 accentARGB = 0xff4dff7a;
    juce::uint32 secondaryARGB = 0xffb6ffc9;
    std::uint64_t tailSeq = 0;  // == seq; torn-frame tripwire
};

class DecaSwap
{
public:
    DecaSwap() = default;
    DecaSwap (const DecaSwap&) = delete;
    DecaSwap& operator= (const DecaSwap&) = delete;

    // Writer (editor timer) only. Fill the returned decoupled
    // slot, then call publish() to swap it in atomically.
    AnimationFrame& writeSlot() noexcept { return slots[(size_t) writeIndex]; }

    void publish() noexcept
    {
        const int old = decaPointer.exchange (writeIndex | freshBit,
                                              std::memory_order_acq_rel);
        writeIndex = old & indexMask;
    }

    // Reader (paint) only. Returns true and copies the newest
    // coherent animation frame into `out` if one was published
    // since the last acquire; otherwise `out` is untouched and
    // the caller keeps rendering its previous snapshot.
    bool acquire (AnimationFrame& out) noexcept
    {
        int cur = decaPointer.load (std::memory_order_acquire);
        while ((cur & freshBit) != 0)
        {
            if (decaPointer.compare_exchange_weak (cur, readIndex,
                                                   std::memory_order_acq_rel,
                                                   std::memory_order_acquire))
            {
                readIndex = cur & indexMask;
                out = slots[(size_t) readIndex];
                return true;
            }
        }
        return false;
    }

private:
    static constexpr int indexMask = 3;
    static constexpr int freshBit = 4;

    std::array<AnimationFrame, 3> slots {};
    // The deca pointer: index of the published slot (+ freshBit),
    // swapped atomically by publish()/acquire() and by nothing else.
    std::atomic<int> decaPointer { 1 };
    int writeIndex = 0; // owned by the writer (timer)
    int readIndex = 2;  // owned by the reader (paint)
};

} // namespace spacemaid

class SpaceMaidLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SpaceMaidLookAndFeel();

    // UI scale relative to the 1100x700 design size; set by the
    // editor on resize so type and trim scale with the window.
    float scale = 1.0f;

    // Live accent, eased by the editor toward the current
    // animation state's colour (catalyst green, chaos white,
    // leyline purple) so dials, arrows and trim follow the set.
    // The secondary colour is the state's companion tone; the LED
    // arc blends accent toward it along its travel.
    juce::Colour accent { 0xff4dff7a };
    juce::Colour secondary { 0xffb6ffc9 };

    // Power-on sequence (Gary, 2026-12-23; gentled same day --
    // the first boot was too aggressive): 0 when the editor
    // opens, the panel sits non-lit briefly, then dial lines,
    // LED rings and glows ease on in panel order like a screen
    // coming on, synchronised with the startup chime, and settle
    // to their exact values. Presentation only; no parameter
    // state is touched, and at 1 drawing is exactly the
    // approved dial.
    float bootProgress = 1.0f;

    // Power-on dial cache (2026-12-24 lag fix): while a dial is
    // still illuminating, its face and machined rim are blitted
    // from a per-size cached image instead of re-rasterising 288
    // rim arc strokes on every timer tick. The cache is rendered
    // by the exact settled drawing code; only the rim opacity
    // tracks illumination, and once a dial reaches bootLocal 1
    // the original direct drawing takes over, so the settled
    // panel is pixel-identical to the approved panel.
    struct DialCacheKey
    {
        int width, height;
        juce::uint32 accent, secondary, scaleBits;
        bool hero, dimmed;
        bool operator< (const DialCacheKey& o) const
        {
            return std::tie (width, height, accent, secondary,
                             scaleBits, hero, dimmed)
                 < std::tie (o.width, o.height, o.accent, o.secondary,
                             o.scaleBits, o.hero, o.dimmed);
        }
    };
    struct DialCacheEntry { juce::Image face, rim; };
    mutable std::map<DialCacheKey, DialCacheEntry> dialCache;

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;

    // Preset browser popup: preset name on the left, its category
    // right-aligned in muted type (carried in the item's shortcut
    // text slot, which the menu reserves for the right edge).
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area,
                            bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu,
                            const juce::String& text,
                            const juce::String& shortcutKeyText,
                            const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator,
                                    int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override;

    // Small plate buttons (the preset step arrows).
    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont (juce::Label&) override;
};

// Preset selector. The processor contract only hands over preset
// names, so the editor derives a category per name and shows it
// right-aligned in the dropdown; the box itself shows the name.
// Choosing from the list reports through onPresetChosen instead of
// the combo change message, so the editor loads exactly once.
class SpaceMaidPresetBox final : public juce::ComboBox
{
public:
    SpaceMaidPresetBox() = default;

    void showPopup() override;

    std::vector<juce::String> presetNames;
    std::vector<juce::String> presetCategories;
    int currentPreset = -1;
    float scale = 1.0f;
    std::function<void (int)> onPresetChosen;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceMaidPresetBox)
};

// Chunky cartoon set-switch arrow. On hover it lifts: it rises,
// grows a touch and its shadow drops away beneath it, eased on the
// editor timer so the motion is smooth rather than a snap.
class SpaceMaidArrowButton final : public juce::Button
{
public:
    explicit SpaceMaidArrowButton (bool pointsRightIn);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    // Advances the lift easing; returns true while still moving.
    bool tickLift();

    float scale = 1.0f;
    juce::Colour accent { 0xff4dff7a };

    // Transparent headroom around the arrow's original 42x64 frame,
    // in scale units. At full hover lift the arrow rises 7 and grows
    // 10%, which put its top point (plus outline) about 8 units above
    // the old frame, where the component clip cut it flat. The frame
    // now carries this padding so the lifted arrow paints whole,
    // while the painted rest geometry, rise, growth and shadow are
    // unchanged and hit-testing stays on the original rectangle.
    static constexpr float framePadX = 6.0f;
    static constexpr float framePadTop = 12.0f;
    static constexpr float framePadBottom = 4.0f;

private:
    bool pointsRight;
    float lift = 0.0f;        // 0 resting, 1 fully lifted
    float liftTarget = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceMaidArrowButton)
};

class SpaceMaidAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::Timer
{
public:
    explicit SpaceMaidAudioProcessorEditor (SpaceMaidAudioProcessor&);
    ~SpaceMaidAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;

    // Deca swap (see spacemaid::DecaSwap above): the timer is the
    // only writer of the producer fields below; at the end of each
    // tick it publishes them as one AnimationFrame, and painting
    // reads only the acquired snapshot (renderFrame). The audio
    // thread never touches either side.
    void publishAnimationFrame();
    void acquireAnimationFrame();

    // Set / pairing logic. switchSet is the safeguard reset: the
    // new set becomes current and face card + animation both snap
    // back to that set's own state. The selectors write faceCard /
    // animState only and never touch setState.
    void switchSet (int direction);
    int  getChoice (const char* paramId) const;
    void setChoice (const char* paramId, int index);
    bool isUnpaired() const;

    // Preset browser: load by index (the Dry/Wet lock behaviour
    // lives in the processor) and step with wraparound.
    void loadPreset (int index);
    void stepPreset (int direction);

    // Painting. The animation fills the whole window behind every
    // panel; hero=true draws the full-screen version, hero=false
    // the same motif fitted inside the face card.
    void paintAnimationState (juce::Graphics&, int state, float alpha);
    void paintNekral (juce::Graphics&, juce::Rectangle<float> bounds,
                      juce::Point<float> centre, float alpha, bool hero);
    void paintCleanChaos (juce::Graphics&, juce::Rectangle<float> bounds,
                          float alpha, bool hero);
    void paintLeylines (juce::Graphics&, juce::Rectangle<float> bounds,
                        juce::Point<float> centre, float alpha, bool hero);
    void paintFaceCard (juce::Graphics&);
    void paintCardFullscreen (juce::Graphics&);
    void setCardFullscreen (bool on);
    void paintHeader (juce::Graphics&);
    void paintPanelsAndLabels (juce::Graphics&);
    void paintMeters (juce::Graphics&);
    void paintRack (juce::Graphics&);
    void setRackOpen (bool open);
    // Synth Rack drawer: same geometry as the FX rack drawer, the
    // two are mutually exclusive views (audio independent). No
    // rack cards (Gary, 2026-12-23): each drawer keeps only its
    // colour -- FX pale gold, Synth mint -- switching the whole
    // panel palette while it is open.
    void paintSynthRack (juce::Graphics&);
    void paintDrawer (juce::Graphics&, bool synth);
    void setSynthOpen (bool open);
    void applyDrawerVisibility();
    int  activeRackStyleIndex() const; // rackStyles index for colour

    void setupDial (juce::Slider&, const juce::String& name,
                    const juce::String& tooltip);
    void setupToggle (juce::ToggleButton&, const juce::String& name,
                      const juce::String& tooltip);
    void setupCombo (juce::ComboBox&, const juce::String& tooltip);

    SpaceMaidAudioProcessor& audioProcessor;
    SpaceMaidLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 600 };

    // Main dials: 0 dry/wet (big), 1 decay, 2 size, 3 pre-delay,
    // 4 damping. Secondary dials in panel order, two rows.
    static constexpr int numMainDials = 5;
    static constexpr int numSecondaryDials = 15;
    std::array<juce::Slider, numMainDials> mainDials;
    std::array<juce::Slider, numSecondaryDials> secondaryDials;

    juce::ComboBox modeBox, fxTypeBox, faceCardBox, animBox;
    SpaceMaidPresetBox presetBox;
    juce::TextButton presetPrevButton { "<" }, presetNextButton { ">" };
    juce::ToggleButton lockToggle, fxPostToggle, filterPostToggle;
    // Feature toggle row in the main panel: harmonics auto scaler,
    // ducking, freeze hold, mono-below, width lock, modulation
    // defeat, early reflections, tail-only audition.
    static constexpr int numFeatureToggles = 9;
    std::array<juce::ToggleButton, numFeatureToggles> featureToggles;
    SpaceMaidArrowButton prevArrow { false }, nextArrow { true };

    // FX rack drawer: eight stackable wet modules in a panel that
    // slides over the bottom section. Closed, the approved panel
    // is exactly as it was; open, each module strip carries its
    // on/off plate and Amount + Rate/Time dials.
    static constexpr int numRackModules = spacemaid::Params::rackModules;
    juce::TextButton rackButton { "FX RACK" };
    juce::ToggleButton rackPostToggle;
    std::array<juce::ToggleButton, numRackModules> rackToggles;
    std::array<juce::Slider, numRackModules> rackAmtDials, rackRateDials;
    bool rackOpen = false;
    float rackBlend = 0.0f; // 0 reverb-state colour, 1 rack colour
    // Synth Rack drawer controls, beside the FX RACK button.
    static constexpr int numSynthModules = spacemaid::Params::synthModules;
    juce::TextButton synthButton { "SYNTH RACK" };
    std::array<juce::ToggleButton, numSynthModules> synthToggles;
    std::array<juce::Slider, numSynthModules> synthAmtDials, synthRateDials;
    bool synthOpen = false;
    bool colourFromSynth = false; // last drawer opened owns the colour

    using SliderAttach = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttach  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttach = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttach>> sliderAttachments;
    std::vector<std::unique_ptr<ComboAttach>>  comboAttachments;
    std::vector<std::unique_ptr<ButtonAttach>> buttonAttachments;

    // Layout, recomputed in resized() at the design scale.
    float uiScale = 1.0f;
    juce::Rectangle<int> headerBounds, cardBounds, mainPanelBounds,
                         bottomPanelBounds, selectorBounds, meterBounds,
                         expandBounds, toggleRowBounds, rackBounds;
    // tier: 0 hero (Dry/Wet), 1 main row, 2 secondary rows.
    struct DialCell { juce::Rectangle<int> cell; juce::String label; int tier; };
    std::vector<DialCell> dialCells;   // label cells for every dial

    // Deca-swap animation publication: timer publishes, paint
    // acquires. renderFrame is the only animation state painting
    // reads; the fields after it are the timer's producer state.
    spacemaid::DecaSwap decaSwap;
    spacemaid::AnimationFrame renderFrame;
    bool haveRenderFrame = false;
    std::uint64_t decaSeq = 0;

    // Live visual feed (producer state, timer-owned), smoothed on
    // the timer so motion is fluid and never strobes. Levels are
    // linear 0..1, bands 0..1. Painting never reads these
    // directly; it reads the deca-swapped renderFrame snapshot.
    double phase = 0.0;                // animation clock, seconds
    // Wall-clock origin for phase/boot (2026-12-24 lag fix):
    // phase used to advance 1/30 per timer callback, so when a
    // boot frame overran the 33 ms budget the whole power-on
    // stretched in slow motion and fell behind the startup
    // chime, which runs in real time. Phase is now elapsed
    // real seconds since the editor opened.
    double editorOpenMs = 0.0;
    float prevBootProgress = 0.0f;
    // Cached power-on overlay gradients (bloom + scan band),
    // rebuilt only when size or accent changes; blitting them
    // replaces two full-screen gradient fills per boot frame.
    juce::Image bootBloomImage, bootScanImage;
    // Cached backdrop layers (2026-12-24 lag fix): the void
    // linear gradient and the card glow radial gradient were
    // re-rasterised over the whole panel every tick (~10 ms of
    // the frame on the proxy renderer). At steady rackBlend
    // (0 or 1 -- boot and settled, the common cases) they are
    // blitted from cache with opacity/scale carrying the live
    // alpha and breathing radius; during a rack colour blend
    // the direct gradients run exactly as before.
    juce::Image voidCache[2][3], glowCache[2][3];
    int backdropCacheWidth = 0, backdropCacheHeight = 0;
    juce::uint32 bootOverlayAccent = 0;
    int bootOverlayWidth = 0, bootOverlayHeight = 0;
    float drySmooth = 0.0f, wetSmooth = 0.0f, tailSmooth = 0.0f;
    std::array<float, 24> bandSmooth {};
    std::array<float, 8> crowdSmooth {}, cutSmooth {};
    float spaceSmooth = 0.0f;
    juce::uint64 lastVisualSeq = 0;
    bool haveVisual = false;

    // Animation crossfade when animState changes.
    int displayedAnim = 0;
    int previousAnim = 0;
    float animFade = 1.0f;             // 1 = fully on displayedAnim
    float flipPhase = 0.0f;            // 0 digital face, 1 analog back
    // Clean Chaos V2 activation, source contract phases:
    // dormant (ordered grid) -> activating -> active (constellation)
    // -> deactivating -> dormant. Progress is eased over
    // 560 + 520*|distance| ms exactly as volume_ii_part_two.js.
    float chaosProgress = 0.0f, chaosFrom = 0.0f, chaosTarget = 0.0f;
    double chaosStart = 0.0, chaosDuration = 1.08, chaosQuietSince = -1.0;
    bool cardFullscreen = false;       // card fills the editor to play
    juce::Colour accentNow { 0xff4dff7a };
    juce::Colour secondaryNow { 0xffb6ffc9 };

    // Deterministic procedural fields, built once in the
    // constructor; paint reads them without allocating.
    struct Star { float x, y, seed, size; };
    std::array<Star, 150> stars {};
    struct Catalyst { int ring; float angle, speed, size; int band; };
    std::array<Catalyst, 16> catalysts {};
    struct LeyNode { float x, y, seed; int band; bool cyan; };
    std::array<LeyNode, 44> leyNodes {};
    struct LeyPair { int a, b; float strength; };
    std::array<LeyPair, 120> leyPairs {};
    int numLeyPairs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpaceMaidAudioProcessorEditor)
};
