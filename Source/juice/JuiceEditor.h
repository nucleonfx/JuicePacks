// JuiceEditor.h - the window of Juice Factory. Two formats from the same parts (Resources/juice/layout.json): 2U with a fifth column for logo, presets
// and buttons, 3U with a header. The four units are the generic panels of the single plugins (rack::UnitPanel).
//
// The art is one large picture per format and state: everything lit, everything dim, and both again with the SETTINGS controls. Per column the lit
// or the dim one is shown: a unit that is on has its own bright outline; the logo part is lit as soon as one unit is on. The pictures are made
// once for the size of the window (rack::ScaledPicture), so that they stay sharp below full size.
#pragma once
#include "../rack/UnitEditor.h"
#include "JuiceProcessor.h"

namespace juice
{
struct Art   // compiled in by the plugin target (JuicePlugin.cpp)
{
    struct File { const char* data = nullptr; int size = 0; };
    File layout, unitLayout[kUnits], dimple, creditsUnit[kUnits], creditsRack;
    File rack[2][2][2];                                    // [2u, 3u] [dim, lit] [wheels, SETTINGS]
};
const Art& art();                                          // JuicePlugin.cpp

// Menu and dialogs in the colours of the rack
struct Look : juce::LookAndFeel_V4
{
    Look() : LookAndFeel_V4 ({ 0xff161617, 0xff1e1e20, 0xff161617, 0xff4b4c50, 0xfff4f4f0, 0xff2c2c2f, 0xffffffff, 0xff3c3c40, 0xfff4f4f0 }) {}
};

class View : public juce::Component
{
public:
    explicit View (Processor&);
    ~View() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setFormat (const juce::String&);                   // "2u" or "3u"
    juce::String format() const { return threeU ? "3u" : "2u"; }
    void setScale (float);
    void refresh();                                         // about 30 times a second, from the editor
    void readPresets() { known = proc.presets(); }          // from the disk: after a change by the user or a project
    rack::UnitPanel& panel (int u) { return *panels[(size_t) u]; }
    juce::Rectangle<float> buttonArea (const juce::String& id) const;
    juce::Rectangle<float> displayArea() const { return display.box; }
    juce::Rectangle<float> logoArea() const { return logo; }
    juce::String displayText() const { return line; }
    void press (const juce::String& id);                    // as if the button was clicked
    bool creditsVisible() const { return credits.isVisible(); }
    rack::CardOverlay& card() { return credits; }
    bool dialogOpen() const { return dialog != nullptr; }
    int picturesMade() const { return pictures->round(); }  // tests: how often the pictures were made
    std::function<void()> onFormat;                         // the format button
    juce::PopupMenu presetMenu();                           // behind the preset name; items: number of the preset, kLoadFile, kShowFolder
    static constexpr int kShowFolder = 10000, kLoadFile = 10001;

private:
    struct Button { juce::String id; juce::Rectangle<float> r; };
    struct Display
    {
        juce::Rectangle<float> box; int cols = 20;
        float x0 = 0, y0 = 0, dot = 1, pitch = 1, glow = 0;
        juce::Colour ink;
    };
    struct Labels                                           // of the buttons
    {
        float size = 15, arrow = 15, iconW = 26, iconLine = 1.7f, iconGap = 7;
        juce::Colour ink, dimInk;
        juce::Path icon[2];                                 // series, parallel; in the box of layout.json, middle left = 0, 0
    };

    void drawRack (juce::Graphics&, bool lit, bool settings, juce::Rectangle<float> part);
    void drawCredits (juce::Graphics&);
    juce::Rectangle<float> creditsArea() const;             // the rack's card, with its margin
    void drawDisplay (juce::Graphics&, bool on) const;
    void drawButton (juce::Graphics&, const Button&, bool on) const;
    juce::String labelOf (const juce::String& id) const;
    juce::String buttonAt (juce::Point<float>) const;
    void readLabels (const juce::var&);
    void showMenu();
    void askName();
    void askFile();
    juce::Rectangle<float> column (int u) const;
    static void warn (const juce::String& title, const juce::String& text);

    Processor& proc;
    juce::var layout, unitLayout, form;                     // of the rack, of one unit (its card and wheel are those of all four), of this format
    bool threeU = false;
    std::shared_ptr<rack::PictureScale> pictures = std::make_shared<rack::PictureScale>();
    rack::ScaledPicture shots[2][2];                        // [dim, lit] [wheels, SETTINGS] of this format
    rack::ScaledPicture rackCredits;
    std::array<std::unique_ptr<rack::UnitPanel>, (size_t) kUnits> panels;
    rack::CardOverlay credits { layout["card"], [this] (juce::Graphics& g) { drawCredits (g); }, [this] { return creditsArea(); } };
    Display display;
    Labels labels;
    std::vector<Button> buttons;
    juce::Rectangle<float> logo;
    juce::String line, down;
    struct Shown { bool lit = false, power = true, parallel = false; } shown;      // as it was drawn last
    rack::GlyphText letters;
    juce::SharedResourcePointer<Look> look;                 // shared: an open menu may outlive the window for a moment
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    Processor::PresetList known;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override { stopTimer(); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void resized() override;
    View& getView() { return view; }
   #ifdef RACK_TEST_HOOKS
    void testTick() { timerCallback(); }
   #endif
private:
    void timerCallback() override;
    void setLimits();
    void takeFormat (const juce::String& f, float scale);
    Processor& proc;
    View view;
    int seenStates = 0, still = 0;                          // still: ticks since the last change of size
    float savedScale = 0;
    bool ready = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
} // namespace juice
