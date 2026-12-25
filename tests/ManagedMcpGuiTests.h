#pragma once
#include <opendaw/ui/MainComponent.h>
#include <opendaw/engine/AudioEngine.h>
#include <atomic>
#include <cmath>
#include <iostream>
#include <thread>

namespace managedMcpGui
{
inline void require(bool value, const char* failure)
{
    if (!value) throw std::runtime_error(failure);
}
inline void until(const auto& predicate, const char* failure, int ms = 10000)
{
    const auto limit = juce::Time::getMillisecondCounterHiRes() + ms;
    while (!predicate() && juce::Time::getMillisecondCounterHiRes() < limit)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(25);
    require(predicate(), failure);
}

inline void shot(juce::Component& view, juce::Rectangle<int> area, const juce::File& destination)
{
    juce::FileOutputStream stream(destination);
    require(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk(), "screenshot file");
    auto image = view.createComponentSnapshot(area);
    require(image.isValid() && juce::PNGImageFormat{}.writeImageToStream(image, stream), "real GUI screenshot");
}

inline int initialize(int port, const juce::String& token = {})
{
    juce::StreamingSocket connection;
    if (!connection.connect("127.0.0.1", port, 250)) return 0;
    const juce::String body = R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"Audio QA","version":"1"}}})";
    juce::String http = "POST /qa/streamable-mcp HTTP/1.1\r\nHost: 127.0.0.1:" + juce::String(port)
        + "\r\nContent-Type: application/json\r\nAccept: application/json, text/event-stream\r\nContent-Length: "
        + juce::String(body.getNumBytesAsUTF8()) + "\r\nConnection: close\r\n";
    if (token.isNotEmpty()) http << "Authorization: Bearer " << token << "\r\n";
    http << "\r\n" << body;
    (void)connection.write(http.toRawUTF8(), static_cast<int>(http.getNumBytesAsUTF8()));
    std::array<char,12> status{};
    if (connection.waitUntilReady(true, 400) <= 0 ||
        connection.read(status.data(), static_cast<int>(status.size()), true) != status.size() ||
        !std::string_view(status.data(), status.size()).starts_with("HTTP/1.1 ")) return 0;
    return juce::String::fromUTF8(status.data() + 9, 3).getIntValue();
}

