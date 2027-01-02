#include "JuiceEditor.h"
#include "../rack/LcdText.h"

namespace juice
{
using rack::colourOf;
static juce::Rectangle<float> rect (const juce::var& e) { return rack::UnitResources::rect (e); }
static rack::ScaledPicture picture (const Art::File& f) { return { f.data, f.size }; }
static juce::var json (const Art::File& f) { return juce::JSON::parse (juce::String::fromUTF8 (f.data, f.size)); }

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

//==============================================================================
View::View (Processor& p) : proc (p), layout (json (art().layout)), unitLayout (json (art().unitLayout[0])), rackCredits (picture (art().creditsRack))
{
    for (int u = 0; u < kUnits; ++u)
    {
        auto r = std::make_shared<rack::UnitResources>();
        r->layout = json (art().unitLayout[u]); r->dimple = picture (art().dimple); r->credits = picture (art().creditsUnit[u]); r->scale = pictures;
        r->rackSettings = [this, u] (juce::Graphics& g)      // called in the coordinates of the unit's panel
        {
            const auto at = panels[(size_t) u]->getPosition().toFloat();
            juce::Graphics::ScopedSaveState s (g);
            g.addTransform (juce::AffineTransform::translation (-at.x, -at.y));
            drawRack (g, ! proc.unit (u).isBypassed(), true, column (u));
        };
        panels[(size_t) u] = std::make_unique<rack::UnitPanel> (proc.unit (u), r);
        addAndMakeVisible (*panels[(size_t) u]);
    }
    addChildComponent (credits);
    readPresets();
    setOpaque (true); setFormat (proc.format());
}

View::~View()
{
    if (dialog != nullptr) dialog->exitModalState (0);       // as Cancel: the dialog goes with the window
}

void View::setFormat (const juce::String& f)
{
    threeU = f == "3u"; form = layout["formats"][juce::Identifier (format())];
    for (int lit = 0; lit < 2; ++lit) for (int set = 0; set < 2; ++set) shots[lit][set] = picture (art().rack[threeU ? 1 : 0][lit][set]);
    setSize ((int) form["size"][0], (int) form["size"][1]);
    credits.setBounds (getLocalBounds()); credits.setVisible (false);
    for (int u = 0; u < kUnits; ++u) panels[(size_t) u]->setBounds ((int) form["units"][u]["x"], (int) form["units"][u]["y"], 360, 400);

    const auto& d = form["display"];
    display.box = rect (d); display.cols = (int) d["cols"];
    display.x0 = (float) d["x0"]; display.y0 = (float) d["y0"]; display.dot = (float) d["dot"]; display.pitch = (float) d["pitch"];
    display.glow = (float) d["glow"]; display.ink = colourOf (d["ink"]);
    readLabels (form["label"]);
    buttons.clear(); for (auto& b : *form["buttons"].getArray()) buttons.push_back ({ b["id"].toString(), rect (b) });
    logo = rect (form["logo"]);
    down.clear(); line = proc.presetLine (display.cols, known); repaint();
}

void View::readLabels (const juce::var& l)
{
    const auto& c = l["icon"];
    labels.size = (float) l["size"]; labels.arrow = (float) l["arrow"]; labels.ink = colourOf (l["ink"]); labels.dimInk = colourOf (l["dimInk"]);
    labels.iconW = (float) c["w"]; labels.iconLine = (float) c["line"]; labels.iconGap = (float) c["gap"];
    const float k = labels.iconW / 26.f, hx = (float) c["head"][0], hy = (float) c["head"][1];       // the icons are given in a box of 26 x 18
    const auto at = [k] (float x, float y) { return juce::Point<float> (k * x, k * (y - 9.f)); };
    for (int w = 0; w < 2; ++w)
    {
        const juce::Identifier which (w == 0 ? "series" : "parallel");
        auto& p = labels.icon[w]; p.clear();
        for (auto& stroke : *c[which].getArray())
            for (int i = 0; i < stroke.size(); ++i)
            {
                const auto to = at ((float) stroke[i][0], (float) stroke[i][1]);
                if (i == 0) p.startNewSubPath (to); else p.lineTo (to);
            }
        for (auto& h : *c["heads"][which].getArray())       // arrow heads
        {
            const float x = (float) h[0], y = (float) h[1];
            p.startNewSubPath (at (x - hx, y - hy)); p.lineTo (at (x, y)); p.lineTo (at (x - hx, y + hy));
        }
    }
}

void View::setScale (float s) { for (auto& p : panels) p->setScale (s); }

juce::Rectangle<float> View::column (int u) const            // the part of the large picture that belongs to a unit; in 3U below the header
{
    const auto b = panels[(size_t) u]->getBounds().toFloat();
    return b.getIntersection (getLocalBounds().toFloat()).withTrimmedTop (threeU ? 60.f - b.getY() : 0.f);
}

//============================================================================== drawing
void View::drawRack (juce::Graphics& g, bool isLit, bool settings, juce::Rectangle<float> part)
{
    pictures->see (g, isShowing());
    juce::Graphics::ScopedSaveState s (g);
    if (! g.reduceClipRegion (part.getSmallestIntegerContainer())) return;
    g.setOpacity (1.f); shots[isLit ? 1 : 0][settings ? 1 : 0].draw (g, getLocalBounds().toFloat(), *pictures);
}

juce::Rectangle<float> View::creditsArea() const
{
    return rack::cardArea (unitLayout, threeU ? (float) getWidth() / 2 : rect (form["frame"]).getCentreX(), (float) form["units"][0]["y"]);
}

// 2U: in front of the logo, its column darker. 3U: in the middle, everything darker. Always as high as the cards of the units.
void View::drawCredits (juce::Graphics& g)
{
    const auto frame = threeU ? juce::Rectangle<float>() : rect (form["frame"]);
    g.setColour (juce::Colours::black.withAlpha ((float) layout["card"]["dim"]));
    if (threeU) g.fillAll(); else g.fillRoundedRectangle (frame.reduced (3.f), 12.f);
    pictures->see (g, isShowing());
    g.setOpacity (1.f); rackCredits.draw (g, creditsArea(), *pictures);
}

void View::paint (juce::Graphics& g)
{
    const bool on = proc.anythingOn();
    drawRack (g, on, false, getLocalBounds().toFloat());
    for (int u = 0; u < kUnits; ++u)
        if (const bool unitLit = ! proc.unit (u).isBypassed(); unitLit != on) drawRack (g, unitLit, false, column (u));
    drawDisplay (g, on);
    for (const auto& b : buttons) drawButton (g, b, on);
}

// the preset name: 5x7 dots, white, with a soft glow; dim while everything is off
void View::drawDisplay (juce::Graphics& g, bool on) const
{
    const float k = on ? 1.f : 0.5f, glow = 4.2f * display.dot;
    const int shift = juce::jmax (0, (display.cols - line.length()) / 2);
    juce::Path dots;
    g.setColour (display.ink.withAlpha (display.glow * k));
    rack::lcdDots (line, display.cols, [&] (int i, int x, int y)
    {
        const juce::Rectangle<float> d (display.x0 + (float) (6 * (i + shift) + x) * display.pitch, display.y0 + (float) y * display.pitch, display.dot, display.dot);
        g.fillEllipse (d.withSizeKeepingCentre (glow, glow)); dots.addRectangle (d);
    });
    g.setColour (display.ink.withAlpha (k)); g.fillPath (dots);
}

juce::String View::labelOf (const juce::String& id) const
{
    if (id == "prev")   return "<";
    if (id == "next")   return ">";
    if (id == "save")   return "SAVE";
    if (id == "route")  return proc.parallel() ? "PAR" : "SER";
    if (id == "format") return threeU ? "2U" : "3U";
    return proc.rackOn() ? "ON" : "OFF";
}

void View::drawButton (juce::Graphics& g, const Button& b, bool on) const
{
    const bool arrow = b.id == "prev" || b.id == "next";
    const float size = arrow ? labels.arrow : labels.size, middle = b.r.getCentreY();
    const auto text = labelOf (b.id).toStdString();
    float x = b.r.getCentreX();
    g.setColour (on || b.id == "power" ? labels.ink : labels.dimInk);
    if (b.id == "route")                                    // the text and its picture together in the middle of the button
    {
        const float extra = labels.iconGap + labels.iconW, full = letters.width (text, size) + extra;
        g.strokePath (labels.icon[proc.parallel() ? 1 : 0], juce::PathStrokeType (labels.iconLine, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::translation (x + full / 2 - labels.iconW, middle));
        x -= extra / 2;
    }
    letters.draw (g, text, x, middle + 0.739f * size / 2, size);    // .739: height of a capital
    if (b.id == down) { g.setColour (juce::Colours::black.withAlpha (0.32f)); g.fillRoundedRectangle (b.r, 5.f); }
}

void View::refresh()
{
    for (auto& p : panels) p->refresh();
    const auto text = proc.presetLine (display.cols, known);
    if (text != line) { line = text; repaint (display.box.getSmallestIntegerContainer()); }
    const Shown now { proc.anythingOn(), proc.rackOn(), proc.parallel() };
    if (now.lit != shown.lit || now.power != shown.power || now.parallel != shown.parallel) { shown = now; repaint(); }
    if (pictures->settle (juce::Time::getMillisecondCounterHiRes())) repaint();
}

//============================================================================== mouse
juce::Rectangle<float> View::buttonArea (const juce::String& id) const
{
    for (const auto& b : buttons) if (b.id == id) return b.r;
    return {};
}
juce::String View::buttonAt (juce::Point<float> p) const
{
    for (const auto& b : buttons) if (b.r.contains (p)) return b.id;
    return display.box.contains (p) ? "name" : logo.contains (p) ? "logo" : juce::String();
}
void View::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (buttonAt (e.position).isEmpty() ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
}
void View::mouseDown (const juce::MouseEvent& e) { down = buttonAt (e.position); repaint(); }
void View::mouseUp (const juce::MouseEvent& e)
{
    const auto id = down; down.clear(); repaint();
    if (id.isNotEmpty() && buttonAt (e.position) == id) press (id);
}

void View::press (const juce::String& id)
{
    if (id == "format") { if (onFormat) onFormat(); return; }        // the window changes: nothing after this
    if (id == "prev" || id == "next") { proc.stepPreset (id == "next" ? 1 : -1); readPresets(); }
    else if (id == "power")  proc.setRackOn (! proc.rackOn());
    else if (id == "save")   askName();
    else if (id == "route")  proc.setParallel (! proc.parallel());
    else if (id == "name")   showMenu();
    else if (id == "logo")
    {
        credits.setVisible (true); credits.toFront (true);
        if (isShowing()) credits.grabKeyboardFocus();
    }
    refresh();
}

//============================================================================== menu and dialogs
void View::warn (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, text);
}

juce::PopupMenu View::presetMenu()
{
    readPresets(); const auto name = proc.presetName();
    juce::PopupMenu m; m.setLookAndFeel (&look.get()); m.addSectionHeader ("Factory");
    for (int i = 0; i < known.size(); ++i)
    {
        if (i == kNumPresets) m.addSectionHeader ("Yours");
        m.addItem (i + 1, juce::String (i + 1).paddedLeft ('0', 2) + "  " + known[i].name, true, known[i].name == name);
    }
    m.addSeparator(); m.addItem (kLoadFile, "Load a file..."); m.addItem (kShowFolder, "Show the folder with your presets");
    return m;
}

void View::showMenu()
{
    auto m = presetMenu();
    juce::Component::SafePointer<View> safe (this); const auto list = known;
    const auto options = juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (display.box.getSmallestIntegerContainer()));
    m.showMenuAsync (options, [safe, list] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == kShowFolder) { const auto f = Processor::userPresetFolder(); f.createDirectory(); f.revealToUser(); return; }
        if (r == kLoadFile) { safe->askFile(); return; }
        if (! safe->proc.loadPreset (list[r - 1])) warn ("Load a preset", list[r - 1].name + " could not be read.");
        safe->refresh();
    });
}

