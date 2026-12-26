#include "ImportSummary.h"
#include "Widgets.h"
#include "AiDrummer.h"
#include "Project.h"

using Drums = RiffWorks::Import::Drums;

namespace
{
constexpr int kWidth = 780, kPad = 16, kRowH = 24, kMaxRows = 7;

juce::String plural (int n, const char* one, const char* many) { return juce::String (n) + " " + (n == 1 ? one : many); }

juce::String minutes (double s)
{
    const int t = (int) std::lround (s);
    return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
}

bool isReal (Drums d) { return d == Drums::imported || d == Drums::stems || d == Drums::bounce || d == Drums::songExport; }

// the real drums first, then the stand-ins, then none
constexpr Drums kOrder[] = { Drums::imported, Drums::stems, Drums::songExport, Drums::bounce, Drums::pattern, Drums::countIn, Drums::off };

// "4/4", or "7/8 > 7/4" when RiffWorks' time signature came across as another (the same length)
juce::String meterText (const RiffWorks::Import::RiffInfo& r)
{
    const auto here = juce::String (r.beats) + "/" + juce::String (r.unit);
    return r.rwMeter == here ? here : r.rwMeter + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + here;
}

void panelBox (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (Theme::panel2.withAlpha (0.55f));
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (Theme::line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText (title.toUpperCase(), r.reduced (12, 0).withHeight (26), juce::Justification::centredLeft);
    }
}

void badge (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour c)
{
    g.setColour (c.withAlpha (0.22f)); g.fillRoundedRectangle (r, r.getHeight() / 2);
    if (Theme::isLight) c = c.darker (0.6f);   // (pale on white otherwise)
    g.setColour (c); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() / 2, 1.0f);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.08f));
    g.drawText (text, r, juce::Justification::centred);
}

