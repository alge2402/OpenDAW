// Included inside the existing Bridge fixture namespace.
void styleTools(Environment &e, const std::string &mode)
{
    if (mode == "lightguide_retired")
    {
        const auto revision = e.commands.snapshot().revision;
        const auto project = e.commands.snapshot().project;
        const auto epoch = e.bridge.epoch();
        const auto checkUnsupported = [](const Json& response) {
            check(!bool(response["ok"]) && response["code"] == Json("not_supported") &&
                      response["status"] == Json("not_supported") && !bool(response["supported"]),
                  "Retired LED commands return an explicit unsupported status");
        };
        for (int attempt=0; attempt<2; ++attempt)
        {
            checkUnsupported(e.call("get_light_guide_status"));
            checkUnsupported(e.call("get_light_guide_colors"));
            checkUnsupported(e.call("set_light_guide_enabled", object({{"enabled", true}})));
            checkUnsupported(e.call("set_light_guide_enabled", object({{"enabled", false}})));
            checkUnsupported(e.call("set_light_guide_zone_colors", object({{"chord", 44}, {"layer1", 24}})));
        }
        check(e.commands.snapshot().revision == revision && e.bridge.epoch() == epoch &&
                  e.commands.snapshot().project == project, "Retired calls never change the project or revision");
        auto info=e.call("get_application_info");good(info);
        check(info["data"]["write_owner"].toString().isEmpty(), "Retired calls cannot acquire the write lease");
        auto policy=e.bridge.policy();policy.allowEdit=false;e.bridge.setPolicy(policy);
        checkUnsupported(e.call("set_light_guide_enabled", object({{"enabled", true}})));
        good(e.call("get_keyboard_performance_status"));
        good(e.call("get_arranger_status"));
        good(e.call("list_styles"));
        return;
    }
    good(e.call("create_style", object({{"name", "MCP User"}})));
    good(e.call("get_style_sections"));
    good(e.call("list_styles"));
    if (mode == "style_paths")
    {
        const auto outside = e.root.parent_path() / "outside-style.odstyle";
        check(e.call("save_style", object({{"path", pathText(outside)}}))["code"] == Json("path_denied"),
              "Outside approved root denied");
        const auto file = e.root / "safe.odstyle";
        std::error_code ec;
        std::filesystem::remove(file, ec);
        good(e.call("save_style", object({{"path", pathText(file)}})));
        auto policy = e.bridge.policy();
        policy.allowDestructive = false;
        e.bridge.setPolicy(policy);
        check(e.call("save_style", object({{"path", pathText(file)}, {"overwrite", true}}))["code"] ==
                  Json("permission_denied"),
              "Style overwrite requires local destructive grant");
        policy.allowExternal = false;
        e.bridge.setPolicy(policy);
        check(e.call("open_style", object({{"path", pathText(file)}}))["code"] == Json("permission_denied"),
              "Style open requires local external grant");
        return;
    }
    auto note = object(
        {{"tick", 120}, {"length", 240}, {"degree", 36}, {"octave", 0}, {"chromatic", 0}, {"velocity", 99}});
    auto notes = array();
    notes.append(note);
    good(e.call("set_style_pattern", object({{"section", 5}, {"part", 0}, {"notes", notes}})));
    auto pattern = e.call("get_style_pattern", object({{"section", 5}, {"part", 0}}));
    good(pattern);
    check(pattern["data"]["notes"].size() == 1, "Atomic complete pattern replacement");
    const auto noteId = pattern["data"]["notes"][0]["note_id"];
    good(e.call("add_style_pattern_note", object({{"section", 5},
                                                  {"part", 0},
                                                  {"tick", 480},
                                                  {"length", 120},
                                                  {"degree", 38},
                                                  {"octave", 0},
                                                  {"chromatic", 0},
                                                  {"velocity", 80}})));
    good(e.call("update_style_pattern_note", object({{"section", 5},
                                                     {"part", 0},
                                                     {"note_id", noteId},
                                                     {"tick", 240},
                                                     {"length", 240},
                                                     {"degree", 36},
                                                     {"octave", 0},
                                                     {"chromatic", 0},
                                                     {"velocity", 70}})));
    good(e.call("remove_style_pattern_note", object({{"section", 5}, {"part", 0}, {"note_id", noteId}})));
    good(e.call("set_style_drum_mapping", object({{"part", 0}, {"source", 38}, {"destination", 40}})));
    good(
        e.call("set_style_section",
               object({{"section", 5}, {"bars", 2}, {"quantization", 960}, {"transition", 3}, {"next", 2}})));
    if (mode == "style_schema")
    {
        auto large = array();
        for (int i = 0; i < 512; ++i)
            large.append(object({{"tick", i * 6},
                                 {"length", 1},
                                 {"degree", 36},
                                 {"octave", 0},
                                 {"chromatic", 0},
                                 {"velocity", 100}}));
        good(e.call("set_style_pattern", object({{"section", 5}, {"part", 0}, {"notes", large}})));
        int offset = 0, total = 0;
        std::set<juce::String> ids;
        const auto revision = id(e.commands.snapshot().revision);
        for (;;)
        {
            const auto page = e.call("get_style_pattern", object({{"section", 5},
                                                                  {"part", 0},
                                                                  {"offset", offset},
                                                                  {"limit", 64},
                                                                  {"revision", revision}}));
            good(page);
            check(encode(page).getNumBytesAsUTF8() < maxMessageBytes,
                  "Full size pattern still fits bounded IPC pages");
            for (const auto &item : *page["data"]["notes"].getArray())
            {
                check(ids.insert(item["note_id"].toString()).second, "No duplicate note across pages");
                ++total;
            }
            if (page["data"]["next_offset"].isVoid())
                break;
            offset = int(page["data"]["next_offset"]);
        }
        check(total == 512, "Every maximum-size pattern note is readable");

        auto bad = object({{"tick", 0},
                           {"length", 120},
                           {"degree", 36},
                           {"octave", 0},
                           {"chromatic", 0},
                           {"velocity", 80},
                           {"path", "forbidden"}});
        auto wrong = array();
        wrong.append(bad);
        check(
            !bool(e.call("set_style_pattern", object({{"section", 5}, {"part", 0}, {"notes", wrong}}))["ok"]),
            "Nested unknown note fields rejected");
        wrong = array();
        for (int i = 0; i < 513; ++i)
            wrong.append(note);
        check(
            !bool(e.call("set_style_pattern", object({{"section", 5}, {"part", 0}, {"notes", wrong}}))["ok"]),
            "Bounded nested note arrays");
        auto stale = e.request("duplicate_style", object({{"name", "stale"}}));
        good(e.call("duplicate_style", object({{"name", "current"}})));
        auto ticket = e.bridge.post(stale);
        e.bridge.pump();
        check(ticket->wait()["code"] == Json("stale_revision"), "Style changes preserve revision guard");
    }
    good(e.call("duplicate_style", object({{"name", "MCP Copy"}})));
    const auto file = e.root / "copy.odstyle";
    std::error_code ec;
    std::filesystem::remove(file, ec);
    good(e.call("save_style", object({{"path", pathText(file)}})));
    good(e.call("open_style", object({{"path", pathText(file)}})));
    good(e.call("preview_style", object({{"play", false}})));
}
