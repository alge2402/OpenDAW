#include "LocalizationTests.h"
#include "ManagedMcpGuiTests.h"
#include "Languages40Tests.h"
#include "Hotfix1UITests.h"
#include "AutomationLayoutTests.h"
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/UserManual.h>
#include <opendaw/ui/LanguageSettings.h>
#include <opendaw/ui/AudioExportPanel.h>
#include <opendaw/ui/SongMetadataPanel.h>
#include <opendaw/ui/AudioSettings.h>
#include <opendaw/ui/ChannelEffectsView.h>
#include <opendaw/ui/PluginBrowser.h>
#include <opendaw/ui/SystemDiagnostics.h>
#include <opendaw/ui/StyleEditorView.h>
#include <opendaw/ui/AnalyzerPanel.h>
#include <opendaw/control/ProjectFile.h>
#include <opendaw/engine/AudioEngine.h>
#include <opendaw/model/Diagnostics.h>
#include <iostream>
#include <thread>
#include "SoundFontFixtures.h"
#include <opendaw/instruments/SoundFont.h>

namespace
{
using namespace opendaw;
using namespace ui::l10n;
void check(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil(35); }
juce::File catalogs()
{ return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("localization"); }
juce::String serialize(control::CommandService& commands,const juce::File& file)
{
    control::ProjectSaveSnapshot save;check(commands.prepareProjectSave(save).ok(),"capture project");
    check(control::writeProjectFile(std::filesystem::u8path(file.getFullPathName().toStdString()),*save.project,save.nextId).ok(),"write project");
    return file.loadFileAsString();
}
void snapshot(juce::Component& component,const juce::File& file)
{
    juce::FileOutputStream stream(file);check(stream.openedOk(),"screenshot output");
    check(stream.setPosition(0) && stream.truncate().wasOk(),"truncate screenshot");
    juce::PNGImageFormat png;check(png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()),stream),"render screenshot");
}
void userManual(const juce::File& dir, bool installed, bool invokeMenu)
{
    using ui::manual::Status;
    auto& service=Localization::instance();
    const auto executable=installed
        ? juce::File::getSpecialLocation(juce::File::currentExecutableFile)
        : dir.getChildFile(juce::String(u8"Ordner mit Leerzeichen – Test/OpenDAW"));
    const auto root=executable.getSiblingFile("docs/manual");
    const auto german=root.getChildFile("de/README.html"),english=root.getChildFile("en/README.html");
    if (!installed)
    {
        for (const auto& page:{german, english})
            check(page.getParentDirectory().createDirectory().wasOk() && page.replaceWithText("<html><title>QA</title></html>"),
                  "write local HTML fixture");
    }

    auto audio=std::make_unique<engine::AudioEngine>();
    auto commands=std::make_unique<control::CommandService>(*audio);
    auto main=std::make_unique<ui::MainComponent>(*commands);
    auto getAction=[&]
    {
        auto menu=main->getMenuForIndex(9,main->getMenuBarNames()[9]);
        const auto label=service.translate("help.manual");
        std::function<void()> action;
        bool diagnostics=false,about=false;
        for (juce::PopupMenu::MenuItemIterator item(menu);item.next();)
        {
            const auto& entry=item.getItem();
            if(entry.text==label && entry.isEnabled)action=entry.action;
            diagnostics|=entry.text==service.translate("help.diagnostics");
            about|=entry.text==service.translate("help.about");
        }
        check(bool(action) && diagnostics && about,"manual, diagnostics and About in Help");
        return action;
    };

    auto accepts=[](const juce::File& path){return path.existsAsFile();};
    auto denies=[](const juce::File&){return false;};
    for (const auto& catalog:service.catalogs())
    {
        check(service.setLanguage(catalog.locale),"live language switch");
        check(service.translate("help.manual")==catalog.messages.at("help.manual"),"localized menu title");
        auto action=getAction();
        const auto result=ui::manual::open(executable,service.language(),accepts);
        check(result.status==Status::opened && result.attempted==(catalog.locale=="de-DE"?german:english)
              && result.requested==result.attempted,"localized executable-relative HTML");
        if(invokeMenu && (catalog.locale=="de-DE" || catalog.locale=="en-GB" || catalog.locale=="fr-FR"))
        {
            action();
            // The desktop opener runs on a separate thread. Continue pumping the message loop.
            for(int i=0;i<20;++i)pump();
        }
    }
    check(service.setLanguage("de-DE") && service.translate("help.manual")=="Benutzerhandbuch","German label");
    check(service.setLanguage("en-US") && service.translate("help.manual")=="User Manual","English label");
    for (const auto* locale:{"de","de-AT","DE_de"})
        check(ui::manual::open(executable,locale,accepts).attempted==german,"German locale prefix");
    check(ui::manual::open(executable,"deceptive",accepts).attempted==english,"exact primary language subtag");
    if(installed)return;

    const auto refused=ui::manual::open(executable,"en-US",denies);
    check(refused.status==Status::launchFailed && refused.attempted==english,"viewer refuses local document");
    check(german.deleteFile(),"remove German fixture");
    const auto fallback=ui::manual::open(executable,"de-DE",accepts);
    check(fallback.status==Status::englishFallback && fallback.requested==german && fallback.attempted==english,
          "reported fallback when German HTML is absent");
    check(english.deleteFile(),"remove English fixture");
    const auto missing=ui::manual::open(executable,"de-DE",accepts);
    check(missing.status==Status::missing && missing.requested==german && missing.attempted==english,
          "both searched paths preserved");
}

