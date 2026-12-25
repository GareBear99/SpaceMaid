#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    // State palettes, taken from the card art: catalyst green on
    // green-black, ordered white on blue-black, leyline purple and
    // cyan on purple-black. The normal face is the V2 live face,
    // drawn procedurally; the analog flip side is the card's exact
    // V1 source art live with its original Eternal Dungeon
    // active-loop effects (embedded frames, drawn unaltered).
    struct StateStyle
    {
        const char* number;        // card number strip
        const char* title;
        const char* subtitle;
        juce::Colour accent;
        juce::Colour secondary;
        juce::Colour voidTop;
        juce::Colour voidBottom;
    };

    const StateStyle stateStyles[3] = {
        { "13", "NEKRAL CATALYST", "ORBITAL CATALYST ROUTE",
          juce::Colour (0xff4dff7a), juce::Colour (0xffb6ffc9),
          juce::Colour (0xff06140a), juce::Colour (0xff010402) },
        { "14", "CLEAN CHAOS", "ORDERED GRID SEED",
          juce::Colour (0xffeaf4ff), juce::Colour (0xff9fc6e8),
          juce::Colour (0xff070b12), juce::Colour (0xff010203) },
        { "15", "ALL-STATE LEYLINES", "LEYLINE NETWORK",
          juce::Colour (0xffa06bff), juce::Colour (0xff4de8ff),
          juce::Colour (0xff0d0618), juce::Colour (0xff020106) },
    };

    // Rack palettes, kept after the rack cards were removed
    // (Gary, 2026-12-23: keep the colours, take away the cards):
    // index 0 is the FX rack, pale gold on warm black; index 1
    // is the Synth Rack, mint green on green black. While a rack
    // drawer is open the whole panel colour switches to that
    // rack's palette (accent, secondary, backdrop void and
    // glow); closing eases it back to the reverb state's
    // palette. Colour only: no parameter or dial setting is
    // touched by the switch.
    struct RackStyle
    {
        juce::Colour accent;
        juce::Colour secondary;
        juce::Colour voidTop;
        juce::Colour voidBottom;
    };

    const RackStyle rackStyles[2] = {
        { juce::Colour (0xffe8d9a0), juce::Colour (0xfff7ecd0),
          juce::Colour (0xff141007), juce::Colour (0xff050302) },
        { juce::Colour (0xff9fd8b4), juce::Colour (0xffd9f2e3),
          juce::Colour (0xff07140d), juce::Colour (0xff010503) },
    };

    const juce::Colour inkWhite { 0xfff2f6f2 };
    const juce::Colour inkSoft  { 0xffaeb8b2 };

    juce::Font font (float size, bool bold = false)
    {
        auto options = juce::FontOptions (size);
        if (bold)
            options = options.withStyle ("Bold");
        return juce::Font (options);
    }

    // Tabular figures for the dial readouts: a monospaced face
    // keeps digits in fixed columns, so values do not jitter
    // sideways while a dial turns.
    juce::Font tabularFont (float size, bool bold = false)
    {
        auto options = juce::FontOptions (size)
                           .withName (juce::Font::getDefaultMonospacedFontName());
        if (bold)
            options = options.withStyle ("Bold");
        return juce::Font (options);
    }

    // Preset category, derived in the editor from the preset name
    // alone (the processor contract gives names only). Keyword
    // order matters: a distinctive family word wins over a generic
    // space word, so "Vocal Wash" files under Vocal, not Ambient.
    // Anything unrecognised files under the house name.
    juce::String presetCategory (const juce::String& name)
    {
        const auto n = name.toLowerCase();
        auto has = [&n] (std::initializer_list<const char*> words)
        {
            for (auto* word : words)
                if (n.contains (word))
                    return true;
            return false;
        };

        if (has ({ "init", "default" }))
            return "Init";
        if (has ({ "vocal", "voice", "sing", "choir", "chant" }))
            return "Vocal";
        if (has ({ "kick", "snare", "tom", "drum", "perc", "clap", "hat", "gated" }))
            return "Drums";
        if (has ({ "nekral", "catalyst", "chaos", "leyline", "glitch",
                   "alien", "haunted", "reverse", "special", "weird",
                   "shimmer", "freeze" }))
            return "Special";
        if (has ({ "synth", "keys", "piano", "lead", "bass", "guitar",
                   "pluck", "arp" }))
            return "Synth";
        if (has ({ "ambient", "pad", "drone", "wash", "cosmic",
                   "nebula", "galaxy", "ether", "void", "cathedral", "hall",
                   "chamber", "plate", "spring", "room", "infinite",
                   "tail", "space" }))
            return "Ambient";
        return "SpaceMaid";
    }

    // Letterspaced display text for the wordmark and card strips.
    juce::String spaced (const juce::String& text, int gaps = 1)
    {
        juce::String out;
        for (int i = 0; i < text.length(); ++i)
        {
            out += text[i];
            if (i + 1 < text.length())
                out += juce::String::repeatedString (" ", gaps);
        }
        return out;
    }

    float clamp01 (float v) { return juce::jlimit (0.0f, 1.0f, v); }

    // Fast attack, slow release smoothing: the animation answers
    // the audio promptly but settles gently, so nothing flashes.
    float smoothToward (float current, float target)
    {
        const float rate = target > current ? 0.35f : 0.06f;
        return current + rate * (target - current);
    }

    // Every plate button floats a little on hover and presses
    // down under the mouse, the same language as the set arrows:
    // hover lifts the plate 2.2px and drops its shadow further
    // beneath it, press sinks it 1.2px past rest and tightens
    // the shadow. Returns the plate's vertical offset.
    float buttonLift (bool highlighted, bool down, float scale)
    {
        return (down ? 1.2f : (highlighted ? -2.2f : 0.0f)) * scale;
    }

    struct DialDef { const char* id; const char* label; const char* tooltip; };

    const DialDef mainDialDefs[5] = {
        { "dryWet",   "DRY / WET", "Blend of dry signal and reverb tail. Lock it to keep the blend across preset changes." },
        { "decay",    "DECAY",     "How long the tail rings before it fades away." },
        { "size",     "SIZE",      "Perceived size of the space; bigger spaces breathe slower and wider." },
        { "predelay", "PRE-DELAY", "Gap between the dry sound and the start of the tail. Keeps attacks clear." },
        { "damping",  "DAMPING",   "Bipolar tone of the tail over time: negative darkens the top, positive thins the lows." },
    };

    // Secondary panel, row one then row two, left to right.
    const DialDef secondaryDialDefs[15] = {
        { "diffusion", "DIFFUSION",  "Smears early reflections into a smooth wash; lower keeps the room grainy and distinct." },
        { "earlyLate", "EARLY/LATE", "Balance between early reflections and the late reverberant field." },
        { "drive",     "DRIVE",      "Saturation into the reverb input; colours the tail, the dry stays clean." },
        { "width",     "WIDTH",      "Stereo spread of the wet signal." },
        { "duck",      "DUCK",       "Tail ducks under the dry signal so the reverb never fights the source." },
        { "monoBelow", "MONO BELOW", "Wet signal sums to mono under this frequency, keeping the low end solid." },
        { "inGain",    "IN",         "Input level into SpaceMaid." },
        { "outGain",   "OUT",        "Output level from SpaceMaid." },
        { "eqLow",     "EQ LOW",     "Low band level on the wet signal." },
        { "eqMid",     "EQ MID",     "Mid band level on the wet signal." },
        { "eqHigh",    "EQ HIGH",    "High band level on the wet signal." },
        { "hpFreq",    "HIGH PASS",  "High-pass filter frequency for the wet path." },
        { "lpFreq",    "LOW PASS",   "Low-pass filter frequency for the wet path." },
        { "fxDepth",   "FX DEPTH",   "Depth of the modulation effect moving inside the tail." },
        { "fxRate",    "FX RATE",    "Speed of the modulation effect inside the tail." },
    };

    const char* modeNames[11] = {
        "Space", "Hall Long", "Spring", "Room", "Chamber", "Plate",
        "Cathedral", "Ambience", "Gated", "Shimmer", "Freeze"
    };
    const char* fxNames[5] = { "Off", "Pitch", "Chorus", "Flanger", "Phaser" };
    const char* stateNames[3] = {
        "13 Nekral Catalyst", "14 Clean Chaos", "15 All-State Leylines"
    };
}

//==============================================================================
// Look and feel

SpaceMaidLookAndFeel::SpaceMaidLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xf8060a08));
    setColour (juce::PopupMenu::textColourId, inkWhite);
    setColour (juce::PopupMenu::highlightedBackgroundColourId,
               juce::Colour (0xff1d2b21));
    setColour (juce::PopupMenu::highlightedTextColourId, inkWhite);
    setColour (juce::ComboBox::textColourId, inkWhite);
    setColour (juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, inkWhite);
    setColour (juce::Label::textColourId, inkWhite);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf20a0f0c));
    setColour (juce::TooltipWindow::textColourId, inkWhite);
    setColour (juce::TooltipWindow::outlineColourId, juce::Colour (0xff33503c));
}

juce::Font SpaceMaidLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return font (13.0f * scale, true);
}

juce::Font SpaceMaidLookAndFeel::getPopupMenuFont()
{
    return font (13.5f * scale);
}

juce::Font SpaceMaidLookAndFeel::getLabelFont (juce::Label& label)
{
    // A dial's value readout is a label owned by the slider; give
    // it tabular figures sized by dial tier so the number under
    // each dial reads cleanly and never shifts while turning.
    if (auto* slider = dynamic_cast<juce::Slider*> (label.getParentComponent()))
    {
        const bool hero = (bool) slider->getProperties()
                              .getWithDefault ("heroDial", false);
        if (hero)
            return font (15.5f * scale, true);
        return font ((slider->getHeight() > 110.0f * scale
                          ? 13.5f : 12.0f) * scale, true);
    }
    return font (12.0f * scale);
}

//==============================================================================
// Preset browser popup and step buttons. The dropdown is a clean
// dark list: preset name left, category right-aligned in muted
// letterspaced type, the loaded preset ticked with an accent dot.

void SpaceMaidLookAndFeel::drawPopupMenuBackground (juce::Graphics& g,
                                                    int width, int height)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
    juce::ColourGradient plate (juce::Colour (0xff101613), bounds.getX(), bounds.getY(),
                                juce::Colour (0xff050807), bounds.getX(), bounds.getBottom(),
                                false);
    g.setGradientFill (plate);
    g.fillRect (bounds);
    g.setColour (accent.withAlpha (0.45f));
    g.drawRect (bounds.reduced (0.5f), 1.0f);
}

void SpaceMaidLookAndFeel::drawPopupMenuItem (juce::Graphics& g,
                                              const juce::Rectangle<int>& area,
                                              bool isSeparator, bool isActive,
                                              bool isHighlighted, bool isTicked,
                                              bool hasSubMenu,
                                              const juce::String& text,
                                              const juce::String& shortcutKeyText,
                                              const juce::Drawable* /*icon*/,
                                              const juce::Colour* /*textColour*/)
{
    auto bounds = area.toFloat();
    if (isSeparator)
    {
        g.setColour (inkWhite.withAlpha (0.14f));
        g.fillRect (bounds.withSizeKeepingCentre (bounds.getWidth() - 16.0f * scale,
                                                  juce::jmax (1.0f, scale)));
        return;
    }

    if (isHighlighted && isActive)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.fillRoundedRectangle (bounds.reduced (3.0f * scale, 1.5f * scale),
                                5.0f * scale);
        g.setColour (accent.withAlpha (0.65f));
        g.drawRoundedRectangle (bounds.reduced (3.0f * scale, 1.5f * scale),
                                5.0f * scale, 1.0f * scale);
    }

    const float alpha = isActive ? 1.0f : 0.45f;

    // Tick: accent dot for the loaded preset.
    if (isTicked)
    {
        const auto dot = juce::Point<float> (bounds.getX() + 13.0f * scale,
                                             bounds.getCentreY());
        g.setColour (accent.withAlpha (0.35f * alpha));
        g.fillEllipse (juce::Rectangle<float> (13.0f * scale, 13.0f * scale)
                           .withCentre (dot));
        g.setColour (accent.withAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (6.0f * scale, 6.0f * scale)
                           .withCentre (dot));
    }

    // Category, right-aligned. Reserve its width so a long preset
    // name truncates before it can run into the category.
    float categoryW = 0.0f;
    if (shortcutKeyText.isNotEmpty())
    {
        g.setFont (font (10.0f * scale, true));
        categoryW = juce::GlyphArrangement::getStringWidth (
                        g.getCurrentFont(), spaced (shortcutKeyText.toUpperCase()))
                    + 14.0f * scale;
        g.setColour ((isHighlighted ? accent : inkSoft).withAlpha (0.9f * alpha));
        g.drawText (spaced (shortcutKeyText.toUpperCase()),
                    area.withTrimmedRight ((int) std::round (12.0f * scale)),
                    juce::Justification::centredRight, false);
    }

    g.setColour (inkWhite.withAlpha (alpha));
    g.setFont (font (13.5f * scale, isTicked || isHighlighted));
    auto nameArea = area.withTrimmedLeft ((int) std::round (24.0f * scale))
                        .withTrimmedRight ((int) std::round (categoryW + 8.0f * scale));
    g.drawText (text, nameArea, juce::Justification::centredLeft, true);

    if (hasSubMenu)
    {
        const auto c = juce::Point<float> (bounds.getRight() - 10.0f * scale,
                                           bounds.getCentreY());
        juce::Path chevron;
        chevron.startNewSubPath (c.x - 3.0f * scale, c.y - 5.0f * scale);
        chevron.lineTo (c.x + 2.0f * scale, c.y);
        chevron.lineTo (c.x - 3.0f * scale, c.y + 5.0f * scale);
        g.setColour (inkSoft.withAlpha (alpha));
        g.strokePath (chevron, juce::PathStrokeType (1.6f * scale,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
    }
}

void SpaceMaidLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text,
                                                      bool isSeparator,
                                                      int standardMenuItemHeight,
                                                      int& idealWidth,
                                                      int& idealHeight)
{
    if (isSeparator)
    {
        idealWidth = (int) std::round (60.0f * scale);
        idealHeight = (int) std::round (9.0f * scale);
        return;
    }
    // Name plus room for the right-aligned category column.
    idealWidth = (int) std::round (
        juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), text)
        + 150.0f * scale);
    idealHeight = juce::jmax (standardMenuItemHeight,
                              (int) std::round (29.0f * scale));
}

void SpaceMaidLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                                 juce::Button& button,
                                                 const juce::Colour&,
                                                 bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat()
                      .reduced (0.5f, 2.5f * scale)
                      .translated (0.0f, buttonLift (highlighted, down, scale));
    const float corner = juce::jmin (8.0f * scale, bounds.getHeight() * 0.3f);

    g.setColour (juce::Colours::black.withAlpha (highlighted && ! down ? 0.38f : 0.55f));
    g.fillRoundedRectangle (bounds.translated (0.0f, (down ? 1.0f : highlighted ? 5.0f : 2.0f) * scale)
                                  .expanded (highlighted && ! down ? 1.5f * scale : 0.0f), corner);
    juce::ColourGradient plate (juce::Colour (down ? 0xd91a201d : 0xd92b3236),
                                bounds.getX(), bounds.getY(),
                                juce::Colour (0xd90d1113), bounds.getX(),
                                bounds.getBottom(), false);
    g.setGradientFill (plate);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (accent.withAlpha (highlighted || down ? 0.9f : 0.4f));
    g.drawRoundedRectangle (bounds, corner, 1.1f * scale);

    g.saveState();
    {
        juce::Path clip;
        clip.addRoundedRectangle (bounds, corner);
        g.reduceClipRegion (clip);
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.12f),
                                    bounds.getX(), bounds.getY(),
                                    juce::Colours::white.withAlpha (0.0f),
                                    bounds.getX(), bounds.getCentreY(), false);
        g.setGradientFill (sheen);
        g.fillRect (bounds.withHeight (bounds.getHeight() * 0.55f));
    }
    g.restoreState();
}

void SpaceMaidLookAndFeel::drawButtonText (juce::Graphics& g,
                                           juce::TextButton& button,
                                           bool highlighted, bool down)
{
    g.setColour ((highlighted || down ? accent : inkWhite)
                     .withAlpha (button.isEnabled() ? 1.0f : 0.4f));
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.drawText (button.getButtonText(),
                button.getLocalBounds().translated (
                    0, (int) std::round (buttonLift (highlighted, down, scale))),
                juce::Justification::centred, false);
}

juce::Font SpaceMaidLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return font (16.0f * scale, true);
}

void SpaceMaidPresetBox::showPopup()
{
    if (presetNames.empty())
        return;

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());

    for (int i = 0; i < (int) presetNames.size(); ++i)
    {
        juce::PopupMenu::Item item (presetNames[(size_t) i]);
        item.itemID = i + 1;
        item.isTicked = (i == currentPreset);
        if (i < (int) presetCategories.size())
            item.shortcutKeyDescription = presetCategories[(size_t) i];
        menu.addItem (std::move (item));
    }

    auto options = juce::PopupMenu::Options()
                       .withTargetComponent (this)
                       .withMinimumWidth (juce::jmax (getWidth(),
                                                      (int) std::round (320.0f * scale)))
                       .withMaximumNumColumns (1)
                       .withStandardItemHeight ((int) std::round (29.0f * scale));

    menu.showMenuAsync (options, [this] (int result)
    {
        if (result > 0)
        {
            currentPreset = result - 1;
            setSelectedId (result, juce::dontSendNotification);
            if (onPresetChosen != nullptr)
                onPresetChosen (currentPreset);
        }
    });
}

