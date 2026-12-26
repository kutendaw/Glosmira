// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
#include "Widgets.h"

namespace vfapp
{
using namespace juce; using vf::P;

namespace
{
struct Tint { const char* id; float hue, strength; uint32 accent, sung; };      // strength: how much of the hue the backgrounds get
constexpr Tint tints[] = { { "mint", 0, -1, 0xff4fc3b0, 0xffe8a65a }, { "lilac", 0.735f, 0.5f, 0xffa899c9, 0xffd9b08a }, { "pink", 0.915f, 0.95f, 0xffff7ab8, 0xffffc46b }, { "blue", 0.605f, 1, 0xff5aa9ff, 0xffffb35c },
                           { "green", 0.38f, 0.85f, 0xff62d584, 0xffffb35c }, { "gold", 0.095f, 0.85f, 0xfff2b84b, 0xff6cb8ff }, { "grey", 0, 0, 0xffd5d8de, 0xffe8a65a } };
const Tint& tint (const String& id) { for (auto& t : tints) if (id == t.id) return t; return tints[0]; }
}
Theme& Theme::get() { static Theme t; return t; }
StringArray Theme::all() { StringArray a; for (auto& t : tints) a.add (t.id); return a; }
Colour Theme::sample (const String& i) { return Colour (tint (i).accent); }
void Theme::set (const String& wanted)
{
    const auto& t = tint (wanted); if (id == t.id) return; id = t.id; const auto c = [&t] (float s, float v) { return Colour::fromHSV (t.hue, s * t.strength, v, 1.0f); };
    col::accent = Colour (t.accent); col::sung = Colour (t.sung);
    if (t.strength < 0) { col::back = Colour (0xff14161c); col::card = Colour (0xff1e2129); col::line = Colour (0xff2e323d); col::text = Colour (0xffe8eaf0); col::dim = Colour (0xff949bab); col::well = Colour (0xff12141a); col::face = Colour (0xff343946); col::tip = Colour (0xff2b2f3a); }
    else { col::back = c (0.48f, 0.145f); col::card = c (0.48f, 0.225f); col::line = c (0.44f, 0.36f); col::text = c (0.05f, 0.95f); col::dim = c (0.18f, 0.74f); col::well = c (0.52f, 0.12f); col::face = c (0.42f, 0.40f); col::tip = c (0.45f, 0.29f); }
    sendSynchronousChangeMessage();
}

Look::Look() { setDefaultSansSerifTypefaceName ("Segoe UI"); refresh(); }
void Look::refresh()
{
    setColour (ResizableWindow::backgroundColourId, col::back); setColour (Label::textColourId, col::text);
    setColour (Slider::textBoxTextColourId, col::text); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, col::accent.withAlpha (0.4f));
    setColour (ComboBox::backgroundColourId, col::well); setColour (ComboBox::outlineColourId, col::line); setColour (ComboBox::textColourId, col::text); setColour (ComboBox::arrowColourId, col::dim);
    setColour (PopupMenu::backgroundColourId, col::card); setColour (PopupMenu::textColourId, col::text); setColour (PopupMenu::headerTextColourId, col::accent);
    setColour (PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.25f)); setColour (PopupMenu::highlightedTextColourId, col::text);
    setColour (TextButton::buttonColourId, col::line); setColour (TextButton::textColourOffId, col::text); setColour (TextButton::buttonOnColourId, col::accent); setColour (TextButton::textColourOnId, col::back);
    setColour (TextEditor::backgroundColourId, col::well); setColour (TextEditor::textColourId, col::text); setColour (TextEditor::outlineColourId, col::line); setColour (TextEditor::focusedOutlineColourId, col::accent);
    setColour (AlertWindow::backgroundColourId, col::card); setColour (AlertWindow::textColourId, col::text); setColour (AlertWindow::outlineColourId, col::line);
    setColour (TooltipWindow::backgroundColourId, col::tip); setColour (TooltipWindow::textColourId, col::text); setColour (TooltipWindow::outlineColourId, col::line);
    setColour (ToggleButton::textColourId, col::text); setColour (CaretComponent::caretColourId, col::accent);
}
Font Look::getLabelFont (Label& l) { return l.getParentComponent() != nullptr && dynamic_cast<Slider*> (l.getParentComponent()) ? font (13) : l.getFont(); }

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto r = Rectangle<int> (x, y, w, h).toFloat().reduced (4); const float d = jmin (r.getWidth(), r.getHeight()), rad = d * 0.5f - 2;
    const auto c = r.getCentre(); const float a = a0 + pos * (a1 - a0); const float al = s.isEnabled() ? 1.0f : 0.4f;
    Path track, val; track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true);
    g.setColour (col::line); g.strokePath (track, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
    // Bipolar controls fill from their centre.
    const float from = s.getMinimum() < 0 && s.getMaximum() > 0 ? a0 + (float) s.valueToProportionOfLength (0) * (a1 - a0) : a0;
    val.addCentredArc (c.x, c.y, rad, rad, 0, jmin (from, a), jmax (from, a), true);
    g.setColour (col::accent.withAlpha (al)); g.strokePath (val, PathStrokeType (4, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (col::face.brighter (s.isMouseOverOrDragging() ? 0.12f : 0.0f)); g.fillEllipse (Rectangle<float> (rad * 1.45f, rad * 1.45f).withCentre (c));
    const auto tip = c.getPointOnCircumference (rad * 0.62f, a), base = c.getPointOnCircumference (rad * 0.25f, a);
    g.setColour (col::text.withAlpha (al)); g.drawLine ({ base, tip }, 2.4f);
    if (s.hasKeyboardFocus (true)) { g.setColour (col::accent.withAlpha (0.6f)); g.drawEllipse (Rectangle<float> (rad * 1.45f, rad * 1.45f).withCentre (c), 1.2f); }
}
void Look::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat(); const auto pill = r.removeFromLeft (34).withSizeKeepingCentre (30, 16);
    const bool on = b.getToggleState();
    g.setColour ((on ? col::accent : col::line).brighter (over ? 0.15f : 0.0f)); g.fillRoundedRectangle (pill, 8);
    if (b.hasKeyboardFocus (false)) { g.setColour (col::text); g.drawRoundedRectangle (pill, 8, 1); }
    g.setColour (on ? col::back : col::dim); g.fillEllipse (Rectangle<float> (12, 12).withCentre ({ on ? pill.getRight() - 8 : pill.getX() + 8, pill.getCentreY() }));
    if (b.getButtonText().isNotEmpty()) { g.setColour (col::text.withAlpha (b.isEnabled() ? 1.0f : 0.5f)); g.setFont (font (14)); g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (4).toNearestInt(), Justification::centredLeft, 2, 0.8f); }
}

void ArrowButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f); g.setColour (col::line.brighter (down ? 0.25f : over && isEnabled() ? 0.12f : 0.0f)); g.fillRoundedRectangle (r, 4); if (hasKeyboardFocus (false)) { g.setColour (col::accent); g.drawRoundedRectangle (r, 4, 1); }
    const auto c = r.getCentre(); Path p, head;
    p.startNewSubPath (-6, -2.5f); p.lineTo (2, -2.5f); p.cubicTo (7, -2.5f, 7, 5, 2, 5); p.lineTo (-3, 5); head.addTriangle (-9, -2.5f, -4, -6.5f, -4, 1.5f);
    const auto t = AffineTransform::scale (forward ? -1.0f : 1.0f, 1).translated (c.x + (forward ? -1.0f : 1.0f), c.y); g.setColour (col::text.withAlpha (isEnabled() ? 1.0f : 0.3f)); g.strokePath (p, PathStrokeType (1.8f), t); g.fillPath (head, t);
}

void retranslateTree (Component& c)
{
    if (auto* l = dynamic_cast<Localised*> (&c)) l->retranslate();
    for (auto* k : c.getChildren()) retranslateTree (*k);
}

//==============================================================================
Knob::Knob (Processor& p, P i, String k) : proc (p), id (i), key (std::move (k))
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag); slider.setTextBoxStyle (Slider::TextBoxBelow, false, 84, 18);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setWantsKeyboardFocus (true); label.setJustificationType (Justification::centred); label.setFont (Look::font (13)); label.setMinimumHorizontalScale (0.75f);
    label.setInterceptsMouseClicks (false, false); addAndMakeVisible (label); addAndMakeVisible (slider); bind (i);
}
void Knob::bind (P i)
{
    id = i; att.reset(); att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.state, vf::spec (i).key, slider);
    slider.textFromValueFunction = [i] (double v) { return formatValue (vf::spec (i), (float) v, true); };
    slider.setDoubleClickReturnValue (true, vf::spec (i).def); retranslate();
}
void Knob::retranslate()
{
    const auto k = key.isEmpty() ? String (vf::spec (id).key) : key;
    slider.setColour (Slider::textBoxTextColourId, col::text); slider.setColour (Slider::textBoxBackgroundColourId, col::well); slider.setColour (Slider::textBoxHighlightColourId, col::accent.withAlpha (0.4f)); label.setColour (Label::textColourId, col::dim);
    label.setText (tr ("p." + k), dontSendNotification); slider.setTooltip (tr ("tip." + k)); slider.setTitle (tr ("p." + k)); slider.updateText();
}
void Knob::resized() { auto r = getLocalBounds(); label.setBounds (r.removeFromTop (17)); slider.setBounds (r); }

