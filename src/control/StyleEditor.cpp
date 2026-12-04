#include <opendaw/control/CommandService.h>
#include <opendaw/model/DirectoryAccess.h>
#include <opendaw/model/Diagnostics.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace opendaw::control
{
namespace
{
std::string utf(const std::filesystem::path &p)
{
    auto u = p.u8string();
    return {u.begin(), u.end()};
}
std::uint64_t nextNote(const model::ArrangerStyle &s)
{
    std::uint64_t id = 0;
    for (const auto &section : s.sections)
        for (const auto &e : section.events)
            id = std::max(id, e.id);
    return id < 0x7fffffffffffffffull ? id + 1 : 0;
}
void sort(model::StyleSection &s)
{
    std::stable_sort(s.events.begin(), s.events.end(),
                     [](const auto &a, const auto &b) { return a.tick < b.tick; });
}
bool beneath(const std::filesystem::path &path, const std::filesystem::path &root)
{
    std::error_code ec;
    const auto p = std::filesystem::weakly_canonical(path, ec);
    if (ec)
        return false;
    const auto r = std::filesystem::weakly_canonical(root, ec);
    if (ec)
        return false;
#ifdef _WIN32
    auto pw = p.native(), rw = r.native();
    while (rw.size() > 3 && (rw.back() == L'\\' || rw.back() == L'/'))
        rw.pop_back();
    return pw.size() >= rw.size() &&
           CompareStringOrdinal(pw.data(), int(rw.size()), rw.data(), int(rw.size()), TRUE) == CSTR_EQUAL &&
           (pw.size() == rw.size() || pw[rw.size()] == L'\\' || pw[rw.size()] == L'/');
#else
    auto a = p.begin();
    for (auto b = r.begin(); b != r.end(); ++b, ++a)
        if (a == p.end() || *a != *b)
            return false;
    return true;
#endif
}
bool writeStyle(const std::filesystem::path &path, const model::ArrangerStyle &s, bool overwrite)
{
    model::DirectoryAccess::require(path);
    std::error_code ec;
    if (path.extension() != ".odstyle" || std::filesystem::is_symlink(path, ec))
        return false;
    ec.clear();
    if (std::filesystem::exists(path) && !overwrite)
        return false;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec)
        return false;
    std::ostringstream text;
    text.imbue(std::locale::classic());
    if (!model::writeArrangerStyle(text, s))
        return false;
    const auto bytes = text.str();
    const auto operation = diagnostics::newOperationId();
    const auto temp = path.parent_path() / std::filesystem::u8path(".style-" + operation + ".tmp");
    struct Remove
    {
        std::filesystem::path p;
        ~Remove()
        {
            std::error_code ec;
            std::filesystem::remove(p, ec);
        }
    } cleanup{temp};
#ifdef _WIN32
    HANDLE file =
        CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD count = 0;
    const bool written = WriteFile(file, bytes.data(), DWORD(bytes.size()), &count, nullptr) &&
                         count == bytes.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!written)
        return false;
    if (std::filesystem::exists(path))
    {
        const auto backup =
            std::filesystem::path(path.wstring() + std::filesystem::path(".bak-" + operation).wstring());
        const auto sourcePin=model::DirectoryAccess::pinRead(path);
        std::filesystem::copy_file(path, backup, std::filesystem::copy_options::none, ec);
        if (ec)
            return false;
    }
    auto publication=model::DirectoryAccess::publication(path);
    return MoveFileExW(temp.c_str(), path.c_str(),
                       MOVEFILE_WRITE_THROUGH | (overwrite ? MOVEFILE_REPLACE_EXISTING : 0)) != FALSE;
#else
    {
        std::ofstream out(temp);
        out << bytes;
        out.flush();
        if (!out)
            return false;
    }
    if (overwrite)
        std::filesystem::rename(temp, path, ec);
    else
        std::filesystem::create_hard_link(temp, path, ec);
    return !ec;
#endif
}
model::ArrangerStyle blank(const std::string &name)
{
    model::ArrangerStyle s;
    s.version = 2;
    s.id = "user-" + diagnostics::newOperationId();
    s.name = name.empty() ? "Neuer Style" : name;
    s.category = "Benutzer";
    s.author = "Benutzer";
    s.parts = {{"Drums", model::ArrangerRole::drums, 128, 0, 10, 36, 0, 127},
               {"Bass", model::ArrangerRole::bass, 0, 32, 2, 36, 24, 60},
               {"Chord 1", model::ArrangerRole::chord, 0, 0, 3, 60, 48, 84},
               {"Chord 2", model::ArrangerRole::chord, 0, 48, 4, 60, 48, 84},
               {"Pad", model::ArrangerRole::pad, 0, 88, 5, 60, 48, 84}};
    return s;
}
void captureDefaults(model::ArrangerStyle &style, const model::ProjectState &project)
{
    for (std::size_t i = 0; i < style.parts.size(); ++i)
    {
        auto &part = style.parts[i];
        const auto &route = project.arranger.parts[i];
        part.volume = route.volume;
        if(style.version==3)part.enabled=route.enabled;
        part.pan = route.pan;
        const auto track = std::find_if(project.tracks.begin(), project.tracks.end(),
                                        [&](const auto &t) { return t.id == route.trackId; });
        if (track == project.tracks.end())
            continue;
        const auto plugin = std::find_if(project.plugins.begin(), project.plugins.end(), [&](const auto &p)
                                         { return p.instrument && p.channel == route.trackId; });
        std::string hint;
        if (plugin != project.plugins.end())
            hint = plugin->description.name;
        else if (track->instrument.kind == model::InstrumentKind::soundFont)
        {
            part.bank = track->instrument.bank;
            part.program = track->instrument.program;
            const auto font =
                std::find_if(project.soundFonts.begin(), project.soundFonts.end(),
                             [&](const auto &f) { return f.id == track->instrument.soundFontId; });
            if (font != project.soundFonts.end())
                hint = font->name;
        }
        else
            hint = track->instrument.kind == model::InstrumentKind::sampler ? "Sampler (lokales Preset)"
                                                                            : "Sinus-Testklang";
        if (part.instrumentHint.empty() && model::validName(hint))
            part.instrumentHint = std::move(hint);
    }
}
} // namespace
std::filesystem::path CommandService::userStyleDirectory() const
{
    return samplerPresetDirectory().parent_path() / "styles";
}
std::filesystem::path CommandService::styleEditorFile() const
{
    return styleEditorGeneration_ == songGeneration_ && savedStyle_.id == arrangerSettings().style.id
               ? styleFile_
               : std::filesystem::path{};
}
bool CommandService::styleEditorDirty() const
{
    return !arrangerSettings().style.id.empty() &&
           (styleEditorGeneration_ != songGeneration_ || styleFile_.empty() ||
            savedStyle_ != arrangerSettings().style);
}
Result CommandService::executeStyleLibrary(const StyleLibrary &c)
{
    using A = StyleLibrary::Action;
    styleEditorMessage_.clear();
    if (c.action == A::save || c.action == A::saveAs)
    {
        if (midiCapture_ || audioBusy_ || instrumentPresetBusy() || samplerPresetLoading())
            return {Error::busy};
        const auto path = c.action == A::save ? styleEditorFile() : c.path;
        if (path.empty())
            return {Error::ioFailure};
        if (beneath(path, arrangerStyleDirectory()))
        {
            styleEditorMessage_ = "Mitgelieferte Styles sind geschützt. Benutzerkopie speichern.";
            return {Error::ioFailure};
        }
        auto s = model::editableStyle(arrangerSettings().style);
        captureDefaults(s, *history_.current());
        s.id = utf(path.stem());
        if (!model::validArrangerStyle(s))
            return {Error::invalidProject};
        if (!writeStyle(path, s, c.action == A::save || c.overwrite))
            return {Error::ioFailure};
        auto cfg = arrangerSettings();
        cfg.style = s;
        const auto result = execute(ArrangerEdit{cfg});
        if (!result.ok())
            return result;
        styleFile_ = path;
        savedStyle_ = s;
        styleEditorGeneration_ = songGeneration_;
        styleEditorMessage_ = "Style gespeichert; Instrumente bleiben lokale Referenzen, Klangbibliotheken "
                              "werden nicht kopiert.";
        return {};
    }
    model::ArrangerStyle s;
    if (c.action == A::create)
        s = blank(c.name);
    else if (c.action == A::open)
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(c.path, ec) || std::filesystem::is_symlink(c.path, ec) ||
            std::filesystem::file_size(c.path, ec) > 1024 * 1024)
            return {Error::ioFailure};
        std::ifstream in(c.path);
        in.imbue(std::locale::classic());
        if (!model::readArrangerStyle(in, s))
            return {Error::invalidProject};
        in >> std::ws;
        if (!in.eof())
            return {Error::invalidProject};
    }
    else
        s = arrangerSettings().style;
    if (s.id.empty())
        s = blank(c.name);
    const auto original = s;
    s = model::editableStyle(std::move(s));
    const bool demo =
        s.id == "pop" || s.id == "rock" || s.id == "ballad" || s.id == "dance" || s.id == "schlager";
    if (c.action == A::duplicate || ((c.action == A::begin || c.action == A::open) && demo))
    {
        s.id = "user-" + diagnostics::newOperationId();
        s.name = c.name.empty() ? s.name + " Kopie" : c.name;
    }
    if (c.action == A::rename)
    {
        if (!model::validName(c.name))
            return {Error::invalidName};
        s.name = c.name;
        auto cfg = arrangerSettings();
        cfg.style = s;
        return execute(ArrangerEdit{cfg});
    }
    const bool keepCurrent =
        (c.action == A::begin || c.action == A::duplicate) && !arrangerSettings().style.id.empty();
    if (keepCurrent || (c.action == A::open && original.version == 1))
        captureDefaults(s, *history_.current());
    if (!model::validArrangerStyle(s))
        return {Error::invalidProject};
    const auto installed = [&]() -> Result
    {
        if (keepCurrent)
        {
            auto cfg = arrangerSettings();
            cfg.enabled = true;
            cfg.style = s;
            if (cfg == arrangerSettings())
                return {};
            return execute(ArrangerEdit{cfg});
        }
        return installArrangerStyle(std::move(s));
    }();
    if (!installed.ok())
        return installed;
    if (c.action != A::begin || styleEditorGeneration_ != songGeneration_ || demo)
    {
        styleFile_ = (c.action == A::open && !demo && !beneath(c.path, arrangerStyleDirectory()))
                         ? c.path
                         : std::filesystem::path{};
        savedStyle_ = original;
        styleEditorGeneration_ = songGeneration_;
    }
    return {};
}
Result CommandService::executeStylePattern(const StylePattern &c)
{
    using A = StylePattern::Action;
    if (c.section < 0 || c.section > 7 || c.part < 0 || c.part >= int(arrangerSettings().style.parts.size()))
        return {Error::invalidPattern};
    auto cfg = arrangerSettings();
    cfg.style = model::editableStyle(std::move(cfg.style));
    auto &section = cfg.style.sections[c.section];
    auto &events = section.events;
    auto found = std::find_if(events.begin(), events.end(),
                              [&](const auto &e) { return e.id == c.noteId && e.part == c.part; });
    auto add = [&](model::StyleEvent e)
    {
        e.part = c.part;
        e.id = nextNote(cfg.style);
        if (!e.id)
            return false;
        events.push_back(e);
        return true;
    };
    if (c.action == A::add)
    {
        if (!add(c.note))
            return {Error::limitExceeded};
    }
    else if (c.action == A::update || c.action == A::remove)
    {
        if (found == events.end())
            return {Error::noteNotFound};
        if (c.action == A::remove)
            events.erase(found);
        else
        {
            auto note = c.note;
            note.part = c.part;
            note.id = c.noteId;
            *found = note;
        }
    }
    else if (c.action == A::clear || c.action == A::replace)
    {
        std::erase_if(events, [&](const auto &e) { return e.part == c.part; });
        if (c.action == A::replace)
        {
            if (c.notes.size() > model::maxSectionEvents)
                return {Error::limitExceeded};
            for (auto e : c.notes)
                if (!add(e))
                    return {Error::limitExceeded};
        }
    }
    else if (c.action == A::duplicate)
    {
        if (c.sourceSection < 0 || c.sourceSection > 7 || c.sourcePart < 0 ||
            c.sourcePart >= int(cfg.style.parts.size()))
            return {Error::invalidPattern};
        const auto source = cfg.style.sections[c.sourceSection];
        std::erase_if(events, [&](const auto &e) { return e.part == c.part; });
        for (auto e : source.events)
            if (e.part == c.sourcePart)
            {
                if (e.tick + e.length > section.bars * 3840)
                    return {Error::invalidLength};
                if (!add(e))
                    return {Error::limitExceeded};
            }
    }
    else if (c.action == A::quantize)
    {
        if (c.grid != 120 && c.grid != 240 && c.grid != 480 && c.grid != 960)
            return {Error::invalidQuantization};
        for (auto &e : events)
            if (e.part == c.part)
            {
                e.tick = std::clamp((e.tick + c.grid / 2) / c.grid * c.grid, 0, section.bars * 3840 - 1);
                e.length =
                    std::clamp((e.length + c.grid / 2) / c.grid * c.grid, 1, section.bars * 3840 - e.tick);
            }
    }
    else if (c.action == A::importClip)
    {
        if (c.referenceMidi < 0 || c.referenceMidi > 127 || unsigned(c.referenceType) > 9)
            return {Error::invalidNote};
        const model::MidiClip *clip = nullptr;
        for (const auto &t : history_.current()->tracks)
            for (const auto &x : t.clips)
                if (x.id == c.clip)
                    clip = &x;
        if (!clip)
            return {Error::clipNotFound};
        const auto visible=model::visibleMidiClip(*clip);clip=&visible;
        if (clip->lengthTicks > 8 * 3840 || clip->notes.size() > model::maxSectionEvents)
            return {Error::limitExceeded};
        section.bars = std::max(section.bars, int((clip->lengthTicks + 3839) / 3840));
        std::erase_if(events, [&](const auto &e) { return e.part == c.part; });
        const auto &part = cfg.style.parts[c.part];
        for (const auto &n : clip->notes)
        {
            model::StyleEvent e;
            e.tick = int(n.startTick);
            e.length = int(n.lengthTicks);
            e.velocity = n.velocity;
            if (part.role == model::ArrangerRole::drums)
                e.degree = n.pitch;
            else
            {
                int diff = int(n.pitch) - c.referenceMidi;
                const int octave = int(std::floor(diff / 12.0));
                const int semitone = diff - octave * 12;
                e.octave = octave;
                e.degree = -1;
                model::Chord chord{0, 0, c.referenceType, 0, true};
                for (int d = 0; d < 4; ++d)
                {
                    const int pitch = model::harmonizePitch(chord, d, 60, 48, 95);
                    if (pitch % 12 == semitone)
                    {
                        e.degree = d;
                        break;
                    }
                }
                if (e.degree < 0)
                {
                    if (!c.allowChromatic)
                        return {Error::invalidNote};
                    e.degree = 5;
                    e.chromatic = semitone;
                }
                if (e.octave < -2 || e.octave > 2)
                    return {Error::invalidNote};
            }
            if (!add(e))
                return {Error::limitExceeded};
        }
        styleEditorMessage_ =
            clip->events.empty()
                ? "MIDI-Noten mit expliziter Akkordreferenz übernommen; Quellclip bleibt erhalten."
                : "Noten übernommen; Controller bleiben unverändert im Quellclip. Interne Auflösung 960 "
                  "PPQ.";
    }
    else
        return {Error::invalidPattern};
    sort(section);
    if (!model::validArrangerStyle(cfg.style))
        return {Error::invalidPattern};
    return execute(ArrangerEdit{cfg});
}
Result CommandService::executeStylePreview(const StylePreview &c)
{
    using O = engine::ArrangerOperation;
    if (!c.play)
    {
        if (stylePreviewOwned_ && stylePreviewGeneration_ == songGeneration_)
        {
            if (!engine_.requestArranger({O::stop}) || !engine_.requestArranger({O::clearPreviewChord}))
                return {Error::busy};
            stylePreviewOwned_ = false;
        }
        return {};
    }
    if (c.section < 0 || c.section > 7 || c.root < 0 || c.root > 11 || unsigned(c.chord) > 9)
        return {Error::invalidPattern};
    if (engine_.isPlaying() || engine_.arrangerStatus().running || engine_.arrangerStatus().recording ||
        engine_.arrangerStatus().takeReady)
        return {Error::busy};
    for (int n = 0; n < 128; ++n)
        if (engine_.keyboardKeyDown(n))
            return {Error::busy};
    const auto ready = arrangerAction({O::previewSection, c.section | (c.root << 3) | (int(c.chord) << 7)});
    if (!ready.ok())
        return ready;
    stylePreviewOwned_ = true;
    stylePreviewGeneration_ = songGeneration_;
    return {};
}
} // namespace opendaw::control