inline void run(const juce::File& output, bool monitorOpen=false)
{
    using namespace opendaw;
    auto& locale = ui::l10n::Localization::instance();
    require(locale.setLanguage("de-DE"), "localize MCP page");
    const auto profile = output.getNonexistentChildFile("profile", {});
    require(profile.createDirectory().wasOk(), "private test profile");
    struct Cleanup
    {
        juce::File directory;
        ~Cleanup() { (void)directory.deleteRecursively(); }
    } cleanup{profile};
    const auto preference = std::filesystem::u8path(profile.getChildFile("workspace.pref").getFullPathName().toStdString());
    auto engine = std::make_unique<engine::AudioEngine>();
    require(engine->prepare(48000), "prepare test audio");
    auto commands = std::make_unique<control::CommandService>(*engine);
    const auto track = commands->execute(control::AddTrack{model::TrackKind::midi, "MCP QA"});
    const auto clip = commands->execute(control::AddMidiClip{track.id,{1,1,0},7680,"MCP QA"});
    require(track.ok() && clip.ok() &&
            commands->execute(control::CreateNotes{clip.id,{{60,0,7000,100,1}}}).ok(), "audible MIDI test fixture");
    auto editor = std::make_unique<ui::MainComponent>(*commands, preference);
    editor->setSize(1250, 780);
    if (monitorOpen)
    {
        auto* monitor = dynamic_cast<juce::TextButton*>(editor->findChildWithID("dsp.indicator"));
        require(monitor!=nullptr,"DSP status button");
        monitor->onClick();
        require(juce::Desktop::getInstance().getNumComponents()>0,"DSP monitor window created");
    }

    std::atomic<int> blocks{}, sounding{};
    std::atomic<double> worstMs{};
    std::jthread audio([&](std::stop_token stop)
    {
        std::array<float,256> left{},right{};
        while (!stop.stop_requested())
        {
            const auto time = juce::Time::getMillisecondCounterHiRes();
            engine->render(left.data(), right.data(), left.size());
            if (monitorOpen)
                engine->recordDeviceCallback(static_cast<std::uint64_t>(1000*(juce::Time::getMillisecondCounterHiRes()-time)),
                                             static_cast<unsigned>(left.size()));
            worstMs = std::max(worstMs.load(), juce::Time::getMillisecondCounterHiRes()-time);
            if (std::any_of(left.begin(),left.end(),[](float v){return std::abs(v)>0.001f;})) ++sounding;
            ++blocks;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    require(commands->execute(control::Play{}).ok(), "play the audio fixture");
    auto indicator = [&]
    {
        auto* button = dynamic_cast<juce::TextButton*>(editor->findChildWithID("managed-mcp-indicator"));
        require(button != nullptr, "MCP status indicator");
        return button;
    };
    auto state = [&](juce::String status) { return indicator()->getTooltip().endsWith(status); };
    auto page = [&]()
    {
        const auto menu = editor->getMenuForIndex(8, editor->getMenuBarNames()[8]);
        std::function<void()> action;
        for (juce::PopupMenu::MenuItemIterator row(menu); row.next();)
            if (row.getItem().text == "MCP-Server") action = row.getItem().action;
        require(bool(action), "MCP Server menu callback");
        action();
        for (int i=0; i<juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* dialog = dynamic_cast<juce::DialogWindow*>(juce::Desktop::getInstance().getComponent(i)))
                if (auto* panel = dialog->getContentComponent())
                    if (panel->findChildWithID("managed-mcp-power")) return panel;
        throw std::runtime_error("MCP Server settings window did not appear");
    };
    auto* panel = page();
    auto control = [&](const char* id) { return panel->findChildWithID(id); };
    auto power = [&] { dynamic_cast<juce::TextButton*>(control("managed-mcp-power"))->onClick(); };
    auto setPort = [&](int port) { dynamic_cast<juce::TextEditor*>(control("managed-mcp-port"))->setText(juce::String(port)); };
    try { until([&]{return state("Deaktiviert") && control("managed-mcp-power")->isEnabled();}, "first start remains disabled"); }
    catch (...) {
        std::cerr << "Initial status tooltip: " << indicator()->getTooltip().toStdString()
                  << "; power enabled: " << control("managed-mcp-power")->isEnabled() << '\n';
        throw;
    }
    require(indicator()->findColour(juce::TextButton::textColourOffId) == juce::Colour(0xffa5adb9), "disabled is grey");
    dynamic_cast<juce::TextButton*>(control("managed-mcp-generate"))->onClick();
    auto* masked = dynamic_cast<juce::TextEditor*>(control("managed-mcp-token"));
    require(masked && bridge::managedMcp::validToken(masked->getText()) && masked->getPasswordCharacter() != 0,
            "64 hex digits generated and masked");
    const auto secret = masked->getText();
    dynamic_cast<juce::ToggleButton*>(control("managed-mcp-auth"))->setToggleState(false, juce::sendNotificationSync);
    dynamic_cast<juce::ToggleButton*>(control("managed-mcp-autostart"))->setToggleState(true, juce::sendNotificationSync);
    auto* writes = dynamic_cast<juce::ToggleButton*>(control("managed-mcp-writable"));
    require(writes && writes->isEnabled(), "Loopback HTTP offers an explicit write option without TLS");
    writes->setToggleState(true, juce::sendNotificationSync);

    juce::StreamingSocket held;
    require(held.createListener(0, "127.0.0.1"), "allocate an owned port-conflict fixture");
    const auto occupied = held.getBoundPort();
    setPort(occupied);
    power();
    until([&]{return state("Fehler");}, "occupied socket produces a real error");
    require(indicator()->findColour(juce::TextButton::textColourOffId) == juce::Colour(0xffff828f), "error is red");
    held.close();

    juce::StreamingSocket chosen;
    require(chosen.createListener(0, "127.0.0.1"), "reserve QA port");
    const auto port = chosen.getBoundPort();
    chosen.close();
    setPort(port);
    for (int round = 0; round < 3; ++round)
    {
        power();
        until([&]{return state("Aktiv");}, "status active only after child and IPC readiness");
        require(indicator()->findColour(juce::TextButton::textColourOffId) == juce::Colour(0xff70de95), "active is green");
        if (round == 0)
        {
            until([&]{return control("managed-mcp-copy")->isEnabled();}, "settings panel shows the ready listener");
            shot(*panel, panel->getLocalBounds(), output.getChildFile("managed-mcp-settings.png"));
            const auto corner = editor->getLocalBounds().removeFromBottom(120).removeFromRight(560);
            shot(*editor, corner, output.getChildFile("managed-mcp-indicator.png"));
        }
        if (round == 2) break;
        power();
        until([&]{return state("Deaktiviert");}, "controlled stop returns to disabled");
        juce::StreamingSocket disconnected;
        require(!disconnected.connect("127.0.0.1", port, 250), "listener gone after stop");
    }

    std::atomic<bool> requested{}, valid{};
    std::jthread reader([&]
    {
        valid = initialize(port) == 200;
        requested = true;
    });
    until([&]{return requested.load();}, "managed HTTP during render completes");
    reader.join();
    require(valid && blocks > 30 && sounding > 3 && worstMs < 120, "HTTP succeeds with live, nonsilent synthetic render");
    const auto beforeBusyGui = sounding.load();
    require(commands->execute(control::Seek{0}).ok() && commands->execute(control::Play{}).ok(),
            "restart the audible fixture for the GUI stall");
    // Exceed the interval for three listener heartbeats without pumping the
    // message queue. Playback and the managed listener have separate owners.
    std::this_thread::sleep_for(std::chrono::seconds(9));
    require(initialize(port) == 200 && sounding > beforeBusyGui,
            "temporary GUI stall must not stop the managed listener or the audio callback");

    const auto preferences = profile.getChildFile("mcp-server/settings.json");
    const auto raw = preferences.loadFileAsString();
    const auto saved = juce::JSON::parse(raw);
    require(saved["tokenReference"].toString().isEmpty() && !raw.contains(secret),
            "token-free configuration ignores the pending token edit");
    require(preferences.getParentDirectory().findChildFiles(juce::File::findFiles, false, "token-*").isEmpty(),
            "token-free start never writes a secret");
    require(bool(saved["autoStart"]) && bool(saved["enabled"]), "save explicit automatic start opt-in");
    require(bool(saved["writable"]) && !bool(saved["authentication"]), "save explicitly enabled token-free approval mode");
    const auto apply = [&] { dynamic_cast<juce::TextButton*>(control("managed-mcp-apply"))->onClick(); };
    dynamic_cast<juce::ToggleButton*>(control("managed-mcp-auth"))->setToggleState(true, juce::sendNotificationSync);
    apply();
    until([&]{return state("Aktiv") && initialize(port) == 401 && initialize(port, secret) == 200;},
          "apply enforces bearer authentication on the replacement listener");
    const auto authenticatedReference = juce::JSON::parse(preferences.loadFileAsString())["tokenReference"].toString();
    require(authenticatedReference.startsWith("token-") && preferences.getSiblingFile(authenticatedReference).existsAsFile(),
            "authenticated configuration writes a protected token and stores its reference");
    until([&]{return control("managed-mcp-generate")->isEnabled();}, "token rotation is available");
    dynamic_cast<juce::TextButton*>(control("managed-mcp-generate"))->onClick();
    const auto rotated = masked->getText();
    require(rotated != secret && bridge::managedMcp::validToken(rotated), "rotate to a different valid token");
    apply();
    until([&]{return state("Aktiv") && initialize(port, secret) == 401 && initialize(port, rotated) == 200;},
          "only the new token connects after rotation");
    const auto rotatedJson = preferences.loadFileAsString();
    require(!rotatedJson.contains(rotated) && !rotatedJson.contains(secret) &&
            !preferences.getSiblingFile(authenticatedReference).exists(),
            "rotation removes the obsolete private token and config carries only a reference");
    const auto current = ui::ManagedMcp::Settings{};
    require(!ui::ManagedMcp::openCode(current,false).contains(secret) &&
            ui::ManagedMcp::openCode(current,false).contains("{env:OPENDAW_MCP_HTTP_TOKEN}") &&
            ui::ManagedMcp::openCode(current,true).contains("OpenDAW-MCP-Server"), "OpenCode configuration excludes tokens");
    require(output.getChildFile("render-metrics.json").replaceWithText(juce::JSON::toString(bridge::object({
        {"blocks",blocks.load()},{"audibleBlocks",sounding.load()},{"worstRenderMs",worstMs.load()}}))),
        "record privacy-safe render statistics");
    for (bool v1 : {false,true})
    {
        const auto version = v1 ? juce::String("v1") : juce::String("v2");
        require(output.getChildFile("opencode-stdio-"+version+".json").replaceWithText(
            ui::ManagedMcp::openCode({},true,v1)), "export stdio settings fixture");
        auto authenticated = ui::ManagedMcp::Settings{};
        require(output.getChildFile("opencode-auth-"+version+".json").replaceWithText(
            ui::ManagedMcp::openCode(authenticated,false,v1)), "export authenticated settings fixture");
        authenticated.authentication = false;
        require(output.getChildFile("opencode-http-"+version+".json").replaceWithText(
            ui::ManagedMcp::openCode(authenticated,false,v1)), "export tokenless settings fixture");
    }
    audio.request_stop();
    audio.join();
    editor.reset();
    editor = std::make_unique<ui::MainComponent>(*commands, preference);
    editor->setSize(1250,780);
    until([&]{return state("Aktiv") || state("Fehler");}, "saved opt-in and autostart reopen the worker");
    panel = page();
    require(state("Aktiv"), "reopened worker must reach active");
    require(initialize(port, rotated) == 200 && initialize(port, secret) == 401,
            "reopened authenticated listener uses only the rotated token");
    auto* reopened = dynamic_cast<juce::TextEditor*>(control("managed-mcp-port"));
    require(reopened && reopened->getText().getIntValue()==port,"saved port restored");
    require(dynamic_cast<juce::ToggleButton*>(control("managed-mcp-writable"))->getToggleState(), "saved loopback write setting restored");
    power();
    until([&]{return state("Deaktiviert");}, "disable persisted after the recreated editor stops the worker");
    require(!bool(juce::JSON::parse(preferences.loadFileAsString())["enabled"]), "disabled persisted");

    editor.reset();
    auto legacy = juce::JSON::parse(preferences.loadFileAsString());
    const auto legacyToken = preferences.getSiblingFile(legacy["tokenReference"].toString());
    require(legacyToken.replaceWithText("invalid protected data"), "corrupt an isolated QA token");
    legacy.getDynamicObject()->setProperty("authentication", false);
    legacy.getDynamicObject()->setProperty("enabled", true);
    require(preferences.replaceWithText(juce::JSON::toString(legacy)), "seed legacy token-free autostart");

    editor = std::make_unique<ui::MainComponent>(*commands, preference);
    editor->setSize(1250, 780);
    until([&]{return state("Aktiv") || state("Fehler");}, "legacy token-free autostart was attempted");
    require(state("Aktiv") && initialize(port) == 200, "token-free autostart ignores a corrupted dormant token");
    panel = page();
    dynamic_cast<juce::ToggleButton*>(control("managed-mcp-auth"))->setToggleState(true, juce::sendNotificationSync);
    apply();
    until([&]{
        auto* feedback = dynamic_cast<juce::Label*>(control("managed-mcp-feedback"));
        return feedback && feedback->getText().contains(ui::l10n::tr("managed.problem.TOKEN_READ").render());
    }, "reactivating auth reports protected token read error");
    require(initialize(port) == 200 && !bool(juce::JSON::parse(preferences.loadFileAsString())["authentication"]),
            "failed authenticated apply leaves the active token-free listener and configuration intact");
    power();
    until([&]{return state("Deaktiviert");}, "legacy token-free worker shuts down");
    editor.reset();

    const auto blockedRoot = profile.getChildFile("blocked-profile");
    require(blockedRoot.replaceWithText("regular file"), "create an unusable profile path");
    ui::ManagedMcp blocked(std::filesystem::u8path(
        blockedRoot.getChildFile("workspace.pref").getFullPathName().toStdString()));
    until([&]{return blocked.status().loaded;}, "load blocked profile fixture");
    ui::ManagedMcp::Settings tokenFree;
    tokenFree.authentication = false;
    blocked.request(ui::ManagedMcp::Action::apply, tokenFree);
    until([&]{return blocked.status().phase == ui::ManagedMcp::Phase::error;}, "blocked profile rejects settings save");
    require(blocked.status().error == "PROFILE", "profile errors are distinct from protected token errors");
}
}
