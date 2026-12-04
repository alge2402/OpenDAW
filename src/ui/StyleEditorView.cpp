#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/StyleEditorView.h>
#include <opendaw/ui/Theme.h>
#include <cmath>
namespace opendaw::ui
{
namespace
{
juce::String text(const std::string &s) { return juce::String::fromUTF8(s.c_str()); }
constexpr float left = 130, step = 30, row = 24;
l10n::Text roleName(int index)
{
    static const l10n::Text keys[]{"style.root","style.third","style.fifth","style.seventh","style.octave","style.chromatic"};
    return l10n::tr(keys[std::clamp(index,0,5)]);
}
void label(l10n::Label &l, const l10n::Text &s)
{
    l.setText(s, juce::dontSendNotification);
    l.setFont(juce::FontOptions(12));
}
void slider(l10n::Slider &s, double low, double high, double increment)
{
    s.setRange(low, high, increment);
    s.setSliderStyle(l10n::Slider::IncDecButtons);
    s.setTextBoxStyle(l10n::Slider::TextBoxLeft, false, 65, 24);
}
} // namespace
StylePatternCanvas::StylePatternCanvas(control::CommandService &c)
    : commands_(c), generation_(c.projectGeneration())
{
    setWantsKeyboardFocus(true);
    setOpaque(true);
}
void StylePatternCanvas::configure(int s, int p, int grid, int root, model::ChordType chord)
{
    if (generation_ != commands_.projectGeneration())
        return;
    style_ = commands_.arrangerSettings().style;
    section_ = s;
    part_ = p;
    grid_ = grid;
    root_ = root;
    chord_ = chord;
    if (p >= int(style_.parts.size()))
        return;
    setSize(int(left + step * style_.sections[s].bars * 3840 / grid),
            int(row * (style_.parts[p].role == model::ArrangerRole::drums ? lanes_.size() : 37) + 32));
    repaint();
}
void StylePatternCanvas::addLane(int n)
{
    if (std::find(lanes_.begin(), lanes_.end(), n) == lanes_.end())
        lanes_.push_back(n);
    configure(section_, part_, grid_, root_, chord_);
}
juce::Rectangle<float> StylePatternCanvas::noteBounds(const model::StyleEvent &e) const
{
    const auto &p = style_.parts[part_];
    int lane = 0;
    if (p.role == model::ArrangerRole::drums)
    {
        auto f = std::find(lanes_.begin(), lanes_.end(), e.degree);
        if (f == lanes_.end())
            return {};
        lane = int(f - lanes_.begin());
    }
    else
    {
        const int pitch = model::harmonizeArrangerPitch({root_, root_, chord_, 0, true}, p.role, e.degree, e.chromatic,
                                                     p.registerRoot + e.octave * 12, 0, 127);
        lane = p.registerRoot + 18 - pitch;
        if (lane < 0 || lane > 36)
            return {};
    }
    return {left + float(e.tick) / grid_ * step, 32 + lane * row + 2,
            std::max(8.0f, float(e.length) / grid_ * step - 2), row - 4};
}
model::StyleEvent StylePatternCanvas::at(juce::Point<float> pos) const
{
    model::StyleEvent e;
    e.part = part_;
    e.tick = std::clamp(int((pos.x - left) / step) * grid_, 0, style_.sections[section_].bars * 3840 - grid_);
    e.length = grid_;
    e.velocity = 100;
    const auto &p = style_.parts[part_];
    const int lane = std::clamp(int((pos.y - 32) / row), 0,
                                p.role == model::ArrangerRole::drums ? int(lanes_.size()) - 1 : 36);
    if (p.role == model::ArrangerRole::drums)
        e.degree = lanes_[lane];
    else
    {
        const int pitch = p.registerRoot + 18 - lane;
        const int difference = pitch - (p.registerRoot - p.registerRoot % 12 + root_);
        e.octave = int(std::floor(difference / 12.0));
        e.chromatic = difference - e.octave * 12;
        e.degree = 5;
        for (int d = 0; d < 4; ++d)
            if (model::harmonizePitch({0, 0, chord_, 0, true}, d, 60, 0, 127) % 12 == e.chromatic)
            {
                e.degree = d;
                break;
            }
        e.octave = std::clamp(e.octave, -2, 2);
    }
    return e;
}
void StylePatternCanvas::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colour(0xff111923));
    if (part_ >= int(style_.parts.size()))
        return;
    const auto &p = style_.parts[part_];
    const int rows = p.role == model::ArrangerRole::drums ? int(lanes_.size()) : 37;
    for (int y = 0; y < rows; ++y)
    {
        g.setColour(y % 2 ? juce::Colour(0xff1d2937) : juce::Colour(0xff182330));
        g.fillRect(0, int(32 + y * row), getWidth(), int(row - 1));
        g.setColour(theme::text);
        juce::String name;
        if (p.role == model::ArrangerRole::drums)
        {
            const int n = lanes_[y];
            name = juce::String(n) + " > " + juce::String(p.drumMap[n]);
            if (n == 36)
                name += " Kick";
            if (n == 38)
                name += " Snare";
            if (n == 42)
                name += " Hi-Hat";
        }
        else
            name = juce::MidiMessage::getMidiNoteName(std::clamp(p.registerRoot + 18 - y, 0, 127), true, true,
                                                      3);
        g.drawText(name, 4, int(32 + y * row), 122, 24, juce::Justification::centredLeft);
    }
    const int cells = style_.sections[section_].bars * 3840 / grid_;
    for (int i = 0; i <= cells; ++i)
    {
        const float x = left + i * step;
        g.setColour(i % (3840 / grid_) ? juce::Colour(0xff344253) : juce::Colour(0xff75869b));
        g.drawVerticalLine(int(x), 32, float(getHeight()));
        if (i % (3840 / grid_) == 0)
        {
            g.setColour(theme::text);
            g.drawText(l10n::tr("style.bar_prefix") + juce::String(i / (3840 / grid_) + 1), int(x + 3), 1, 110, 30,
                       juce::Justification::centredLeft);
        }
    }
    for (const auto &e : style_.sections[section_].events)
        if (e.part == part_)
        {
            const auto b = noteBounds(dragging_ && e.id == selected_ ? drag_ : e);
            if (b.isEmpty())
                continue;
            g.setColour(e.id == selected_
                            ? juce::Colour(0xffffbb55)
                            : juce::Colour(0xff51b7ba).withAlpha(.35f + .65f * e.velocity / 127));
            g.fillRoundedRectangle(b, 3);
            g.setColour(juce::Colours::black);
            if (b.getWidth() > 40)
                g.drawText(p.role == model::ArrangerRole::drums
                               ? juce::String(e.velocity)
                               : roleName(e.degree) + " " + juce::String(e.velocity),
                           b.reduced(3).toNearestInt(), juce::Justification::centredLeft);
        }
}
void StylePatternCanvas::send(control::StylePattern c)
{
    const auto r = generation_ == commands_.projectGeneration()
                       ? commands_.execute(c)
                       : control::Result{control::Error::staleRevision};
    if (onResult)
        onResult(r);
    configure(section_, part_, grid_, root_, chord_);
}
void StylePatternCanvas::mouseDown(const juce::MouseEvent &e)
{
    grabKeyboardFocus();
    if (part_ >= int(style_.parts.size()) || e.x < left || e.y < 32)
        return;
    selected_ = 0;
    for (const auto &n : style_.sections[section_].events)
        if (n.part == part_ && noteBounds(n).contains(e.position))
        {
            selected_ = n.id;
            original_ = drag_ = n;
            break;
        }
    if (onSelect)
        onSelect(selected_);
    if (e.mods.isRightButtonDown())
    {
        repaint();
        return;
    }
    control::StylePattern c;
    c.section = section_;
    c.part = part_;
    c.noteId = selected_;
    if (selected_ && (e.mods.isAltDown() || style_.parts[part_].role == model::ArrangerRole::drums))
    {
        c.action = control::StylePattern::Action::remove;
        send(c);
        selected_ = 0;
    }
    else if (selected_)
    {
        dragging_ = true;
        anchor_ = e.position;
        resize_ = e.x > noteBounds(original_).getRight() - 7;
    }
    else
    {
        c.note = at(e.position);
        c.action = control::StylePattern::Action::add;
        send(c);
    }
    repaint();
}
void StylePatternCanvas::mouseDrag(const juce::MouseEvent &e)
{
    if (!dragging_)
        return;
    drag_ = original_;
    const int dt = int(std::round((e.position.x - anchor_.x) / step)) * grid_;
    if (resize_)
        drag_.length =
            std::clamp(original_.length + dt, 1, style_.sections[section_].bars * 3840 - original_.tick);
    else
    {
        drag_.tick =
            std::clamp(original_.tick + dt, 0, style_.sections[section_].bars * 3840 - original_.length);
        const auto p = at({e.position.x, e.position.y});
        drag_.degree = p.degree;
        drag_.octave = p.octave;
        drag_.chromatic = p.chromatic;
    }
    repaint();
}
void StylePatternCanvas::mouseUp(const juce::MouseEvent &)
{
    if (!dragging_)
        return;
    dragging_ = false;
    if (drag_ != original_)
    {
        control::StylePattern c;
        c.action = control::StylePattern::Action::update;
        c.section = section_;
        c.part = part_;
        c.noteId = selected_;
        c.note = drag_;
        send(c);
    }
    repaint();
}
bool StylePatternCanvas::keyPressed(const juce::KeyPress &k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
    {
        if (selected_)
        {
            control::StylePattern c;
            c.action = control::StylePattern::Action::remove;
            c.section = section_;
            c.part = part_;
            c.noteId = selected_;
            send(c);
            selected_ = 0;
        }
        return true;
    }
    return false;
}
StyleEditorView::StyleEditorView(control::CommandService &c)
    : commands_(c), partControls_(c), canvas_(c), generation_(c.projectGeneration())
{
    setSize(1260, 930);
    setWantsKeyboardFocus(true);
    addAndMakeVisible(partControls_);
    partControls_.onSelect=[this](int index){if(parts_.getNumItems()!=int(commands_.arrangerSettings().style.parts.size()))refresh();parts_.setSelectedId(index+1,juce::dontSendNotification);selected_=0;refresh();};
    partControls_.onResult=[this](const auto& result){status_.setText(result.ok()?l10n::tr("parts.applied"):l10n::errorText(result.error),juce::dontSendNotification);};
    partControls_.onInstrument=[this](auto id){if(onInstrument)onInstrument(id);};partControls_.onSampler=[this](auto id){if(onSampler)onSampler(id);};partControls_.onVst=[this](auto id){if(onVst)onVst(id);};
    viewport_.setViewedComponent(&canvas_, false);
    viewport_.setScrollBarsShown(true, true);
    for (auto *x : std::initializer_list<juce::Component *>{&actualInstrument_,
                                                            &title_,
                                                            &status_,
                                                            &help_,
                                                            &format_,
                                                            &viewport_,
                                                            &sections_,
                                                            &parts_,
                                                            &library_,
                                                            &grid_,
                                                            &transition_,
                                                            &next_,
                                                            &target_,
                                                            &test_,
                                                            &role_,
                                                            &clip_,
                                                            &refType_,
                                                            &quantum_,
                                                            &bars_,
                                                            &tempo_,
                                                            &channel_,
                                                            &register_,
                                                            &low_,
                                                            &high_,
                                                            &volume_,
                                                            &pan_,
                                                            &velocityPercent_,
                                                            &noteVelocity_,
                                                            &octave_,
                                                            &chromatic_,
                                                            &sourceDrum_,
                                                            &destDrum_,
                                                            &refMidi_,
                                                            &enabled_,
                                                            &allowChromatic_,
                                                            &instrument_,
                                                            &midi_,
                                                            &preview_,
                                                            &stop_,
                                                            &tempoButton_,
                                                            &copy_,
                                                            &paste_,
                                                            &double_,
                                                            &clear_,
                                                            &quantize_,
                                                            &map_,
                                                            &lane_,
                                                            &importClip_,
                                                            &font_,
                                                            &sampler_,
                                                            &vst_})
        addAndMakeVisible(x);
    const l10n::Text actions[]{l10n::tr("common.new"), l10n::tr("common.open"), l10n::tr("common.save"), l10n::tr("common.save_as"),
                                    l10n::tr("common.duplicate"), l10n::tr("common.rename"), l10n::tr("common.import"), l10n::tr("common.export"),
                                    l10n::tr("common.undo"),        l10n::tr("common.redo")};
    for (int i = 0; i < 10; ++i)
    {
        addAndMakeVisible(files_[i]);
        files_[i].setButtonText(actions[i]);
        files_[i].onClick = [this, i]
        {
            using A = control::StyleLibrary::Action;
            switch (i)
            {
            case 0:
                resolveDirty([this] { library(A::create); });
                break;
            case 1:
            case 6:
                resolveDirty([this, i] { chooseFile(false, i == 6); });
                break;
            case 2:
                if (commands_.styleEditorFile().empty())
                    chooseFile(true);
                else
                    library(A::save);
                break;
            case 3:
            case 7:
                chooseFile(true);
                break;
            case 4:
                library(A::duplicate);
                break;
            case 5:
            {
                control::StyleLibrary cmd;
                cmd.action = A::rename;
                cmd.name = meta_[0].getText().toStdString();
                send(cmd);
                break;
            }
            case 8:
                send(control::Undo{});
                break;
            case 9:
                send(control::Redo{});
                break;
            }
        };
    }
    const l10n::Text names[]{l10n::tr("style.name"),    l10n::tr("common.category"), l10n::tr("common.author"),
                                  l10n::tr("common.description"), "Tags",      "Instrument / Referenz"};
    for (int i = 0; i < 6; ++i)
    {
        addAndMakeVisible(meta_[i]);
        addAndMakeVisible(metaLabels_[i]);
        label(metaLabels_[i], names[i]);
        meta_[i].setInputRestrictions(128);
        meta_[i].onReturnKey = [this] { metadata(); };
        meta_[i].onFocusLost = [this] { metadata(); };
    }
    meta_[5].setVisible(false);
    metaLabels_[5].setVisible(false);
    instrument_.setInputRestrictions(128);
    instrument_.setTextToShowWhenEmpty(juce::String::fromUTF8("Instrumentenhinweis für Style-Austausch"), juce::Colours::grey);
    sourceDrum_.setTooltip(l10n::tr("style.source_note"));
    destDrum_.setTooltip(l10n::tr("style.destination_note"));
    refMidi_.setTooltip(juce::String::fromUTF8("MIDI-Grundton der ausdrücklichen Akkordreferenz für den Clipimport"));
    instrument_.onFocusLost = [this] { settings(); };
    instrument_.onReturnKey = [this] { settings(); };
    const l10n::Text labels[]{l10n::tr("style.section"),        l10n::tr("style.part"),   l10n::tr("style.bars"),          "Tempo",
                                   l10n::tr("style.channel"),       l10n::tr("style.register"),       l10n::tr("style.low"),   l10n::tr("style.high"),
                                   l10n::tr("style.target_volume"), l10n::tr("style.target_pan"),       "Velocity %",     l10n::tr("style.target_instrument"),
                                   l10n::tr("style.transition"),        l10n::tr("style.next_section"), l10n::tr("style.grid"),         l10n::tr("style.test_chord"),
                                   l10n::tr("style.note_velocity"),   l10n::tr("style.octave_register"),      l10n::tr("style.chromatic_range"), l10n::tr("style.change_grid"),
                                   l10n::tr("style.harmonic_role")};
    for (int i = 0; i < 21; ++i)
    {
        addAndMakeVisible(labels_[i]);
        label(labels_[i], labels[i]);
    }
    for (int i = 0; i < 8; ++i)
    {
        sections_.addItem(model::arrangerSectionName(model::ArrangerSection(i)), i + 1);
        next_.addItem(model::arrangerSectionName(model::ArrangerSection(i)), i + 1);
    }
    sections_.setSelectedId(2, juce::dontSendNotification);
    sections_.onChange = [this]
    {
        selected_ = 0;
        refresh();
    };
    parts_.onChange = [this]
    {
        if (generation_ != commands_.projectGeneration())
            return;
        selected_ = 0;
        refresh();
        const auto cfg = commands_.arrangerSettings();
        viewport_.setViewPosition(0, cfg.style.parts[part()].role == model::ArrangerRole::drums
                                         ? 0
                                         : std::max(0, 464 - viewport_.getHeight() / 2));
    };
    for (auto *x :
         {&bars_, &tempo_, &channel_, &register_, &low_, &high_, &volume_, &pan_, &velocityPercent_})
        x->onValueChange = [this] { settings(); };
    slider(bars_, 1, 8, 1);
    slider(tempo_, 20, 400, 1);
    slider(channel_, 0, 16, 1);
    slider(register_, 0, 127, 1);
    register_.setTooltip(
        "Oktavregister als MIDI-Ankernote; Halbton-Transposition unter MIDI / Transposition.");
    slider(low_, 0, 127, 1);
    slider(high_, 0, 127, 1);
    slider(volume_, 0, 2, .01);
    slider(pan_, -1, 1, .01);
    slider(velocityPercent_, 1, 200, 1);
    slider(noteVelocity_, 1, 127, 1);
    slider(octave_, -2, 2, 1);
    slider(chromatic_, 0, 11, 1);
    slider(sourceDrum_, 0, 127, 1);
    slider(destDrum_, -1, 127, 1);
    slider(refMidi_, 0, 127, 1);
    for (auto *x : {&transition_, &next_, &quantum_})
        x->onChange = [this] { settings(); };
    target_.onChange = [this]
    {
        if (updating_ || generation_ != commands_.projectGeneration())
            return;
        auto cfg = commands_.arrangerSettings();
        cfg.style.sections[section()].parts[part()].target = target_.getSelectedId() - 2;
        send(control::ArrangerEdit{cfg});
    };
    transition_.addItemList({l10n::tr("style.auto_transition"), l10n::tr("style.repeat"), l10n::tr("common.stop"), l10n::tr("style.next_section")},
                            1);
    for (int i = 0; i < 6; ++i)
        role_.addItem(roleName(i), i + 1);
    role_.onChange = [this] { noteSettings(); };
    for (auto *x : {&noteVelocity_, &octave_, &chromatic_})
        x->onValueChange = [this] { noteSettings(); };
    enabled_.onClick = [this] { settings(); };
    for (int n : {120, 240, 480, 960})
        grid_.addItem("1/" + juce::String(3840 / n), n);
    grid_.setSelectedId(240, juce::dontSendNotification);
    grid_.onChange = [this] { refresh(); };
    for (int n : {120, 240, 480, 960, 1920, 3840})
        quantum_.addItem(n == 3840 ? l10n::tr("style.bar") : l10n::Text("1/" + juce::String(3840 / n)), n);
    test_.addItemList({"C", "Am", "F", "G7", "Dm7"}, 1);
    test_.setSelectedId(1, juce::dontSendNotification);
    test_.onChange = [this] { refresh(); };
    for (int i = 0; i < 10; ++i)
        refType_.addItem(l10n::tr("style.chord") + " " + model::chordSuffix(model::ChordType(i)), i + 1);
    refType_.setSelectedId(1, juce::dontSendNotification);
    refMidi_.setValue(36, juce::dontSendNotification);
    preview_.onClick = [this]
    {
        if (generation_ != commands_.projectGeneration())
            return;
        const auto [root, type] = testChord();
        const auto r = commands_.execute(control::StylePreview{true, section(), root, type});
        pendingPreview_ = r.error == control::Error::engineUnavailable;
        if (pendingPreview_)
            status_.setText(l10n::tr("style.wait_engine"),
                            juce::dontSendNotification);
        if (!pendingPreview_)
            status_.setText(r.ok() ? l10n::tr("style.preview_started") : l10n::errorText(r.error),
                            juce::dontSendNotification);
    };
    stop_.onClick = [this]
    {
        pendingPreview_ = false;
        send(control::StylePreview{false});
    };
    tempoButton_.onClick = [this] { send(control::SetTempo{commands_.arrangerSettings().style.tempo}); };
    copy_.onClick = [this]
    {
        clipboard_.clear();
        const auto cfg = commands_.arrangerSettings();
        clipboardBars_ = cfg.style.sections[section()].bars;
        for (const auto &e : cfg.style.sections[section()].events)
            if (e.part == part())
                clipboard_.push_back(e);
        status_.setText(l10n::tr("style.pattern_copied"), juce::dontSendNotification);
    };
    paste_.onClick = [this]
    {
        control::StylePattern p;
        p.action = control::StylePattern::Action::replace;
        p.section = section();
        p.part = part();
        p.notes = clipboard_;
        send(p);
    };
    clear_.onClick = [this] { pattern(control::StylePattern::Action::clear); };
    quantize_.onClick = [this] { pattern(control::StylePattern::Action::quantize); };
    double_.onClick = [this]
    {
        auto cfg = commands_.arrangerSettings();
        auto &s = cfg.style.sections[section()];
        if (s.bars > 4)
            return;
        const int length = s.bars * 3840;
        s.bars *= 2;
        std::uint64_t id = 1;
        for (const auto &sec : cfg.style.sections)
            for (const auto &n : sec.events)
                id = std::max(id, n.id + 1);
        const auto notes = s.events;
        for (auto n : notes)
            if (n.part == part())
            {
                n.tick += length;
                n.id = id++;
                s.events.push_back(n);
            }
        std::stable_sort(s.events.begin(), s.events.end(),
                         [](const auto &a, const auto &b) { return a.tick < b.tick; });
        send(control::ArrangerEdit{cfg});
    };
    map_.onClick = [this]
    {
        if (generation_ != commands_.projectGeneration())
            return;
        auto cfg = commands_.arrangerSettings();
        cfg.style.parts[part()].drumMap[int(sourceDrum_.getValue())] = int(destDrum_.getValue());
        send(control::ArrangerEdit{cfg});
    };
    lane_.onClick = [this] { canvas_.addLane(int(sourceDrum_.getValue())); };
    sourceDrum_.onValueChange = [this]
    {
        if (generation_ != commands_.projectGeneration())
            return;
        if (!updating_)
        {
            const auto cfg = commands_.arrangerSettings();
            destDrum_.setValue(cfg.style.parts[part()].drumMap[int(sourceDrum_.getValue())],
                               juce::dontSendNotification);
        }
    };
    importClip_.onClick = [this]
    {
        const int choice = clip_.getSelectedId() - 1;
        if (choice < 0 || choice >= int(clips_.size()))
            return;
        control::StylePattern p;
        p.action = control::StylePattern::Action::importClip;
        p.section = section();
        p.part = part();
        p.clip = clips_[choice];
        p.referenceMidi = int(refMidi_.getValue());
        p.referenceType = model::ChordType(refType_.getSelectedId() - 1);
        p.allowChromatic = allowChromatic_.getToggleState();
        send(p);
    };
    auto instrument = [this](int type)
    {
        if (generation_ != commands_.projectGeneration())
            return;
        const auto cfg = commands_.arrangerSettings();
        const int mapped = cfg.style.sections[section()].parts[part()].target;
        const auto id = cfg.parts[mapped < 0 ? part() : mapped].trackId;
        if (type == 0 && onInstrument)
            onInstrument(id);
        if (type == 1 && onSampler)
            onSampler(id);
        if (type == 2 && onVst)
            onVst(id);
        if (type == 3 && onMidiSettings)
            onMidiSettings(id);
    };
    midi_.onClick = [instrument] { instrument(3); };
    font_.onClick = [instrument] { instrument(0); };
    sampler_.onClick = [instrument] { instrument(1); };
    vst_.onClick = [instrument] { instrument(2); };
    library_.onChange = [this]
    {
        const int n = library_.getSelectedId() - 1;
        if (updating_ || n < 0 || n >= int(catalog_.size()))
            return;
        const auto file = catalog_[n].path;
        resolveDirty([this, file]
                     { send(control::StyleLibrary{control::StyleLibrary::Action::open, file}); });
    };
    canvas_.onSelect = [this](auto id) { selectNote(id); };
    canvas_.onResult = [this](const auto &r)
    {
        status_.setText(r.ok() ? l10n::tr("style.pattern_edited") : l10n::errorText(r.error),
                        juce::dontSendNotification);
        refresh();
    };
    help_.setText(
        juce::String::fromUTF8("Drums: Klick schaltet Step; Rechtsklick wählt Velocity. Piano-Roll: setzen, ziehen, rechter Rand = "
        "Länge; Alt-Klick/Entf löscht.\nNoten folgen Akkordrollen. Alle Änderungen sind im Projekt "
        "eingebettet. Vorschau nutzt Songtempo; Styletempo bei Bedarf anwenden."),
        juce::dontSendNotification);
    refresh();
    startTimerHz(10);
}
StyleEditorView::~StyleEditorView()
{
    stopTimer();
    if (generation_ == commands_.projectGeneration())
        (void)commands_.execute(control::StylePreview{false});
}
int StyleEditorView::section() const { return std::clamp(sections_.getSelectedId() - 1, 0, 7); }
int StyleEditorView::part() const { return std::max(0, parts_.getSelectedId() - 1); }
int StyleEditorView::grid() const { return std::max(120, grid_.getSelectedId()); }
std::pair<int, model::ChordType> StyleEditorView::testChord() const
{
    switch (test_.getSelectedId())
    {
    case 2:
        return {9, model::ChordType::minor};
    case 3:
        return {5, model::ChordType::major};
    case 4:
        return {7, model::ChordType::dominant7};
    case 5:
        return {2, model::ChordType::minor7};
    default:
        return {0, model::ChordType::major};
    }
}
bool StyleEditorView::send(const control::Command &c)
{
    if (generation_ != commands_.projectGeneration())
    {
        status_.setText(l10n::tr("style.project_changed"), juce::dontSendNotification);
        return false;
    }
    const auto r = commands_.execute(c);
    status_.setText(r.ok() ? text(commands_.styleEditorMessage().empty() ? std::string("Änderung übernommen")
                                                                         : commands_.styleEditorMessage())
                           : l10n::errorText(r.error),
                    juce::dontSendNotification);
    refresh();
    return r.ok();
}
void StyleEditorView::library(control::StyleLibrary::Action a)
{
    catalog_.clear();
    send(control::StylePreview{false});
    control::StyleLibrary c;
    c.action = a;
    if (a == control::StyleLibrary::Action::duplicate)
        c.name = meta_[0].getText().toStdString() + " Kopie";
    send(c);
}
void StyleEditorView::pattern(control::StylePattern::Action a)
{
    control::StylePattern c;
    c.action = a;
    c.section = section();
    c.part = part();
    c.grid = grid();
    send(c);
}
void StyleEditorView::metadata()
{
    if (generation_ != commands_.projectGeneration())
        return;
    if (updating_)
        return;
    auto cfg = commands_.arrangerSettings();
    auto &s = cfg.style;
    s.name = meta_[0].getText().toStdString();
    s.category = meta_[1].getText().toStdString();
    s.author = meta_[2].getText().toStdString();
    s.description = meta_[3].getText().toStdString();
    s.tags = meta_[4].getText().toStdString();
    if (s != commands_.arrangerSettings().style)
        send(control::ArrangerEdit{cfg});
}
void StyleEditorView::settings()
{
    if (generation_ != commands_.projectGeneration())
        return;
    if (updating_)
        return;
    auto cfg = commands_.arrangerSettings();
    auto &s = cfg.style;
    auto &p = s.parts[part()];
    auto &sec = s.sections[section()];
    auto &sp = sec.parts[part()];
    s.tempo = tempo_.getValue();
    sec.bars = int(bars_.getValue());
    sec.quantization = quantum_.getSelectedId();
    sec.transition = transition_.getSelectedId() - 1;
    sec.next = sec.transition == 3 ? next_.getSelectedId() - 1 : -1;
    sp.channel = int(channel_.getValue());
    p.registerRoot = int(register_.getValue());
    p.low = int(low_.getValue());
    p.high = int(high_.getValue());
    const int destination = sp.target < 0 ? part() : sp.target;
    auto &mix = s.parts[destination];
    mix.volume = volume_.getValue();
    mix.pan = pan_.getValue();
    mix.instrumentHint = instrument_.getText().toStdString();
    cfg.parts[destination].volume = mix.volume;
    cfg.parts[destination].pan = mix.pan;
    sp.enabled = enabled_.getToggleState();
    sp.target = target_.getSelectedId() - 2;
    sp.velocityPercent = int(velocityPercent_.getValue());
    send(control::ArrangerEdit{cfg});
}
void StyleEditorView::selectNote(std::uint64_t id)
{
    if (generation_ != commands_.projectGeneration())
        return;
    selected_ = id;
    const juce::ScopedValueSetter<bool> guard(updating_, true);
    const auto cfg = commands_.arrangerSettings();
    bool found = false;
    for (const auto &n : cfg.style.sections[section()].events)
        if (n.id == id)
        {
            found = true;
            noteVelocity_.setValue(n.velocity, juce::dontSendNotification);
            octave_.setValue(n.octave, juce::dontSendNotification);
            chromatic_.setValue(n.chromatic, juce::dontSendNotification);
            role_.setSelectedId(std::clamp(n.degree + 1, 1, 6), juce::dontSendNotification);
        }
    selected_ = found ? id : 0;
    const bool selected = found, drums = cfg.style.parts[part()].role == model::ArrangerRole::drums;
    noteVelocity_.setEnabled(selected);
    octave_.setEnabled(selected && !drums);
    chromatic_.setEnabled(selected && !drums);
    role_.setEnabled(selected && !drums);
}
void StyleEditorView::noteSettings()
{
    if (generation_ != commands_.projectGeneration())
        return;
    if (updating_ || !selected_)
        return;
    const auto cfg = commands_.arrangerSettings();
    for (auto n : cfg.style.sections[section()].events)
        if (n.id == selected_)
        {
            n.velocity = int(noteVelocity_.getValue());
            if (cfg.style.parts[part()].role != model::ArrangerRole::drums)
            {
                n.degree = role_.getSelectedId() - 1;
                n.octave = int(octave_.getValue());
                n.chromatic = int(chromatic_.getValue());
            }
            control::StylePattern c;
            c.action = control::StylePattern::Action::update;
            c.section = section();
            c.part = part();
            c.noteId = n.id;
            c.note = n;
            send(c);
            break;
        }
}
void StyleEditorView::refresh()
{
    if (generation_ != commands_.projectGeneration())
        return;
    const juce::ScopedValueSetter<bool> guard(updating_, true);
    const auto cfg = commands_.arrangerSettings();
    if (cfg.style.parts.empty())
        return;
    const auto &s = cfg.style;
    const int p = std::min(part(), int(s.parts.size()) - 1);
    const auto &sec = s.sections[section()];
    const auto &sp = sec.parts[p];
    const auto &part = s.parts[p];
    title_.setText(l10n::tr("style.editor_heading") + juce::String(commands_.styleEditorDirty() ? " *" : ""),
                   juce::dontSendNotification);
    title_.setFont(juce::FontOptions(22));
    format_.setText(l10n::tr("style.format_prefix") + juce::String(s.version) + " | 4/4 | 960 PPQ",
                    juce::dontSendNotification);
    std::array<std::string, 5> values{s.name, s.category, s.author, s.description, s.tags};
    for (int i = 0; i < 5; ++i)
        if (!meta_[i].hasKeyboardFocus(true))
            meta_[i].setText(text(values[i]), false);
    parts_.clear(juce::dontSendNotification);
    target_.clear(juce::dontSendNotification);
    target_.addItem(l10n::tr("style.own_part"), 1);
    for (int i = 0; i < int(s.parts.size()); ++i)
    {
        parts_.addItem(text(s.parts[i].name), i + 1);
        target_.addItem(text(s.parts[i].name), i + 2);
    }
    parts_.setSelectedId(p + 1, juce::dontSendNotification);
    partControls_.refresh(p);
    target_.setSelectedId(sp.target + 2, juce::dontSendNotification);
    bars_.setValue(sec.bars, juce::dontSendNotification);
    tempo_.setValue(s.tempo, juce::dontSendNotification);
    channel_.setValue(sp.channel, juce::dontSendNotification);
    register_.setValue(part.registerRoot, juce::dontSendNotification);
    low_.setValue(part.low, juce::dontSendNotification);
    high_.setValue(part.high, juce::dontSendNotification);
    const int destination = sp.target < 0 ? p : sp.target;
    volume_.setValue(cfg.parts[destination].volume, juce::dontSendNotification);
    pan_.setValue(cfg.parts[destination].pan, juce::dontSendNotification);
    velocityPercent_.setValue(sp.velocityPercent, juce::dontSendNotification);
    enabled_.setToggleState(sp.enabled, juce::dontSendNotification);
    transition_.setSelectedId(sec.transition + 1, juce::dontSendNotification);
    next_.setSelectedId(std::max(1, sec.next + 1), juce::dontSendNotification);
    next_.setEnabled(sec.transition == 3);
    quantum_.setSelectedId(sec.quantization, juce::dontSendNotification);
    if (!instrument_.hasKeyboardFocus(true))
        instrument_.setText(text(s.parts[destination].instrumentHint), false);
    const auto trackId = cfg.parts[destination].trackId;
    juce::String actual = "Ziel: nicht zugeordnet";
    for (const auto &track : commands_.tracks().items)
        if (track.id == trackId)
            actual = track.instrument.kind == model::InstrumentKind::soundFont
                         ? "Ziel: SoundFont " + juce::String(track.instrument.bank) + ":" +
                               juce::String(track.instrument.program)
                     : track.instrument.kind == model::InstrumentKind::sampler
                         ? "Ziel: Sampler"
                         : "Ziel: Sinus-Testklang (Instrument zuordnen)";
    for (const auto &slot : commands_.pluginSlots().items)
        if (slot.instrument && slot.channel == trackId)
            actual = "Ziel: VST3 " + text(slot.description.name);
    actualInstrument_.setText(actual, juce::dontSendNotification);
    const bool drums = part.role == model::ArrangerRole::drums;
    for (auto *value : {&register_, &low_, &high_})
        value->setEnabled(!drums);
    for (auto *x : std::initializer_list<juce::Component *>{&sourceDrum_, &destDrum_, &map_, &lane_})
        x->setEnabled(drums);
    destDrum_.setValue(part.drumMap[int(sourceDrum_.getValue())], juce::dontSendNotification);
    const auto [root, type] = testChord();
    canvas_.configure(section(), p, grid(), root, type);
    selectNote(selected_);
    const int oldClip = clip_.getSelectedId();
    clip_.clear(juce::dontSendNotification);
    clips_.clear();
    for (const auto &track : commands_.tracks().items)
        for (const auto &c : commands_.clips(track.id).items)
        {
            clips_.push_back(c.id);
            clip_.addItem(text(track.name + " / " + c.name), int(clips_.size()));
        }
    clip_.setSelectedId(std::min(std::max(1, oldClip), int(clips_.size())), juce::dontSendNotification);
    clip_.setTextWhenNothingSelected(l10n::tr("style.no_midi"));
    if (catalog_.empty())
        catalog_ = commands_.arrangerStyles();
    library_.clear(juce::dontSendNotification);
    for (std::size_t i = 0; i < catalog_.size(); ++i)
        library_.addItem(text(catalog_[i].name), int(i + 1));
    library_.setTextWhenNothingSelected(l10n::tr("style.library_search"));
    revision_ = commands_.snapshot().revision;
}
void StyleEditorView::timerCallback()
{
    if (generation_ != commands_.projectGeneration())
    {
        pendingPreview_ = false;
        setEnabled(false);
        status_.setText(l10n::tr("style.project_changed"), juce::dontSendNotification);
        return;
    }
    if (pendingPreview_)
    {
        const auto [root, type] = testChord();
        const auto r = commands_.execute(control::StylePreview{true, section(), root, type});
        if (r.error != control::Error::engineUnavailable)
        {
            pendingPreview_ = false;
            status_.setText(r.ok() ? l10n::tr("style.preview_started") : l10n::errorText(r.error),
                            juce::dontSendNotification);
        }
    }
    if (revision_ != commands_.snapshot().revision)
        refresh();
    const auto arranger=commands_.arrangerStatus();partControls_.setEnabled(!arranger.recording&&!arranger.takeReady);
}
void StyleEditorView::chooseFile(bool save, bool, std::function<void()> after)
{
    if (chooser_)
        return;
    const auto initial = commands_.styleEditorFile().empty()
                             ? commands_.userStyleDirectory() / "MeinStyle.odstyle"
                             : commands_.styleEditorFile();
    chooser_ = std::make_unique<juce::FileChooser>(
        save ? "Style speichern / exportieren" : juce::String::fromUTF8("Style öffnen / importieren"),
        juce::File(juce::String(initial.wstring().c_str())), "*.odstyle");
    const auto revision = commands_.snapshot().revision;
    juce::Component::SafePointer<StyleEditorView> safe(this);
    chooser_->launchAsync(
        (save ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
              : juce::FileBrowserComponent::openMode) |
            juce::FileBrowserComponent::canSelectFiles,
        [safe, save, revision, after](const juce::FileChooser &chooser)
        {
            if (!safe)
                return;
            const auto file = chooser.getResult();
            juce::MessageManager::callAsync(
                [safe, file, save, revision, after]
                {
                    if (!safe)
                        return;
                    safe->chooser_.reset();
                    if (file == juce::File{})
                        return;
                    if (safe->commands_.snapshot().revision != revision)
                    {
                        safe->status_.setText(
                            juce::String::fromUTF8("Projekt wurde inzwischen geändert. Dateiauswahl erneut starten."),
                            juce::dontSendNotification);
                        return;
                    }
                    control::StyleLibrary c;
                    c.action =
                        save ? control::StyleLibrary::Action::saveAs : control::StyleLibrary::Action::open;
                    c.path = std::filesystem::path(file.getFullPathName().toWideCharPointer());
                    c.overwrite = save && file.existsAsFile();
                    safe->catalog_.clear();
                    if (safe->send(c) && after)
                        after();
                });
        });
}
void StyleEditorView::resolveDirty(std::function<void()> after)
{
    if (generation_ != commands_.projectGeneration())
    {
        after();
        return;
    }
    if (modal_)
        return;
    if (!commands_.styleEditorDirty())
    {
        after();
        return;
    }
    modal_ = true;
    juce::Component::SafePointer<StyleEditorView> safe(this);
    juce::AlertWindow::showAsync(
        juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Ungespeicherter Style")
            .withMessage(juce::String::fromUTF8("Style in einer wiederverwendbaren Datei speichern? Änderungen bleiben zusätzlich "
                         "im Projekt eingebettet."))
            .withButton(l10n::tr("common.save"))
            .withButton("Ohne Style-Datei fortfahren")
            .withButton(l10n::tr("common.cancel")),
        [safe, after](int result)
        {
            if (!safe)
                return;
            safe->modal_ = false;
            if (safe->generation_ != safe->commands_.projectGeneration())
                return;
            if (result == 1)
            {
                if (safe->commands_.styleEditorFile().empty())
                    safe->chooseFile(true, false, after);
                else if (safe->send(control::StyleLibrary{control::StyleLibrary::Action::save}))
                    after();
            }
            else if (result == 2)
                after();
        });
}
void StyleEditorView::requestClose(std::function<void()> after)
{
    if (generation_ != commands_.projectGeneration())
    {
        after();
        return;
    }
    pendingPreview_ = false;
    send(control::StylePreview{false});
    resolveDirty(std::move(after));
}
void StyleEditorView::paint(juce::Graphics &g) { g.fillAll(theme::background); }
bool StyleEditorView::keyPressed(const juce::KeyPress &k)
{
    if (k.getModifiers().isCommandDown() && k.getTextCharacter() == 'z')
    {
        send(k.getModifiers().isShiftDown() ? control::Command(control::Redo{})
                                            : control::Command(control::Undo{}));
        return true;
    }
    return false;
}
void StyleEditorView::resized()
{
    const int w = getWidth() - 24;
    title_.setBounds(12, 8, w - 260, 30);
    format_.setBounds(getWidth() - 260, 8, 248, 30);
    for (int i = 0; i < 10; ++i)
        files_[i].setBounds(12 + i * w / 10, 44, w / 10 - 4, 28);
    library_.setBounds(12, 80, 300, 28);
    midi_.setBounds(324, 80, 190, 28);
    for (int i = 0; i < 3; ++i)
    {
        int x = 12 + i * w / 3;
        metaLabels_[i].setBounds(x, 112, w / 3 - 8, 18);
        meta_[i].setBounds(x, 132, w / 3 - 8, 26);
    }
    for (int i = 3; i < 5; ++i)
    {
        int x = 12 + (i - 3) * w / 2;
        metaLabels_[i].setBounds(x, 160, w / 2 - 8, 18);
        meta_[i].setBounds(x, 180, w / 2 - 8, 26);
    }
    std::array<juce::Component *, 16> controls{
        &sections_, &parts_,           &bars_,   &tempo_,      &channel_, &register_, &low_, &high_, &volume_,
        &pan_,      &velocityPercent_, &target_, &transition_, &next_,    &grid_,     &test_};
    for (int i = 0; i < 16; ++i)
    {
        int x = 12 + (i % 8) * w / 8, y = 286 + (i / 8) * 55;
        labels_[i].setBounds(x, y, w / 8 - 6, 18);
        controls[i]->setBounds(x, y + 19, w / 8 - 6, 28);
    }
    labels_[19].setBounds(12, 398, 135, 18);
    quantum_.setBounds(12, 418, 135, 27);
    enabled_.setBounds(155, 418, 120, 27);
    actualInstrument_.setBounds(280, 398, std::max(100, w - 780), 18);
    actualInstrument_.setFont(juce::FontOptions(12));
    instrument_.setBounds(280, 418, std::max(100, w - 780), 27);
    font_.setBounds(getWidth() - 485, 418, 95, 27);
    sampler_.setBounds(getWidth() - 385, 418, 95, 27);
    vst_.setBounds(getWidth() - 285, 418, 75, 27);
    tempoButton_.setBounds(getWidth() - 205, 418, 193, 27);
    preview_.setBounds(12, 453, 100, 28);
    stop_.setBounds(118, 453, 70, 28);
    copy_.setBounds(194, 453, 95, 28);
    paste_.setBounds(295, 453, 95, 28);
    double_.setBounds(396, 453, 155, 28);
    clear_.setBounds(557, 453, 95, 28);
    quantize_.setBounds(658, 453, 125, 28);
    labels_[16].setBounds(792, 446, 110, 18);
    noteVelocity_.setBounds(792, 465, 110, 25);
    labels_[20].setBounds(910, 446, 130, 18);
    role_.setBounds(910, 465, 130, 25);
    labels_[17].setBounds(1048, 446, 85, 18);
    octave_.setBounds(1048, 465, 85, 25);
    labels_[18].setBounds(1141, 446, 100, 18);
    chromatic_.setBounds(1141, 465, 100, 25);
    const int bottom = getHeight() - 175;
    viewport_.setBounds(12, 498, w, std::max(100, bottom - 498));
    sourceDrum_.setBounds(12, bottom + 6, 95, 26);
    destDrum_.setBounds(113, bottom + 6, 95, 26);
    map_.setBounds(214, bottom + 6, 185, 26);
    lane_.setBounds(405, bottom + 6, 170, 26);
    clip_.setBounds(12, bottom + 38, 290, 26);
    refMidi_.setBounds(308, bottom + 38, 90, 26);
    refType_.setBounds(404, bottom + 38, 125, 26);
    allowChromatic_.setBounds(535, bottom + 38, 240, 26);
    importClip_.setBounds(781, bottom + 38, 205, 26);
    help_.setBounds(12, bottom + 71, w, 48);
    status_.setBounds(12, bottom + 124, w, 40);
    // Explicit offsets also apply during the initial setSize(), before children are attached.
    partControls_.setBounds(12,214,w,66);
}
bool StyleEditorView::runDynamicPartsSmokeTest()
{
    // Check the first opening at the constructor size, before tests resize the editor.
    for(auto* child:getChildren())if(child!=&partControls_ && child->isVisible() && child->getBounds().intersects(partControls_.getBounds()))return false;
    if(!partControls_.runSmokeTest())return false;
    const auto count=commands_.arrangerSettings().style.parts.size();refresh();
    if(parts_.getNumItems()!=int(count) || target_.getNumItems()!=int(count)+1)return false;
    parts_.setSelectedId(int(count),juce::sendNotificationSync);
    for(int section=0;section<8;++section)
    {
        sections_.setSelectedId(section+1,juce::sendNotificationSync);
        control::StylePattern note;note.part=int(count-1);note.section=section;note.note={int(count-1),240,240,1,0,90};
        if(!send(note))return false;
    }
    for(auto size:{juce::Point<int>{1260,930},juce::Point<int>{1920,1080}})
    {setSize(size.x,size.y);if(!getLocalBounds().contains(partControls_.getBounds()) || partControls_.getBounds().intersects(viewport_.getBounds()) || viewport_.getHeight()<100)return false;}
    return true;
}
bool StyleEditorView::runSmokeTest(bool piano)
{
    const auto check = [](bool b) { return b; };
    auto event = [this](juce::Point<int> point, int mods = juce::ModifierKeys::leftButtonModifier)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point.toFloat(),
                                juce::ModifierKeys(mods), 1, 0, 0, 0, 0, &canvas_, &canvas_,
                                juce::Time::getCurrentTime(), point.toFloat(), juce::Time::getCurrentTime(),
                                1, false);
    };
    for (int sec = 0; sec < 8; ++sec)
    {
        sections_.setSelectedId(sec + 1, juce::sendNotificationSync);
        parts_.setSelectedId(1, juce::sendNotificationSync);
        const juce::Point<int> point{135, 44};
        canvas_.mouseDown(event(point));
        canvas_.mouseUp(event(point));
        const auto cfg = commands_.arrangerSettings();
        if (cfg.style.sections[sec].events.size() != 1)
            return false;
    }
    sections_.setSelectedId(6, juce::sendNotificationSync);
    const auto before = commands_.arrangerSettings().style;
    clear_.onClick();
    if (!commands_.arrangerSettings().style.sections[5].events.empty())
        return false;
    files_[8].onClick();
    if (commands_.arrangerSettings().style != before)
        return false;
    canvas_.mouseDown(event({135, 44}, juce::ModifierKeys::rightButtonModifier));
    noteVelocity_.setValue(77, juce::sendNotificationSync);
    if (commands_.arrangerSettings().style.sections[5].events.front().velocity != 77)
        return false;
    for (int p = 1; p < 5; ++p)
    {
        parts_.setSelectedId(p + 1, juce::sendNotificationSync);
        canvas_.mouseDown(event({165, 464}));
        canvas_.mouseUp(event({165, 464}));
        const auto cfg = commands_.arrangerSettings();
        if (std::none_of(cfg.style.sections[5].events.begin(), cfg.style.sections[5].events.end(),
                         [p](const auto &n) { return n.part == p; }))
            return false;
        if (p == 1)
        {
            canvas_.mouseDown(event({165, 476}));
            const auto revision = commands_.snapshot().revision;
            canvas_.mouseDrag(event({195, 452}));
            if (commands_.snapshot().revision != revision)
                return false;
            canvas_.mouseUp(event({195, 452}));
            canvas_.mouseDown(event({216, 452}));
            canvas_.mouseDrag(event({246, 452}));
            canvas_.mouseUp(event({246, 452}));
            const auto moved = commands_.arrangerSettings();
            if (std::none_of(moved.style.sections[5].events.begin(), moved.style.sections[5].events.end(),
                             [](const auto &n)
                             {
                                 return n.part == 1 && n.tick == 480 && n.length == 480 && n.degree == 5 &&
                                        n.chromatic == 1;
                             }))
                return false;
        }
    }
    parts_.setSelectedId(1, juce::sendNotificationSync);
    copy_.onClick();
    sections_.setSelectedId(3, juce::sendNotificationSync);
    paste_.onClick();
    sourceDrum_.setValue(36, juce::dontSendNotification);
    destDrum_.setValue(35, juce::dontSendNotification);
    map_.onClick();
    if (commands_.arrangerSettings().style.parts[0].drumMap[36] != 35)
        return false;
    sections_.setSelectedId(6, juce::sendNotificationSync);
    if (piano)
        parts_.setSelectedId(2, juce::sendNotificationSync);
    for (auto size : {juce::Point<int>(1260, 930), juce::Point<int>(1260, 1000)})
    {
        setSize(size.x, size.y);
        resized();
        if (!check(viewport_.getWidth() > 900 && viewport_.getHeight() > 200 && canvas_.getWidth() > 500))
            return false;
    }
    return true;
}
bool StyleEditorView::runGenerationGuardSmokeTest()
{
    if (!commands_.execute(control::NewProject{}).ok() ||
        !commands_.execute(control::StyleLibrary{control::StyleLibrary::Action::create, {}, "Other project"})
             .ok())
        return false;
    const auto before = commands_.snapshot().revision;
    const juce::Point<int> point{225, 44};
    const auto event = juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point.toFloat(),
                                        juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1, 0, 0,
                                        0, 0, &canvas_, &canvas_, juce::Time::getCurrentTime(),
                                        point.toFloat(), juce::Time::getCurrentTime(), 1, false);
    canvas_.mouseDown(event);
    canvas_.mouseUp(event);
    metadata();
    settings();
    bool closed = false;
    requestClose([&] { closed = true; });
    return closed && commands_.snapshot().revision == before;
}
StyleEditorWindow::StyleEditorWindow(StyleEditorView *view)
    : DialogWindow(l10n::tr("window.style"), theme::background, true)
{
    setUsingNativeTitleBar(true);
    setContentOwned(view, true);
    setResizable(true, false);
    setResizeLimits(1260, 930, 2400, 1600);
    centreWithSize(view->getWidth(), view->getHeight());
    setVisible(true);
}
void StyleEditorWindow::closeButtonPressed()
{
    juce::Component::SafePointer<StyleEditorWindow> safe(this);
    if (auto *view = dynamic_cast<StyleEditorView *>(getContentComponent()))
        view->requestClose(
            [safe]
            {
                if (safe)
                    delete safe.getComponent();
            });
}
} // namespace opendaw::ui