// Matte black hardware dial ringed by small round LED dots, in
// the manner of a clean studio gate: discrete dots light up to
// the value in the state accent, unlit dots stay as faint markers,
// and the knob body itself is quiet -- near-black, a thin machined
// rim, one faint diagonal sheen for the dial reflection, and a
// short bright tick near the rim instead of a needle.
// All drawing is original procedural work.
void SpaceMaidLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y,
                                             int width, int height,
                                             float sliderPosProportional,
                                             float rotaryStartAngle,
                                             float rotaryEndAngle,
                                             juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y,
                                          (float) width, (float) height)
                      .reduced (3.0f * scale);
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle = rotaryStartAngle
                        + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    const bool active = slider.isEnabled();
    const float dim = active ? 1.0f : 0.4f;
    const bool hero = (bool) slider.getProperties()
                          .getWithDefault ("heroDial", false);

    // Power-on illumination for this dial (Gary, 2026-12-23: the
    // first boot was too aggressive -- non-lit first, nothing
    // active basically, then dial lines, lights and glows come on
    // gently like a screen). Staggered by panel order, each dial
    // starts unlit (faint outline only: illum floor), its lines
    // and LED ring rise with a soft ease and a restrained glow
    // swell (flash scaled to about a third of the first boot),
    // then everything settles to the exact value reading. At
    // bootLocal 1, illum is exactly 1 and flash exactly 0, so
    // the settled dial is pixel-identical to the approved one.
    const float bootOrder = (float) (double) slider.getProperties()
                                .getWithDefault ("bootOrder", 0.0);
    const float bootLocal = clamp01 ((bootProgress - bootOrder * 0.45f)
                                     / 0.55f);
    const float bootEase = bootLocal * bootLocal
                           * (3.0f - 2.0f * bootLocal);
    const float illum = bootLocal >= 1.0f ? 1.0f
                                          : 0.10f + 0.90f * bootEase;
    // Boot dimmer (Gary, 2026-12-25): the v1.0.2 boot measured
    // essentially as bright at peak as v1.0.1 (mean luminance
    // down ~1.7 levels, p99/max unchanged), so the flash swell
    // itself is cut here and the veil/bloom/scan are deepened in
    // paintOverChildren. Boot-only: at bootLocal 1 flash is
    // exactly 0 and the settled dial is unchanged.
    const float bootFlash = bootLocal >= 1.0f ? 0.0f
        : 0.22f * std::pow (std::sin (juce::MathConstants<float>::pi
                                      * bootLocal),
                            0.7f);
    const float bootSweep = bootEase; // ring lights up to here

    const float bodyR = radius * 0.76f;
    const float dotR = juce::jmax (1.5f * scale, radius * (hero ? 0.042f : 0.045f));
    const float ringR = bodyR + dotR * 2.6f;
    const int dots = hero ? 29 : (radius > 46.0f * scale ? 23 : 17);

    // LED dot ring: small round dots with real gaps between them.
    for (int i = 0; i < dots; ++i)
    {
        const float t = (float) i / (float) (dots - 1);
        const float a = rotaryStartAngle
                        + (rotaryEndAngle - rotaryStartAngle) * t;
        const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
        const auto pos = centre + dir * ringR;
        const float valueLit = clamp01 ((sliderPosProportional - t)
                                        * (float) (dots - 1) + 0.5f);
        const float sweepLit = clamp01 ((bootSweep - t)
                                        * (float) (dots - 1) + 0.5f)
                               * bootFlash;
        const float lit = juce::jmax (valueLit * bootEase, sweepLit);
        if (lit > 0.001f)
        {
            const auto led = accent.interpolatedWith (secondary, t * 0.45f);
            const float glowBoost = 1.0f + 1.6f * bootFlash;
            g.setColour (led.withAlpha (juce::jmin (1.0f,
                                        0.30f * dim * lit * glowBoost)));
            const float halo = dotR * 4.2f * (1.0f + 0.45f * bootFlash);
            g.fillEllipse (juce::Rectangle<float> (halo, halo)
                               .withCentre (pos));
            g.setColour (led.interpolatedWith (juce::Colours::white,
                                               0.35f + 0.4f * bootFlash)
                             .withAlpha (dim * (0.45f + 0.55f * lit)));
            const float core = dotR * 2.0f * (1.0f + 0.30f * bootFlash);
            g.fillEllipse (juce::Rectangle<float> (core, core)
                               .withCentre (pos));
        }
        else
        {
            g.setColour (inkSoft.withAlpha (0.20f * dim * illum));
            g.fillEllipse (juce::Rectangle<float> (dotR * 1.5f, dotR * 1.5f)
                               .withCentre (pos));
        }
    }

    // Face and rim as callable layers so the power-on cache
    // below can render them once per dial size with this exact
    // code. The lambda parameters shadow illum/bootFlash, so
    // the settled drawing is unchanged.
    auto drawFace = [&] (juce::Graphics& g, float illum, float bootFlash)
    {
    // Body: soft shadow, matte near-black face, thin rim.
    auto body = juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (body.expanded (1.5f * scale).translated (0.0f, 2.5f * scale));

    juce::ColourGradient face (juce::Colour (0xff262b2e),
                               centre.x - bodyR * 0.5f, centre.y - bodyR * 0.65f,
                               juce::Colour (0xff07090a),
                               centre.x + bodyR * 0.55f, centre.y + bodyR * 0.8f,
                               true);
    face.addColour (0.45, juce::Colour (0xff14181a));
    g.setGradientFill (face);
    g.fillEllipse (body);

    // Faint diagonal reflection sheen, clipped to the face: the
    // dial reflection, kept quiet so the body reads matte.
    g.saveState();
    {
        juce::Path clip;
        clip.addEllipse (body);
        g.reduceClipRegion (clip);
        // Sheen reflects the state backlight, not plain white.
        const auto sheenColour = accent.interpolatedWith (secondary, 0.35f)
                                     .interpolatedWith (juce::Colours::white, 0.45f);
        juce::ColourGradient sheen (sheenColour.withAlpha ((0.045f * illum + 0.16f * bootFlash) * dim),
                                    centre.x - bodyR, centre.y - bodyR,
                                    juce::Colours::white.withAlpha (0.0f),
                                    centre.x + bodyR * 0.25f, centre.y + bodyR * 0.1f,
                                    false);
        g.setGradientFill (sheen);
        g.fillEllipse (juce::Rectangle<float> (bodyR * 1.7f, bodyR * 1.15f)
                           .withCentre (centre + juce::Point<float> (-bodyR * 0.28f,
                                                                     -bodyR * 0.42f)));
        // Inner bevel shadow at the lower edge.
        juce::Path bevel;
        bevel.addCentredArc (centre.x, centre.y, bodyR * 0.94f, bodyR * 0.94f,
                             0.0f, juce::MathConstants<float>::pi * 0.55f,
                             juce::MathConstants<float>::pi * 1.45f, true);
        g.setColour (juce::Colours::black.withAlpha (0.35f * dim));
        g.strokePath (bevel, juce::PathStrokeType (bodyR * 0.07f,
                                                   juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }
    g.restoreState();

    };
    auto drawRim = [&] (juce::Graphics& g, float illum, float bootFlash)
    {
    // Machined rim: a hairline, as it was -- one pixel, not a
    // layered white band. The blend is in the colour, not the
    // width: the hairline reflects the state backlight (accent
    // toward secondary, lifted only slightly toward white at the
    // specular core), its alpha falls off smoothly away from the
    // upper-left light, and a single faint backlight halo one
    // step wider lets it dissolve into the face. No plain-white
    // stroke remains, so the left side reads as backlight
    // catching the machined edge in every state -- green for
    // Nekral, pale blue for Clean Chaos, purple-cyan for
    // Leylines -- instead of a white line.
    {
        const float lightAngle = -juce::MathConstants<float>::pi * 0.45f;
        const int segments = 96;
        const float segAngle = juce::MathConstants<float>::twoPi
                               / (float) segments;
        auto falloff = [lightAngle] (float a)
        {
            const float facing = juce::jmax (0.0f, std::cos (a - lightAngle));
            return 0.06f + 0.94f * std::pow (facing, 1.8f);
        };
        const auto backlight = accent.interpolatedWith (secondary, 0.35f);
        const auto hairline  = backlight.interpolatedWith (juce::Colours::white, 0.30f);
        // Halo first (backlight only, very faint), hairline over it.
        for (auto [widthPx, alpha, colour] : {
                 std::tuple { 2.6f, 0.10f * illum + 0.35f * bootFlash, backlight },
                 std::tuple { 1.0f, 0.55f * illum + 0.45f * bootFlash, hairline } })
        {
            const float width = widthPx * scale;
            const float rimR = bodyR - width * 0.5f;
            for (int i = 0; i < segments; ++i)
            {
                const float a0 = -juce::MathConstants<float>::pi
                                 + segAngle * (float) i;
                juce::Path seg;
                seg.addCentredArc (centre.x, centre.y, rimR, rimR, 0.0f,
                                   a0, a0 + segAngle * 1.6f, true);
                g.setColour (colour.withAlpha (
                    alpha * dim * falloff (a0 + segAngle * 0.5f)));
                g.strokePath (seg, juce::PathStrokeType (
                                       width, juce::PathStrokeType::curved,
                                       juce::PathStrokeType::rounded));
            }
        }

        // Concentric machined ring: same backlight hairline,
        // fainter, same angular falloff.
        const float ringR2 = bodyR * 0.82f;
        for (int i = 0; i < segments; ++i)
        {
            const float a0 = -juce::MathConstants<float>::pi
                             + segAngle * (float) i;
            juce::Path seg;
            seg.addCentredArc (centre.x, centre.y, ringR2, ringR2, 0.0f,
                               a0, a0 + segAngle * 1.6f, true);
            g.setColour (backlight.withAlpha (
                (0.10f * illum + 0.30f * bootFlash) * dim
                * falloff (a0 + segAngle * 0.5f)));
            g.strokePath (seg, juce::PathStrokeType (
                                   0.8f * scale, juce::PathStrokeType::curved,
                                   juce::PathStrokeType::rounded));
        }
    }

    };

    if (bootLocal >= 1.0f)
    {
        // Settled dial: the exact approved direct drawing.
        drawFace (g, illum, bootFlash);
        drawRim (g, illum, bootFlash);
    }
    else
    {
        // Illuminating dial: blit the cached face/rim layers.
        // Re-rasterising every dial's 288 rim arc strokes on
        // every tick was the power-on lag (boot frame measured
        // ~59 ms against a 33 ms budget on the proxy renderer,
        // settled ~23 ms). The rim image is the settled rim;
        // its opacity tracks illumination plus the flash, and
        // reaches exactly 1 as the dial settles, where the
        // direct drawing above takes over seamlessly.
        juce::uint32 scaleBits = 0;
        std::memcpy (&scaleBits, &scale, sizeof scaleBits);
        const DialCacheKey key { width, height, accent.getARGB(),
                                 secondary.getARGB(), scaleBits,
                                 hero, dim < 1.0f };
        auto it = dialCache.find (key);
        if (it == dialCache.end())
        {
            if (dialCache.size() > 48)
                dialCache.clear();
            DialCacheEntry entry;
            entry.face = juce::Image (juce::Image::ARGB,
                                      width, height, true);
            entry.rim  = juce::Image (juce::Image::ARGB,
                                      width, height, true);
            {
                juce::Graphics cg (entry.face);
                cg.setOrigin (-x, -y);
                drawFace (cg, 1.0f, 0.0f);
            }
            {
                juce::Graphics cg (entry.rim);
                cg.setOrigin (-x, -y);
                drawRim (cg, 1.0f, 0.0f);
            }
            it = dialCache.emplace (key, std::move (entry)).first;
        }
        g.drawImage (it->second.face, x, y, width, height,
                     0, 0, it->second.face.getWidth(),
                     it->second.face.getHeight());
        // Flash sheen over the cached face: the cache carries
        // the settled sheen, this adds the boot flash component
        // (0.16 * bootFlash in the direct drawing) so the face
        // still blooms as the dial illuminates.
        if (bootFlash > 0.01f)
        {
            const float bodyR2 = radius * 0.76f;
            auto body2 = juce::Rectangle<float> (bodyR2 * 2.0f, bodyR2 * 2.0f)
                             .withCentre (centre);
            g.saveState();
            juce::Path clip;
            clip.addEllipse (body2);
            g.reduceClipRegion (clip);
            const auto sheenColour = accent.interpolatedWith (secondary, 0.35f)
                                         .interpolatedWith (juce::Colours::white, 0.45f);
            juce::ColourGradient sheen (sheenColour.withAlpha (0.16f * bootFlash * dim),
                                        centre.x - bodyR2, centre.y - bodyR2,
                                        juce::Colours::white.withAlpha (0.0f),
                                        centre.x + bodyR2 * 0.25f,
                                        centre.y + bodyR2 * 0.1f, false);
            g.setGradientFill (sheen);
            g.fillEllipse (juce::Rectangle<float> (bodyR2 * 1.7f, bodyR2 * 1.15f)
                               .withCentre (centre + juce::Point<float> (-bodyR2 * 0.28f,
                                                                         -bodyR2 * 0.42f)));
            g.restoreState();
        }
        g.setOpacity (clamp01 (illum + 0.55f * bootFlash)); // boot dimmer: restrained rim halo
        g.drawImage (it->second.rim, x, y, width, height,
                     0, 0, it->second.rim.getWidth(),
                     it->second.rim.getHeight());
        g.setOpacity (1.0f);
    }

    // Short bright tick near the rim, aligned with the lit dots.
    const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
    const float tickW = juce::jmax (2.0f * scale, bodyR * (hero ? 0.045f : 0.06f));
    g.setColour (accent.withAlpha ((0.35f * illum + 0.55f * bootFlash) * dim));
    g.drawLine ({ centre + dir * (bodyR * 0.58f), centre + dir * (bodyR * 0.86f) },
                tickW * (2.2f + 2.0f * bootFlash));
    g.setColour (accent.interpolatedWith (juce::Colours::white,
                                          0.45f + 0.45f * bootFlash)
                     .withAlpha (dim * (bootLocal >= 1.0f ? 1.0f
                                        : 0.06f + 0.88f * illum)));
    g.drawLine ({ centre + dir * (bodyR * 0.60f), centre + dir * (bodyR * 0.85f) },
                tickW * (1.0f + 0.6f * bootFlash));

    // Tiny centre dimple.
    g.setColour (juce::Colours::white.withAlpha (0.10f * dim * illum));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 0.10f, bodyR * 0.10f)
                       .withCentre (centre));
}

void SpaceMaidLookAndFeel::drawToggleButton (juce::Graphics& g,
                                             juce::ToggleButton& button,
                                             bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat()
                      .reduced (0.5f, 2.5f * scale)
                      .translated (0.0f, buttonLift (highlighted, down, scale));
    const bool on = button.getToggleState();
    const float corner = juce::jmin (9.0f * scale, bounds.getHeight() * 0.32f);

    g.setColour (juce::Colours::black.withAlpha (highlighted && ! down ? 0.38f : 0.55f));
    g.fillRoundedRectangle (bounds.translated (0.0f, (down ? 1.0f : highlighted ? 5.0f : 2.0f) * scale)
                                  .expanded (highlighted && ! down ? 1.5f * scale : 0.0f), corner);
    juce::ColourGradient plate (juce::Colour (down ? 0xd91a201d : 0xd92b3236), bounds.getX(), bounds.getY(),
                                juce::Colour (0xd90d1113), bounds.getX(), bounds.getBottom(),
                                false);
    g.setGradientFill (plate);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (accent.withAlpha (down ? 0.95f : on ? 0.95f : (highlighted ? 0.7f : 0.3f)));
    g.drawRoundedRectangle (bounds, corner, (on ? 1.4f : 1.0f) * scale);

    // Gloss sheen across the top half.
    g.saveState();
    {
        juce::Path clip;
        clip.addRoundedRectangle (bounds, corner);
        g.reduceClipRegion (clip);
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.14f),
                                    bounds.getX(), bounds.getY(),
                                    juce::Colours::white.withAlpha (0.0f),
                                    bounds.getX(), bounds.getCentreY(), false);
        g.setGradientFill (sheen);
        g.fillRect (bounds.withHeight (bounds.getHeight() * 0.55f));
    }
    g.restoreState();

    const float ledR = 3.4f * scale;
    const auto ledCentre = juce::Point<float> (bounds.getX() + 13.0f * scale,
                                               bounds.getCentreY());
    if (on)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (ledR * 4.4f, ledR * 4.4f)
                           .withCentre (ledCentre));
    }
    g.setColour (on ? accent : inkSoft.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (ledR * 2.0f, ledR * 2.0f)
                       .withCentre (ledCentre));

    g.setColour (on ? inkWhite : inkSoft);
    // Shrink the label only when it would truncate (the feature
    // toggle row); wider toggles keep the full 12.5 size.
    float labelSize = 12.5f * scale;
    while (labelSize > 8.0f * scale
           && juce::GlyphArrangement::getStringWidth (font (labelSize, true),
                                                      button.getButtonText())
                  > bounds.getWidth() - 27.0f * scale)
        labelSize -= 0.5f * scale;
    g.setFont (font (labelSize, true));
    g.drawText (button.getButtonText(),
                bounds.withTrimmedLeft (22.0f * scale).toNearestInt(),
                juce::Justification::centredLeft, false);
}

void SpaceMaidLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height,
                                         bool isButtonDown,
                                         int buttonX, int buttonY,
                                         int buttonW, int buttonH,
                                         juce::ComboBox& box)
{
    const bool highlighted = box.isMouseOver();
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height)
                      .reduced (0.5f, 2.5f * scale)
                      .translated (0.0f, buttonLift (highlighted, isButtonDown, scale));
    const float corner = juce::jmin (8.0f * scale, bounds.getHeight() * 0.3f);

    g.setColour (juce::Colours::black.withAlpha (highlighted && ! isButtonDown ? 0.38f : 0.55f));
    g.fillRoundedRectangle (bounds.translated (0.0f, (isButtonDown ? 1.0f : highlighted ? 5.0f : 2.0f) * scale)
                                  .expanded (highlighted && ! isButtonDown ? 1.5f * scale : 0.0f), corner);
    juce::ColourGradient plate (juce::Colour (isButtonDown ? 0xd91a201d : 0xd92b3236), bounds.getX(), bounds.getY(),
                                juce::Colour (0xd90d1113), bounds.getX(), bounds.getBottom(),
                                false);
    g.setGradientFill (plate);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (accent.withAlpha (highlighted || isButtonDown ? 0.9f : 0.4f));
    g.drawRoundedRectangle (bounds, corner, 1.1f * scale);

    g.saveState();
    {
        juce::Path clip;
        clip.addRoundedRectangle (bounds, corner);
        g.reduceClipRegion (clip);
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.12f),
                                    bounds.getX(), bounds.getY(),
                                    juce::Colours::white.withAlpha (0.0f),
                                    bounds.getX(), bounds.getCentreY(), false);
        g.setGradientFill (sheen);
        g.fillRect (bounds.withHeight (bounds.getHeight() * 0.55f));
    }
    g.restoreState();

    // Chevron.
    const auto chevron = juce::Rectangle<float> ((float) buttonX,
                                                 (float) buttonY + buttonLift (highlighted, isButtonDown, scale),
                                                 (float) buttonW, (float) buttonH)
                             .reduced (buttonW * 0.28f, buttonH * 0.36f);
    juce::Path path;
    path.startNewSubPath (chevron.getX(), chevron.getY());
    path.lineTo (chevron.getCentreX(), chevron.getBottom());
    path.lineTo (chevron.getRight(), chevron.getY());
    g.setColour (accent);
    g.strokePath (path, juce::PathStrokeType (2.0f * scale,
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

//==============================================================================
// Cartoon set-switch arrow: chunky rounded chevron with a thick
// outline, glossy top light and a soft shadow. Hovering floats it
// up in place and grows it slightly while the shadow under it
// enlarges and softens; pressing sinks it and the shadow contracts.

SpaceMaidArrowButton::SpaceMaidArrowButton (bool pointsRightIn)
    : juce::Button (pointsRightIn ? "Next set" : "Previous set"),
      pointsRight (pointsRightIn)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

bool SpaceMaidArrowButton::hitTest (int x, int y)
{
    // Only the original arrow rectangle is clickable/hoverable; the
    // surrounding headroom exists purely so the lifted arrow is not
    // clipped by the component frame.
    return x >= (int) std::round (framePadX * scale)
        && x < getWidth() - (int) std::round (framePadX * scale)
        && y >= (int) std::round (framePadTop * scale)
        && y < getHeight() - (int) std::round (framePadBottom * scale);
}

void SpaceMaidArrowButton::mouseEnter (const juce::MouseEvent&) { liftTarget = 1.0f; }
void SpaceMaidArrowButton::mouseExit (const juce::MouseEvent&)  { liftTarget = 0.0f; }

bool SpaceMaidArrowButton::tickLift()
{
    const float before = lift;
    lift += (liftTarget - lift) * 0.22f;
    if (std::abs (liftTarget - lift) < 0.002f)
        lift = liftTarget;
    if (lift != before)
        repaint();
    return lift != liftTarget;
}

void SpaceMaidArrowButton::paintButton (juce::Graphics& g, bool /*highlighted*/,
                                        bool down)
{
    // The original arrow rectangle, inset by the frame headroom (see
    // framePadTop in the header) so the full hover lift stays inside
    // the component instead of being cut off at the top.
    auto bounds = juce::Rectangle<float> (
                      framePadX * scale, framePadTop * scale,
                      (float) getWidth() - 2.0f * framePadX * scale,
                      (float) getHeight() - (framePadTop + framePadBottom) * scale)
                      .reduced (4.0f * scale);
    const float press = down ? 0.35f : 0.0f;
    const float rise = (lift - press) * 7.0f * scale;
    const float grow = 1.0f + lift * 0.1f - press * 0.04f;

    // Shadow stays on the ground while the arrow floats up in
    // place: the higher it floats, the larger and softer the
    // shadow under it grows, and pressing sinks the arrow back
    // toward it so the shadow contracts again. Layered ellipses
    // give the falloff, so the growth reads fluid and alive
    // rather than a hard-edged blob scaling up.
    const float air = juce::jmax (0.0f, lift - press);
    // Subtle by design: a few percent of growth and a gentle
    // lightening, not a doubling blob. The shadow should breathe
    // with the float, barely noticed until it is gone.
    auto shadow = bounds.reduced (bounds.getWidth() * 0.16f, bounds.getHeight() * 0.36f)
                      .translated (0.0f, bounds.getHeight() * 0.3f + air * 1.5f * scale)
                      .expanded (air * 2.0f * scale, air * 1.0f * scale);
    const struct { float growX, growY, alpha, fade; } layers[3] = {
        { 3.0f, 1.8f, 0.07f, 0.015f },
        { 1.5f, 0.9f, 0.11f, 0.02f },
        { 0.0f, 0.0f, 0.30f, 0.05f },
    };
    for (const auto& layer : layers)
    {
        g.setColour (juce::Colours::black.withAlpha (layer.alpha - air * layer.fade));
        g.fillEllipse (shadow.expanded ((layer.growX + air * layer.growX * 0.25f) * scale,
                                        (layer.growY + air * layer.growY * 0.25f) * scale));
    }

    // Arrow body, lifted and grown around its centre.
    auto body = bounds.withSizeKeepingCentre (bounds.getWidth() * grow,
                                              bounds.getHeight() * grow)
                      .translated (0.0f, -rise);
    const float w = body.getWidth();
    const float h = body.getHeight();
    const float dir = pointsRight ? 1.0f : -1.0f;
    const float cx = body.getCentreX();
    const float cy = body.getCentreY();

    // Chunky cartoon chevron: fat shaft, rounded point, notched tail.
    juce::Path arrow;
    const float tailX = cx - dir * w * 0.42f;
    const float notchX = cx - dir * w * 0.16f;
    const float shoulderX = cx + dir * w * 0.08f;
    const float tipX = cx + dir * w * 0.46f;
    arrow.startNewSubPath (tailX, cy - h * 0.34f);
    arrow.lineTo (shoulderX, cy - h * 0.34f);
    arrow.lineTo (shoulderX, cy - h * 0.5f);
    arrow.quadraticTo (tipX, cy - h * 0.12f, tipX, cy);
    arrow.quadraticTo (tipX, cy + h * 0.12f, shoulderX, cy + h * 0.5f);
    arrow.lineTo (shoulderX, cy + h * 0.34f);
    arrow.lineTo (tailX, cy + h * 0.34f);
    arrow.lineTo (notchX, cy);
    arrow.closeSubPath();

    // Dark outline pass, slightly larger, gives the cartoon edge.
    g.setColour (juce::Colour (0xff05070a));
    g.strokePath (arrow, juce::PathStrokeType (5.0f * scale,
                                               juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
    juce::ColourGradient fill (accent.brighter (0.55f), body.getX(), body.getY(),
                               accent.darker (0.55f), body.getX(), body.getBottom(),
                               false);
    fill.addColour (0.45, accent);
    g.setGradientFill (fill);
    g.fillPath (arrow);
    g.setColour (juce::Colours::white.withAlpha (0.55f + lift * 0.3f));
    g.strokePath (arrow, juce::PathStrokeType (1.4f * scale,
                                               juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    // Glossy highlight along the top of the shaft.
    g.saveState();
    g.reduceClipRegion (arrow);
    juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.5f + lift * 0.25f),
                                body.getX(), body.getY(),
                                juce::Colours::white.withAlpha (0.0f),
                                body.getX(), cy, false);
    g.setGradientFill (gloss);
    g.fillRect (body.withHeight (h * 0.52f));
    g.restoreState();
}

//==============================================================================
// Editor

SpaceMaidAudioProcessorEditor::SpaceMaidAudioProcessorEditor (
    SpaceMaidAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);
    setResizable (true, true);
    setResizeLimits (880, 560, 1650, 1050);
    getConstrainer()->setFixedAspectRatio (1100.0 / 700.0);
    setWantsKeyboardFocus (true);

    // Deterministic procedural fields for the three animations.
    {
        juce::Random rng (20261221);
        for (auto& star : stars)
        {
            star.x = rng.nextFloat();
            star.y = rng.nextFloat();
            star.seed = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            star.size = 0.6f + rng.nextFloat() * 1.5f;
        }
        for (int i = 0; i < (int) catalysts.size(); ++i)
        {
            auto& c = catalysts[(size_t) i];
            c.ring = 1 + (i % 6);
            c.angle = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            c.speed = (0.05f + rng.nextFloat() * 0.11f)
                      * (c.ring % 2 == 0 ? 1.0f : -1.0f);
            c.size = 0.7f + rng.nextFloat() * 0.8f;
            c.band = (i * 5) % 24;
        }
        for (int i = 0; i < (int) leyNodes.size(); ++i)
        {
            auto& n = leyNodes[(size_t) i];
            n.x = 0.03f + rng.nextFloat() * 0.94f;
            n.y = 0.04f + rng.nextFloat() * 0.92f;
            n.seed = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            n.band = (i * 7) % 24;
            n.cyan = (i % 4 == 0);
        }
        // Leyline pairs: connect each node to its nearest neighbours.
        numLeyPairs = 0;
        for (int i = 0; i < (int) leyNodes.size() && numLeyPairs < (int) leyPairs.size(); ++i)
        {
            int nearest[3] = { -1, -1, -1 };
            float nearestDist[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
            for (int j = 0; j < (int) leyNodes.size(); ++j)
            {
                if (j == i)
                    continue;
                const float dx = leyNodes[(size_t) i].x - leyNodes[(size_t) j].x;
                const float dy = (leyNodes[(size_t) i].y - leyNodes[(size_t) j].y) * 0.64f;
                const float d = dx * dx + dy * dy;
                for (int k = 0; k < 3; ++k)
                    if (d < nearestDist[k])
                    {
                        for (int m = 2; m > k; --m)
                        {
                            nearestDist[m] = nearestDist[m - 1];
                            nearest[m] = nearest[m - 1];
                        }
                        nearestDist[k] = d;
                        nearest[k] = j;
                        break;
                    }
            }
            for (int k = 0; k < 3 && numLeyPairs < (int) leyPairs.size(); ++k)
            {
                if (nearest[k] <= i)
                    continue;
                leyPairs[(size_t) numLeyPairs++] = {
                    i, nearest[k],
                    juce::jlimit (0.25f, 1.0f, 1.0f - std::sqrt (nearestDist[k]) * 2.2f)
                };
            }
        }
    }

    auto& apvts = audioProcessor.apvts;

    for (int i = 0; i < numMainDials; ++i)
    {
        setupDial (mainDials[(size_t) i], mainDialDefs[i].label,
                   mainDialDefs[i].tooltip);
        sliderAttachments.push_back (std::make_unique<SliderAttach> (
            apvts, mainDialDefs[i].id, mainDials[(size_t) i]));
    }
    // Dry/Wet is the hero dial: bigger, brighter LED ring.
    mainDials[0].getProperties().set ("heroDial", true);
    for (int i = 0; i < numSecondaryDials; ++i)
    {
        setupDial (secondaryDials[(size_t) i], secondaryDialDefs[i].label,
                   secondaryDialDefs[i].tooltip);
        sliderAttachments.push_back (std::make_unique<SliderAttach> (
            apvts, secondaryDialDefs[i].id, secondaryDials[(size_t) i]));
    }

    // Mode and FX type are choice parameters; the combo attachment
    // keeps the selector and the parameter in step both ways.
   #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
    for (int i = 0; i < 3; ++i)
   #else
    for (int i = 0; i < 11; ++i)
   #endif
        modeBox.addItem (modeNames[i], i + 1);
    setupCombo (modeBox, "Reverb mode. Space, Hall Long and Spring are the Lite modes; the rest open up in the full suite.");
    comboAttachments.push_back (std::make_unique<ComboAttach> (apvts, "mode", modeBox));

    for (int i = 0; i < 5; ++i)
        fxTypeBox.addItem (fxNames[i], i + 1);
    setupCombo (fxTypeBox, "Modulation inside the tail only: pitch vibrato, chorus, flanger or phaser. The dry stays clean.");
    comboAttachments.push_back (std::make_unique<ComboAttach> (apvts, "fxType", fxTypeBox));

    // Face card and animation selectors. These write faceCard and
    // animState only -- any card can wear any animation, and the
    // set itself is untouched until an arrow switches it.
    for (int i = 0; i < 3; ++i)
    {
        faceCardBox.addItem (stateNames[i], i + 1);
        animBox.addItem (stateNames[i], i + 1);
    }
    setupCombo (faceCardBox, "Face card and its sonic role: Nekral Catalyst dark and driven, Clean Chaos clean diffusion, All-State Leylines wide networked tail. Independent of the animation; switching sets with the arrows resets the pair.");
    setupCombo (animBox, "Full-screen animation. Independent of the face card; switching sets with the arrows resets the pair.");
    comboAttachments.push_back (std::make_unique<ComboAttach> (apvts, "faceCard", faceCardBox));
    comboAttachments.push_back (std::make_unique<ComboAttach> (apvts, "animState", animBox));

    // Factory presets. The dropdown shows each preset with its
    // category right-aligned (derived from the name in the
    // editor); the step arrows beside it walk the list with
    // wraparound. Loading itself, including the Dry/Wet lock
    // behaviour, is the processor's.
    presetBox.setTextWhenNothingSelected ("Preset");
    for (int i = 0; i < audioProcessor.getNumFactoryPresets(); ++i)
    {
        const auto name = audioProcessor.getFactoryPresetName (i);
        presetBox.addItem (name, i + 1);
        presetBox.presetNames.push_back (name);
        presetBox.presetCategories.push_back (presetCategory (name));
    }
    setupCombo (presetBox, "Factory presets, named for the job the tail does in the chain. The category on the right of each entry is read from its name.");
    presetBox.onPresetChosen = [this] (int index) { loadPreset (index); };
    // Keyboard selection on the focused box changes the combo
    // directly; route it through the same load path. Dropdown and
    // step-arrow loads set the selection silently, so this never
    // double-loads.
    presetBox.onChange = [this]
    {
        const int index = presetBox.getSelectedId() - 1;
        if (index >= 0 && index != presetBox.currentPreset)
            loadPreset (index);
    };

    presetPrevButton.setTooltip ("Previous factory preset.");
    presetNextButton.setTooltip ("Next factory preset.");
    presetPrevButton.onClick = [this] { stepPreset (-1); };
    presetNextButton.onClick = [this] { stepPreset (1); };
    presetPrevButton.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
    addAndMakeVisible (presetPrevButton);
    presetNextButton.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
    addAndMakeVisible (presetNextButton);

    setupToggle (lockToggle, "Lock",
                 "Dry/Wet lock: preset changes leave your blend where it is.");
    setupToggle (fxPostToggle, "FX Post",
                 "Modulation after the reverb instead of feeding into it.");
    setupToggle (filterPostToggle, "Filter Post",
                 "HP/LP filters after the reverb instead of shaping what feeds it.");
    buttonAttachments.push_back (std::make_unique<ButtonAttach> (apvts, "dryWetLock", lockToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttach> (apvts, "fxPost", fxPostToggle));
    buttonAttachments.push_back (std::make_unique<ButtonAttach> (apvts, "filterPost", filterPostToggle));

    {
        struct ToggleDef { const char* id; const char* label; const char* tooltip; };
        const ToggleDef featureDefs[numFeatureToggles] = {
            { "harmonicScale", "Harmonics",
              "Harmonics auto scaler: lifts the tail's harmonics as it decays, backing off on loud tails so it never turns to grit." },
            { "duckOn", "Duck",
              "Ducking on/off. The Duck dial sets how far the tail steps aside under the dry signal." },
            { "freezeHold", "Freeze",
              "Freeze hold: holds the ringing tail indefinitely, whatever mode is selected." },
            { "monoBelowOn", "Mono Low",
              "Mono-below on/off. The Mono Below dial sets the frequency under which the wet lows sum to mono." },
            { "widthLock", "Width Lock",
              "Locks the wet width at unity, whatever the Width dial and face card would otherwise do." },
            { "modulationDefeat", "Mod Defeat",
              "Defeats all modulation: wet FX depth and tank drift go to zero for a still tail." },
            { "earlyReflections", "Early Refl",
              "Early reflections on/off. Off leaves the late reverberant field alone." },
            { "tailOnly", "Tail Only",
              "Audition the tail only: dry muted, wet full, whatever Dry/Wet says." },
            { "autoBandSpace", "Auto Band",
              "Auto Band spacing (on by default): eight bands meter the wet tail and crowded bands are spaced back gently, so everything-on stacks instead of toppling into clash. Normal levels are untouched." },
        };
        for (int i = 0; i < numFeatureToggles; ++i)
        {
            setupToggle (featureToggles[(size_t) i], featureDefs[i].label,
                         featureDefs[i].tooltip);
            buttonAttachments.push_back (std::make_unique<ButtonAttach> (
                apvts, featureDefs[i].id, featureToggles[(size_t) i]));
        }
       #if defined (SPACEMAID_LITE) && SPACEMAID_LITE
        featureToggles[2].setEnabled (false); // Freeze is full-suite
        featureToggles[2].setTooltip ("Freeze hold is a full-suite feature.");
       #endif
    }

    {
        // FX rack drawer controls. Module names and second-dial
        // meanings match the DSP rack order exactly.
        const char* rackNames[numRackModules] = {
            "Pitch", "Chorus", "Flanger", "Phaser",
            "Echo", "Tremolo", "Crush", "Ring" };
        const char* rackRateNames[numRackModules] = {
            "Rate", "Rate", "Rate", "Rate",
            "Time", "Rate", "Hold", "Freq" };
        rackButton.setTooltip ("FX rack: eight wet modules that stack in series. Open the rack drawer.");
        // Not clicking-toggles-state: JUCE toggle buttons route the
        // click to onStateChange and never call onClick. The drawer
        // state drives the button's toggle visual instead.
        rackButton.onClick = [this] { setRackOpen (! rackOpen); };
        rackButton.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
        addAndMakeVisible (rackButton);
        setupToggle (rackPostToggle, "Rack Post",
                     "Rack after the reverb instead of feeding into it.");
        buttonAttachments.push_back (std::make_unique<ButtonAttach> (
            apvts, "rackPost", rackPostToggle));
        for (int i = 0; i < numRackModules; ++i)
        {
            const juce::String n = rackNames[i];
            setupToggle (rackToggles[(size_t) i], n,
                         "Rack " + n + " module on/off. Modules stack in series on the wet tail only; the dry stays clean.");
            buttonAttachments.push_back (std::make_unique<ButtonAttach> (
                apvts, "rackOn" + juce::String (i), rackToggles[(size_t) i]));
            setupDial (rackAmtDials[(size_t) i], n + " Amount",
                       i == 6 ? "Crush Amount: the one big knob at the end of the rack. "
                                "Blend, bit depth and Hold follow the exact approved "
                                "Auto-protected Crush setup to maximum."
                              : "How much " + n + " is in the tail.");
            sliderAttachments.push_back (std::make_unique<SliderAttach> (
                apvts, "rackAmt" + juce::String (i), rackAmtDials[(size_t) i]));
            if (i == 6)
            {
                // Crush has no second knob (Gary, 2026-12-23):
                // one big Amount knob only; internal Hold follows
                // the exact approved setup (0.40 to Amount 0.70,
                // then to 0.80 at maximum). The rate parameter
                // stays in the layout for session compatibility
                // but no dial is shown or attached.
                rackAmtDials[(size_t) i].getProperties().set ("heroDial", true);
                rackRateDials[(size_t) i].setVisible (false);
            }
            else
            {
                setupDial (rackRateDials[(size_t) i], n + " " + rackRateNames[i],
                           n + " " + juce::String (rackRateNames[i]) + " control.");
                sliderAttachments.push_back (std::make_unique<SliderAttach> (
                    apvts, "rackRate" + juce::String (i), rackRateDials[(size_t) i]));
            }
        }
        setRackOpen (false);
    }

    {
        // Synth Rack drawer controls, beside the FX RACK button.
        // Module names and second-dial meanings match the DSP
        // synth rack order exactly. Name settled by Gary:
        // "Synth Rack", not Synth FX.
        const char* synthNames[numSynthModules] = {
            "Fold", "Drive", "PWM", "Detune",
            "Ring", "Gate", "Sweep", "Octave" };
        const char* synthRateNames[numSynthModules] = {
            "Rate", "Tone", "Rate", "Rate",
            "Freq", "Rate", "Rate", "HP" };
        synthButton.setTooltip ("Synth Rack: eight wet synth modules that stack in series after the reverb. Open the Synth Rack drawer.");
        synthButton.onClick = [this] { setSynthOpen (! synthOpen); };
        synthButton.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
        addAndMakeVisible (synthButton);
        for (int i = 0; i < numSynthModules; ++i)
        {
            const juce::String n = synthNames[i];
            setupToggle (synthToggles[(size_t) i], n,
                         "Synth Rack " + n + " module on/off. Modules stack in series on the wet tail only; the dry stays clean.");
            buttonAttachments.push_back (std::make_unique<ButtonAttach> (
                apvts, "synthOn" + juce::String (i), synthToggles[(size_t) i]));
            setupDial (synthAmtDials[(size_t) i], n + " Amount",
                       "How much " + n + " is in the tail.");
            sliderAttachments.push_back (std::make_unique<SliderAttach> (
                apvts, "synthAmt" + juce::String (i), synthAmtDials[(size_t) i]));
            setupDial (synthRateDials[(size_t) i], n + " " + synthRateNames[i],
                       n + " " + juce::String (synthRateNames[i]) + " control.");
            sliderAttachments.push_back (std::make_unique<SliderAttach> (
                apvts, "synthRate" + juce::String (i), synthRateDials[(size_t) i]));
        }
        setSynthOpen (false);
    }

    prevArrow.setTooltip ("Previous set. Switching sets resets the face card and animation to that set's pair. Left arrow key works too.");
    nextArrow.setTooltip ("Next set. Switching sets resets the face card and animation to that set's pair. Right arrow key works too.");
    prevArrow.onClick = [this] { switchSet (-1); };
    nextArrow.onClick = [this] { switchSet (1); };
    prevArrow.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
    addAndMakeVisible (prevArrow);
    nextArrow.setBufferedToImage (true); // 30 Hz backdrop, see setupDial
    addAndMakeVisible (nextArrow);

    // Open on the current animation state with no crossfade.
    displayedAnim = previousAnim = getChoice ("animState");
    accentNow = stateStyles[displayedAnim].accent;
    secondaryNow = stateStyles[displayedAnim].secondary;
    lookAndFeel.accent = accentNow;
    lookAndFeel.secondary = secondaryNow;
    prevArrow.accent = nextArrow.accent = accentNow;

    // Power-on order: main dials first, then the secondary rows,
    // then rack dials -- the lights chase across the panel.
    {
        int order = 0;
        const int total = numMainDials + numSecondaryDials
                          + 2 * (numRackModules + numSynthModules);
        auto assign = [&] (juce::Slider& d)
        {
            d.getProperties().set ("bootOrder",
                                   (double) order / (double) (total - 1));
            ++order;
        };
        for (auto& d : mainDials) assign (d);
        for (auto& d : secondaryDials) assign (d);
        for (auto& d : rackAmtDials) assign (d);
        for (auto& d : rackRateDials) assign (d);
        for (auto& d : synthAmtDials) assign (d);
        for (auto& d : synthRateDials) assign (d);
    }
    lookAndFeel.bootProgress = 0.0f;
    // Light turning-on sound, synchronised with the illumination
    // (once per processor instance; see PluginProcessor).
    audioProcessor.requestStartupChime();

    // Publish the opening animation frame through the deca swap
    // so the first paint renders a swapped snapshot, not live
    // producer fields.
    publishAnimationFrame();
    acquireAnimationFrame();

    setSize (1100, 700);
    editorOpenMs = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

SpaceMaidAudioProcessorEditor::~SpaceMaidAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SpaceMaidAudioProcessorEditor::setupDial (juce::Slider& s,
                                               const juce::String& name,
                                               const juce::String& tooltip)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                           juce::MathConstants<float>::pi * 2.75f, true);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
    s.setName (name);
    s.setTooltip (tooltip);
    s.setMouseDragSensitivity (220);
    // Shift-drag swaps to velocity mode for fine adjustment.
    s.setVelocityModeParameters (0.35, 1, 0.0, true);
    // Numeric readout under the dial: plain white figures on the
    // panel, no plate and no outline, like a studio hardware label.
    s.setColour (juce::Slider::textBoxTextColourId, inkWhite);
    s.setColour (juce::Slider::textBoxBackgroundColourId,
                 juce::Colours::transparentBlack);
    s.setColour (juce::Slider::textBoxOutlineColourId,
                 juce::Colours::transparentBlack);
    s.setColour (juce::Slider::textBoxHighlightColourId,
                 juce::Colour (0x554dff7a));
    // Catalina lag fix (2026-12-24): the editor repaints at 30 Hz
    // for the living backdrop, and an unbuffered dial re-rasterised
    // its 288 rim arc strokes, gradients and readout on every tick
    // even when its value had not moved. Buffering keeps the exact
    // same paint code and pixels; JUCE blits the cached image until
    // the dial itself is invalidated (value, accent, boot, resize).
    s.setBufferedToImage (true);
    addAndMakeVisible (s);
}

void SpaceMaidAudioProcessorEditor::setupToggle (juce::ToggleButton& b,
                                                 const juce::String& name,
                                                 const juce::String& tooltip)
{
    b.setButtonText (name);
    b.setName (name);
    b.setTooltip (tooltip);
    b.setClickingTogglesState (true);
    b.setBufferedToImage (true); // see setupDial: 30 Hz backdrop
    addAndMakeVisible (b);
}

void SpaceMaidAudioProcessorEditor::setupCombo (juce::ComboBox& box,
                                                const juce::String& tooltip)
{
    box.setTooltip (tooltip);
    box.setJustificationType (juce::Justification::centredLeft);
    box.setBufferedToImage (true); // see setupDial: 30 Hz backdrop
    addAndMakeVisible (box);
}

int SpaceMaidAudioProcessorEditor::getChoice (const char* paramId) const
{
    if (auto* raw = audioProcessor.apvts.getRawParameterValue (paramId))
        return juce::jlimit (0, 2, (int) std::round (raw->load()));
    return 0;
}

void SpaceMaidAudioProcessorEditor::setChoice (const char* paramId, int index)
{
    if (auto* param = audioProcessor.apvts.getParameter (paramId))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) index));
        param->endChangeGesture();
    }
}