void View::askName()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name (a preset of yours with this name is replaced):", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&look.get()); w->addTextEditor ("name", proc.presetName());
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog = w;
    juce::Component::SafePointer<View> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        if (! safe->proc.savePreset (w->getTextEditorContents ("name"))) warn ("Save preset", "The preset could not be saved. Try another name.");
        safe->readPresets(); safe->refresh();
    }), true);
}

void View::askFile()
{
    const auto dir = Processor::userPresetFolder(); dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Load a preset", dir, "*" + juce::String (Processor::kFileType));
    juce::Component::SafePointer<View> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& c)
    {
        const auto f = c.getResult(); if (safe == nullptr || f == juce::File()) return;
        if (! safe->proc.loadPreset ({ f.getFileNameWithoutExtension(), f })) warn ("Load a preset", f.getFileName() + " is not a Juice Factory preset.");
        safe->readPresets(); safe->refresh();
    });
}

//============================================================================== window
Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p), view (p)
{
    addAndMakeVisible (view);
    view.onFormat = [this]
    {
        const auto f = view.format() == "2u" ? "3u" : "2u";
        proc.setWindow (f, proc.scale()); takeFormat (f, proc.scale());
    };
    setResizable (true, false);                                 // the host's window edge; no grip over the art
    float s = proc.scale();
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        s = juce::jmin (s, 0.96f * (float) d->userBounds.getWidth() / (float) view.getWidth());
    seenStates = proc.stateCount(); takeFormat (proc.format(), juce::jmax (Processor::kMinScale, s));
    savedScale = proc.scale(); ready = true;
    startTimerHz (30);
}