void germanUtf8(const juce::File& dir)
{
    auto& service=Localization::instance();
    check(service.setLanguage("de-DE"),"select German UTF-8 test locale");
    for(const auto& entry:std::initializer_list<std::pair<const char*,juce::String>>{
        {"common.delete",juce::String(u8"Löschen")},{"common.open",juce::String(u8"Öffnen…")},
        {"common.add",juce::String(u8"Hinzufügen")},{"common.close",juce::String(u8"Schließen")},
        {"plugins.open_editor",juce::String(u8"Editor öffnen")}})
        check(service.translate(entry.first)==entry.second,"German UI spelling regression");
    const juce::String sample(u8"ä ö ü Ä Ö Ü ß | Frühling-Cluster | Flöte | Hörner | Klaviergröße");
    check(juce::String::fromUTF8(sample.toRawUTF8())==sample,"all seven German characters roundtrip as UTF-8");
    Label label;label.setSize(920,60);label.setText(sample,juce::dontSendNotification);label.setTooltip(sample);
    TextEditor editor;editor.setText(sample,false);
    check(label.getText()==sample && label.getTooltip()==sample && editor.getText()==sample,"JUCE labels, tooltips and editable names preserve umlauts");
    snapshot(label,dir.getChildFile("german-glyphs.png"));
    juce::PopupMenu menu;menu.addItem(1,service.translate("common.open"));menu.addItem(2,sample);
    juce::PopupMenu nested;nested.addItem(3,service.translate("common.delete"));menu.addSubMenu(sample,nested);
    bool found=false;for(juce::PopupMenu::MenuItemIterator it(menu,true);it.next();)if(it.getItem().itemID==2)found=it.getItem().text==sample;
    check(found,"nested menu UTF-8 text");
    juce::AlertWindow dialog(service.translate("common.open"),sample,juce::MessageBoxIconType::WarningIcon);
    dialog.addButton(service.translate("common.close"),0);
    check(dialog.getName()==service.translate("common.open") && dialog.getDescription().endsWith(sample),"dialog title and accessible warning text preserve UTF-8");
    snapshot(dialog,dir.getChildFile("german-dialog.png"));
    engine::AudioEngine audio;
    {
        control::CommandService commands(audio);
        model::SongMetadata metadata;metadata.title=juce::String(u8"Frühling-Cluster äöü ÄÖÜ ß").toStdString();
        check(commands.execute(control::SetSongMetadata{metadata}).ok(),"German project title accepted");
        for(const auto* name:{u8"Flöte",u8"Hörner",u8"Klaviergröße"})
            check(commands.execute(control::AddTrack{model::TrackKind::midi,juce::String(name).toStdString()}).ok(),"German track name accepted");
        const auto file=dir.getChildFile(juce::String(u8"Frühling-Cluster.opendaw"));
        const auto before=serialize(commands,file);
        model::ProjectState restored;
        check(control::readProjectFile(std::filesystem::u8path(file.getFullPathName().toStdString()),restored).ok(),"open project with German filename");
        check(restored==*commands.clusterProject(),"all project data including German names survive exact disk roundtrip");
        TextButton permission(tr("mcp.destructive"));
        check(permission.getButtonText()==juce::String(u8"Löschen / Verwerfen / Überschreiben erlauben"),"localized MCP permission button");
        check(service.setLanguage("en-US"),"English remains selectable");
        check(permission.getButtonText()=="Allow deletion / discarding / overwriting","new permission text follows live language changes");
        check(service.translate("common.open")==juce::String(u8"Open…"),"English menu unchanged");
        check(label.getText()==sample && editor.getText()==sample,"language switch never transliterates user data");
        check(serialize(commands,dir.getChildFile("english.opendaw"))==before,"locale does not change project serialization");
    }
    auto data=sfFixtures::font(false,{});
    const std::array<std::uint8_t,4> phdr{'p','h','d','r'};
    const auto at=std::search(data.begin(),data.end(),phdr.begin(),phdr.end());
    check(at!=data.end(),"generated SoundFont preset header");
    const auto name=juce::String(u8"Flöte-ÄÖÜ-ß").toStdString();check(name.size()<20,"SoundFont name fits existing header format");
    std::fill(at+8,at+28,0);std::copy(name.begin(),name.end(),at+8);
    const auto fontPath=std::filesystem::u8path(dir.getChildFile(juce::String(u8"Frühlingsklänge.sf2")).getFullPathName().toStdString());
    sfFixtures::write(fontPath,data);
    const auto font=instruments::loadSoundFont(fontPath,false);
    check(font.bank && !font.bank->presets.empty() && font.bank->presets.front().name==name,"SoundFont loader preserves UTF-8 preset name bytes");
    ComboBox presets;presets.addItem(juce::String::fromUTF8(font.bank->presets.front().name.c_str()),1);presets.setSelectedId(1,juce::dontSendNotification);
    check(presets.getText()==juce::String::fromUTF8(name.c_str()),"SoundFont preset name displayed with umlauts");
    check(service.setLanguage("de-DE"),"restore German locale");
}
void gui(const juce::File& dir,const juce::String& locale)
{
    auto& service=Localization::instance();check(service.setLanguage("de-DE"),"initial GUI language");pump();
    engine::AudioEngine audio;check(audio.prepare(48000),"prepare engine");
    control::CommandService commands(audio,std::filesystem::u8path(dir.getChildFile("plugins").getFullPathName().toStdString()),std::filesystem::u8path(dir.getChildFile("presets").getFullPathName().toStdString()));
    const auto track=commands.execute(control::AddTrack{model::TrackKind::midi,"File – user track Ä"});check(track.ok(),"create test track");
    const auto clip=commands.execute(control::AddMidiClip{track.id,{1,1,0},3840,"File user clip"});check(clip.ok(),"create piano-roll fixture");
    check(commands.execute(control::CreateNotes{clip.id,{{60,0,960,100,1},{64,960,960,90,1}}}).ok(),"create visible notes");
    check(commands.execute(control::StyleLibrary{control::StyleLibrary::Action::create,{},"Test Style"}).ok(),"new editable style");
    {
        auto main=std::make_unique<ui::MainComponent>(commands);
        // Like the application, allocate additional large view trees on the heap.
        // Several simultaneous editors exceed Windows' default test stack.
        auto mixer=std::make_unique<ui::MixerView>(commands);mixer->setSize(1000,360);mixer->refresh();
        auto timeline=std::make_unique<ui::ArrangerView>(commands);timeline->setSize(1000,500);timeline->selectTrack(track.id);
        auto piano=std::make_unique<ui::PianoRollView>(commands);piano->setSize(1000,500);check(piano->openClip(clip.id),"open localized piano roll");
        auto automation=std::make_unique<ui::TrackAutomationView>(commands);automation->setSize(1000,350);automation->setChannel(track.id);
        ui::MidiInputRouter router(commands,{});
        auto performance=std::make_unique<ui::KeyboardPerformanceView>(commands,router);
        auto arranger=std::make_unique<ui::KeyboardArrangerView>(commands,router);
       #if JUCE_WINDOWS || JUCE_LINUX
        auto style=std::make_unique<ui::StyleEditorView>(commands);
       #endif
        auto exportPanel=std::make_unique<ui::AudioExportPanel>(commands);
        auto metadata=std::make_unique<ui::SongMetadataPanel>(commands);
        auto audioSettings=std::make_unique<ui::AudioSettings>(commands);
        auto effects=std::make_unique<ui::ChannelEffectsView>(commands,track.id);
        auto plugins=std::make_unique<ui::PluginBrowser>(commands);
        auto diagnostics=std::make_unique<ui::SystemDiagnostics>(commands);
        auto languages=std::make_unique<ui::LanguageSettings>();
        auto analyzer=std::make_unique<ui::AnalyzerPanel>(commands,track.id);
        pump();
        check(commands.execute(control::SaveProject{std::filesystem::u8path(dir.getChildFile("clean.opendaw").getFullPathName().toStdString())}).ok(),"save clean project fixture");
        check(!commands.snapshot().dirty,"project starts clean before language switch");
        const auto before=commands.snapshot();const auto original=serialize(commands,dir.getChildFile("before.opendaw"));
        check(service.setLanguage(locale),"GUI language selection");pump();
        check(main->getMenuBarNames()[0]==service.translate("menu.file"),"main menu follows selected locale");
        bool languageMenu=false;
        auto menu=main->getMenuForIndex(8,{});
        for(juce::PopupMenu::MenuItemIterator it(menu,true);it.next();)if(it.getItem().itemID==356)
        {languageMenu=true;check(it.getItem().text==service.translate("menu.language_more"),"localized language search menu");}
        check(languageMenu,"settings action present");
        const std::vector<std::pair<juce::Component*,juce::String>> views{
            {main.get(),"main"},{performance.get(),"keyboard-performance"},{arranger.get(),"keyboard-arranger"},
            {mixer.get(),"mixer"},{timeline.get(),"arranger"},{piano.get(),"piano-roll"},{automation.get(),"automation"},
           #if JUCE_WINDOWS || JUCE_LINUX
            {style.get(),"style-editor"},
           #endif
            {exportPanel.get(),"audio-export"},{metadata.get(),"song-metadata"},
            {audioSettings.get(),"audio-settings"},{effects.get(),"fx-inserts"},{plugins.get(),"plugin-browser"},
            {diagnostics.get(),"system-diagnostics"},{languages.get(),"language-settings"},{analyzer.get(),"analyzer"}};
        for(const auto& [view,name]:views)
        {
            const auto size=juce::Point(view->getWidth(),view->getHeight());
            for(float scale:{1.0f,1.5f,2.0f})
            {
                // Render at different pixel scales without changing global OS DPI.
                juce::Image image(juce::Image::ARGB,juce::roundToInt(size.x*scale),juce::roundToInt(size.y*scale),true);
                juce::Graphics graphics(image);graphics.addTransform(juce::AffineTransform::scale(scale));view->paintEntireComponent(graphics,true);
                check(image.isValid(),"scaled GUI rendering");
            }
            snapshot(*view,dir.getChildFile(name+"-"+locale+".png"));
        }
        main->setSize(1000,800);check(main->hasValidLayout(),"minimum main layout");snapshot(*main,dir.getChildFile("main-small-"+locale+".png"));
        check(commands.snapshot().revision==before.revision && commands.snapshot().dirty==before.dirty,"language does not change revision/dirty");
        check(serialize(commands,dir.getChildFile("after.opendaw"))==original,"language leaves serialized project identical");
        model::ProjectState loaded;check(control::readProjectFile(std::filesystem::u8path(dir.getChildFile("before.opendaw").getFullPathName().toStdString()),loaded).ok(),"project reload in selected locale");
        check(loaded==*commands.clusterProject(),"all project data survives reload in the selected locale");
    }
    audio.shutdown();pump();
}
}