Switch::Switch (Processor& p, P i, String k, bool t) : proc (p), id (i), key (std::move (k)), showText (t) { bind (i); }
void Switch::bind (P i) { id = i; att.reset(); att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.state, vf::spec (i).key, *this); retranslate(); }
void Switch::retranslate()
{
    const auto k = key.isEmpty() ? String (vf::spec (id).key) : key;
    setButtonText (showText ? tr ("p." + k) : String()); setTooltip (tr ("tip." + k)); setTitle (tr ("p." + k));
}

Choice::Choice (Processor& p, P i) : id (i), items (StringArray::fromTokens (vf::spec (i).choices, "|", ""))
{
    label.setFont (Look::font (13)); addAndMakeVisible (label); addAndMakeVisible (box);
    box.addItemList (items, 1); att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, vf::spec (i).key, box); retranslate();
}
void Choice::retranslate()
{
    const int sel = box.getSelectedId();        // must be read first: it is matched by text
    for (int n = 0; n < items.size(); ++n) if (Strings::get().has ("choice." + items[n])) box.changeItemText (n + 1, tr ("choice." + items[n]));
    if (sel > 0) box.setText (box.getItemText (sel - 1), dontSendNotification);
    label.setColour (Label::textColourId, col::dim); const String k (vf::spec (id).key); label.setText (tr ("p." + k), dontSendNotification); box.setTooltip (tr ("tip." + k)); box.setTitle (tr ("p." + k));
}
void Choice::resized() { auto r = getLocalBounds(); label.setBounds (r.removeFromTop (17)); box.setBounds (r.removeFromTop (26)); }

//==============================================================================
Card::Card (Processor& p, String t, P onP, std::atomic<float>* red) : title (std::move (t)), on (p, onP == P::count ? P::bypass : onP, {}, false), gr (red), hasSwitch (onP != P::count)
{
    if (hasSwitch) addAndMakeVisible (on); if (gr != nullptr) startTimerHz (30);
}
void Card::addGrid (std::vector<Component*> c, int columns) { grid = std::move (c); cols = columns; for (auto* x : grid) addAndMakeVisible (x); }
void Card::addRow (std::vector<Component*> c, int titleWidth) { side = titleWidth; addGrid (std::move (c), 1); }
void Card::resized()
{
    if (side > 0)
    {
        on.setBounds (12, 38, 36, 22); auto r = getLocalBounds().reduced (8).withTrimmedLeft (side - 8); constexpr int wide = 128; int lists = 0; for (auto* x : grid) lists += dynamic_cast<Choice*> (x) != nullptr;
        const int w = (r.getWidth() - lists * wide) / jmax (1, (int) grid.size() - lists);
        for (auto* x : grid) if (dynamic_cast<Choice*> (x) != nullptr) x->setBounds (r.removeFromLeft (wide).withSizeKeepingCentre (wide - 10, 46)); else x->setBounds (r.removeFromLeft (w).reduced (2, 0));
        return;
    }
    on.setBounds (getWidth() - 46, 10, 36, 22); if (grid.empty()) return;
    const auto r = content(); const int rows = ((int) grid.size() + cols - 1) / cols, w = r.getWidth() / cols, h = jmin (92, r.getHeight() / rows);
    for (int i = 0; i < (int) grid.size(); ++i)
    {
        const Rectangle<int> cell (r.getX() + (i % cols) * w, r.getY() + (i / cols) * h, w, h);
        const bool knob = dynamic_cast<Knob*> (grid[(size_t) i]) != nullptr;
        grid[(size_t) i]->setBounds (knob ? cell.reduced (2) : cell.reduced (4, 0).withSizeKeepingCentre (w - 8, dynamic_cast<Choice*> (grid[(size_t) i]) ? 46 : 26));
    }
}
void Card::paint (Graphics& g)
{
    g.setColour (col::card); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
    g.setColour (col::text); g.setFont (Look::font (15, true)); g.drawFittedText (tr (title), 12, 8, side > 0 ? side - 16 : getWidth() - 62, 24, Justification::centredLeft, 1, 0.75f);
    if (side > 0) { const int top = hasSwitch ? 62 : 34; g.setColour (col::dim); g.setFont (Look::font (12)); g.drawFittedText (hint, 12, top, side - 18, getHeight() - top - 6, Justification::topLeft, hasSwitch ? 2 : 4, 0.85f); }
    if (gr != nullptr)
    {
        const Rectangle<float> bar (12, 33, (float) getWidth() - 24, 3); g.setColour (col::line); g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (col::sung); g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * jmin (1.0f, shown / 20.0f)), 1.5f);
    }
}
void Card::timerCallback() { const float v = gr->load(); if (std::abs (v - shown) > 0.05f) { shown = v; repaint (0, 30, getWidth(), 9); } }
}