bool SpaceMaidAudioProcessorEditor::isUnpaired() const
{
    const int set = getChoice ("setState");
    return getChoice ("faceCard") != set || getChoice ("animState") != set;
}

// The safeguard reset: a set switch lands on that set's own pair,
// whatever mix was showing before. Mixing again afterwards is one
// selector change away.
void SpaceMaidAudioProcessorEditor::switchSet (int direction)
{
    const int next = (getChoice ("setState") + direction + 3) % 3;
    setChoice ("faceCard", next);
    setChoice ("animState", next);
    setChoice ("setState", next);
    setChoice ("cardFlip", 0); // safeguard: new set lands digital side up
    repaint();
}

// Load a factory preset by index and reflect it in the browser.
// The Dry/Wet lock behaviour lives in the processor's load.
void SpaceMaidAudioProcessorEditor::loadPreset (int index)
{
    const int count = audioProcessor.getNumFactoryPresets();
    if (index < 0 || index >= count)
        return;
    presetBox.currentPreset = index;
    presetBox.setSelectedId (index + 1, juce::dontSendNotification);
    audioProcessor.loadFactoryPreset (index);
}

void SpaceMaidAudioProcessorEditor::stepPreset (int direction)
{
    const int count = audioProcessor.getNumFactoryPresets();
    if (count <= 0)
        return;
    const int next = presetBox.currentPreset < 0
                         ? (direction > 0 ? 0 : count - 1)
                         : (presetBox.currentPreset + direction + count) % count;
    loadPreset (next);
}

void SpaceMaidAudioProcessorEditor::setCardFullscreen (bool on)
{
    cardFullscreen = on;
    // Panels hide without losing state: every control keeps its
    // value and attachment, only visibility changes.
    for (auto* child : getChildren())
        child->setVisible (! on);
    if (! on)
        applyDrawerVisibility(); // drawers keep their own state
    grabKeyboardFocus();
    repaint();
}

void SpaceMaidAudioProcessorEditor::setRackOpen (bool open)
{
    rackOpen = open;
    if (open)
    {
        synthOpen = false; // drawers are mutually exclusive views
        colourFromSynth = false;
    }
    applyDrawerVisibility();
    repaint();
}

void SpaceMaidAudioProcessorEditor::setSynthOpen (bool open)
{
    synthOpen = open;
    if (open)
    {
        rackOpen = false; // drawers are mutually exclusive views
        colourFromSynth = true;
    }
    applyDrawerVisibility();
    repaint();
}

// One visibility pass for both drawers. Audio is independent of
// which drawer is showing; opening or switching drawers writes
// no parameter at all.
void SpaceMaidAudioProcessorEditor::applyDrawerVisibility()
{
    const bool anyOpen = rackOpen || synthOpen;
    rackButton.setToggleState (rackOpen, juce::dontSendNotification);
    synthButton.setToggleState (synthOpen, juce::dontSendNotification);
    rackPostToggle.setVisible (rackOpen);
    // The drawer overlays the bottom section: controls under it
    // hide while it is open so nothing paints through the panel,
    // and return exactly as they were on close.
    for (auto& d : secondaryDials) d.setVisible (! anyOpen);
    for (auto& t : featureToggles) t.setVisible (! anyOpen);
    fxTypeBox.setVisible (! anyOpen);
    filterPostToggle.setVisible (! anyOpen);
    fxPostToggle.setVisible (! anyOpen);
    faceCardBox.setVisible (! anyOpen);
    animBox.setVisible (! anyOpen);
    for (int i = 0; i < numRackModules; ++i)
    {
        rackToggles[(size_t) i].setVisible (rackOpen);
        rackAmtDials[(size_t) i].setVisible (rackOpen);
        // Crush (6) is one big Amount knob: no second dial, ever.
        rackRateDials[(size_t) i].setVisible (rackOpen && i != 6);
    }
    for (int i = 0; i < numSynthModules; ++i)
    {
        synthToggles[(size_t) i].setVisible (synthOpen);
        synthAmtDials[(size_t) i].setVisible (synthOpen);
        synthRateDials[(size_t) i].setVisible (synthOpen);
    }
}

// Which rack palette the panel colour switches to: the last
// drawer opened owns it, so closing eases back from the right
// colour. FX is pale gold (index 0), Synth is mint (index 1).
int SpaceMaidAudioProcessorEditor::activeRackStyleIndex() const
{
    return colourFromSynth ? 1 : 0;
}

bool SpaceMaidAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && (rackOpen || synthOpen)
        && ! cardFullscreen)
    {
        setRackOpen (false);
        setSynthOpen (false);
        return true;
    }
    if (key == juce::KeyPress::escapeKey && cardFullscreen)
    {
        setCardFullscreen (false);
        return true;
    }
    if (key.getTextCharacter() == 'f' || key.getTextCharacter() == 'F')
    {
        setCardFullscreen (! cardFullscreen);
        return true;
    }
    if (key == juce::KeyPress::leftKey)
    {
        switchSet (-1);
        return true;
    }
    if (key == juce::KeyPress::rightKey)
    {
        switchSet (1);
        return true;
    }
    return false;
}

void SpaceMaidAudioProcessorEditor::mouseDown (const juce::MouseEvent& event)
{
    grabKeyboardFocus();
    const auto pos = event.getPosition();
    if (cardFullscreen)
    {
        const auto area = getLocalBounds();
        const int closeSize = 52;
        if (juce::Rectangle<int> (area.getRight() - closeSize - 14, 14,
                                  closeSize, closeSize).contains (pos))
        {
            setCardFullscreen (false);
            return;
        }
        if (juce::Rectangle<int> (0, area.getCentreY() - 60, 64, 120)
                .contains (pos))
        {
            switchSet (-1);
            return;
        }
        if (juce::Rectangle<int> (area.getRight() - 64,
                                  area.getCentreY() - 60, 64, 120)
                .contains (pos))
        {
            switchSet (1);
            return;
        }
        // Clicking the full-screen card flips it, same as panel size.
        setChoice ("cardFlip", getChoice ("cardFlip") > 0 ? 0 : 1);
        return;
    }
    // Expand square above the card, in line with its right edge,
    // clear of the title and the card art: full-screen play.
    if (expandBounds.contains (pos))
    {
        setCardFullscreen (true);
        return;
    }
    // Clicks inside an open rack drawer are swallowed here so
    // they can never fall through to the reverb face card
    // underneath the drawer.
    if ((rackOpen || synthOpen) && rackBounds.contains (pos))
        return;
    // Clicking the face card flips it between its V2 live face
    // (normal) and its exact V1 art, live with its original effects (analog side).
    if (cardBounds.contains (pos))
        setChoice ("cardFlip", getChoice ("cardFlip") > 0 ? 0 : 1);
}

//==============================================================================


// Deca swap publication (Gary gate, 2026-12-25). The timer fills
// a decoupled slot from its producer fields and publishes it with
// one atomic index swap; painting acquires the newest frame and
// renders only from that snapshot. See spacemaid::DecaSwap in
// PluginEditor.h for why this cannot halt playback: the audio
// thread is not a party to this mechanism in either direction.
void SpaceMaidAudioProcessorEditor::publishAnimationFrame()
{
    auto& f = decaSwap.writeSlot();
    f.seq = ++decaSeq;
    f.phase = phase;
    f.bootProgress = lookAndFeel.bootProgress;
    f.drySmooth = drySmooth;
    f.wetSmooth = wetSmooth;
    f.tailSmooth = tailSmooth;
    f.spaceSmooth = spaceSmooth;
    f.bands = bandSmooth;
    f.crowd = crowdSmooth;
    f.cut = cutSmooth;
    f.animFade = animFade;
    f.flipPhase = flipPhase;
    f.chaosProgress = chaosProgress;
    f.rackBlend = rackBlend;
    f.displayedAnim = displayedAnim;
    f.previousAnim = previousAnim;
    f.accentARGB = accentNow.getARGB();
    f.secondaryARGB = secondaryNow.getARGB();
    f.tailSeq = f.seq;
    decaSwap.publish();
}

void SpaceMaidAudioProcessorEditor::acquireAnimationFrame()
{
    spacemaid::AnimationFrame fresh;
    if (decaSwap.acquire (fresh))
    {
        renderFrame = fresh;
        haveRenderFrame = true;
    }
    if (haveRenderFrame)
    {
        // Child dials/arrows paint between paint() and
        // paintOverChildren() through the look-and-feel; sync it
        // from the acquired snapshot so they too render the
        // swapped frame, never the timer's live fields. A
        // child-only repaint between editor paints reuses the
        // last acquired snapshot, which is coherent by
        // construction.
        lookAndFeel.bootProgress = renderFrame.bootProgress;
        lookAndFeel.accent = juce::Colour (renderFrame.accentARGB);
        lookAndFeel.secondary = juce::Colour (renderFrame.secondaryARGB);
        prevArrow.accent = nextArrow.accent = lookAndFeel.accent;
    }
}

void SpaceMaidAudioProcessorEditor::timerCallback()
{
    // Wall-clock phase (2026-12-24 power-on lag fix): advancing
    // phase by 1/30 per callback made every timed sequence run
    // in slow motion whenever a frame overran the budget --
    // during boot, frames measured ~59 ms on the proxy
    // renderer, so the 2.4 s power-on stretched toward 4 s and
    // fell behind the real-time startup chime. Phase is now
    // elapsed real seconds; dt is the real tick interval,
    // clamped so a host stall cannot jump the animations.
    const double prevPhase = phase;
    phase = (juce::Time::getMillisecondCounterHiRes()
             - editorOpenMs) / 1000.0;
    const float dt = (float) juce::jlimit (0.0, 0.1, phase - prevPhase);

    // Power-on sequence (gentler, Gary 2026-12-23): the panel
    // sits non-lit for ~0.3 s, then illumination eases in over
    // ~2.1 s like a screen coming on, synchronised with the
    // startup chime swell. Dials are children, so repaint them
    // explicitly while it runs.
    if (lookAndFeel.bootProgress < 1.0f)
    {
        const float x = clamp01 ((float) ((phase - 0.30) / 2.1));
        lookAndFeel.bootProgress = x * x * (3.0f - 2.0f * x);
        // Repaint only dials whose own illumination actually
        // changed this tick. Dials already settled (bootLocal 1)
        // or not yet started (bootLocal 0) are static; repainting
        // them anyway forced a full re-raster of every dial on
        // every boot tick. The lifting veil in paintOverChildren
        // still reveals the not-yet-started dials.
        const float bootNow = lookAndFeel.bootProgress;
        const float bootPrev = prevBootProgress;
        prevBootProgress = bootNow;
        auto repaintVisible = [bootNow, bootPrev] (auto& dials)
        {
            for (auto& d : dials)
            {
                if (! d.isVisible())
                    continue;
                const float order = (float) (double) d.getProperties()
                                        .getWithDefault ("bootOrder", 0.0);
                const float localNow  = clamp01 ((bootNow  - order * 0.45f) / 0.55f);
                const float localPrev = clamp01 ((bootPrev - order * 0.45f) / 0.55f);
                if (localNow != localPrev)
                    d.repaint();
            }
        };
        repaintVisible (mainDials);
        repaintVisible (secondaryDials);
        repaintVisible (rackAmtDials);
        repaintVisible (rackRateDials);
        repaintVisible (synthAmtDials);
        repaintVisible (synthRateDials);
    }

    // Pull the latest visual frame. If the processor has nothing
    // new (silence, bypass), targets decay toward rest and the
    // idle motion carries the animation on its own.
    SpaceMaidAudioProcessor::VisualState visual;
    if (audioProcessor.getVisualState (visual)
        && (! haveVisual || visual.seq != lastVisualSeq))
    {
        haveVisual = true;
        lastVisualSeq = visual.seq;
        drySmooth  = smoothToward (drySmooth,  clamp01 (visual.dryLevel));
        wetSmooth  = smoothToward (wetSmooth,  clamp01 (visual.wetLevel));
        tailSmooth = smoothToward (tailSmooth, clamp01 (visual.tailEnergy));
        for (int i = 0; i < 24; ++i)
            bandSmooth[(size_t) i] = smoothToward (bandSmooth[(size_t) i],
                                                   clamp01 (visual.bands[i]));
        for (int i = 0; i < 8; ++i)
        {
            crowdSmooth[(size_t) i] = smoothToward (crowdSmooth[(size_t) i],
                                                    clamp01 (visual.bandCrowd[i]));
            cutSmooth[(size_t) i] = smoothToward (cutSmooth[(size_t) i],
                                                  clamp01 (visual.bandCutDb[i] / 7.0f));
        }
        spaceSmooth = smoothToward (spaceSmooth, clamp01 (visual.spaceAmount));
    }
    else
    {
        drySmooth  = smoothToward (drySmooth, 0.0f);
        wetSmooth  = smoothToward (wetSmooth, 0.0f);
        tailSmooth = smoothToward (tailSmooth, 0.0f);
        for (auto& band : bandSmooth)
            band = smoothToward (band, 0.0f);
        for (auto& v : crowdSmooth) v = smoothToward (v, 0.0f);
        for (auto& v : cutSmooth) v = smoothToward (v, 0.0f);
        spaceSmooth = smoothToward (spaceSmooth, 0.0f);
    }

    // Crossfade the full-screen animation when animState changes,
    // whether from a selector, a set switch or host automation.
    const int wantedAnim = getChoice ("animState");
    if (wantedAnim != displayedAnim && animFade >= 1.0f)
    {
        previousAnim = displayedAnim;
        displayedAnim = wantedAnim;
        animFade = 0.0f;
    }
    if (animFade < 1.0f)
        animFade = juce::jmin (1.0f, animFade + dt / 0.6f);

    // Clean Chaos grid activation follows the source contract:
    // audio presence activates the ordered grid into the
    // constellation, sustained silence deactivates it back to the
    // grid. Hysteresis plus a quiet hold stop note gaps flickering
    // the phase; the eased progress itself is the source timing.
    {
        const float level = juce::jmax (drySmooth,
                                        juce::jmax (wetSmooth, tailSmooth));
        float wanted = chaosTarget;
        if (level > 0.08f)
        {
            wanted = 1.0f;
            chaosQuietSince = -1.0;
        }
        else if (level < 0.09f)
        {
            if (chaosQuietSince < 0.0)
                chaosQuietSince = phase;
            else if (phase - chaosQuietSince > 0.5)
                wanted = 0.0f;
        }
        else
            chaosQuietSince = -1.0;

        if (wanted != chaosTarget)
        {
            chaosFrom = chaosProgress;
            chaosTarget = wanted;
            chaosStart = phase;
            chaosDuration = 0.560 + 0.520 * std::fabs (chaosTarget - chaosFrom);
        }
        const double t = juce::jlimit (0.0, 1.0,
                                       (phase - chaosStart) / chaosDuration);
        const double eased = t < 0.5 ? 2.0 * t * t
                                     : 1.0 - std::pow (-2.0 * t + 2.0, 2.0) / 2.0;
        chaosProgress = chaosFrom
                        + (chaosTarget - chaosFrom) * (float) eased;
    }

    // Card flip animation: 0.9 s turn between the V2 live face
    // (normal) and the exact V1 art live with its original effects (analog side).
    {
        const float target = getChoice ("cardFlip") > 0 ? 1.0f : 0.0f;
        const float step = dt / 0.9f;
        flipPhase = target > flipPhase ? juce::jmin (target, flipPhase + step)
                                       : juce::jmax (target, flipPhase - step);
    }

    // Rack colour blend: eases in while the drawer is open and
    // back out on close, so the backdrop travels with the accent.
    {
        const float target = (rackOpen || synthOpen) ? 1.0f : 0.0f;
        const float step = dt / 0.4f;
        rackBlend = target > rackBlend ? juce::jmin (target, rackBlend + step)
                                       : juce::jmax (target, rackBlend - step);
    }

    // Ease the accent toward its colour so the dials and arrows
    // travel with the crossfade. While a rack drawer is open the
    // target is that rack's colour (FX gold, Synth mint), so the
    // whole panel switches to the rack; closing it eases back to
    // the animation state's colour. Colour only, no state writes.
    const auto& rackStyle = rackStyles[activeRackStyleIndex()];
    const bool drawerOpen = rackOpen || synthOpen;
    const auto targetAccent = drawerOpen ? rackStyle.accent
                                         : stateStyles[displayedAnim].accent;
    const auto targetSecondary = drawerOpen ? rackStyle.secondary
                                            : stateStyles[displayedAnim].secondary;
    // Snap the last few steps: repeated integer interpolation
    // stalls a few counts short of the target, and the panel
    // colour must land exactly on the rack/state colour.
    const float colourEase = 1.0f - std::pow (0.86f, dt * 30.0f);
    auto easeColour = [colourEase] (juce::Colour from, juce::Colour target)
    {
        const auto stepped = from.interpolatedWith (target, colourEase);
        const int dist = std::abs ((int) stepped.getRed()   - (int) target.getRed())
                       + std::abs ((int) stepped.getGreen() - (int) target.getGreen())
                       + std::abs ((int) stepped.getBlue()  - (int) target.getBlue());
        return dist <= 24 ? target : stepped;
    };
    const auto eased = easeColour (accentNow, targetAccent);
    const auto easedSecondary = easeColour (secondaryNow, targetSecondary);
    if (eased != accentNow || easedSecondary != secondaryNow)
    {
        accentNow = eased;
        secondaryNow = easedSecondary;
        lookAndFeel.accent = accentNow;
        lookAndFeel.secondary = secondaryNow;
        prevArrow.accent = nextArrow.accent = accentNow;
        const bool settled = accentNow == targetAccent
                             && secondaryNow == targetSecondary;
        auto refreshDial = [this, settled] (juce::Slider& dial)
        {
            if (settled)
            {
                dial.setColour (juce::Slider::textBoxOutlineColourId,
                                juce::Colours::transparentBlack);
                dial.setColour (juce::Slider::textBoxHighlightColourId,
                                accentNow.withAlpha (0.35f));
            }
            if (dial.isVisible())
                dial.repaint();
        };
        for (auto& dial : mainDials)
            refreshDial (dial);
        for (auto& dial : secondaryDials)
            refreshDial (dial);
        for (auto& dial : rackAmtDials)
            refreshDial (dial);
        for (auto& dial : rackRateDials)
            refreshDial (dial);
        for (auto& dial : synthAmtDials)
            refreshDial (dial);
        for (auto& dial : synthRateDials)
            refreshDial (dial);
        // Every other accent-dependent child: buffered now, so an
        // explicit repaint is what carries the new accent into
        // toggles, selectors and plate buttons.
        auto repaintVisible = [] (juce::Component& c)
        {
            if (c.isVisible())
                c.repaint();
        };
        repaintVisible (prevArrow);
        repaintVisible (nextArrow);
        repaintVisible (presetPrevButton);
        repaintVisible (presetNextButton);
        repaintVisible (rackButton);
        repaintVisible (synthButton);
        repaintVisible (modeBox);
        repaintVisible (fxTypeBox);
        repaintVisible (faceCardBox);
        repaintVisible (animBox);
        repaintVisible (presetBox);
        repaintVisible (lockToggle);
        repaintVisible (fxPostToggle);
        repaintVisible (filterPostToggle);
        repaintVisible (rackPostToggle);
        for (auto& t : featureToggles) repaintVisible (t);
        for (auto& t : rackToggles)    repaintVisible (t);
        for (auto& t : synthToggles)   repaintVisible (t);
    }

    prevArrow.tickLift();
    nextArrow.tickLift();
    // Publish this tick's animation frame through the deca swap;
    // the repaint below acquires it and renders only the snapshot.
    publishAnimationFrame();
    // The animation is the whole screen, so the whole editor
    // repaints each tick; children repaint over it in order.
    repaint();
}

void SpaceMaidAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / 1100.0f;
    uiScale = s;
    lookAndFeel.scale = s;
    prevArrow.scale = nextArrow.scale = s;
    presetBox.scale = s;

    auto area = getLocalBounds();
    const int margin = (int) std::round (18.0f * s);

    headerBounds = area.removeFromTop ((int) std::round (64.0f * s));
    auto body = area.reduced (margin, 0);
    body.removeFromTop ((int) std::round (6.0f * s));

    // Bottom secondary panel first so the hero row gets the rest.
    bottomPanelBounds = body.removeFromBottom ((int) std::round (184.0f * s));
    body.removeFromBottom ((int) std::round (10.0f * s));

    // Hero row: arrow, face card, arrow, main panel. Selectors sit
    // under the card inside the same column width. The arrow slots
    // are wider than the arrows themselves, so each arrow stands
    // clear of the card edge instead of touching it.
    const int arrowSlotW = (int) std::round (58.0f * s);
    const int arrowW = (int) std::round (42.0f * s);
    const int cardW = (int) std::round (232.0f * s);
    const int selectorH = (int) std::round (90.0f * s);

    auto heroRow = body;
    auto cardColumn = heroRow.removeFromLeft (arrowSlotW + cardW + arrowSlotW);
    heroRow.removeFromLeft ((int) std::round (12.0f * s));
    mainPanelBounds = heroRow;

    selectorBounds = cardColumn.removeFromBottom (selectorH);
    cardBounds = cardColumn.withSizeKeepingCentre (
        cardW, juce::jmin (cardColumn.getHeight(),
                           (int) std::round (330.0f * s)));

    const int arrowH = (int) std::round (64.0f * s);
    // Frame carries transparent headroom (framePad*) around the
    // original arrowW x arrowH rectangle so the hover lift is not
    // clipped at the top; the rectangle itself stays exactly where
    // it was, centred on the card.
    const int arrowFrameW = arrowW + (int) std::round (2.0f * SpaceMaidArrowButton::framePadX * s);
    const int arrowFrameH = arrowH + (int) std::round ((SpaceMaidArrowButton::framePadTop
                                                         + SpaceMaidArrowButton::framePadBottom) * s);
    const int arrowFrameCentreY = cardBounds.getCentreY()
        + (int) std::round ((SpaceMaidArrowButton::framePadBottom
                             - SpaceMaidArrowButton::framePadTop) * 0.5f * s);
    prevArrow.setBounds (juce::Rectangle<int> (arrowFrameW, arrowFrameH)
                             .withCentre ({ cardColumn.getX() + arrowSlotW / 2,
                                            arrowFrameCentreY }));
    nextArrow.setBounds (juce::Rectangle<int> (arrowFrameW, arrowFrameH)
                             .withCentre ({ cardColumn.getRight() - arrowSlotW / 2,
                                            arrowFrameCentreY }));

    // Full-screen expand square above the card, its right edge in
    // line with the card's right edge, clear of the title on its
    // left and clear of the card art below it, so the cards
    // themselves stay exactly as the tutorial video shows.
    {
        const int expandSize = (int) std::round (34.0f * s);
        expandBounds = juce::Rectangle<int> (
            cardBounds.getRight() - expandSize,
            cardBounds.getY() - expandSize - (int) std::round (8.0f * s),
            expandSize, expandSize);
    }

    // Header controls: mode and preset selectors right of the
    // wordmark, labels painted above them in paintHeader.
    {
        auto header = headerBounds.reduced (margin, 0);
        header.removeFromLeft ((int) std::round (300.0f * s));
        const int comboY = header.getY() + (int) std::round (26.0f * s);
        const int comboH = (int) std::round (30.0f * s);
        modeBox.setBounds (header.getX(), comboY,
                           (int) std::round (190.0f * s), comboH);
        rackButton.setBounds (header.getX() + (int) std::round (202.0f * s),
                              comboY, (int) std::round (104.0f * s), comboH);
        synthButton.setBounds (header.getX() + (int) std::round (314.0f * s),
                               comboY, (int) std::round (128.0f * s), comboH);
        // Preset browser: step arrow, dropdown, step arrow.
        const int stepW = (int) std::round (28.0f * s);
        const int gap = (int) std::round (6.0f * s);
        const int presetW = (int) std::round (238.0f * s);
        const int clusterX = header.getRight() - (stepW * 2 + gap * 2 + presetW);
        presetPrevButton.setBounds (clusterX, comboY, stepW, comboH);
        presetBox.setBounds (clusterX + stepW + gap, comboY, presetW, comboH);
        presetNextButton.setBounds (clusterX + stepW + gap + presetW + gap,
                                    comboY, stepW, comboH);
    }

    // Face card / animation selectors under the card.
    {
        auto selectors = selectorBounds.withX (cardBounds.getX())
                             .withWidth (cardBounds.getWidth());
        const int labelH = (int) std::round (15.0f * s);
        const int comboH = (int) std::round (26.0f * s);
        auto faceRow = selectors.removeFromTop (labelH + comboH);
        faceRow.removeFromTop (labelH);
        faceCardBox.setBounds (faceRow);
        selectors.removeFromTop ((int) std::round (4.0f * s));
        auto animRow = selectors.removeFromTop (labelH + comboH);
        animRow.removeFromTop (labelH);
        animBox.setBounds (animRow);
    }

    dialCells.clear();

    // Main panel: big Dry/Wet with its lock, then Decay, Size,
    // Pre-delay and Damping in a row; meters and set readout below.
    {
        auto panel = mainPanelBounds.reduced ((int) std::round (16.0f * s),
                                              (int) std::round (12.0f * s));
        meterBounds = panel.removeFromBottom ((int) std::round (104.0f * s));
        toggleRowBounds = panel.removeFromBottom ((int) std::round (38.0f * s));
        {
            auto row = toggleRowBounds.reduced (0, (int) std::round (3.0f * s));
            const int gap = (int) std::round (5.0f * s);
            const int cellW = (row.getWidth() - gap * (numFeatureToggles - 1))
                              / numFeatureToggles;
            for (int i = 0; i < numFeatureToggles; ++i)
            {
                featureToggles[(size_t) i].setBounds (row.removeFromLeft (cellW));
                row.removeFromLeft (gap);
            }
        }
        const int labelH = (int) std::round (18.0f * s);

        auto bigCell = panel.removeFromLeft ((int) std::round (196.0f * s));
        dialCells.push_back ({ bigCell, mainDialDefs[0].label, 0 });
        auto bigDial = bigCell.withTrimmedTop (labelH);
        lockToggle.setBounds (bigDial.removeFromBottom ((int) std::round (30.0f * s))
                                  .reduced ((int) std::round (34.0f * s), 0));
        mainDials[0].setBounds (bigDial);
        mainDials[0].setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                      (int) std::round (94.0f * s),
                                      (int) std::round (22.0f * s));

        const int cellW = panel.getWidth() / 4;
        for (int i = 1; i < numMainDials; ++i)
        {
            auto cell = panel.removeFromLeft (cellW);
            dialCells.push_back ({ cell, mainDialDefs[i].label, 1 });
            auto dialArea = cell.withTrimmedTop (labelH)
                                .withSizeKeepingCentre (
                                    juce::jmin (cell.getWidth(),
                                                (int) std::round (138.0f * s)),
                                    juce::jmin (cell.getHeight() - labelH,
                                                (int) std::round (168.0f * s)));
            mainDials[(size_t) i].setBounds (dialArea);
            mainDials[(size_t) i].setTextBoxStyle (
                juce::Slider::TextBoxBelow, false,
                (int) std::round (82.0f * s), (int) std::round (20.0f * s));
        }
    }

    // Bottom panel: two rows of small dials with the FX selector
    // and post toggles closing each row.
    {
        auto panel = bottomPanelBounds.reduced ((int) std::round (14.0f * s),
                                                (int) std::round (8.0f * s));
        const int rowH = panel.getHeight() / 2;
        const int labelH = (int) std::round (15.0f * s);
        const int cellW = panel.getWidth() / 9;

        for (int row = 0; row < 2; ++row)
        {
            auto rowArea = panel.removeFromTop (rowH);
            const int firstDial = row == 0 ? 0 : 8;
            const int dialCount = row == 0 ? 8 : 7;
            for (int i = 0; i < dialCount; ++i)
            {
                auto cell = rowArea.removeFromLeft (cellW);
                const int dialIndex = firstDial + i;
                dialCells.push_back ({ cell, secondaryDialDefs[dialIndex].label, 2 });
                auto dialArea = cell.withTrimmedTop (labelH)
                                    .withSizeKeepingCentre (
                                        juce::jmin (cell.getWidth(),
                                                    (int) std::round (84.0f * s)),
                                        cell.getHeight() - labelH);
                secondaryDials[(size_t) dialIndex].setBounds (dialArea);
                secondaryDials[(size_t) dialIndex].setTextBoxStyle (
                    juce::Slider::TextBoxBelow, false,
                    (int) std::round (70.0f * s),
                    (int) std::round (17.0f * s));
            }

            if (row == 0)
            {
                auto cell = rowArea;
                dialCells.push_back ({ cell, "FX TYPE", 2 });
                fxTypeBox.setBounds (cell.withTrimmedTop (labelH)
                                         .withSizeKeepingCentre (
                                             cell.getWidth(),
                                             (int) std::round (30.0f * s)));
            }
            else
            {
                auto filterCell = rowArea.removeFromLeft (cellW);
                filterPostToggle.setBounds (
                    filterCell.withSizeKeepingCentre (
                        filterCell.getWidth() - (int) std::round (8.0f * s),
                        (int) std::round (32.0f * s)));
                fxPostToggle.setBounds (
                    rowArea.withSizeKeepingCentre (
                        rowArea.getWidth() - (int) std::round (8.0f * s),
                        (int) std::round (32.0f * s)));
            }
        }
    }

    // FX rack drawer: overlays the bottom panel and the foot of
    // the hero row when open. Eight module strips left to right,
    // Rack Post closing the header row.
    {
        const int rackH = (int) std::round (308.0f * s);
        rackBounds = juce::Rectangle<int> (margin, getHeight() - margin - rackH,
                                          getWidth() - margin * 2, rackH);
        auto panel = rackBounds.reduced ((int) std::round (14.0f * s),
                                         (int) std::round (10.0f * s));
        // No card column (Gary, 2026-12-23): the eight module
        // strips use the full drawer width.
        auto head = panel.removeFromTop ((int) std::round (34.0f * s));
        rackPostToggle.setBounds (
            head.removeFromRight ((int) std::round (130.0f * s))
                .withSizeKeepingCentre ((int) std::round (122.0f * s),
                                        (int) std::round (30.0f * s)));
        const int gap = (int) std::round (8.0f * s);
        const int cellW = (panel.getWidth() - gap * (numRackModules - 1))
                          / numRackModules;
        // FX drawer columns left to right, Crush control LAST
        // (Gary, 2026-12-23). This is presentation only: the DSP
        // signal point stays at the exact approved Auto-protected
        // position before Ring, because moving Crush after Ring
        // changed the approved sound. Internal indices are
        // unchanged (6 = Crush, 7 = Ring) so sessions and presets
        // keep their meaning. The Synth drawer keeps its own
        // straight order in the same geometry.
        const int fxOrder[numRackModules] = { 0, 1, 2, 3, 4, 5, 7, 6 };
        for (int col = 0; col < numRackModules; ++col)
        {
            const int i = col;                 // synth module
            const int fx = fxOrder[col];       // FX module in this column
            auto cell = panel.removeFromLeft (cellW);
            panel.removeFromLeft (gap);
            const auto toggleBounds =
                cell.removeFromTop ((int) std::round (34.0f * s));
            cell.removeFromTop ((int) std::round (16.0f * s)); // AMOUNT label
            auto amtArea = cell.removeFromTop ((int) std::round (104.0f * s));
            const auto amtBounds = amtArea.withSizeKeepingCentre (
                juce::jmin (cellW, (int) std::round (92.0f * s)), amtArea.getHeight());
            cell.removeFromTop ((int) std::round (14.0f * s)); // RATE label
            const auto rateBounds = cell.withSizeKeepingCentre (
                juce::jmin (cellW, (int) std::round (92.0f * s)), cell.getHeight());
            // Crush: one BIG Amount knob filling the whole strip
            // where the two dials used to sit, no second knob.
            const auto crushBounds = juce::Rectangle<int> (
                toggleBounds.getX(), amtArea.getY(), cellW,
                rateBounds.getBottom() - amtArea.getY());
            rackToggles[(size_t) fx].setBounds (toggleBounds);
            synthToggles[(size_t) i].setBounds (toggleBounds);
            rackAmtDials[(size_t) fx].setBounds (fx == 6 ? crushBounds : amtBounds);
            synthAmtDials[(size_t) i].setBounds (amtBounds);
            rackRateDials[(size_t) fx].setBounds (rateBounds);
            synthRateDials[(size_t) i].setBounds (rateBounds);
            for (auto* dial : { &rackAmtDials[(size_t) fx],
                                &synthAmtDials[(size_t) i],
                                &rackRateDials[(size_t) fx],
                                &synthRateDials[(size_t) i] })
                dial->setTextBoxStyle (juce::Slider::TextBoxBelow, false,
                                       (int) std::round (70.0f * s),
                                       (int) std::round (17.0f * s));
        }
    }
}

//==============================================================================
// Painting. The animation is the whole screen; panels, the face
// card and labels float over it, and the controls (children) paint
// last. Idle motion never stops: every state drifts slowly in
// silence, and the audio only feeds brightness, size and energy.

void SpaceMaidAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Deca swap: render only the newest published animation
    // snapshot. If the timer has not published since the last
    // paint, the previous snapshot is rendered again unchanged.
    acquireAnimationFrame();
    if (cardFullscreen)
    {
        paintCardFullscreen (g);
        return;
    }
    // Void backdrop, crossfading with the animation state.
    // While a rack drawer is open the backdrop colour switches
    // to the rack colour too: void, glow and starfield blend by
    // rack blend.
    const auto& rackStyle = rackStyles[activeRackStyleIndex()];
    auto paintVoid = [&] (int state, float alpha)
    {
        const auto& style = stateStyles[state];
        const auto voidTop = style.voidTop.interpolatedWith (rackStyle.voidTop, renderFrame.rackBlend);
        const auto voidBottom = style.voidBottom.interpolatedWith (rackStyle.voidBottom, renderFrame.rackBlend);
        const auto glowColour = style.accent.interpolatedWith (rackStyle.accent, renderFrame.rackBlend);
        // Slow breathing glow behind the face card.
        const auto centre = cardBounds.getCentre().toFloat();
        const float glowR = (float) juce::jmax (getWidth(), getHeight())
                            * (0.42f + 0.05f * renderFrame.tailSmooth
                               + 0.02f * std::sin ((float) renderFrame.phase * 0.4f));
        const bool steadyBlend = renderFrame.rackBlend <= 0.0f || renderFrame.rackBlend >= 1.0f;
        if (! steadyBlend)
        {
            juce::ColourGradient voidGrad (voidTop.withAlpha (alpha),
                                           (float) getWidth() * 0.22f, 0.0f,
                                           voidBottom.withAlpha (alpha),
                                           (float) getWidth() * 0.75f, (float) getHeight(),
                                           false);
            g.setGradientFill (voidGrad);
            g.fillAll();
            juce::ColourGradient glow (glowColour.withAlpha (alpha * (0.10f + 0.13f * renderFrame.tailSmooth)),
                                       centre.x, centre.y,
                                       glowColour.withAlpha (0.0f),
                                       centre.x + glowR, centre.y, true);
            g.setGradientFill (glow);
            g.fillRect (getLocalBounds());
            return;
        }
        // Steady blend: blit the cached gradient rasters. The
        // void cache is the exact linear gradient at alpha 1,
        // drawn with the crossfade alpha as opacity; the glow
        // cache is the radial gradient at its maximum alpha,
        // scaled to the live breathing radius with opacity
        // carrying the live tail-driven alpha.
        if (backdropCacheWidth != getWidth()
            || backdropCacheHeight != getHeight())
        {
            backdropCacheWidth = getWidth();
            backdropCacheHeight = getHeight();
            for (auto& row : voidCache) for (auto& im : row) im = {};
            for (auto& row : glowCache) for (auto& im : row) im = {};
        }
        const int rackIdx = renderFrame.rackBlend >= 1.0f ? 1 : 0;
        auto& voidImg = voidCache[rackIdx][state];
        auto& glowImg = glowCache[rackIdx][state];
        if (voidImg.isNull())
        {
            voidImg = juce::Image (juce::Image::RGB,
                                   getWidth(), getHeight(), false);
            juce::Graphics cg (voidImg);
            juce::ColourGradient voidGrad (voidTop,
                                           (float) getWidth() * 0.22f, 0.0f,
                                           voidBottom,
                                           (float) getWidth() * 0.75f, (float) getHeight(),
                                           false);
            cg.setGradientFill (voidGrad);
            cg.fillAll();
        }
        const int glowD = juce::jmax (2, (int) std::round (
            (float) juce::jmax (getWidth(), getHeight()) * 0.94f));
        if (glowImg.isNull())
        {
            glowImg = juce::Image (juce::Image::ARGB, glowD, glowD, true);
            juce::Graphics cg (glowImg);
            juce::ColourGradient glow (glowColour.withAlpha (0.23f),
                                       glowD * 0.5f, glowD * 0.5f,
                                       glowColour.withAlpha (0.0f),
                                       (float) glowD, glowD * 0.5f, true);
            cg.setGradientFill (glow);
            cg.fillAll();
        }
        g.setOpacity (alpha);
        g.drawImageAt (voidImg, 0, 0);
        g.setOpacity (alpha * (0.10f + 0.13f * renderFrame.tailSmooth) / 0.23f);
        g.drawImage (glowImg,
                     (int) std::round (centre.x - glowR),
                     (int) std::round (centre.y - glowR),
                     (int) std::round (glowR * 2.0f),
                     (int) std::round (glowR * 2.0f),
                     0, 0, glowD, glowD);
        g.setOpacity (1.0f);
    };

    // Crossfade previous -> displayed, then stay on displayed:
    // painting the previous animation unconditionally left the backdrop on
    // the old card's void colour forever after the fade finished
    // (green Nekral void under the Leylines card).
    paintVoid (renderFrame.animFade < 1.0f ? renderFrame.previousAnim : renderFrame.displayedAnim, 1.0f);
    if (renderFrame.animFade < 1.0f)
        paintVoid (renderFrame.displayedAnim, renderFrame.animFade);

    // Starfield shared by all three states.
    {
        const auto tint = stateStyles[renderFrame.displayedAnim].secondary
                              .interpolatedWith (rackStyle.secondary, renderFrame.rackBlend);
        for (const auto& star : stars)
        {
            const float twinkle = 0.5f + 0.5f * std::sin (
                (float) renderFrame.phase * 0.7f + star.seed);
            const float a = 0.08f + 0.3f * twinkle
                            + 0.25f * renderFrame.bands[(size_t) ((int) (star.seed * 10.0f) % 24)];
            g.setColour (tint.withAlpha (clamp01 (a) * 0.8f));
            const float r = star.size * uiScale;
            g.fillEllipse (star.x * (float) getWidth() - r,
                           star.y * (float) getHeight() - r, r * 2.0f, r * 2.0f);
        }
    }

    if (renderFrame.animFade < 1.0f)
        paintAnimationState (g, renderFrame.previousAnim, 1.0f - renderFrame.animFade);
    paintAnimationState (g, renderFrame.displayedAnim, renderFrame.animFade);

    paintPanelsAndLabels (g);
    paintFaceCard (g);
    // Expand square above the card, in line with its right edge,
    // clear of the title and the card art: full-screen card play.
    {
        const auto box = expandBounds.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (box, 7.0f * uiScale);
        g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (0.95f));
        g.drawRoundedRectangle (box, 7.0f * uiScale, 1.4f * uiScale);
        const float m = 9.0f * uiScale, l = 8.0f * uiScale;
        const float x0 = box.getX() + m, x1 = box.getRight() - m;
        const float y0 = box.getY() + m, y1 = box.getBottom() - m;
        for (auto [cx, cy, dx, dy] : { std::tuple { x0, y0, 1.0f, 1.0f },
                                       { x1, y0, -1.0f, 1.0f },
                                       { x0, y1, 1.0f, -1.0f },
                                       { x1, y1, -1.0f, -1.0f } })
        {
            g.drawLine (cx, cy, cx + dx * l, cy, 2.2f * uiScale);
            g.drawLine (cx, cy, cx, cy + dy * l, 2.2f * uiScale);
        }
    }
    paintHeader (g);
    paintMeters (g);
    if (rackOpen)
        paintRack (g);
    if (synthOpen)
        paintSynthRack (g);

    // Version footer.
    g.setColour (inkSoft.withAlpha (0.75f));
    g.setFont (font (10.5f * uiScale, true));
    g.drawText (spaced ("SPACEMAID 1.0.2 ALPHA"),
                getLocalBounds().reduced ((int) std::round (18.0f * uiScale), 0)
                    .removeFromBottom ((int) std::round (16.0f * uiScale)),
                juce::Justification::bottomRight, false);
}