bool runLocalizationTests(const juce::StringArray& args)
{
    try
    {
        check(args.size()>=3,"localization test arguments");
        const auto mode=args[1];juce::File dir(args[2].unquoted());check(dir.createDirectory().wasOk(),"test directory");
        auto& service=Localization::instance();
        if(mode=="language_search" || mode=="about_dialog" || mode=="unicode_rtl" || mode=="about_dpi")check(ui::runLanguages40Tests(mode,dir),"40-language/About acceptance");
        else if(mode=="mcp_permissions_gui")check(runMcpPermissionsGuiTests(dir),"MCP permissions dialog persistence");
        else if(mode=="mcp_server_gui" || mode=="dsp_mcp_gui")managedMcpGui::run(dir,mode=="dsp_mcp_gui");
        else if(mode=="automation_layout")check(runAutomationLayoutTests(dir),"Hotfix4 automation layout acceptance");
        else if(mode=="hotfix1")check(runHotfix1UiTests(dir),"Hotfix A/D GUI acceptance");
        else if(mode=="german_utf8")germanUtf8(dir);
        else if(mode=="manual" || mode=="manual_package")userManual(dir,mode=="manual_package",args.contains("launch"));
        else if(mode=="catalogs")
        {
            check(service.catalogs().size()==40,"exactly forty catalogs loaded");
            const auto count=service.catalogs().front().messages.size();check(count>=299,"registered key count");
            for(const auto& catalog:service.catalogs())
            {
                check(catalog.messages.size()==count,"complete key coverage");check(service.setLanguage(catalog.locale),"all forty locales selectable");
                check(service.translate("menu.file")==catalog.messages.at("menu.file"),"catalog selection");
                std::set<juce::String> actual,expected;
                for(const auto& [key,text]:catalog.messages)
                {check(Localization::placeholders(text,actual),"valid placeholders");check(Localization::placeholders(service.catalogs().front().messages.at(key),expected) && actual==expected,"equal placeholder sets");}
            }
            check(service.setLanguage("de-DE") && service.translate("common.undo")==juce::String(u8"Rückgängig"),"UTF-8 umlauts");
            check(!service.setLanguage("../../bad"),"unknown locale rejected");
        }
        else if(mode=="format")
        {
            check(Localization::format("{{{name}}}",{{"name",juce::String(u8"%s {other} Ä")}})==juce::String(u8"{%s {other} Ä}"),"substitutions are literal, one pass");
            check(Localization::format("{missing}",{})=="{missing}","missing argument remains readable");
            std::set<juce::String> names;check(!Localization::placeholders("bad {name",names),"unterminated placeholder rejected");
            check(!Localization::placeholders("bad }",names),"unmatched closing brace rejected");
            check(!Localization::placeholders("{name:%s}",names),"format directives rejected");
            check(service.translate("missing.test")=="[missing.test]" && service.missingKeys().count("missing.test"),"missing key diagnostics");
        }
        else if(mode=="corrupt" || mode=="fallback")
        {
            Catalog parsed;juce::String error;
            auto parse=[&](const char* data){return Localization::parseCatalog(juce::MemoryBlock(data,std::strlen(data)),parsed,error);};
            check(!parse("{broken"),"damaged JSON rejected");
            const std::string deeplyNested=std::string(50000,'[')+"0"+std::string(50000,']');
            check(!parse(deeplyNested.c_str()) && error=="catalog_depth","deeply nested JSON rejected before recursive parsing");
            const std::string nestedObjects=std::string("{\"extra\":")+std::string(50000,'[')+"{}"+std::string(50000,']')+"}";
            check(!parse(nestedObjects.c_str()) && error=="catalog_depth","nested unknown field rejected before recursive parsing");
            check(parse(R"({"version":1,"locale":"en-US","nativeName":"English","messages":[{"key":"quoted","text":"{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{{\\\"quoted\\\"}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}}"}]})"),"quoted braces and escaped quotes do not count as containers");
            check(!Localization::parseCatalog(juce::MemoryBlock(2*1024*1024+1,true),parsed,error),"oversize catalog rejected");
            check(!parse(R"({"version":9,"locale":"de-DE","nativeName":"Deutsch","messages":[]})"),"unknown catalog version rejected");
            check(!parse(R"({"version":1,"locale":"de-DE","nativeName":"Deutsch","messages":[{"key":"x","text":"A"},{"key":"x","text":"B"}]})"),"duplicate key rejected");
            const char badUtf8[]{char(0xc0),char(0x80)};check(!Localization::parseCatalog(juce::MemoryBlock(badUtf8,2),parsed,error),"invalid UTF-8 rejected");
            check(dir.getChildFile("en-US.json").replaceWithText("corrupt"),"damaged reference fixture");
            check(dir.getChildFile("fr-FR.json").replaceWithText(juce::String::fromUTF8(R"({"version":1,"locale":"fr-FR","nativeName":"Français","messages":[{"key":"menu.file","text":"Fichier"},{"key":"language.coverage","text":"{wrong}"}]})"),false,false),"partial locale fixture");
            check(service.initialise(dir),"embedded references survive missing/corrupt files");
            check(service.setLanguage("fr-FR"),"partial locale selectable");
            check(service.translate("menu.file")=="Fichier","valid partial translation used");
            check(service.translate("common.save")=="Save","missing key falls back to English");
            check(service.translate("language.coverage",{{"translated","3"},{"total","9"}})=="3 of 9 messages","mismatched placeholders fall back to reference");
            check(!service.diagnostics().isEmpty(),"corruption diagnostics exposed");
        }
        else if(mode=="widgets")
        {
            service.setLanguage("de-DE");pump();
            TextButton button(tr("common.save"));Label label;label.setText(tr("common.undo"),juce::dontSendNotification);
            Label user;user.setText("Datei",juce::dontSendNotification);
            static_cast<juce::Label&>(user).setText("User edit: File",juce::dontSendNotification);
            ToggleButton toggle(tr("fx.bypass"));toggle.setToggleState(true,juce::dontSendNotification);
            TextEditor editor;editor.setText("Own File",false);editor.setTextToShowWhenEmpty(tr("plugins.search_hint"),juce::Colours::grey);
            TextEditor readonly;readonly.setReadOnly(true);readonly.setText(tr("analyzer.readonly_info"),false);
            button.setTitle(tr("common.save"));
            ComboBox combo;combo.addItem(tr("common.save"),17);combo.addItem(tr("common.cancel"),22);combo.setSelectedId(17,juce::dontSendNotification);
            int callbacks=0;combo.onChange=[&]{++callbacks;};button.onClick=[&]{++callbacks;};label.onTextChange=[&]{++callbacks;};editor.onTextChange=[&]{++callbacks;};toggle.onClick=[&]{++callbacks;};
            button.setTooltip(tr("language.hint"));
            for(const auto& catalog:service.catalogs())
            {
                check(service.setLanguage(catalog.locale),"live widget language");pump();
                check(button.getButtonText()==service.translate("common.save"),"open button refreshes");
                check(label.getText()==service.translate("common.undo"),"open label refreshes");
                check(combo.getText()==service.translate("common.save") && combo.getSelectedId()==17,"combo text updates, stable selection retained");
                check(button.getTooltip()==service.translate("language.hint"),"tooltip refreshes");
                check(toggle.getButtonText()==service.translate("fx.bypass") && toggle.getToggleState(),"toggle label updates without changing its value");
                check(button.getTitle()==service.translate("common.save"),"accessible title refreshes");
                check(readonly.getText()==service.translate("analyzer.readonly_info"),"read-only explanatory text refreshes");
                check(user.getText()=="User edit: File" && editor.getText()=="Own File" && callbacks==0,"user edits and musical callbacks unchanged");
            }
        }
        else if(mode=="persistence_write" || mode=="persistence_read")
        {
            check(service.initialise(catalogs(),dir.getChildFile("language.txt")),"isolated preference initialization");
            if(mode=="persistence_write")check(service.setLanguage("es-ES"),"persist language");
            else check(service.language()=="es-ES","restore language in a new process");
            check(dir.getChildFile("language.txt").loadFileAsString().trim()=="es-ES","preference contains only a locale");
            if(mode=="persistence_read")
            {
                check(dir.getChildFile("blocker").replaceWithText("file"),"blocked preference fixture");
                check(service.initialise(catalogs(),dir.getChildFile("blocker/language.txt")),"blocked preference initialization");
                check(!service.setLanguage("fr-FR") && service.language()=="fr-FR" && service.persistenceFailed(),"failed persistence reported while session language remains usable");
            }
        }
        else if(mode=="gui")
        { check(args.size()==4,"GUI locale argument");gui(dir,args[3]); }
        else if(mode=="realtime")
        {
            engine::AudioEngine audio;check(audio.prepare(48000),"prepare realtime engine");control::CommandService commands(audio);
            check(commands.execute(control::Play{}).ok(),"start transport");
            std::atomic<unsigned> blocks{};std::atomic<bool> stop{};
            std::jthread render([&](std::stop_token token){std::array<float,256> left{},right{};while(!stop.load() && !token.stop_requested()){audio.render(left.data(),right.data(),256);++blocks;std::this_thread::sleep_for(std::chrono::milliseconds(1));}});
            const auto before=commands.snapshot();const auto violations=diagnostics::realtimeViolations();
            auto last=juce::Time::getMillisecondCounterHiRes();double maximum=0;
            for(const auto& catalog:service.catalogs())
            {check(service.setLanguage(catalog.locale),"language during playback");pump();const auto now=juce::Time::getMillisecondCounterHiRes();maximum=std::max(maximum,now-last);last=now;}
            stop=true;render.join();
            check(blocks>8 && commands.engineTelemetry().playing,"audio callback and transport continue");
            check(maximum<250,"message loop heartbeat below 250 ms");
            check(diagnostics::realtimeViolations()==violations && commands.snapshot().revision==before.revision,"no realtime diagnostics or musical mutation");
            audio.shutdown();
        }
        else throw std::runtime_error("unknown localization test");
        std::cout<<"PASS localization "<<mode<<'\n';return true;
    }
    catch(const std::exception& error){std::cerr<<"FAIL localization: "<<error.what()<<'\n';return false;}
}