void Editor::setLimits()
{
    const auto px = [] (int size, float scale) { return juce::roundToInt ((float) size * scale); };
    const int w = view.getWidth(), h = view.getHeight();
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (0.0);
    setResizeLimits (px (w, Processor::kMinScale), px (h, Processor::kMinScale), px (w, Processor::kMaxScale), px (h, Processor::kMaxScale));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) w / (double) h);
}

void Editor::takeFormat (const juce::String& f, float s)
{
    ready = false;
    if (view.format() != f) view.setFormat (f);
    if (auto* c = getConstrainer()) { c->setFixedAspectRatio (0.0); c->setSizeLimits (1, 1, 10000, 10000); }     // the old limits must not cut the new size
    setSize (juce::roundToInt ((float) view.getWidth() * s), juce::roundToInt ((float) view.getHeight() * s));
    setLimits(); ready = true; resized();
}

void Editor::resized()
{
    if (! ready) return;
    const float s = juce::jmin ((float) getWidth() / (float) view.getWidth(), (float) getHeight() / (float) view.getHeight() * 1.005f);
    view.setTransform (juce::AffineTransform::scale (s)); view.setScale (s); still = 0;
}

void Editor::timerCallback()
{
    if (proc.stateCount() != seenStates)                                  // the host loaded a project: follow it
    {
        seenStates = proc.stateCount(); savedScale = proc.scale(); view.readPresets();
        if (view.format() != proc.format()) takeFormat (proc.format(), proc.scale());
    }
    view.refresh();
    const float s = (float) getWidth() / (float) view.getWidth();         // remember a new size once it stands still for half a second
    if (++still == 15 && std::abs (s - savedScale) > 0.004f) { savedScale = s; proc.setWindow (view.format(), s); }
}
} // namespace juice
