#include <opendaw/bridge/Bridge.h>
namespace opendaw::bridge
{
namespace
{
Json ok(Json data) { return object({{"ok", true}, {"data", data}}); }
Json str(const std::string &s) { return juce::String::fromUTF8(s.c_str()); }

std::uint64_t number(const Json &a, const char *key)
{
    std::uint64_t id{};
    unsignedId(a[key], id);
    return id;
}
model::StyleEvent note(const Json &a, int part)
{
    return {part,
            int(a["tick"]),
            int(a["length"]),
            int(a["degree"]),
            int(a["octave"]),
            int(a["velocity"]),
            int(a["chromatic"])};
}
Json noteJson(const model::StyleEvent &e)
{
    return object({{"note_id", id(e.id)},
                   {"tick", e.tick},
                   {"length", e.length},
                   {"degree", e.degree},
                   {"octave", e.octave},
                   {"chromatic", e.chromatic},
                   {"velocity", e.velocity}});
}
} // namespace
Json Bridge::dispatchStyle(const Request &r)
{
    using namespace control;
    const auto &n = r.name;
    const auto &a = r.arguments;
    if (retiredLightGuideTool(n))
    {
        auto response = failure("not_supported", "S61 MK2 Light Guide wurde eingestellt; keine LED-/HID-Steuerung. MIDI-Keyboard, Performance, Arranger und Style-Editor bleiben verfuegbar.");
        response.getDynamicObject()->setProperty("status", "not_supported");
        response.getDynamicObject()->setProperty("supported", false);
        return response;
    }
    if (n == "list_styles")
    {
        auto items = array();
        for (const auto &s : commands_.arrangerStyles())
            items.append(object({{"id", str(s.id)},
                                 {"name", str(s.name)},
                                 {"category", str(s.category)},
                                 {"tempo", s.tempo}}));
        return ok(object({{"items", items}}));
    }
    if (n == "create_style" || n == "duplicate_style")
    {
        StyleLibrary c;
        c.action = n == "create_style" ? StyleLibrary::Action::create : StyleLibrary::Action::duplicate;
        c.name = a["name"].toString().toStdString();
        return execute(c, r);
    }
    if (n == "open_style" || n == "save_style")
    {
        const auto path = std::filesystem::u8path(a["path"].toString().toStdString());
        if (!djPathAllowed(path))
            return failure("path_denied", "Style path must remain inside the locally approved directory");
        const auto sourcePin=n=="open_style"?model::DirectoryAccess::pinRead(path):std::shared_ptr<void>{};
        const bool overwrite = bool(a["overwrite"]);
        if (overwrite && !policy_.allowDestructive)
            return failure("permission_denied", "Overwriting a style requires local destructive permission");
        return execute(
            StyleLibrary{n == "save_style" ? StyleLibrary::Action::saveAs : StyleLibrary::Action::open,
                         path,
                         {},
                         overwrite},
            r);
    }
    if (n == "preview_style")
        return execute(StylePreview{bool(a["play"]), a.hasProperty("section") ? int(a["section"]) : 1,
                                    int(a["root"]), model::ChordType(int(a["chord_type"]))},
                       r);
    const auto &current = commands_.arrangerSettings().style;
    if (n == "get_style_sections")
    {
        auto sections = array(), parts = array();
        for (int i = 0; i < 8; ++i)
        {
            const auto &s = current.sections[i];
            auto settings = array();
            for (std::size_t j = 0; j < current.parts.size(); ++j)
            {
                const auto &p = s.parts[j];
                settings.append(object({{"part", int(j)},
                                        {"enabled", p.enabled},
                                        {"target", p.target},
                                        {"velocity_percent", p.velocityPercent},
                                        {"channel", p.channel}}));
            }
            sections.append(object({{"section", i},
                                    {"name", model::arrangerSectionName(model::ArrangerSection(i))},
                                    {"bars", s.bars},
                                    {"quantization", s.quantization},
                                    {"transition", s.transition},
                                    {"next", s.next},
                                    {"event_count", int(s.events.size())},
                                    {"parts", settings}}));
        }
        for (std::size_t i = 0; i < current.parts.size(); ++i)
        {
            const auto &p = current.parts[i];
            auto map = array();
            for (int x : p.drumMap)
                map.append(x);
            parts.append(object({{"part", int(i)},
                                 {"name", str(p.name)},
                                 {"role", int(p.role)},
                                 {"bank", p.bank},
                                 {"program", p.program},
                                 {"channel", p.channel},
                                 {"register", p.registerRoot},
                                 {"low", p.low},
                                 {"high", p.high},
                                 {"volume", p.volume},
                                 {"pan", p.pan},
                                 {"instrument_hint", str(p.instrumentHint)},
                                 {"drum_mapping", map}}));
        }
        return ok(object({{"id", str(current.id)},
                          {"name", str(current.name)},
                          {"category", str(current.category)},
                          {"author", str(current.author)},
                          {"description", str(current.description)},
                          {"tags", str(current.tags)},
                          {"tempo", current.tempo},
                          {"format", int(current.version)},
                          {"numerator", 4},
                          {"denominator", 4},
                          {"dirty", commands_.styleEditorDirty()},
                          {"sections", sections},
                          {"parts", parts}}));
    }
    const int part = int(a["part"]), section = int(a["section"]);
    if (part >= int(current.parts.size()))
        return failure("not_found", "Style part is absent");
    if (n == "get_style_pattern")
    {
        const auto revision = commands_.snapshot().revision;
        if (a.hasProperty("revision") && number(a, "revision") != revision)
            return failure("stale_revision", "Style changed while paging notes");
        const auto offset = a.hasProperty("offset") ? std::size_t(int(a["offset"])) : 0;
        const auto limit = a.hasProperty("limit") ? std::size_t(int(a["limit"])) : maxPageSize;
        auto notes = array();
        std::size_t count = 0;
        for (const auto &e : current.sections[section].events)
            if (e.part == part)
            {
                if (count >= offset && count - offset < limit)
                    notes.append(noteJson(e));
                ++count;
            }
        const auto next = offset + std::size_t(notes.size());
        return ok(object({{"section", section},
                          {"part", part},
                          {"bars", current.sections[section].bars},
                          {"notes", notes},
                          {"revision", id(revision)},
                          {"next_offset", next < count ? Json(int(next)) : Json()}}));
    }
    if (n == "set_style_section" || n == "set_style_drum_mapping")
    {
        auto cfg = commands_.arrangerSettings();
        cfg.style = model::editableStyle(std::move(cfg.style));
        if (n == "set_style_section")
        {
            auto &s = cfg.style.sections[section];
            s.bars = int(a["bars"]);
            s.quantization = int(a["quantization"]);
            s.transition = int(a["transition"]);
            s.next = s.transition == 3 ? int(a["next"]) : -1;
            if (s.transition == 3 && !a.hasProperty("next"))
                return failure("invalid_request", "Explicit transition requires next section");
        }
        else
        {
            if (cfg.style.parts[part].role != model::ArrangerRole::drums)
                return failure("command_failed", "Mapping applies only to a drum part");
            cfg.style.parts[part].drumMap[int(a["source"])] = int(a["destination"]);
        }
        return execute(ArrangerEdit{cfg}, r);
    }
    StylePattern c;
    c.part = part;
    c.section = section;
    if (n == "import_clip_to_style")
    {
        c.action = StylePattern::Action::importClip;
        c.clip = number(a, "clip_id");
        c.referenceMidi = int(a["reference_midi"]);
        c.referenceType = model::ChordType(int(a["chord_type"]));
        c.allowChromatic = bool(a["allow_chromatic"]);
    }
    else if (n == "set_style_pattern")
    {
        c.action = StylePattern::Action::replace;
        for (const auto &item : *a["notes"].getArray())
            c.notes.push_back(note(item, part));
    }
    else
    {
        c.action = n == "add_style_pattern_note"      ? StylePattern::Action::add
                   : n == "update_style_pattern_note" ? StylePattern::Action::update
                                                      : StylePattern::Action::remove;
        c.noteId = number(a, "note_id");
        c.note = note(a, part);
    }
    return execute(c, r);
}
} // namespace opendaw::bridge