// a round icon: a tick (good), "!" (look here) or "i"
void icon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, char kind)
{
    g.setColour (c); g.fillEllipse (r);
    g.setColour (Theme::textOn (c));
    if (kind == 'v')
    {
        juce::Path p;
        p.startNewSubPath (r.getX() + r.getWidth() * 0.27f, r.getCentreY() + r.getHeight() * 0.02f);
        p.lineTo (r.getX() + r.getWidth() * 0.44f, r.getY() + r.getHeight() * 0.70f);
        p.lineTo (r.getX() + r.getWidth() * 0.75f, r.getY() + r.getHeight() * 0.32f);
        g.strokePath (p, juce::PathStrokeType (r.getWidth() * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        g.setFont (juce::FontOptions (r.getHeight() * 0.78f, juce::Font::bold));
        g.drawText (juce::String::charToString ((juce::juce_wchar) kind), r, juce::Justification::centred);
    }
}
}

juce::String ImportSummary::drumsLabel (Drums d)
{
    switch (d)
    {
        case Drums::imported:   return "Your own InstantDrummer parts (imported)";
        case Drums::stems:      return "Transcribed from RiffWorks' drum stems";
        case Drums::songExport: return "Transcribed from the song's export";
        case Drums::bounce:     return "Transcribed from the song's bounce";
        case Drums::pattern:    return "RiffForge pattern standing in";
        case Drums::countIn:    return "Count-in (drums off)";
        case Drums::off:        break;
    }
    return "No drums";
}

juce::String ImportSummary::drumsBadge (Drums d)
{
    switch (d)
    {
        case Drums::imported:   return "YOURS";
        case Drums::stems:      return "STEMS";
        case Drums::songExport: return "EXPORT";
        case Drums::bounce:     return "BOUNCE";
        case Drums::pattern:    return "PATTERN";
        case Drums::countIn:    return "COUNT-IN";
        case Drums::off:        break;
    }
    return "OFF";
}

juce::Colour ImportSummary::drumsColour (Drums d)
{
    switch (d)
    {
        case Drums::imported:   return juce::Colour (0xff4fc3f7);
        case Drums::stems:      return juce::Colour (0xff57e36c);
        case Drums::songExport: return juce::Colour (0xff3cc9a0);
        case Drums::bounce:     return juce::Colour (0xff9fd356);
        case Drums::pattern:    return juce::Colour (0xfff5a623);
        case Drums::countIn:    return juce::Colour (0xff8d84d8);
        case Drums::off:        break;
    }
    return juce::Colour (0xff6a6d7e);
}

// ---- every riff, a row each
struct ImportSummary::Table : juce::Component
{
    explicit Table (ImportSummary& o) : owner (o) { setSize (kWidth - 2 * kPad - 26, juce::jmax (1, (int) o.im.riffInfo.size()) * kRowH); }

    // column x positions and widths (header drawn by the owner with the same)
    static std::array<std::pair<int, int>, 7> columns (int w)
    {
        const int drums = 230, tempo = 76, meter = 104, bars = 46, layers = 54, fx = 150;   // (2.4.5: FX, RiffWorks' effects)
        const int name = w - drums - tempo - meter - bars - layers - fx - 18;
        int x = 18;
        std::array<std::pair<int, int>, 7> c;
        for (int i = 0; auto cw : { name, tempo, meter, bars, layers, fx, drums }) { c[(size_t) i++] = { x, cw }; x += cw; }
        return c;
    }

    void paint (juce::Graphics& g) override
    {
        const auto cols = columns (getWidth());
        for (int i = 0; i < (int) owner.im.riffInfo.size(); ++i)
        {
            const auto& r = owner.im.riffInfo[(size_t) i];
            const auto row = juce::Rectangle<int> (0, i * kRowH, getWidth(), kRowH);
            if (i % 2 == 1) { g.setColour (Theme::panel2.withAlpha (0.45f)); g.fillRect (row); }
            const auto c = owner.colours.count (r.riffId) ? owner.colours[r.riffId] : Theme::muted;
            g.setColour (c); g.fillRoundedRectangle (juce::Rectangle<float> (5, (float) row.getY() + 6, 7, (float) kRowH - 12), 2);
            auto cell = [&] (int k) { return juce::Rectangle<int> (cols[(size_t) k].first, row.getY(), cols[(size_t) k].second - 6, kRowH); };
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (r.name, cell (0), juce::Justification::centredLeft, true);
            g.setFont (Skin::mono (12.0f));
            g.drawText (Project::bpmText (r.bpm), cell (1), juce::Justification::centredLeft);
            g.setColour (r.rwMeter == juce::String (r.beats) + "/" + juce::String (r.unit) ? Theme::text : juce::Colour (0xfff5a623));
            g.drawText (meterText (r), cell (2), juce::Justification::centredLeft);
            g.setColour (Theme::text);
            g.drawText (juce::String (r.bars), cell (3), juce::Justification::centredLeft);
            g.setColour (r.layers == 0 ? Theme::muted : Theme::text);
            g.drawText (juce::String (r.layers), cell (4), juce::Justification::centredLeft);
            {   // 2.4.5: RiffWorks' effects: the riff's (as RIFF FX) and how many layers had their own
                juce::String fx = r.riffFx.replace ("Compressor", "Comp").replace ("Modulation", "Mod");
                if (r.layersWithFx > 0) fx << (fx.isEmpty() ? "" : " + ") << r.layersWithFx << (r.layersWithFx == 1 ? " layer" : " layers");
                g.setFont (juce::FontOptions (12.0f));
                g.setColour (fx.isEmpty() ? Theme::muted : Theme::text);
                g.drawText (fx.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")) : fx, cell (5), juce::Justification::centredLeft, true);
            }
            auto d = cell (6);
            badge (g, d.removeFromLeft (74).reduced (0, 4).toFloat(), drumsBadge (r.drums), drumsColour (r.drums));
            d.removeFromLeft (8);
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (12.0f));
            // (a drummer with InstantDrummer off isn't news)
            juce::String what = r.drums == Drums::pattern || r.drums == Drums::imported ? r.pattern + (r.drummer.isNotEmpty() ? " (for " + r.drummer + ")" : juce::String())
                              : r.drums == Drums::off ? juce::String() : r.drummer;
            g.drawText (what, d, juce::Justification::centredLeft, true);
        }
    }

    ImportSummary& owner;
};

// ---- everything above the AI choices and the buttons (it scrolls on a small screen)
struct ImportSummary::Body : juce::Component, juce::TooltipClient
{
    explicit Body (ImportSummary& o) : owner (o) {}
    void paint (juce::Graphics& g) override { owner.paintBody (g); }
    juce::String getTooltip() override { return owner.tooltipAt (getMouseXYRelative()); }
    ImportSummary& owner;
};

ImportSummary::ImportSummary (const RiffWorks::Import& import, const juce::String& songName, bool offerExport, juce::PropertiesFile* settings, int maxHeight)
    : im (import), song (songName), exportOffered (offerExport), props (settings)
{
    im.project = {};   // (not needed here)
    for (size_t i = 0; i < im.riffInfo.size(); ++i) colours[im.riffInfo[i].riffId] = Theme::trackColour ((int) (i % 6));   // as AppState::riffColour

    body = std::make_unique<Body> (*this);
    bodyView.setViewedComponent (body.get(), false);
    bodyView.setScrollBarsShown (true, false);
    bodyView.setScrollBarThickness (10);
    addAndMakeVisible (bodyView);
    table = std::make_unique<Table> (*this);
    tableView.setViewedComponent (table.get(), false);
    tableView.setScrollBarsShown (true, false);
    body->addAndMakeVisible (tableView);

    // 2.4.5: the effects from RiffWorks, riff by riff: its RIFF FX and each layer's
    {
        juce::String t;
        for (auto& r : im.riffInfo)
            if (! r.fxDetails.isEmpty())
            {
                t << r.name << "\n";
                for (auto& d : r.fxDetails) t << "    " << d << "\n";
            }
        if (t.isNotEmpty())
        {
            effects.setMultiLine (true);
            effects.setReadOnly (true);
            effects.setScrollbarsShown (true);
            effects.setCaretVisible (false);
            effects.setWantsKeyboardFocus (false);
            effects.setMouseClickGrabsKeyboardFocus (false);
            effects.setFont (juce::FontOptions (12.5f));
            effects.setColour (juce::TextEditor::backgroundColourId, Theme::screen);
            effects.setColour (juce::TextEditor::textColourId, Theme::text);
            effects.setColour (juce::TextEditor::outlineColourId, Theme::line);
            effects.setText (t.trimEnd(), false);
            body->addAndMakeVisible (effects);
        }
    }
    if (! im.notes.isEmpty())
    {
        juce::String t;
        for (auto& n : im.notes) t << juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 ")) << n << "\n";
        notes.setMultiLine (true);
        notes.setReadOnly (true);
        notes.setScrollbarsShown (true);
        notes.setCaretVisible (false);
        notes.setWantsKeyboardFocus (false);          // (it was focused when the window opened, its text all selected)
        notes.setMouseClickGrabsKeyboardFocus (false);
        notes.setFont (juce::FontOptions (12.5f));
        notes.setColour (juce::TextEditor::backgroundColourId, Theme::screen);
        notes.setColour (juce::TextEditor::textColourId, Theme::text);
        notes.setColour (juce::TextEditor::outlineColourId, Theme::line);
        notes.setText (t.trimEnd(), false);
        body->addAndMakeVisible (notes);
    }

    for (auto* b : { &drumsAi, &bassAi }) { addAndMakeVisible (b); b->setColour (juce::ToggleButton::textColourId, Theme::text); }
    const bool installed = AiDrummer::Library::isInstalled();
    drumsAi.setToggleState (installed && props != nullptr && props->getBoolValue ("importAiDrummer", false), juce::dontSendNotification);
    drumsAi.setEnabled (installed);
    if (! installed) drumsAi.setButtonText (drumsAi.getButtonText() + "  (install it from AI DRUMMER... first)");
    drumsAi.setTooltip ("Riffs whose real InstantDrummer drums came from the song's export keep them");
    bassAi.setToggleState (props != nullptr && props->getBoolValue ("importAiBassist", false), juce::dontSendNotification);
    bassAi.setTooltip ("Riffs with a bass layer of their own are left as they are");

    saveBtn.getProperties().set ("bold", true);
    saveBtn.onClick = [this] { finish (1); };
    exportBtn.onClick = [this] { finish (2); };
    logBtn.onClick = [this] { finish (3); };
    laterBtn.onClick = [this] { finish (0); };
    cancelBtn.onClick = [this] { finish (4); };
    cancelBtn.setTooltip ("Leave this import: nothing of it is kept, and you're back at the start window. Your RiffWorks file is never changed.");
    laterBtn.setTooltip ("Look around first: save it as a RiffForge song when you're ready");
    tipsLink.setButtonText (juce::String (juce::CharPointer_UTF8 ("How to get the best RiffWorks import \xe2\x86\x92")));
    tipsLink.setURL (juce::URL (tipsUrl));
    tipsLink.setFont (juce::FontOptions (12.5f, juce::Font::bold), false, juce::Justification::centredRight);
    tipsLink.setColour (juce::HyperlinkButton::textColourId, Theme::accent);
    tipsLink.setTooltip ("The user guide's checklist: what to bring from RiffWorks for the real drums and every take");
    addAndMakeVisible (tipsLink);
    grade = im.grade();
    exportBtn.setTooltip ("RiffWorks' own export of this song (WAV, MP3...): RiffForge takes the real drums from it");
    logBtn.setTooltip ("A text file on your Desktop with what was read from the song (settings and file names, no audio), for a bug report");
    for (auto* b : { &saveBtn, &exportBtn, &logBtn, &laterBtn, &cancelBtn }) addAndMakeVisible (b);
    exportBtn.setVisible (exportOffered);
    saveBtn.addShortcut (juce::KeyPress (juce::KeyPress::returnKey));

    const int rows = juce::jlimit (1, kMaxRows, (int) im.riffInfo.size());
    bodyHeight = 76 + 84 + 80 + 244 + (30 + rows * kRowH + 18) + (effects.isVisible() ? 150 : 0) + (im.notes.isEmpty() ? 0 : 92);
    viewHeight = maxHeight > 0 ? juce::jlimit (200, bodyHeight, maxHeight - footerHeight) : bodyHeight;
    setSize (kWidth, viewHeight + footerHeight);
}

ImportSummary::~ImportSummary()
{
    tableView.setViewedComponent (nullptr, false);
    bodyView.setViewedComponent (nullptr, false);
    table.reset();
    body.reset();
}

void ImportSummary::finish (int result)
{
    if (props != nullptr)
    {
        if (drumsAi.isEnabled()) props->setValue ("importAiDrummer", drumsAi.getToggleState());
        props->setValue ("importAiBassist", bassAi.getToggleState());
    }
    const bool d = aiDrums(), b = aiBass();
    auto done = onDone;
    onDone = nullptr;
    auto* dw = findParentComponentOfClass<juce::DialogWindow>();
    if (dw != nullptr) dw->exitModalState (result);   // (deletes this soon: nothing of it is used after)
    if (done) done (result, d, b);
}

void ImportSummary::resized()
{
    bodyView.setBounds (0, 0, getWidth(), viewHeight);
    body->setSize (getWidth() - (scrolls() ? bodyView.getScrollBarThickness() : 0), bodyHeight);
    layoutBody (body->getWidth());

    auto r = getLocalBounds().withTrimmedTop (viewHeight + 8).reduced (kPad, 0);
    auto ai = r.removeFromTop (60);
    drumsAi.setBounds (ai.removeFromTop (28));
    bassAi.setBounds (ai.removeFromTop (28));
    tipsLink.setBounds (r.removeFromTop (24).removeFromRight (300));   // (beside the line about the RiffWorks file)
    footArea = r.removeFromTop (48);
    auto f = footArea.withSizeKeepingCentre (footArea.getWidth(), 32);
    saveBtn.setBounds (f.removeFromRight (110)); f.removeFromRight (8);
    laterBtn.setBounds (f.removeFromRight (100)); f.removeFromRight (8);
    cancelBtn.setBounds (f.removeFromRight (120)); f.removeFromRight (8);
    logBtn.setBounds (f.removeFromLeft (132)); f.removeFromLeft (8);
    if (exportOffered) exportBtn.setBounds (f.removeFromLeft (juce::jmin (180, f.getWidth())));
}

void ImportSummary::layoutBody (int width)
{
    auto r = juce::Rectangle<int> (0, 0, width, bodyHeight).reduced (kPad, 0);
    gradeArea = r.withHeight (76).removeFromRight (330).withTrimmedTop (8).withTrimmedBottom (8);
    r.removeFromTop (76);                                  // title and grade
    tilesArea = r.removeFromTop (84).withTrimmedBottom (12);
    mapArea = r.removeFromTop (80).withTrimmedBottom (12);
    {
        auto mid = r.removeFromTop (244).withTrimmedBottom (12);
        tempoArea = mid.removeFromLeft ((mid.getWidth() - 12) / 2);
        mid.removeFromLeft (12);
        drumsArea = mid;
    }
    const int rows = juce::jlimit (1, kMaxRows, (int) im.riffInfo.size());
    tableArea = r.removeFromTop (30 + rows * kRowH + 18).withTrimmedBottom (12);
    tableView.setBounds (tableArea.withTrimmedTop (30).reduced (4, 0));
    table->setSize (tableView.getWidth() - (rows < (int) im.riffInfo.size() ? tableView.getScrollBarThickness() : 0), table->getHeight());
    if (effects.isVisible())
    {
        effectsArea = r.removeFromTop (150).withTrimmedBottom (12);
        effects.setBounds (effectsArea.withTrimmedTop (26).reduced (8, 0).withTrimmedBottom (8));
    }
    if (! im.notes.isEmpty())
    {
        notesArea = r.removeFromTop (92).withTrimmedBottom (12);
        notes.setBounds (notesArea.withTrimmedTop (26).reduced (8, 0).withTrimmedBottom (8));
    }
}

juce::String ImportSummary::tooltipAt (juce::Point<int> pos)
{
    for (auto& [r, t] : lookedTips)
        if (r.contains (pos)) return t;
    const auto bar = mapArea.withTrimmedTop (28).reduced (12, 0).withTrimmedBottom (12);
    if (! bar.contains (pos)) return {};
    double total = 0;
    for (auto& [id, s] : im.songMap) total += s;
    if (total <= 0) return {};
    const double at = (pos.x - bar.getX()) / (double) bar.getWidth() * total;
    double t = 0;
    for (size_t i = 0; i < im.songMap.size(); ++i)
    {
        const auto& [id, s] = im.songMap[i];
        if (at < t + s || i + 1 == im.songMap.size())
        {
            for (auto& r : im.riffInfo)
                if (r.riffId == id)
                    return "Block " + juce::String ((int) i + 1) + " at " + minutes (t) + ": " + r.name + ", " + Project::bpmText (r.bpm) + " BPM, "
                         + meterText (r) + ", " + plural (r.bars, "bar", "bars") + " (" + juce::String (s, 1) + " s)";
            return {};
        }
        t += s;
    }
    return {};
}

void ImportSummary::paint (juce::Graphics& g)
{
    g.fillAll (Theme::modern() ? Theme::bg : juce::Colour (0xff23252e));
    if (scrolls())   // (where the scrolling part ends)
    {
        g.setColour (Theme::line);
        g.fillRect (0, viewHeight, getWidth(), 1);
    }
    // ---- the RiffWorks file
    g.setColour (Theme::muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("Your RiffWorks file hasn't been changed. Save to keep this as a RiffForge song.",
                footArea.withY (footArea.getY() - 24).withHeight (22), juce::Justification::centredLeft);
}

void ImportSummary::paintBody (juce::Graphics& g)
{
    g.fillAll (Theme::modern() ? Theme::bg : juce::Colour (0xff23252e));
    const auto& rows = im.riffInfo;

    // ---- title
    {
        auto t = body->getLocalBounds().reduced (kPad, 0).removeFromTop (68).withTrimmedRight (gradeArea.getWidth() + 12);
        g.setColour (Theme::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.16f));
        g.drawText ("IMPORTED FROM RIFFWORKS", t.removeFromTop (30).withTrimmedTop (10), juce::Justification::bottomLeft);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (song, t, juce::Justification::centredLeft, true);
    }

    // ---- the grade: a letter, the percent and its three parts
    {
        const auto gc = grade.percent >= 90 ? juce::Colour (0xff57e36c) : grade.percent >= 80 ? juce::Colour (0xff9fd356)
                      : grade.percent >= 70 ? juce::Colour (0xfff5c518) : grade.percent >= 60 ? juce::Colour (0xfff5a623) : juce::Colour (0xffff5a4e);
        auto a = gradeArea;
        auto disc = a.removeFromRight (60).withSizeKeepingCentre (56, 56).toFloat();
        g.setColour (gc.withAlpha (0.18f)); g.fillEllipse (disc);
        g.setColour (gc); g.drawEllipse (disc.reduced (1.5f), 3.0f);
        g.setColour (Theme::isLight ? gc.darker (0.6f) : gc);
        g.setFont (juce::FontOptions (grade.letter.length() > 1 ? 24.0f : 28.0f, juce::Font::bold));
        g.drawText (grade.letter, disc.toNearestInt(), juce::Justification::centred);
        a.removeFromRight (10);
        auto head = a.removeFromTop (14);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText ("IMPORT QUALITY", head, juce::Justification::centredLeft);
        g.setColour (Theme::text);
        g.setFont (Skin::mono (14.0f));
        g.drawText (juce::String (grade.percent) + "%", head, juce::Justification::centredRight);
        a.removeFromTop (1);
        for (auto [label, v] : { std::pair<const char*, int> { "TAKES", grade.takes }, { "DRUMS", grade.drums }, { "TIMING", grade.timing }, { "FX", grade.fx } })
        {
            auto line = a.removeFromTop (11); a.removeFromTop (1);
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold).withKerningFactor (0.1f));
            g.drawText (label, line.removeFromLeft (50), juce::Justification::centredLeft);
            g.drawText (juce::String (v) + "%", line.removeFromRight (36), juce::Justification::centredRight);
            auto track = line.reduced (4, 3).toFloat();
            g.setColour (Theme::screen); g.fillRoundedRectangle (track, 2);
            const auto c = v >= 90 ? juce::Colour (0xff57e36c) : v >= 70 ? juce::Colour (0xfff5c518) : juce::Colour (0xfff5a623);
            g.setColour (c); g.fillRoundedRectangle (track.withWidth (juce::jmax (3.0f, track.getWidth() * v / 100.0f)), 2);
        }
    }

    // ---- tiles
    {
        double length = 0;
        for (auto& [id, s] : im.songMap) length += s;
        const std::array<std::pair<juce::String, juce::String>, 4> tiles {{
            { juce::String (rows.size()), rows.size() == 1 ? "RIFF" : "RIFFS" },
            { juce::String (im.layers), im.layers == 1 ? "LAYER" : "LAYERS" },
            { juce::String (im.songMap.size()), im.songMap.size() == 1 ? "SONG BLOCK" : "SONG BLOCKS" },
            { minutes (length), "LENGTH" } }};
        auto a = tilesArea;
        const int w = (a.getWidth() - 3 * 10) / 4;
        for (size_t i = 0; i < tiles.size(); ++i)
        {
            auto tile = a.removeFromLeft (w); a.removeFromLeft (10);
            Skin::lcdBox (g, tile.toFloat());
            g.setColour (Theme::lcdText);
            g.setFont (Skin::mono (28.0f));
            g.drawText (tiles[i].first, tile.withTrimmedBottom (20), juce::Justification::centred);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.14f));
            g.setColour (Theme::lcdText.withAlpha (0.75f));
            g.drawText (tiles[i].second, tile.removeFromBottom (24), juce::Justification::centred);
        }
    }

    // ---- the song map
    {
        panelBox (g, mapArea, "Song map");
        auto bar = mapArea.withTrimmedTop (28).reduced (12, 0).withTrimmedBottom (12);
        double total = 0;
        for (auto& [id, s] : im.songMap) total += s;
        g.setColour (Theme::screen); g.fillRoundedRectangle (bar.toFloat(), 4);
        if (total > 0)
        {
            double t = 0;
            std::map<juce::String, juce::String> names;
            for (auto& r : rows) names[r.riffId] = r.name;
            for (size_t i = 0; i < im.songMap.size(); ++i)
            {
                const auto& [id, s] = im.songMap[i];
                const float x0 = bar.getX() + (float) (t / total) * bar.getWidth(), x1 = bar.getX() + (float) ((t + s) / total) * bar.getWidth();
                t += s;
                const auto c = colours.count (id) ? colours[id] : Theme::muted;
                auto block = juce::Rectangle<float> (x0, (float) bar.getY(), juce::jmax (1.0f, x1 - x0), (float) bar.getHeight()).reduced (0.5f, 2.0f);
                g.setColour (c); g.fillRoundedRectangle (block, 2.5f);
                if (block.getWidth() > 34)
                {
                    g.setColour (Theme::textOn (c));
                    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                    g.drawText (names[id], block.reduced (4, 0).toNearestInt(), juce::Justification::centredLeft, true);
                }
            }
            g.setColour (Theme::muted);
            g.setFont (Skin::mono (11.0f));
            g.drawText (plural ((int) im.songMap.size(), "block", "blocks") + ", " + minutes (total), mapArea.reduced (12, 0).withHeight (26), juce::Justification::centredRight);
        }
    }

    // ---- tempos and time signatures
    {
        panelBox (g, tempoArea, "Tempos & time signatures");
        // seconds of the song at each tempo (riffs not in the song: their own length)
        std::map<juce::String, double> secondsOf;
        for (auto& [id, s] : im.songMap) secondsOf[id] += s;
        std::map<double, std::pair<double, int>> tempos;   // bpm -> seconds, riffs
        for (auto& r : rows) { auto& e = tempos[r.bpm]; e.first += secondsOf.count (r.riffId) ? secondsOf[r.riffId] : 0.0; ++e.second; }
        std::vector<std::pair<double, std::pair<double, int>>> list (tempos.begin(), tempos.end());
        std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.second.first > b.second.first; });
        double most = 1e-9;
        for (auto& e : list) most = juce::jmax (most, e.second.first);
        auto a = tempoArea.withTrimmedTop (28).reduced (12, 0);
        const int shown = list.size() > 4 ? 3 : (int) list.size();
        for (int i = 0; i < shown; ++i)
        {
            auto line = a.removeFromTop (20); a.removeFromTop (3);
            const auto& [bpm, e] = list[(size_t) i];
            g.setColour (Theme::text);
            g.setFont (Skin::mono (12.0f));
            g.drawText (Project::bpmText (bpm) + " BPM", line.removeFromLeft (92), juce::Justification::centredLeft);
            auto count = line.removeFromRight (64);
            g.setColour (Theme::muted);
            g.setFont (juce::FontOptions (11.5f));
            g.drawText (plural (e.second, "riff", "riffs"), count, juce::Justification::centredRight);
            auto track = line.reduced (4, 5).toFloat();
            g.setColour (Theme::screen); g.fillRoundedRectangle (track, 3);
            g.setColour (Theme::accent);
            g.fillRoundedRectangle (track.withWidth (juce::jmax (4.0f, track.getWidth() * (float) (e.first / most))), 3);
        }
        if ((int) list.size() > shown)
        {
            g.setColour (Theme::muted); g.setFont (juce::FontOptions (11.5f));
            g.drawText ("+ " + plural ((int) list.size() - shown, "more tempo", "more tempos"), a.removeFromTop (16), juce::Justification::centredLeft);
        }
        // the tempo across the song: a step line under the arrangement's colours
        {
            auto chart = juce::Rectangle<int> (tempoArea.getX() + 12, a.getY() + 6, tempoArea.getWidth() - 24, tempoArea.getBottom() - 46 - (a.getY() + 6));
            double total = 0;
            for (auto& [id, s] : im.songMap) total += s;
            if (chart.getHeight() > 50 && total > 0)
            {
                std::map<juce::String, double> bpmOf;
                for (auto& r : rows) bpmOf[r.riffId] = r.bpm;
                double lo = 1e9, hi = 0;
                for (auto& [id, s] : im.songMap) { lo = juce::jmin (lo, bpmOf[id]); hi = juce::jmax (hi, bpmOf[id]); }
                g.setColour (Theme::muted);
                g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.14f));
                g.drawText ("TEMPO ACROSS THE SONG", chart.removeFromTop (16), juce::Justification::centredLeft);
                auto plot = chart.withTrimmedLeft (34).withTrimmedBottom (2).toFloat();
                g.setColour (Theme::screen); g.fillRoundedRectangle (plot, 4);
                const double span = juce::jmax (1.0, hi - lo);
                auto yOf = [&] (double bpm) { return plot.getBottom() - 8 - (float) ((bpm - lo) / span) * (plot.getHeight() - 16); };
                g.setColour (Theme::muted);
                g.setFont (Skin::mono (9.5f));
                g.drawText (Project::bpmText (hi), juce::Rectangle<float> (chart.getX() - 2.0f, yOf (hi) - 7, 34, 14), juce::Justification::centredLeft);
                if (hi - lo > 0.5)
                    g.drawText (Project::bpmText (lo), juce::Rectangle<float> (chart.getX() - 2.0f, yOf (lo) - 7, 34, 14), juce::Justification::centredLeft);
                juce::Path line;
                double t = 0;
                for (size_t i = 0; i < im.songMap.size(); ++i)
                {
                    const auto& [id, s] = im.songMap[i];
                    const float x0 = plot.getX() + (float) (t / total) * plot.getWidth(), x1 = plot.getX() + (float) ((t + s) / total) * plot.getWidth();
                    t += s;
                    const float y = yOf (bpmOf[id]);
                    // the riff's colour under its stretch
                    g.setColour ((colours.count (id) ? colours[id] : Theme::muted).withAlpha (0.28f));
                    g.fillRect (juce::Rectangle<float> (x0, y, x1 - x0, plot.getBottom() - y).reduced (0.5f, 0));
                    if (i == 0) line.startNewSubPath (x0, y); else line.lineTo (x0, y);
                    line.lineTo (x1, y);
                }
                g.setColour (Theme::accent);
                g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
            }
        }
        // the time signatures as chips
        std::map<juce::String, int> meters;
        for (auto& r : rows) ++meters[meterText (r)];
        auto chips = tempoArea.withTrimmedTop (tempoArea.getHeight() - 38).reduced (12, 8);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        for (auto& [m, n] : meters)
        {
            const auto text = m + (n > 1 ? "  x" + juce::String (n) : juce::String());
            const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 18;
            if (w > chips.getWidth()) break;
            const bool converted = m.contains (juce::CharPointer_UTF8 ("\xe2\x86\x92"));
            badge (g, chips.removeFromLeft (w).toFloat(), text, converted ? juce::Colour (0xfff5a623) : Theme::thumb);
            chips.removeFromLeft (6);
        }
    }

    // ---- drums
    {
        panelBox (g, drumsArea, "Drums");
        std::map<Drums, int> kinds;
        int withDrums = 0, real = 0;
        for (auto& r : rows) { ++kinds[r.drums]; if (r.drums != Drums::off && r.drums != Drums::countIn) ++withDrums; if (isReal (r.drums)) ++real; }
        auto body = drumsArea.withTrimmedTop (26).reduced (12, 0);
        auto a = body.removeFromTop (92);                       // the ring and its legend
        auto verdictArea = body.removeFromTop (44);
        auto looked = body.withTrimmedBottom (6);               // what was looked for
        auto ringArea = a.removeFromLeft (96).withSizeKeepingCentre (80, 80).toFloat();
        // the ring: a slice per kind, by riffs
        const float total = (float) juce::jmax (1, (int) rows.size());
        float angle = 0;
        for (auto k : kOrder)
        {
            if (! kinds.count (k)) continue;
            const int n = kinds[k];
            const float sweep = juce::MathConstants<float>::twoPi * n / total;
            juce::Path p;
            p.addPieSegment (ringArea, angle, angle + sweep - (kinds.size() > 1 ? 0.04f : 0.0f), 0.62f);
            g.setColour (drumsColour (k)); g.fillPath (p);
            angle += sweep;
        }
        g.setColour (Theme::text);
        g.setFont (Skin::mono (17.0f));
        g.drawText (juce::String (real) + "/" + juce::String (withDrums), ringArea.translated (0, -5).toNearestInt(), juce::Justification::centred);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold).withKerningFactor (0.1f));
        g.drawText ("REAL", ringArea.translated (0, 10).toNearestInt(), juce::Justification::centred);
        // the legend
        a.removeFromLeft (6);
        auto legend = a;
        for (auto k : kOrder)
        {
            if (! kinds.count (k)) continue;
            const int n = kinds[k];
            auto line = legend.removeFromTop (19);
            g.setColour (drumsColour (k)); g.fillEllipse (line.removeFromLeft (14).withSizeKeepingCentre (9, 9).toFloat());
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (drumsLabel (k), line.withTrimmedRight (30), juce::Justification::centredLeft, true);
            g.setColour (Theme::muted);
            g.drawText (juce::String (n), line, juce::Justification::centredRight);
        }
        // the verdict
        auto v = verdictArea.reduced (0, 4);
        juce::String text; juce::Colour c; char kind;
        if (withDrums == 0) { text = "InstantDrummer was off in this song, so the Virtual Drummer is too."; c = Theme::muted; kind = 'i'; }
        else if (real == withDrums)
        {
            text = "These are the drums InstantDrummer played, transcribed from "
                 + (kinds.count (Drums::stems) ? juce::String ("its drum stems.") : im.usedExport ? "the song's export, " + im.songExport.getFileName() + "." : juce::String ("the song's bounce."));
            c = juce::Colour (0xff57e36c); kind = 'v';
        }
        else
        {
            const int stand = withDrums - real;
            text = plural (stand, "riff plays", "riffs play") + " RiffForge patterns in InstantDrummer's style. "
                 + (im.exportRejected ? "The export doesn't have this song's takes in it (another mix or version?)."
                    : exportOffered && ! im.riffFile ? "Use the song's export for the real drums." : "They're close, not what it played.");
            c = juce::Colour (0xfff5a623); kind = '!';
        }
        icon (g, v.removeFromLeft (18).withSizeKeepingCentre (18, 18).toFloat(), c, kind);
        v.removeFromLeft (8);
        g.setColour (Theme::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (text, v, juce::Justification::centredLeft, 3, 1.0f);

        // what RiffForge looked for, best first: found (a tick) or not (a dash)
        lookedTips.clear();
        if (im.riffFile)
        {   // a riff on its own: there's no song export or bounce to look for
            g.setColour (Theme::line); g.fillRect (looked.removeFromTop (1));
            looked.removeFromTop (6);
            auto tip = looked;
            icon (g, tip.removeFromLeft (14).withSizeKeepingCentre (12, 12).withY (tip.getY() + 2).toFloat(), Theme::thumb, 'i');
            tip.removeFromLeft (6);
            g.setColour (Theme::text);
            g.setFont (juce::FontOptions (11.5f));
            g.drawFittedText (withDrums > real ? "A riff on its own. Have a WAV of it from RiffWorks? VIRTUAL DRUMMER > SESSION > Drums from audio... transcribes its drums."
                                               : "A riff on its own, exported from RiffWorks.",
                              tip, juce::Justification::topLeft, 3, 1.0f);
        }
        else
        {
        g.setColour (Theme::line); g.fillRect (looked.removeFromTop (1));
        looked.removeFromTop (4);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText ("LOOKED FOR", looked.removeFromTop (16), juce::Justification::centredLeft);
        const int stems = kinds.count (Drums::stems) ? kinds[Drums::stems] : 0;
        // each: 2 found and used (a tick), 1 found but not usable (a "!"), 0 not found (a dash)
        juce::String exportText;
        int exportState = 0;
        const auto exportName = im.songExport != juce::File() ? im.songExport.getFileName() : im.exportsTried.joinIntoString (", ");
        if (! im.bounceRiff.isEmpty()) exportText = "Song's export: not needed (the bounce has the drums)";
        else if (im.usedExport) { exportText = "Song's export: " + exportName + (im.exportChosen ? " (you chose it)" : juce::String()); exportState = 2; }
        else if (im.exportRejected || im.exportChosen)
        {
            exportText = "Song's export: " + exportName + " doesn't match the takes";
            exportState = 1;
        }
        else if (! im.exportsTried.isEmpty()) { exportText = "Song's export: " + exportName + (im.exportsTried.size() == 1 ? " isn't" : " aren't") + " this song"; exportState = 1; }
        else exportText = "Song's export: none next to the song";
        const std::array<std::pair<int, juce::String>, 3> items {{
            { stems > 0 ? 2 : im.layersFolder ? 1 : 0,
              stems > 0 ? "Drum stems (Layers folder): used for " + plural (stems, "riff", "riffs")
                        : im.layersFolder ? juce::String ("Drum stems: a Layers folder, but no drums in it for these riffs")
                                          : juce::String ("Drum stems: no Layers folder next to the song") },
            { im.bounceRiff.isNotEmpty() ? 2 : 0, im.bounceRiff.isNotEmpty() ? "Bounce in the song (Mix To Riff): found, " + im.bounceRiff
                                                                             : juce::String ("Bounce in the song (Mix To Riff): not found") },
            { exportState, exportText } }};
        for (auto& [state, t] : items)
        {
            auto line = looked.removeFromTop (17);
            auto dot = line.removeFromLeft (14).withSizeKeepingCentre (12, 12).toFloat();
            if (state == 2) icon (g, dot, juce::Colour (0xff57e36c), 'v');
            else if (state == 1) icon (g, dot, juce::Colour (0xfff5a623), '!');
            else { const auto c = juce::Colour (0xff6a6d7e); g.setColour (c); g.drawEllipse (dot.reduced (0.5f), 1.2f); g.fillRect (dot.withSizeKeepingCentre (6, 1.5f)); }
            line.removeFromLeft (6);
            g.setColour (state > 0 ? Theme::text : Theme::muted);
            g.setFont (juce::FontOptions (11.5f));
            g.drawText (t, line, juce::Justification::centredLeft, true);
            lookedTips.push_back ({ line, t });   // (the whole line on hover, when it doesn't fit)
        }
        }
    }

    // ---- the riffs
    {
        panelBox (g, tableArea, {});
        const auto cols = Table::columns (table->getWidth());
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold).withKerningFactor (0.12f));
        const char* heads[] = { "RIFF", "TEMPO", "TIME", "BARS", "LAYERS", "FX", "DRUMS" };
        for (size_t i = 0; i < cols.size(); ++i)
            g.drawText (heads[i], tableView.getX() + cols[i].first, tableArea.getY(), cols[i].second, 30, juce::Justification::centredLeft);
    }

    // ---- 2.4.5: the effects from RiffWorks
    if (effects.isVisible())
    {
        panelBox (g, effectsArea, {});
        auto h = effectsArea.reduced (12, 0).withHeight (26);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText ("EFFECTS FROM RIFFWORKS", h, juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("now RIFF FX and each layer's FX", h, juce::Justification::centredRight);
    }
    // ---- what didn't come across exactly
    if (! im.notes.isEmpty())
    {
        panelBox (g, notesArea, {});
        auto h = notesArea.reduced (12, 0).withHeight (26);
        icon (g, h.removeFromLeft (14).withSizeKeepingCentre (14, 14).toFloat(), Theme::thumb, 'i');
        h.removeFromLeft (8);
        g.setColour (Theme::muted);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold).withKerningFactor (0.14f));
        g.drawText ("GOOD TO KNOW", h, juce::Justification::centredLeft);
    }
}
