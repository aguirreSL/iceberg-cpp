#include "Theme.h"

namespace iceberg::juce_app {

namespace {

juce::Colour rgb(int r, int g, int b) {
    return juce::Colour::fromRGB(static_cast<juce::uint8>(r), static_cast<juce::uint8>(g),
                                 static_cast<juce::uint8>(b));
}

// Dark surfaces with light text.
Palette make_dark() {
    Palette p;
    p.window         = rgb(20, 22, 28);
    p.panel          = rgb(36, 38, 44);
    p.field          = rgb(28, 30, 36);
    p.row_alt        = rgb(32, 34, 40);
    p.status         = rgb(22, 24, 30);
    p.outline        = rgb(84, 89, 100);
    p.button_off     = rgb(58, 60, 68);
    p.segment_on     = rgb(98, 102, 114);
    p.segment_on_text = rgb(236, 238, 242);
    p.text           = rgb(220, 222, 226);
    p.text_dim       = rgb(180, 184, 192);
    p.text_faint     = rgb(160, 164, 172);
    p.placeholder    = rgb(110, 114, 122);
    p.message        = rgb(200, 204, 212);
    p.row_selected   = rgb(44, 58, 92);
    p.row_playing    = rgb(40, 110, 110);
    p.playing_marker = rgb(120, 230, 200);
    p.good           = rgb(96, 200, 120);
    p.warn           = rgb(220, 180, 80);
    p.good_text      = p.good;
    p.warn_text      = p.warn;
    p.busy           = rgb(240, 210, 100);
    p.idle           = rgb(120, 124, 132);
    p.error          = rgb(240, 110, 100);
    p.trajectory     = rgb(240, 180, 80);
    p.live_on        = rgb(90, 170, 120);
    p.prep_on        = rgb(220, 140, 60);
    p.on_text        = rgb(0, 0, 0);
    p.pad_ring       = rgb(60, 64, 72);
    p.pad_cross      = rgb(50, 54, 62);
    p.ls_dim         = rgb(70, 74, 82);
    p.ls             = rgb(140, 144, 152);
    p.ls_lit         = rgb(96, 168, 255);
    p.ls_halo        = juce::Colour::fromRGBA(96, 168, 255, 89);
    p.ls_number      = rgb(20, 22, 26);
    p.source         = rgb(80, 180, 255);
    p.source_ring    = rgb(255, 255, 255);
    p.pad_centre     = rgb(80, 84, 92);
    return p;
}

// Light surfaces with dark text; the state colours are darker so they
// keep their contrast on white.
Palette make_light() {
    Palette p;
    p.window         = rgb(222, 226, 232);
    p.panel          = rgb(244, 245, 248);
    p.field          = rgb(255, 255, 255);
    p.row_alt        = rgb(234, 237, 241);
    p.status         = rgb(220, 223, 228);
    p.outline        = rgb(160, 166, 176);
    p.button_off     = rgb(208, 212, 219);
    p.segment_on     = rgb(255, 255, 255);
    p.segment_on_text = rgb(28, 30, 36);
    p.text           = rgb(28, 30, 36);
    p.text_dim       = rgb(74, 79, 88);
    p.text_faint     = rgb(96, 101, 110);
    p.placeholder    = rgb(150, 154, 162);
    p.message        = rgb(52, 56, 64);
    p.row_selected   = rgb(218, 228, 246);
    p.row_playing    = rgb(184, 228, 220);
    p.playing_marker = rgb(20, 140, 110);
    p.good           = rgb(40, 150, 70);
    p.warn           = rgb(196, 140, 20);
    p.good_text      = rgb(22, 116, 48);
    p.warn_text      = rgb(138, 92, 0);
    p.busy           = rgb(210, 170, 40);
    p.idle           = rgb(140, 145, 153);
    p.error          = rgb(200, 50, 45);
    p.trajectory     = rgb(214, 130, 20);
    p.live_on        = rgb(110, 190, 140);
    p.prep_on        = rgb(236, 160, 80);
    p.on_text        = rgb(0, 0, 0);
    p.pad_ring       = rgb(176, 182, 191);
    p.pad_cross      = rgb(214, 218, 224);
    p.ls_dim         = rgb(200, 204, 211);
    p.ls             = rgb(140, 145, 153);
    p.ls_lit         = rgb(40, 110, 220);
    p.ls_halo        = juce::Colour::fromRGBA(40, 110, 220, 64);
    p.ls_number      = rgb(255, 255, 255);
    p.source         = rgb(30, 140, 235);
    p.source_ring    = rgb(20, 50, 100);
    p.pad_centre     = rgb(160, 165, 173);
    return p;
}

const Palette kDark = make_dark();
const Palette kLight = make_light();
const Palette* current = &kDark;

}  // namespace

const Palette& theme() { return *current; }

void style_primary(juce::TextButton& button) {
    const Palette& p = theme();
    button.setColour(juce::TextButton::buttonColourId, p.ls_lit);
    button.setColour(juce::TextButton::textColourOffId, p.ls_number);
}

void paint_card(juce::Graphics& g, juce::Rectangle<int> bounds) {
    if (bounds.isEmpty()) return;
    const Palette& p = theme();
    const auto r = bounds.toFloat();
    g.setColour(p.panel);
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(p.outline.withAlpha(0.6f));
    g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
}

void apply_theme(bool dark, juce::LookAndFeel_V4& lnf) {
    current = dark ? &kDark : &kLight;
    lnf.setColourScheme(dark ? juce::LookAndFeel_V4::getDarkColourScheme()
                             : juce::LookAndFeel_V4::getLightColourScheme());
    // The scheme's own highlight is not this palette's: sliders take the
    // accent, and a toggle that is on the neutral segment.
    const Palette& p = *current;
    lnf.setColour(juce::Slider::trackColourId, p.ls_lit);
    lnf.setColour(juce::Slider::thumbColourId, p.ls_lit);
    lnf.setColour(juce::Slider::backgroundColourId, p.outline.withAlpha(0.5f));
    lnf.setColour(juce::TextButton::buttonOnColourId, p.segment_on);
    lnf.setColour(juce::TextButton::textColourOnId, p.segment_on_text);
}

}  // namespace iceberg::juce_app