// Screen power-on over the whole panel (gentler, Gary
// 2026-12-23): a dark veil makes the panel read non-lit first,
// then lifts as the dial lines, lights and glows ease on, with
// a soft accent bloom and one faint scan band travelling down
// like a screen coming on. Gone entirely once bootProgress
// reaches 1, so the settled panel is pixel-identical to the
// approved panel.
void SpaceMaidAudioProcessorEditor::paintOverChildren (juce::Graphics& g)
{
    acquireAnimationFrame();
    const float boot = renderFrame.bootProgress;
    if (boot >= 1.0f || cardFullscreen)
        return;
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.80f * (1.0f - boot))); // boot dimmer veil
    g.fillRect (bounds);
    const float swell = std::sin (juce::MathConstants<float>::pi
                                  * clamp01 (boot / 0.9f));
    // Bloom and scan gradients are cached images, rebuilt only
    // on size/accent change and blitted with swell as opacity.
    // Filling two gradients over the whole panel on every boot
    // tick cost ~13 ms of the ~59 ms boot frame on the proxy
    // renderer; the cached blits carry the identical gradient
    // raster. The veil above stays a plain fill.
    const int bandH = juce::jmax (1, (int) std::round (90.0f * uiScale));
    if (bootOverlayWidth != getWidth()
        || bootOverlayHeight != getHeight()
        || bootOverlayAccent != juce::Colour (renderFrame.accentARGB).getARGB()
        || bootBloomImage.isNull() || bootScanImage.isNull())
    {
        bootOverlayWidth = getWidth();
        bootOverlayHeight = getHeight();
        bootOverlayAccent = juce::Colour (renderFrame.accentARGB).getARGB();
        bootBloomImage = juce::Image (juce::Image::ARGB,
                                      getWidth(), getHeight(), true);
        {
            juce::Graphics cg (bootBloomImage);
            juce::ColourGradient bloom (
                juce::Colour (renderFrame.accentARGB).withAlpha (0.038f), // boot dimmer bloom
                bounds.getCentreX(), bounds.getCentreY(),
                juce::Colour (renderFrame.accentARGB).withAlpha (0.0f),
                bounds.getRight(), bounds.getBottom(), true);
            cg.setGradientFill (bloom);
            cg.fillRect (bounds);
        }
        bootScanImage = juce::Image (juce::Image::ARGB,
                                     getWidth(), bandH * 2, true);
        {
            juce::Graphics cg (bootScanImage);
            juce::ColourGradient scan (
                juce::Colour (renderFrame.accentARGB).withAlpha (0.0f), 0.0f, 0.0f,
                juce::Colour (renderFrame.accentARGB).withAlpha (0.0f), 0.0f, (float) (bandH * 2),
                false);
            scan.addColour (0.5, juce::Colour (renderFrame.accentARGB).interpolatedWith (
                                      juce::Colours::white, 0.35f)
                                      .withAlpha (0.026f)); // boot dimmer scan
            cg.setGradientFill (scan);
            cg.fillRect (0, 0, getWidth(), bandH * 2);
        }
    }
    g.setOpacity (swell);
    g.drawImageAt (bootBloomImage, 0, 0);
    const int bandY = (int) std::round (bounds.getHeight() * boot);
    g.drawImageAt (bootScanImage, 0, bandY - bandH);
    g.setOpacity (1.0f);
}

void SpaceMaidAudioProcessorEditor::paintAnimationState (juce::Graphics& g,
                                                         int state, float alpha)
{
    if (alpha <= 0.001f)
        return;
    auto bounds = getLocalBounds().toFloat();
    const auto centre = cardBounds.getCentre().toFloat();
    switch (state)
    {
        case 0:  paintNekral (g, bounds, centre, alpha, true); break;
        case 1:  paintCleanChaos (g, bounds, alpha, true); break;
        default: paintLeylines (g, bounds, centre, alpha, true); break;
    }
}

// 13 Nekral Catalyst: concentric orbital rings around a pentagon
// core, square catalyst nodes riding the rings, spokes from the
// core. Bands pulse individual rings; tail energy swells the
// whole orbit system and speeds the catalysts.
void SpaceMaidAudioProcessorEditor::paintNekral (juce::Graphics& g,
                                                 juce::Rectangle<float> bounds,
                                                 juce::Point<float> centre,
                                                 float alpha, bool hero)
{
    const auto& style = stateStyles[0];
    const float s = uiScale;
    const float maxR = hero ? juce::jmax (bounds.getWidth(), bounds.getHeight()) * 0.58f
                            : juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.47f;
    const int rings = hero ? 8 : 6;
    const float swell = 1.0f + 0.05f * renderFrame.tailSmooth
                        + 0.015f * std::sin ((float) renderFrame.phase * 0.45f);

    for (int ring = 0; ring < rings; ++ring)
    {
        const float t = (float) (ring + 1) / (float) rings;
        const float band = renderFrame.bands[(size_t) ((ring * 3) % 24)];
        const float r = maxR * (0.16f + 0.84f * t) * swell
                        * (1.0f + 0.03f * band);
        const float ringAlpha = alpha * (0.5f - 0.34f * t) * (0.55f + 0.7f * band
                                  + 0.35f * renderFrame.tailSmooth);
        auto ringBounds = juce::Rectangle<float> (r * 2.0f, r * 2.0f)
                              .withCentre (centre);
        g.setColour (style.accent.withAlpha (clamp01 (ringAlpha)));
        g.drawEllipse (ringBounds, (ring % 2 == 0 ? 1.5f : 1.0f) * s);

        // A brighter arc travelling each ring, direction alternating.
        const float dir = ring % 2 == 0 ? 1.0f : -1.0f;
        const float arcStart = (float) renderFrame.phase * 0.07f * dir * (1.0f + renderFrame.tailSmooth)
                               + (float) ring * 1.37f;
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, r, r, 0.0f,
                           arcStart, arcStart + 1.15f, true);
        g.setColour (style.secondary.withAlpha (
            clamp01 (alpha * (0.35f + 0.5f * band) * (1.0f - 0.5f * t))));
        g.strokePath (arc, juce::PathStrokeType (2.0f * s,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    // Pentagon core, turning slowly, breathing with the wet level.
    {
        const float coreR = maxR * 0.145f * (1.0f + 0.1f * renderFrame.wetSmooth
                              + 0.03f * std::sin ((float) renderFrame.phase * 0.8f));
        const float rot = (float) renderFrame.phase * 0.06f;
        for (int pass = 0; pass < 2; ++pass)
        {
            const float rr = coreR * (pass == 0 ? 1.0f : 0.72f);
            juce::Path pentagon;
            for (int i = 0; i < 5; ++i)
            {
                const float a = rot + juce::MathConstants<float>::twoPi
                                * (float) i / 5.0f - juce::MathConstants<float>::halfPi;
                const auto p = centre + juce::Point<float> (std::cos (a), std::sin (a)) * rr;
                if (i == 0)
                    pentagon.startNewSubPath (p);
                else
                    pentagon.lineTo (p);
            }
            pentagon.closeSubPath();
            if (pass == 0)
            {
                g.setColour (style.accent.withAlpha (alpha * (0.14f + 0.2f * renderFrame.wetSmooth)));
                g.fillPath (pentagon);
            }
            g.setColour (style.accent.withAlpha (alpha * (0.75f + 0.25f * renderFrame.wetSmooth)));
            g.strokePath (pentagon, juce::PathStrokeType (1.6f * s,
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
        }
        const float heartR = coreR * 0.34f * (1.0f + 0.35f * renderFrame.wetSmooth);
        juce::ColourGradient heart (style.secondary.withAlpha (alpha * (0.75f + 0.25f * renderFrame.wetSmooth)),
                                    centre.x, centre.y,
                                    style.accent.withAlpha (0.0f),
                                    centre.x + heartR * 2.2f, centre.y, true);
        g.setGradientFill (heart);
        g.fillEllipse (juce::Rectangle<float> (heartR * 4.4f, heartR * 4.4f)
                           .withCentre (centre));
    }

    // Catalyst nodes: bright squares riding their rings, spokes
    // back to the core. Size and glow follow their band.
    const int nodeCount = hero ? (int) catalysts.size() : 10;
    for (int i = 0; i < nodeCount; ++i)
    {
        const auto& c = catalysts[(size_t) i];
        const float t = (float) (c.ring + 1) / (float) (rings + 1);
        const float r = maxR * (0.16f + 0.84f * t) * swell;
        const float a = c.angle + (float) renderFrame.phase * c.speed * (0.7f + 0.9f * renderFrame.tailSmooth);
        const auto p = centre + juce::Point<float> (std::cos (a), std::sin (a)) * r;
        const float band = renderFrame.bands[(size_t) c.band];

        if (i % 3 == 0)
        {
            g.setColour (style.accent.withAlpha (alpha * (0.1f + 0.22f * band)));
            g.drawLine ({ centre, p }, 1.0f * s);
        }

        const float size = (5.0f + 7.0f * band + 3.0f * renderFrame.wetSmooth)
                           * c.size * s * (hero ? 1.0f : 0.8f);
        juce::Path square;
        square.addRectangle (juce::Rectangle<float> (size, size).withCentre (p));
        square.applyTransform (juce::AffineTransform::rotation (a + (float) renderFrame.phase * 0.2f,
                                                                 p.x, p.y));
        g.setColour (style.accent.withAlpha (alpha * (0.16f + 0.3f * band)));
        g.fillPath (square, juce::AffineTransform::scale (1.9f, 1.9f, p.x, p.y));
        g.setColour (style.secondary.interpolatedWith (style.accent, 0.4f)
                         .withAlpha (alpha * (0.65f + 0.35f * band)));
        g.fillPath (square);
    }
}

// 14 Clean Chaos card face: the source V2 live renderer
// (drawChaosV2 in volume_ii_part_two.js) reproduced in geometry.
// 34 seeded points sit on a 6-column ordered grid when dormant;
// activation progress p morphs each point to its seeded
// constellation home while sinusoidal drift grows with p, links
// appear by distance threshold, and points swell. Deactivation
// reverses the same path back to the exact grid. The full-screen
// backdrop below keeps its established room treatment unchanged.
void SpaceMaidAudioProcessorEditor::paintCleanChaos (juce::Graphics& g,
                                                     juce::Rectangle<float> bounds,
                                                     float alpha, bool hero)
{
    if (! hero)
    {
        const float p = clamp01 (renderFrame.chaosProgress);
        const double timeMs = renderFrame.phase * 1000.0;
        // Preserve the source 500x700 card aspect, centred, at any
        // size from panel card to full-screen.
        const float scale = juce::jmin (bounds.getWidth() / 500.0f,
                                        bounds.getHeight() / 700.0f);
        const float ox = bounds.getCentreX() - 250.0f * scale;
        const float oy = bounds.getCentreY() - 350.0f * scale;
        auto mapX = [&] (float x) { return ox + x * scale; };
        auto mapY = [&] (float y) { return oy + y * scale; };

        struct Pt { float x, y; };
        std::array<Pt, 34> pts {};
        juce::uint32 seed = 14014;
        auto rnd = [&seed]
        {
            seed = seed * 1664525u + 1013904223u;
            return (float) seed / 4294967296.0f;
        };
        for (int i = 0; i < 34; ++i)
        {
            const float homeX = 55.0f + rnd() * 390.0f;
            const float homeY = 115.0f + rnd() * 500.0f;
            const float ptPhase = rnd() * 6.28f;
            const float orderX = 80.0f + (float) (i % 6) * 68.0f;
            const float orderY = 140.0f + (float) (i / 6) * 85.0f;
            const float jitter = 24.0f * p
                                 * std::sin ((float) (timeMs * 0.002) + ptPhase);
            const float x = orderX * (1.0f - p) + homeX * p + jitter;
            const float y = orderY * (1.0f - p) + homeY * p
                            + 20.0f * p * std::cos ((float) (timeMs * 0.0017)
                                                    + ptPhase);
            pts[(size_t) i] = { x, y };
        }

        // Distance-threshold links, source alpha falloff.
        for (int i = 0; i < 34; ++i)
            for (int j = i + 1; j < 34; ++j)
            {
                const float dx = pts[(size_t) i].x - pts[(size_t) j].x;
                const float dy = pts[(size_t) i].y - pts[(size_t) j].y;
                const float d = std::sqrt (dx * dx + dy * dy);
                if (d < 90.0f + 35.0f * p)
                {
                    const float a = alpha * (0.22f + 0.25f * p)
                                    * (1.0f - d / (125.0f + 35.0f * p));
                    g.setColour (juce::Colour (190, 220, 255)
                                     .withAlpha (clamp01 (a)));
                    g.drawLine (mapX (pts[(size_t) i].x), mapY (pts[(size_t) i].y),
                                mapX (pts[(size_t) j].x), mapY (pts[(size_t) j].y),
                                juce::jmax (0.7f, scale));
                }
            }

        // Points swell from r=2 dormant to r=5 active (source units);
        // band energy only lifts brightness, never the geometry.
        for (int i = 0; i < 34; ++i)
        {
            const float band = renderFrame.bands[(size_t) (i % 24)];
            const float r = (2.0f + 3.0f * p) * scale
                            * (1.0f + 0.18f * band * p);
            const float a = alpha * (0.45f + 0.5f * p)
                            * (0.85f + 0.3f * band);
            g.setColour (juce::Colour (225, 240, 255)
                             .withAlpha (clamp01 (a)));
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f)
                               .withCentre ({ mapX (pts[(size_t) i].x),
                                              mapY (pts[(size_t) i].y) }));
        }
        return;
    }

    const auto& style = stateStyles[1];
    const float s = uiScale;
    const int cols = hero ? 11 : 7;
    const int rows = hero ? 7 : 8;
    const auto field = bounds.reduced (bounds.getWidth() * 0.045f,
                                       bounds.getHeight() * 0.06f);
    const float cellW = field.getWidth() / (float) (cols - 1);
    const float cellH = field.getHeight() / (float) (rows - 1);

    // Chaos amount: a resting wander in silence, opening up with
    // dry attack and tail energy. Smoothed upstream, so the mesh
    // morphs rather than jumps.
    const float chaos = clamp01 (0.16f + 0.45f * renderFrame.tailSmooth + 0.4f * renderFrame.drySmooth);
    const float wander = (0.12f + 0.62f * chaos) * juce::jmin (cellW, cellH);

    auto nodePos = [&] (int col, int row)
    {
        const float seed = (float) (col * 17 + row * 31) * 0.618f;
        const float baseX = field.getX() + cellW * (float) col;
        const float baseY = field.getY() + cellH * (float) row;
        const float dx = std::sin ((float) renderFrame.phase * 0.31f + seed) * wander
                         + std::sin ((float) renderFrame.phase * 0.83f + seed * 2.7f) * wander * 0.35f;
        const float dy = std::cos ((float) renderFrame.phase * 0.27f + seed * 1.3f) * wander
                         + std::cos ((float) renderFrame.phase * 0.71f + seed * 3.1f) * wander * 0.35f;
        return juce::Point<float> (baseX + dx, baseY + dy);
    };

    // The ordered seed: faint dots on the true grid.
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col)
        {
            const auto base = juce::Point<float> (field.getX() + cellW * (float) col,
                                                  field.getY() + cellH * (float) row);
            g.setColour (style.accent.withAlpha (alpha * 0.16f));
            g.fillEllipse (juce::Rectangle<float> (2.2f * s, 2.2f * s).withCentre (base));
        }

    // Mesh lines to right, down and some diagonals; intensity
    // follows the band the line belongs to and the tail.
    auto drawLink = [&] (juce::Point<float> a, juce::Point<float> b, int bandIndex)
    {
        const float band = renderFrame.bands[(size_t) (bandIndex % 24)];
        const float lineAlpha = alpha * (0.08f + 0.34f * band + 0.18f * renderFrame.tailSmooth)
                                * (0.45f + 0.55f * chaos);
        g.setColour (style.accent.withAlpha (clamp01 (lineAlpha)));
        g.drawLine ({ a, b }, 1.0f * s);
    };

    for (int row = 0; row < rows; ++row)
    {
        for (int col = 0; col < cols; ++col)
        {
            const auto p = nodePos (col, row);
            const int bandIndex = col * 3 + row * 5;
            if (col + 1 < cols)
                drawLink (p, nodePos (col + 1, row), bandIndex);
            if (row + 1 < rows)
                drawLink (p, nodePos (col, row + 1), bandIndex + 7);
            if (col + 1 < cols && row + 1 < rows && (col + row) % 3 == 0)
                drawLink (p, nodePos (col + 1, row + 1), bandIndex + 13);
        }
    }

    // Constellation nodes, sized and lit by their band.
    for (int row = 0; row < rows; ++row)
    {
        for (int col = 0; col < cols; ++col)
        {
            const auto p = nodePos (col, row);
            const float band = renderFrame.bands[(size_t) ((col * 3 + row * 5) % 24)];
            const float r = (1.3f + 2.6f * band + 1.2f * renderFrame.wetSmooth) * s;
            g.setColour (style.secondary.withAlpha (alpha * (0.12f + 0.3f * band)));
            g.fillEllipse (juce::Rectangle<float> (r * 4.2f, r * 4.2f).withCentre (p));
            g.setColour (style.accent.withAlpha (alpha * (0.55f + 0.45f * band)));
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
        }
    }
}

// 15 All-State Leylines: a purple network of ley lines between
// drifting nodes, with atom-orbit ellipses turning around the
// card and cyan nodes travelling the orbits. Line intensity
// follows the bands; orbit speed follows the tail.
void SpaceMaidAudioProcessorEditor::paintLeylines (juce::Graphics& g,
                                                   juce::Rectangle<float> bounds,
                                                   juce::Point<float> centre,
                                                   float alpha, bool hero)
{
    const auto& style = stateStyles[2];
    const float s = uiScale;

    auto nodePos = [&] (const LeyNode& n)
    {
        const float drift = (hero ? 9.0f : 4.0f) * s;
        return juce::Point<float> (
            bounds.getX() + n.x * bounds.getWidth()
                + std::sin ((float) renderFrame.phase * 0.22f + n.seed) * drift,
            bounds.getY() + n.y * bounds.getHeight()
                + std::cos ((float) renderFrame.phase * 0.19f + n.seed * 1.7f) * drift);
    };

    const int nodeCount = hero ? (int) leyNodes.size() : 26;
    for (int i = 0; i < numLeyPairs; ++i)
    {
        const auto& pair = leyPairs[(size_t) i];
        if (pair.a >= nodeCount || pair.b >= nodeCount)
            continue;
        const float band = renderFrame.bands[(size_t) leyNodes[(size_t) pair.a].band];
        const float lineAlpha = alpha * pair.strength
                                * (0.1f + 0.4f * band + 0.22f * renderFrame.tailSmooth);
        g.setColour (style.accent.withAlpha (clamp01 (lineAlpha)));
        g.drawLine ({ nodePos (leyNodes[(size_t) pair.a]),
                      nodePos (leyNodes[(size_t) pair.b]) },
                    1.0f * s);
    }

    for (int i = 0; i < nodeCount; ++i)
    {
        const auto& n = leyNodes[(size_t) i];
        const auto p = nodePos (n);
        const float band = renderFrame.bands[(size_t) n.band];
        const float r = (1.4f + 2.4f * band + 1.0f * renderFrame.wetSmooth) * s;
        const auto colour = n.cyan ? style.secondary : style.accent;
        g.setColour (colour.withAlpha (alpha * (0.12f + 0.28f * band)));
        g.fillEllipse (juce::Rectangle<float> (r * 4.4f, r * 4.4f).withCentre (p));
        g.setColour (colour.withAlpha (alpha * (0.6f + 0.4f * band)));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
    }

    // Atom orbits around the centre, precessing slowly; cyan
    // nodes travel each ellipse, quicker as the tail builds.
    const float orbitR = hero ? juce::jmax (bounds.getWidth(), bounds.getHeight()) * 0.3f
                              : juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.44f;
    const int orbits = 5;
    for (int i = 0; i < orbits; ++i)
    {
        const float rot = (float) renderFrame.phase * 0.03f
                          + juce::MathConstants<float>::pi * (float) i / (float) orbits;
        const float rx = orbitR * (0.92f + 0.05f * std::sin ((float) renderFrame.phase * 0.4f + (float) i));
        const float ry = orbitR * 0.38f;
        juce::Path ellipse;
        ellipse.addEllipse (juce::Rectangle<float> (rx * 2.0f, ry * 2.0f)
                                .withCentre (centre));
        ellipse.applyTransform (juce::AffineTransform::rotation (rot, centre.x, centre.y));
        const float band = renderFrame.bands[(size_t) ((i * 5 + 2) % 24)];
        g.setColour (style.secondary.interpolatedWith (style.accent, 0.45f)
                         .withAlpha (alpha * (0.22f + 0.4f * band + 0.18f * renderFrame.tailSmooth)));
        g.strokePath (ellipse, juce::PathStrokeType (1.2f * s,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));

        for (int k = 0; k < 2; ++k)
        {
            const float t = (float) renderFrame.phase * (0.24f + 0.35f * renderFrame.tailSmooth)
                            * (i % 2 == 0 ? 1.0f : -1.0f)
                            + (float) i * 1.9f + (float) k * juce::MathConstants<float>::pi;
            const auto local = juce::Point<float> (std::cos (t) * rx, std::sin (t) * ry);
            const auto p = centre + local.rotatedAboutOrigin (rot);
            const float r = (2.2f + 2.6f * band + 1.4f * renderFrame.wetSmooth) * s;
            g.setColour (style.secondary.withAlpha (alpha * (0.2f + 0.35f * band)));
            g.fillEllipse (juce::Rectangle<float> (r * 4.0f, r * 4.0f).withCentre (p));
            g.setColour (style.secondary.withAlpha (alpha * (0.75f + 0.25f * band)));
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p));
        }
    }

    // Nucleus.
    const float nucleusR = orbitR * 0.09f * (1.0f + 0.3f * renderFrame.wetSmooth);
    juce::ColourGradient nucleus (style.secondary.withAlpha (alpha * (0.7f + 0.3f * renderFrame.wetSmooth)),
                                  centre.x, centre.y,
                                  style.accent.withAlpha (0.0f),
                                  centre.x + nucleusR * 2.4f, centre.y, true);
    g.setGradientFill (nucleus);
    g.fillEllipse (juce::Rectangle<float> (nucleusR * 4.8f, nucleusR * 4.8f)
                       .withCentre (centre));
}

