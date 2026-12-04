#define main originalArrangerTestsEntry
#include "ArrangerTests.cpp"
#undef main
int main(int argc, char **argv)
{
    try
    {
        check(argc == 4, "case directory assets");
        const std::string mode = argv[1];
        auto f = std::make_unique<F>(std::filesystem::absolute(std::filesystem::u8path(argv[2])),
                                     std::filesystem::u8path(argv[3]));
        using L = StyleLibrary::Action;
        using P = StylePattern::Action;
        const auto original = f->config().style;
        if (mode == "mixload")
        {
            auto mix = f->config();
            mix.parts[1].volume = .37;
            mix.parts[1].pan = -.4;
            f->config(mix);
            const auto file = f->dir / "mix-source.sf2";
            sfFixtures::write(file, sfFixtures::font(false, {}));
            const auto font = f->command(SessionTransaction{{LoadSoundFont{file, "Style reference bank"}}});
            for (int part : {0, 1})
                f->command(SessionTransaction{
                    {AssignInstrument{mix.parts[part].trackId, {InstrumentKind::soundFont, font, 0, 0}}}});
            f->ready();
        }
        f->command(StyleLibrary{L::begin});
        f->ready();
        check(f->config().style.version == 2 && f->config().style.id != original.id,
              "Bundled style becomes editable user copy");
        if (mode == "mixload")
        {
            std::cout << "editor_open_volume=" << f->config().parts[1].volume
                      << " pan=" << f->config().parts[1].pan << '\n';
            check(f->config().parts[1].volume == .37 && f->config().parts[1].pan == -.4,
                  "Opening editor preserves live accompaniment mix");
            check(f->config().style.parts[0].bank == 0 && f->config().style.parts[1].program == 0,
                  "Editable copy captures real SoundFont bank/program, including non-GM drums");
            auto cfg = f->config();
            cfg.style.parts[1].volume = .37;
            cfg.style.parts[1].pan = -.4;
            f->config(cfg);
            f->command(StyleLibrary{L::saveAs, f->dir / "mix.odstyle"});
            cfg = f->config();
            cfg.parts[1].volume = 1;
            cfg.parts[1].pan = 0;
            f->config(cfg);
            f->command(StyleLibrary{L::open, f->dir / "mix.odstyle"});
            f->ready();
            check(f->config().parts[1].volume == .37 && f->config().parts[1].pan == -.4,
                  "Style mix restored on existing part tracks");
        }
        else if (mode == "missing_instrument")
        {
            run("soundfont_guard", *f);
            check(f->api->execute(StylePreview{true, 5}).error == Error::invalidInstrument,
                  "Edited style preview reports required missing instrument");
        }
        else if (mode == "import_reject")
        {
            const auto track = f->command(AddTrack{TrackKind::midi, "Uninterpreted source"}),
                       clip = f->command(AddMidiClip{track, {1, 1, 0}, 3840});
            f->command(CreateNotes{clip, {{37, 0, 480, 100, 1}}});
            const auto before = f->config();
            StylePattern c;
            c.action = P::importClip;
            c.part = 1;
            c.clip = clip;
            c.referenceMidi = 36;
            check(f->api->execute(c).error == Error::invalidNote && f->config() == before,
                  "No guessed harmony or partial import");
        }
        else if (mode == "boundaries")
        {
            f->command(StylePreview{true, 5, 0, ChordType::minor});
            f->render(4);
            auto cfg = f->config();
            cfg.style.parts[0].drumMap[38] = 40;
            cfg.style.sections[5].parts[0].channel = 1;
            f->config(cfg);
            f->until(7800);
            f->command(StylePreview{false});
            f->render(4);
            std::map<ObjectId, E> held;
            for (std::size_t i = 0; i < f->sink.count; ++i)
            {
                const auto &e = f->sink.data[i];
                if ((e.status & 0xf0) == 0x90 && e.velocity)
                {
                    check(!held.contains(e.id), "No duplicate generated note during edit");
                    held[e.id] = e;
                }
                else if ((e.status & 0xf0) == 0x80)
                {
                    const auto found = held.find(e.id);
                    check(found != held.end() && found->second.pitch == e.pitch &&
                              (found->second.status & 15) == (e.status & 15),
                          "Edited mapping preserves original active Note-Off target");
                    held.erase(found);
                }
            }
            check(held.empty(), "No hanging notes after live mapping edit and stop");
        }
        else if (mode == "new")
        {
            f->command(StyleLibrary{L::create, {}, "Mein Style"});
            f->ready();
            check(f->config().style.name == "Mein Style" && f->config().style.parts.size() == 5,
                  "Create full style");
            for (const auto &s : f->config().style.sections)
                check(s.events.empty() && s.bars == 1, "Eight independent blank sections");
        }
        else if (mode == "roundtrip" || mode == "metadata" || mode == "mapping" || mode == "channels")
        {
            auto cfg = f->config();
            cfg.style.description = "Eigener Style";
            cfg.style.tags = "Pop,Live";
            cfg.style.parts[0].drumMap[38] = 40;
            cfg.style.parts[0].channel = 1;
            cfg.style.parts[1].volume = .7;
            cfg.style.parts[1].instrumentHint = "FM8";
            cfg.style.sections[5].parts[1].target = 2;
            cfg.style.sections[5].parts[2].velocityPercent = 80;
            cfg.style.sections[5].quantization = 960;
            f->config(cfg);
            std::stringstream data;
            check(writeArrangerStyle(data, cfg.style), "Write v2");
            ArrangerStyle restored;
            check(readArrangerStyle(data, restored) && restored == cfg.style, "Exact extended roundtrip");
        }
        else if (mode == "sections" || mode == "steps" || mode == "velocity" || mode == "bass" ||
                 mode == "chord" || mode == "pad")
        {
            for (int section = 0; section < 8; ++section)
            {
                StylePattern add;
                add.section = section;
                add.part = mode == "bass" ? 1 : mode == "chord" ? 2 : mode == "pad" ? 4 : 0;
                add.note = {add.part, section * 120, 80, add.part ? 0 : 36, 0, 71 + section};
                f->command(add);
            }
            f->ready();
            const auto cfg = f->config();
            for (int section = 0; section < 8; ++section)
                check(std::any_of(cfg.style.sections[section].events.begin(),
                                  cfg.style.sections[section].events.end(), [&](const auto &e)
                                  { return e.tick == section * 120 && e.velocity == 71 + section; }),
                      "Actual selected section changed independently");
        }
        else if (mode == "roles" || mode == "minor")
        {
            Chord c{0, 0, ChordType::major, 0, true};
            check(harmonizeStylePitch(c, 1, 0, 60, 48, 84) == 64, "Major third");
            c.type = ChordType::minor;
            check(harmonizeStylePitch(c, 1, 0, 60, 48, 84) == 63, "Minor third");
            c.type = ChordType::dominant7;
            check(harmonizeStylePitch(c, 3, 0, 60, 48, 84) == 70, "Dominant seventh");
            check(harmonizeStylePitch(c, 4, 0, 60, 48, 84) == 72 &&
                      harmonizeStylePitch(c, 5, 1, 60, 48, 84) == 61,
                  "Octave and explicit chromatic passing tone");
        }
        else if (mode == "duplicate" || mode == "undo")
        {
            const auto before = f->config().style;
            StylePattern clear;
            clear.action = P::clear;
            clear.section = 5;
            clear.part = 0;
            f->command(clear);
            f->ready();
            check(f->config().style.sections[1] == before.sections[1], "No shared mutable section data");
            f->command(Undo{});
            f->ready();
            check(f->config().style == before, "Full style undo");
            f->command(Redo{});
            f->ready();
            check(f->config().style.sections[5] != before.sections[5], "Full style redo");
            if (mode == "duplicate")
            {
                f->command(StyleLibrary{L::duplicate, {}, "Neue Kopie"});
                f->ready();
                check(f->config().style.id != before.id && f->config().style.name == "Neue Kopie",
                      "Style duplicate identity");
            }
        }
        else if (mode == "save" || mode == "protect" || mode == "migration")
        {
            if (mode == "protect")
            {
                check(!f->api->execute(StyleLibrary{L::saveAs, f->assets / "pop.odstyle", {}, true}).ok(),
                      "Never overwrite bundled file");
            }
            else
            {
                const auto file = f->dir / "User.odstyle";
                f->command(StyleLibrary{L::saveAs, file});
                check(!f->api->styleEditorDirty(), "Saved baseline");
                const auto expected = f->config().style;
                f->command(StyleLibrary{L::create});
                f->command(StyleLibrary{L::open, file});
                f->ready();
                check(f->config().style == expected && !f->api->styleEditorDirty(), "Open saved style");
                check(original.version == 1, "Legacy input remains v1");
            }
        }
        else if (mode == "corrupt" || mode == "limits")
        {
            auto bad = f->config().style;
            bad.sections[0].events[0].id = bad.sections[1].events[0].id;
            check(!validArrangerStyle(bad), "Duplicate stable IDs rejected");
            bad = f->config().style;
            bad.sections[0].parts[0].target = 99;
            check(!validArrangerStyle(bad), "Invalid destination rejected");
            std::istringstream input(
                "OPENDAW_STYLE 2 STYLE \"x\" \"x\" \"x\" \"x\" 120 4 4 META \"\" \"\" PARTS 99999999");
            check(!readArrangerStyle(input, bad), "Bounded corrupt file parser");
        }
        else if (mode == "import" || mode == "chromatic_import")
        {
            const auto track = f->command(AddTrack{TrackKind::midi, "Original source"}),
                       clip = f->command(AddMidiClip{track, {3, 1, 0}, 3840});
            f->command(
                CreateNotes{clip, {{36, 120, 480, 93, 1}, {mode == "import" ? 40 : 37, 960, 240, 77, 1}}});
            StylePattern input;
            input.action = P::importClip;
            input.section = 2;
            input.part = 1;
            input.clip = clip;
            input.referenceMidi = 36;
            input.allowChromatic = mode == "chromatic_import";
            f->command(input);
            f->ready();
            check(f->api->notes(clip).items.size() == 2, "Source MIDI untouched");
            int found = 0;
            const auto imported = f->config();
            for (const auto &e : imported.style.sections[2].events)
                if (e.part == 1)
                {
                    check(e.tick == 120 || e.tick == 960, "Local clip offsets retained");
                    ++found;
                }
            check(found == 2, "Imported all source notes");
        }
        else if (mode == "copy_pattern")
        {
            StylePattern copy;
            copy.action = P::duplicate;
            copy.section = 2;
            copy.sourceSection = 5;
            copy.part = 0;
            copy.sourcePart = 0;
            f->command(copy);
            f->ready();
            const auto copiedConfig = f->config();
            int count = 0, source = 0;
            for (const auto &e : copiedConfig.style.sections[2].events)
                count += e.part == 0;
            for (const auto &e : copiedConfig.style.sections[5].events)
                source += e.part == 0;
            check(count == source, "Pattern copy count");
        }
        else if (mode == "preview" || mode == "preview_guards" || mode == "empty" || mode == "realtime" ||
                 mode == "commit" || mode == "transition" || mode == "target")
        {
            if (mode == "empty")
            {
                f->command(StyleLibrary{L::create});
                f->ready();
            }
            if (mode == "transition")
            {
                auto cfg = f->config();
                cfg.style.sections[5].transition = 2;
                f->config(cfg);
            }
            if (mode == "target")
            {
                auto cfg = f->config();
                for (auto &section : cfg.style.sections)
                    section.parts[0].target = 1;
                cfg.style.parts[0].drumMap[38] = 40;
                cfg.style.sections[5].parts[0].channel = 1;
                f->config(cfg);
                const auto path = f->dir / "unused-source.sf2";
                sfFixtures::write(path, sfFixtures::font(false, {}));
                const auto font =
                    f->command(SessionTransaction{{LoadSoundFont{path, "Unused rerouted source"}}});
                f->command(SessionTransaction{
                    {AssignInstrument{cfg.parts[0].trackId, {InstrumentKind::soundFont, font, 128, 0}}}});
                f->ready();
                std::filesystem::rename(path, f->dir / "unused-source-moved.sf2");
                f->command(SetTempo{399});
                f->ready();
                const auto build = f->audio->buildStatus();
                check(std::any_of(build->fonts.begin(), build->fonts.end(),
                                  [](const auto &bank) { return !bank.error.empty(); }),
                      "Rerouted source has reproducibly unavailable base instrument");
            }
            f->command(StylePreview{true, 5, 0, ChordType::minor});
            f->render();
            check(f->api->arrangerStatus().section == ArrangerSection::fill,
                  "Preview starts requested section without Main pre-roll");
            if (mode == "preview_guards")
                check(f->api->execute(StylePreview{}).error == Error::busy, "Never double existing playback");
            if (mode == "commit")
                f->action(engine::ArrangerOperation::captureStart);
            if (mode == "realtime")
            {
                auto violations = diagnostics::realtimeViolations();
                double maximum = 0;
                for (int i = 0; i < 500; ++i)
                {
                    auto begin = std::chrono::steady_clock::now();
                    arrangerRT = true;
                    f->render();
                    arrangerRT = false;
                    maximum = std::max(maximum, std::chrono::duration<double, std::milli>(
                                                    std::chrono::steady_clock::now() - begin)
                                                    .count());
                }
                check(!arrangerAllocations && !arrangerFrees &&
                          diagnostics::realtimeViolations() == violations && maximum < 256000.0 / 48000,
                      "Editor style unchanged RT budget/no allocations");
                std::cout << "style_editor_max_ms=" << maximum << '\n';
            }
            else
                f->until(4000);
            if (mode == "transition")
                check(!f->api->arrangerStatus().running, "Configured one-shot stop transition");
            if (mode == "target")
            {
                check(f->sink.ons(f->config().parts[1].trackId, 40) > 0,
                      "Mapped drums reach selected instrument destination");
            }
            if (mode == "commit")
            {
                f->action(engine::ArrangerOperation::captureStop);
                f->render();
                f->command(CommitArrangerToMidi{});
                f->ready();
                check(f->api->arrangerCommitInfo().generatedNotes > 0, "Edited style generated MIDI commit");
            }
            else
            {
                f->command(StylePreview{false});
                f->render(3);
                check(!f->api->arrangerStatus().running, "Preview clean stop");
            }
        }
        else if (mode == "project")
        {
            ProjectSaveSnapshot save;
            check(f->api->prepareProjectSave(save).ok() &&
                      writeProjectFile(f->dir / "v21.opendaw", *save.project, save.nextId).ok(),
                  "Save embedded v2");
            ProjectState result;
            check(readProjectFile(f->dir / "v21.opendaw", result).ok() && result.arranger == f->config(),
                  "Project 21 exact roundtrip");
        }
        else
            throw std::runtime_error("Unknown style editor test");
        std::cout << "PASS style_editor." << mode << '\n';
        return 0;
    }
    catch (const std::exception &e)
    {
        arrangerRT = false;
        std::cerr << "FAIL style editor: " << e.what() << '\n';
        return 1;
    }
}