//==============================================================================
// The face card: portrait hero panel framed like the card art --
// double border in the state colour, title strip with the card
// number, the state's motif living inside, footer strip naming
// the set and whether the pair is intact. The card fill is near
// opaque so the motif reads clearly, with the full-screen
// animation glowing around and faintly through it.

namespace
{
    // Exact V1 source art per face card (Volume II Part Two
    // final_source 500x700 PNGs, embedded byte-identical), kept as
    // the fallback if a live sheet ever fails to decode.
    juce::Image v1StaticArt (int face)
    {
        static const juce::Image art[3] = {
            juce::ImageCache::getFromMemory (BinaryData::_13_nekral_catalyst_500x700_png,
                                             BinaryData::_13_nekral_catalyst_500x700_pngSize),
            juce::ImageCache::getFromMemory (BinaryData::_14_clean_chaos_500x700_png,
                                             BinaryData::_14_clean_chaos_500x700_pngSize),
            juce::ImageCache::getFromMemory (BinaryData::_15_all_state_leylines_all_shape_500x700_png,
                                             BinaryData::_15_all_state_leylines_all_shape_500x700_pngSize),
        };
        return art[juce::jlimit (0, 2, face)];
    }

    // The analog side is live with its original Eternal Dungeon
    // effects: the Volume II Part Two active_loop GIFs (24 frames,
    // 70 ms each, 500x700) embedded frame-for-frame as 6x4 sheets,
    // decoded losslessly from the originals -- no recolour, no
    // redraw, original timing. Nekral's squares orbit and pulse,
    // Clean Chaos's seed rings rotate, Leylines' nodes travel.
    // Playback is continuous, not stepped: the editor repaints at
    // 30 Hz, so holding each 70 ms frame until the next would show
    // it for two ticks, then three, and jump -- including a larger
    // jump across the loop seam (frame 23 -> 0 measures 2-3x the
    // median adjacent-frame difference in the source art). Instead
    // consecutive original frames are crossfaded linearly across
    // their 70 ms interval, seam included, so the card moves on
    // every repaint, passes through each exact original frame at
    // its own instant, and never jumps or freezes. The phase clock
    // is global and never reset by flipping, switching sets or
    // entering full-screen, so the loop also continues across
    // those actions instead of restarting.
    // Catalina lag fix (2026-12-24): decode only the showing
    // face's sheet (the old static array decoded all three
    // 3000x2800 sheets on first analog paint, a ~0.8 s freeze
    // retaining ~100 MB), and at panel size extract the 24 frames
    // pre-scaled to the destination once, so each 30 Hz tick blits
    // 1:1 instead of downscaling 500x700 twice for the crossfade.
    // Frames are extracted with the identical drawImage scaling,
    // so the exact original frames, timing and crossfade are
    // preserved; only when the scaling happens moves.
    juce::Image liveSheet (int face)
    {
        switch (juce::jlimit (0, 2, face))
        {
            case 0:  return juce::ImageCache::getFromMemory (
                         BinaryData::_13_nekral_catalyst_live_24f_png,
                         BinaryData::_13_nekral_catalyst_live_24f_pngSize);
            case 1:  return juce::ImageCache::getFromMemory (
                         BinaryData::_14_clean_chaos_live_24f_png,
                         BinaryData::_14_clean_chaos_live_24f_pngSize);
            default: return juce::ImageCache::getFromMemory (
                         BinaryData::_15_all_state_leylines_live_24f_png,
                         BinaryData::_15_all_state_leylines_live_24f_pngSize);
        }
    }

    struct LiveFrameCache
    {
        int face = -1, width = 0, height = 0;
        juce::Image frames[24];
    };

    void paintV1LiveArt (juce::Graphics& g, int face, double phaseSeconds,
                         juce::Rectangle<float> card)
    {
        face = juce::jlimit (0, 2, face);
        g.setColour (juce::Colours::white);
        g.setOpacity (1.0f);
        const double framePos = phaseSeconds / 0.070;
        const int frame = ((int) std::floor (framePos)) % 24;
        const int nextFrame = (frame + 1) % 24;
        const float blend = (float) (framePos - std::floor (framePos));
        // Aspect-preserved destination, same placement as the static
        // art it replaces.
        const float scale = std::min (card.getWidth() / 500.0f,
                                      card.getHeight() / 700.0f);
        const auto dest = juce::Rectangle<float> (500.0f * scale, 700.0f * scale)
                              .withCentre (card.getCentre());
        const int destW = (int) std::round (dest.getWidth());
        const int destH = (int) std::round (dest.getHeight());
        const int destX = (int) std::round (dest.getX());
        const int destY = (int) std::round (dest.getY());

        // Panel size: pre-scaled frame cache, 1:1 blits.
        if (destW <= 320 && destH <= 448)
        {
            static LiveFrameCache cache;
            if (cache.face != face || cache.width != destW
                || cache.height != destH)
            {
                {
                    const auto img = liveSheet (face);
                    if (! img.isValid() || img.getWidth() < 3000
                        || img.getHeight() < 2800)
                    {
                        g.drawImage (v1StaticArt (face), card,
                                     juce::RectanglePlacement::centred);
                        return;
                    }
                    for (int f = 0; f < 24; ++f)
                    {
                        juce::Image scaled (juce::Image::ARGB, destW, destH, true);
                        juce::Graphics sg (scaled);
                        sg.drawImage (img, 0, 0, destW, destH,
                                      (f % 6) * 500, (f / 6) * 700, 500, 700);
                        cache.frames[f] = scaled;
                    }
                }
                cache.face = face;
                cache.width = destW;
                cache.height = destH;
                // The decoded sheet is no longer needed at panel
                // size; do not retain ~33 MB per face.
                juce::ImageCache::releaseUnusedImages();
            }
            g.drawImageAt (cache.frames[frame], destX, destY);
            if (blend > 0.001f)
            {
                g.setOpacity (blend);
                g.drawImageAt (cache.frames[nextFrame], destX, destY);
                g.setOpacity (1.0f);
            }
            return;
        }

        // Full-screen: direct draw from the showing face's sheet.
        const auto img = liveSheet (face);
        if (! img.isValid() || img.getWidth() < 3000 || img.getHeight() < 2800)
        {
            g.drawImage (v1StaticArt (face), card,
                         juce::RectanglePlacement::centred);
            return;
        }
        auto drawFrame = [&] (int f)
        {
            g.drawImage (img, destX, destY, destW, destH,
                         (f % 6) * 500, (f / 6) * 700, 500, 700);
        };
        drawFrame (frame);
        if (blend > 0.001f)
        {
            g.setOpacity (blend);
            drawFrame (nextFrame);
            g.setOpacity (1.0f);
        }
    }

    // Bright vertical edge as the card passes edge-on mid-flip, so
    // the turn reads even on the small card.
    void paintFlipEdge (juce::Graphics& g, juce::Rectangle<float> card,
                        float squeeze)
    {
        const float edge = juce::jlimit (0.0f, 1.0f, 1.0f - squeeze * 2.5f);
        if (edge <= 0.0f)
            return;
        g.setColour (juce::Colours::white.withAlpha (0.85f * edge));
        g.fillRect (juce::Rectangle<float> (3.0f, card.getHeight())
                        .withCentre (card.getCentre()));
    }
}

// Full-screen card play: the face card fills the editor, live and
// audio-reactive at full size. Whichever side is showing stays
// showing; clicking flips, side arrows switch sets with the pair
// safeguard, close control / Esc / F returns to the panel.
void SpaceMaidAudioProcessorEditor::paintCardFullscreen (juce::Graphics& g)
{
    const int face = getChoice ("faceCard");
    const auto& style = stateStyles[face];
    const auto area = getLocalBounds().toFloat();
    juce::ColourGradient body (style.voidTop, area.getX(), area.getY(),
                               style.voidBottom, area.getX(), area.getBottom(),
                               false);
    g.setGradientFill (body);
    g.fillRect (area);

    const float squeeze = std::max (0.04f,
        std::fabs (std::cos (juce::MathConstants<float>::pi * renderFrame.flipPhase)));
    auto card = area.reduced (46.0f, 30.0f);
    card = card.withSizeKeepingCentre (card.getWidth() * squeeze,
                                       card.getHeight());
    if (renderFrame.flipPhase > 0.5f)
    {
        paintV1LiveArt (g, face, renderFrame.phase, card);
    }
    else
    {
        auto art = card.reduced (30.0f, 70.0f);
        switch (face)
        {
            case 0:  paintNekral (g, art, art.getCentre(), 1.0f, false); break;
            case 1:  paintCleanChaos (g, art, 1.0f, false); break;
            default: paintLeylines (g, art, art.getCentre(), 1.0f, false); break;
        }
    }
    paintFlipEdge (g, card, squeeze);

    // Title and renderFrame.phase subtitle.
    g.setColour (inkWhite);
    g.setFont (font (30.0f, true));
    g.drawText (spaced (juce::String (style.number) + "  " + style.title),
                area.withHeight (64.0f), juce::Justification::centred, false);
    const auto subtitle = face == 1
        ? (renderFrame.chaosProgress < 0.01f ? "CLEAN ORDERED SEED"
           : renderFrame.chaosProgress < 0.99f ? "CLEAN CHAOS TRANSITION"
                                   : "ACTIVE CLEAN CHAOS HOLD")
        : style.subtitle;
    g.setColour (style.secondary.withAlpha (0.9f));
    g.setFont (font (15.0f, true));
    g.drawText (spaced (renderFrame.flipPhase > 0.5f ? "V1 LIVE - ANALOG" : subtitle),
                area.withTrimmedTop (52.0f).withHeight (30.0f),
                juce::Justification::centred, false);
    g.setColour (inkSoft.withAlpha (0.85f));
    g.setFont (font (13.0f, true));
    g.drawText ("CLICK CARD TO FLIP   -   ARROWS SWITCH SET   -   ESC EXITS",
                area.withTrimmedTop (area.getHeight() - 34.0f),
                juce::Justification::centred, false);

    // Set arrows.
    for (int dir = -1; dir <= 1; dir += 2)
    {
        const float cx = dir < 0 ? 32.0f : area.getRight() - 32.0f;
        const float cy = area.getCentreY();
        juce::Path tri;
        tri.startNewSubPath (cx + dir * 16.0f, cy);
        tri.lineTo (cx - dir * 12.0f, cy - 26.0f);
        tri.lineTo (cx - dir * 12.0f, cy + 26.0f);
        tri.closeSubPath();
        g.setColour (style.accent.withAlpha (0.85f));
        g.fillPath (tri);
    }
    // Close control.
    const auto close = juce::Rectangle<float> (area.getRight() - 66.0f, 14.0f,
                                               52.0f, 52.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (close, 10.0f);
    g.setColour (style.accent.withAlpha (0.9f));
    g.drawRoundedRectangle (close, 10.0f, 1.6f);
    g.drawLine (close.getX() + 15.0f, close.getY() + 15.0f,
                close.getRight() - 15.0f, close.getBottom() - 15.0f, 3.0f);
    g.drawLine (close.getRight() - 15.0f, close.getY() + 15.0f,
                close.getX() + 15.0f, close.getBottom() - 15.0f, 3.0f);
}

void SpaceMaidAudioProcessorEditor::paintFaceCard (juce::Graphics& g)
{
    const float s = uiScale;
    const int face = getChoice ("faceCard");
    const int set = getChoice ("setState");
    const auto& style = stateStyles[face];
    const bool back = renderFrame.flipPhase > 0.5f;
    const juce::Colour accent = juce::Colour (renderFrame.accentARGB);
    const juce::Colour secondary = juce::Colour (renderFrame.secondaryARGB);
    auto card = cardBounds.toFloat();
    // Flip turn: horizontal squeeze through edge-on at mid-flip.
    // Normal side is the V2 live face; past edge-on the card shows
    // its exact V1 source art live with its original Eternal Dungeon effects, which is the analog side.
    const float squeeze = std::max (0.04f,
        std::fabs (std::cos (juce::MathConstants<float>::pi * renderFrame.flipPhase)));
    card = card.withSizeKeepingCentre (card.getWidth() * squeeze,
                                       card.getHeight());
    const float corner = 14.0f * s;

    if (back)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (card.translated (0.0f, 6.0f * s).expanded (2.0f * s),
                                corner);
        // Exact V1 art, aspect preserved, never recoloured/redrawn.
        // (Reset fill first: drawImage tints by the current colour,
        // and the shadow colour above would dim the art.)
        paintV1LiveArt (g, face, renderFrame.phase, card);
        paintFlipEdge (g, card, squeeze);
        return;
    }

    // Shadow and body.
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (card.translated (0.0f, 6.0f * s).expanded (2.0f * s),
                            corner);
    juce::ColourGradient body (style.voidTop.withAlpha (0.94f),
                               card.getX(), card.getY(),
                               style.voidBottom.withAlpha (0.96f),
                               card.getX(), card.getBottom(), false);
    g.setGradientFill (body);
    g.fillRoundedRectangle (card, corner);

    // Motif inside, clipped to the card.
    const float titleH = 44.0f * s;
    const float footerH = 34.0f * s;
    auto art = card.reduced (10.0f * s);
    art.removeFromTop (titleH);
    art.removeFromBottom (footerH);
    g.saveState();
    {
        juce::Path clip;
        clip.addRoundedRectangle (card.reduced (3.0f * s), corner - 3.0f * s);
        g.reduceClipRegion (clip);
    }
    switch (face)
    {
        case 0:  paintNekral (g, art, art.getCentre(), 0.95f, false); break;
        case 1:  paintCleanChaos (g, art, 0.95f, false); break;
        default: paintLeylines (g, art, art.getCentre(), 0.95f, false); break;
    }
    // Glass sheen over the card face.
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.09f),
                                card.getX(), card.getY(),
                                juce::Colours::white.withAlpha (0.0f),
                                card.getRight() * 0.7f, card.getBottom() * 0.55f,
                                false);
    g.setGradientFill (sheen);
    g.fillRect (card);
    g.restoreState();

    // Double frame in the state colour, outer line glowing softly.
    g.setColour (accent.withAlpha (0.28f + 0.2f * renderFrame.tailSmooth));
    g.drawRoundedRectangle (card.expanded (1.5f * s), corner + 1.5f * s, 3.5f * s);
    g.setColour (accent.withAlpha (0.95f));
    g.drawRoundedRectangle (card, corner, 1.8f * s);
    g.setColour (accent.withAlpha (0.45f));
    g.drawRoundedRectangle (card.reduced (5.0f * s), corner - 4.0f * s, 1.0f * s);

    // Title strip.
    auto title = card.reduced (12.0f * s, 10.0f * s)
                     .removeFromTop (titleH - 8.0f * s);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (title, 7.0f * s);
    g.setColour (accent.withAlpha (0.7f));
    g.drawRoundedRectangle (title, 7.0f * s, 1.0f * s);
    g.setColour (inkWhite);
    // Shrink the title until the letterspaced text fits the strip, so
    // long state names never clip ("ALL-STATE LEYLINES").
    const auto titleText = spaced (juce::String (style.number) + "  " + style.title);
    float titleSize = 14.5f * s;
    while (titleSize > 9.0f * s
           && juce::GlyphArrangement::getStringWidth (font (titleSize, true), titleText)
                  > title.getWidth() - 12.0f * s)
        titleSize -= 0.5f * s;
    g.setFont (font (titleSize, true));
    g.drawText (titleText,
                title.withTrimmedTop ((int) std::round (3.0f * s))
                     .removeFromTop ((int) std::round (20.0f * s)),
                juce::Justification::centred, false);
    g.setColour (secondary.withAlpha (0.85f));
    g.setFont (font (8.5f * s, true));
    const auto subtitle = face == 1
        ? (renderFrame.chaosProgress < 0.01f ? "CLEAN ORDERED SEED"
           : renderFrame.chaosProgress < 0.99f ? "CLEAN CHAOS TRANSITION"
                                   : "ACTIVE CLEAN CHAOS HOLD")
        : style.subtitle;
    g.drawText (spaced (subtitle),
                title.removeFromBottom ((int) std::round (14.0f * s)),
                juce::Justification::centred, false);

    // Footer strip: set identity and pairing state.
    auto footer = card.reduced (12.0f * s, 10.0f * s)
                      .removeFromBottom (footerH - 8.0f * s);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (footer, 7.0f * s);
    g.setColour (accent.withAlpha (0.5f));
    g.drawRoundedRectangle (footer, 7.0f * s, 1.0f * s);

    const bool unpaired = isUnpaired();
    const auto dotCentre = juce::Point<float> (footer.getX() + 16.0f * s,
                                               footer.getCentreY());
    const auto dotColour = unpaired ? juce::Colour (0xffffc24d) : accent;
    g.setColour (dotColour.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (13.0f * s, 13.0f * s).withCentre (dotCentre));
    g.setColour (dotColour);
    g.fillEllipse (juce::Rectangle<float> (6.0f * s, 6.0f * s).withCentre (dotCentre));

    g.setColour (inkSoft);
    g.setFont (font (9.5f * s, true));
    const juce::String footerText =
        "SET " + juce::String (stateStyles[set].number) + "  -  "
        + (unpaired ? "UNPAIRED MIX" : "PAIRED");
    g.drawText (spaced (footerText),
                footer.withTrimmedLeft ((int) std::round (28.0f * s)),
                juce::Justification::centredLeft, false);
    paintFlipEdge (g, card, squeeze);
}

void SpaceMaidAudioProcessorEditor::paintHeader (juce::Graphics& g)
{
    const float s = uiScale;
    auto header = headerBounds.reduced ((int) std::round (18.0f * s), 0);

    // Boxed wordmark: SPACE in white, MAID boxed in the accent,
    // following the house wordmark language.
    const float markY = (float) header.getY() + 14.0f * s;
    g.setFont (font (25.0f * s, true));
    const juce::String spaceText = spaced ("SPACE");
    const juce::String maidText = spaced ("MAID");
    const float spaceW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), spaceText);
    const float maidW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), maidText);
    g.setColour (inkWhite);
    g.drawText (spaceText,
                juce::Rectangle<float> ((float) header.getX(), markY, spaceW + 6.0f * s, 32.0f * s),
                juce::Justification::centredLeft, false);
    auto maidBox = juce::Rectangle<float> ((float) header.getX() + spaceW + 12.0f * s,
                                           markY + 1.0f * s,
                                           maidW + 16.0f * s, 30.0f * s);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (maidBox, 6.0f * s);
    g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (0.9f));
    g.drawRoundedRectangle (maidBox, 6.0f * s, 1.6f * s);
    g.setColour (juce::Colour (renderFrame.accentARGB));
    g.drawText (maidText, maidBox, juce::Justification::centred, false);

    g.setColour (inkSoft.withAlpha (0.9f));
    g.setFont (font (9.5f * s, true));
    g.drawText (spaced ("REVERB - THREE STATES, ONE SPACE"),
                juce::Rectangle<float> ((float) header.getX(),
                                        markY + 34.0f * s,
                                        300.0f * s, 14.0f * s),
                juce::Justification::centredLeft, false);

    // Selector labels above the mode and preset combos.
    g.setColour (inkSoft);
    g.setFont (font (10.0f * s, true));
    g.drawText (spaced ("MODE"),
                modeBox.getBounds().translated (2, -(int) std::round (16.0f * s))
                    .withHeight ((int) std::round (14.0f * s)),
                juce::Justification::centredLeft, false);
    g.drawText (spaced ("FX RACK"),
                rackButton.getBounds().translated (2, -(int) std::round (16.0f * s))
                    .withHeight ((int) std::round (14.0f * s)),
                juce::Justification::centredLeft, false);
    g.drawText (spaced ("SYNTH RACK"),
                synthButton.getBounds().translated (2, -(int) std::round (16.0f * s))
                    .withHeight ((int) std::round (14.0f * s)),
                juce::Justification::centredLeft, false);
    g.drawText (spaced ("PRESET"),
                presetPrevButton.getBounds()
                    .translated (2, -(int) std::round (16.0f * s))
                    .withHeight ((int) std::round (14.0f * s))
                    .withWidth ((int) std::round (120.0f * s)),
                juce::Justification::centredLeft, false);
}

void SpaceMaidAudioProcessorEditor::paintPanelsAndLabels (juce::Graphics& g)
{
    const float s = uiScale;

    // Premium dark floating panels: near-opaque so the LED dials
    // and readouts carry maximum contrast, with the animation
    // still glowing faintly through and around them.
    auto paintPanel = [&] (juce::Rectangle<int> bounds)
    {
        auto panel = bounds.toFloat();
        const float corner = 16.0f * s;
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (panel.translated (0.0f, 4.0f * s), corner);
        juce::ColourGradient fill (juce::Colour (0xd90d120f),
                                   panel.getX(), panel.getY(),
                                   juce::Colour (0xd9040605),
                                   panel.getX(), panel.getBottom(), false);
        g.setGradientFill (fill);
        g.fillRoundedRectangle (panel, corner);
        g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (0.38f));
        g.drawRoundedRectangle (panel, corner, 1.1f * s);
        g.setColour (inkWhite.withAlpha (0.06f));
        g.drawRoundedRectangle (panel.reduced (3.0f * s), corner - 3.0f * s,
                                1.0f * s);
        // Top edge light.
        juce::Path topEdge;
        topEdge.startNewSubPath (panel.getX() + corner, panel.getY() + 1.0f);
        topEdge.lineTo (panel.getRight() - corner, panel.getY() + 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.strokePath (topEdge, juce::PathStrokeType (1.0f * s));
    };

    paintPanel (mainPanelBounds);
    paintPanel (bottomPanelBounds);

    // Dial labels, centred over each cell, sized by tier: the
    // hero label carries the accent, the rest stay clean white
    // over the dark panel. The numeric readout sits under each
    // dial, so label-above / value-below is consistent everywhere.
    for (const auto& cell : dialCells)
    {
        const float size = cell.tier == 0 ? 13.0f
                           : cell.tier == 1 ? 11.5f : 10.5f;
        g.setFont (font (size * s, true));
        g.setColour (cell.tier == 0 ? juce::Colour (renderFrame.accentARGB) : inkWhite.withAlpha (0.94f));
        g.drawText (spaced (cell.label),
                    cell.cell.withHeight ((int) std::round (17.0f * s))
                        .translated (0, (int) std::round (2.0f * s)),
                    juce::Justification::centred, false);
    }

    // Selector labels under the card, with the unpaired flag.
    auto selectors = selectorBounds.withX (cardBounds.getX())
                         .withWidth (cardBounds.getWidth());
    g.setColour (inkSoft);
    g.setFont (font (10.0f * s, true));
    g.drawText (spaced ("FACE CARD"),
                selectors.withHeight ((int) std::round (14.0f * s)),
                juce::Justification::centredLeft, false);
    g.drawText (spaced ("ANIMATION"),
                animBox.getBounds().translated (0, -(int) std::round (16.0f * s))
                    .withHeight ((int) std::round (14.0f * s)),
                juce::Justification::centredLeft, false);

    if (isUnpaired())
    {
        const auto amber = juce::Colour (0xffffc24d);
        g.setColour (amber);
        g.setFont (font (10.0f * s, true));
        g.drawText (spaced ("UNPAIRED"),
                    selectors.withHeight ((int) std::round (14.0f * s)),
                    juce::Justification::centredRight, false);
        const auto dot = juce::Point<float> (
            (float) selectors.getRight()
                - juce::GlyphArrangement::getStringWidth (
                      g.getCurrentFont(), spaced ("UNPAIRED")) - 10.0f * s,
            (float) selectors.getY() + 7.0f * s);
        g.setColour (amber.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (11.0f * s, 11.0f * s).withCentre (dot));
        g.setColour (amber);
        g.fillEllipse (juce::Rectangle<float> (5.0f * s, 5.0f * s).withCentre (dot));
    }
}

void SpaceMaidAudioProcessorEditor::paintRack (juce::Graphics& g)
{
    paintDrawer (g, false);
}

void SpaceMaidAudioProcessorEditor::paintSynthRack (juce::Graphics& g)
{
    paintDrawer (g, true);
}

// Rack drawer panel (FX or Synth): module strips in drawer order
// across the full drawer width, each with its on/off plate and
// Amount + Rate dials. Painted over the bottom section; the
// controls themselves are children on top.
void SpaceMaidAudioProcessorEditor::paintDrawer (juce::Graphics& g, bool synth)
{
    const float s = uiScale;
    auto panel = rackBounds.toFloat();
    const float corner = 16.0f * s;
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (panel.translated (0.0f, 5.0f * s), corner);
    juce::ColourGradient fill (juce::Colour (0xf20d120f), panel.getX(), panel.getY(),
                               juce::Colour (0xf2040605), panel.getX(), panel.getBottom(),
                               false);
    g.setGradientFill (fill);
    g.fillRoundedRectangle (panel, corner);
    g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (0.55f));
    g.drawRoundedRectangle (panel, corner, 1.2f * s);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawLine (panel.getX() + corner, panel.getY() + 1.0f,
                panel.getRight() - corner, panel.getY() + 1.0f, 1.0f * s);

    auto inner = rackBounds.reduced ((int) std::round (14.0f * s),
                                     (int) std::round (10.0f * s));
    auto head = inner.removeFromTop ((int) std::round (34.0f * s));
    g.setColour (juce::Colour (renderFrame.accentARGB));
    g.setFont (font (13.0f * s, true));
    g.drawText (spaced (synth ? "SYNTH RACK - WET MODULES IN SERIES"
                              : "FX RACK - WET MODULES IN SERIES"),
                head.withWidth ((int) std::round (520.0f * s)),
                juce::Justification::centredLeft, false);
    g.setColour (inkSoft);
    g.setFont (font (10.0f * s, true));
    g.drawText (spaced ("DRY STAYS CLEAN - ESC CLOSES"),
                head.withTrimmedRight ((int) std::round (140.0f * s)),
                juce::Justification::centredRight, false);

    const char* fxRateLabels[numRackModules] = {
        "RATE", "RATE", "RATE", "RATE", "TIME", "RATE", "HOLD", "FREQ" };
    const char* synthRateLabels[numSynthModules] = {
        "RATE", "TONE", "RATE", "RATE", "FREQ", "RATE", "RATE", "HP" };
    const char* const* rateLabels = synth ? synthRateLabels : fxRateLabels;
    auto& toggles = synth ? synthToggles : rackToggles;
    auto& amtDials = synth ? synthAmtDials : rackAmtDials;
    auto& rateDials = synth ? synthRateDials : rackRateDials;
    for (int i = 0; i < numRackModules; ++i)
    {
        const auto toggle = toggles[(size_t) i].getBounds();
        const auto amt = amtDials[(size_t) i].getBounds();
        const auto rate = rateDials[(size_t) i].getBounds();
        // Strip backing so each module reads as one unit.
        auto strip = juce::Rectangle<int> (toggle.getX() - (int) std::round (3.0f * s),
                                           toggle.getY() - (int) std::round (4.0f * s),
                                           toggle.getWidth() + (int) std::round (6.0f * s),
                                           rate.getBottom() - toggle.getY()
                                               + (int) std::round (8.0f * s));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (strip.toFloat(), 10.0f * s);
        g.setColour (inkWhite.withAlpha (0.08f));
        g.drawRoundedRectangle (strip.toFloat(), 10.0f * s, 0.8f * s);
        g.setColour (inkWhite.withAlpha (0.94f));
        g.setFont (font (10.5f * s, true));
        g.drawText (spaced ("AMOUNT"),
                    juce::Rectangle<int> (toggle.getX(), amt.getY() - (int) std::round (17.0f * s),
                                          toggle.getWidth(), (int) std::round (15.0f * s)),
                    juce::Justification::centred, false);
        // Crush is one big Amount knob: no HOLD label under it.
        if (synth || i != 6)
            g.drawText (spaced (rateLabels[i]),
                        juce::Rectangle<int> (toggle.getX(), rate.getY() - (int) std::round (15.0f * s),
                                              toggle.getWidth(), (int) std::round (15.0f * s)),
                        juce::Justification::centred, false);
        // Chevron after every strip except the rightmost one
        // (Crush, at the end of the FX rack).
        if (strip.getRight() < rackBounds.getRight() - (int) std::round (20.0f * s))
        {
            // Signal-flow chevron between strips.
            const float cx = (float) strip.getRight() + 4.0f * s;
            const float cy = (float) toggle.getCentreY();
            g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (0.7f));
            juce::Path chev;
            chev.startNewSubPath (cx - 3.0f * s, cy - 5.0f * s);
            chev.lineTo (cx + 3.0f * s, cy);
            chev.lineTo (cx - 3.0f * s, cy + 5.0f * s);
            g.strokePath (chev, juce::PathStrokeType (1.6f * s));
        }
    }
}

// Dry / wet / tail meters and the current set readout, in the
// foot of the main panel.
void SpaceMaidAudioProcessorEditor::paintMeters (juce::Graphics& g)
{
    const float s = uiScale;
    auto area = meterBounds.reduced ((int) std::round (4.0f * s),
                                     (int) std::round (2.0f * s));

    const int set = getChoice ("setState");
    const auto& style = stateStyles[set];
    g.setColour (inkSoft);
    g.setFont (font (10.0f * s, true));
    g.drawText (spaced ("SET " + juce::String (style.number) + " - " + style.title
                        + (isUnpaired() ? "  (UNPAIRED MIX)" : "  (PAIRED)")),
                area.removeFromTop ((int) std::round (16.0f * s)),
                juce::Justification::centredLeft, false);
    area.removeFromTop ((int) std::round (6.0f * s));

    struct Meter { const char* label; float level; juce::Colour colour; };
    const Meter meters[3] = {
        { "DRY",  renderFrame.drySmooth,  inkWhite },
        { "WET",  renderFrame.wetSmooth,  juce::Colour (renderFrame.accentARGB) },
        { "TAIL", renderFrame.tailSmooth, juce::Colour (renderFrame.secondaryARGB) },
    };

    const int labelW = (int) std::round (52.0f * s);
    for (const auto& meter : meters)
    {
        auto row = area.removeFromTop ((int) std::round (17.0f * s));
        g.setColour (inkSoft);
        g.setFont (font (10.0f * s, true));
        g.drawText (spaced (meter.label), row.removeFromLeft (labelW),
                    juce::Justification::centredLeft, false);

        auto bar = row.toFloat().reduced (0.0f, 4.0f * s);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (bar, bar.getHeight() * 0.5f);
        g.setColour (inkWhite.withAlpha (0.14f));
        g.drawRoundedRectangle (bar, bar.getHeight() * 0.5f, 0.8f * s);

        const float level = clamp01 (meter.level);
        if (level > 0.003f)
        {
            auto filled = bar.withWidth (juce::jmax (bar.getHeight(),
                                                     bar.getWidth() * level));
            juce::ColourGradient grad (meter.colour.withAlpha (0.55f),
                                       filled.getX(), filled.getY(),
                                       meter.colour,
                                       filled.getRight(), filled.getY(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (filled, bar.getHeight() * 0.5f);
            // Bright head at the leading edge.
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.fillEllipse (juce::Rectangle<float> (bar.getHeight(), bar.getHeight())
                               .withCentre ({ filled.getRight() - bar.getHeight() * 0.5f,
                                              bar.getCentreY() }));
        }
        area.removeFromTop ((int) std::round (3.0f * s));
    }

    // Auto Band resonator meter: eight band segments, low to
    // high. Segment fill is band crowd against the field; the
    // bright cap is the spacing cut actually applied. Dim when
    // the Auto Band toggle is off (meter still reads the field).
    {
        auto row = area.removeFromTop ((int) std::round (17.0f * s));
        const bool autoOn = getChoice ("autoBandSpace") > 0;
        g.setColour (autoOn ? inkSoft : inkSoft.withAlpha (0.45f));
        g.setFont (font (10.0f * s, true));
        g.drawText (spaced ("AUTO"), row.removeFromLeft (labelW),
                    juce::Justification::centredLeft, false);
        const int segGap = (int) std::round (3.0f * s);
        const int segW = (row.getWidth() - segGap * 7) / 8;
        for (int i = 0; i < 8; ++i)
        {
            auto seg = row.removeFromLeft (segW).toFloat()
                           .reduced (0.0f, 3.0f * s);
            row.removeFromLeft (segGap);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (seg, 3.0f * s);
            g.setColour (inkWhite.withAlpha (0.14f));
            g.drawRoundedRectangle (seg, 3.0f * s, 0.8f * s);
            const float crowd = clamp01 (renderFrame.crowd[(size_t) i]);
            if (crowd > 0.003f)
            {
                auto filled = seg.withWidth (juce::jmax (4.0f * s,
                                                         seg.getWidth() * crowd));
                g.setColour (juce::Colour (renderFrame.accentARGB).withAlpha (autoOn ? 0.75f : 0.30f));
                g.fillRoundedRectangle (filled, 3.0f * s);
            }
            const float cut = clamp01 (renderFrame.cut[(size_t) i]);
            if (autoOn && cut > 0.01f)
            {
                // Cut cap: white tick whose height is the cut.
                const float h = juce::jmax (2.0f * s, seg.getHeight() * cut);
                g.setColour (juce::Colours::white.withAlpha (0.95f));
                g.fillRoundedRectangle (
                    juce::Rectangle<float> (seg.getRight() - 6.0f * s,
                                            seg.getBottom() - h,
                                            6.0f * s, h),
                    2.0f * s);
            }
        }
    }
}
