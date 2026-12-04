#include "Languages40Tests.h"
#include <opendaw/ui/AboutDialog.h>
#include <opendaw/ui/FontSupport.h>
#include <opendaw/ui/LanguageSettings.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/bridge/Protocol.h>
#include <iostream>
#include <future>
#include <thread>
#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace opendaw::ui
{
namespace
{
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void capture(juce::Component& component,const juce::File& file,float scale=1.f)
{
    juce::FileOutputStream stream(file);require(stream.openedOk() && stream.setPosition(0) && stream.truncate().wasOk(),"Fresh PNG output");
    juce::PNGImageFormat png;require(png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds(),true,scale),stream),"PNG render");
}
juce::File catalogs(){return juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("localization");}
}
struct Languages40TestAccess
{
    static void verifyMixer(MixerView& mixer)
    {require(mixer.host_.getButtonText().endsWith(l10n::Localization::instance().translate("hotfix.host.change")),"Open mixer host caption follows the local display language");}
    static void collectMixers(juce::Component& root,juce::Array<juce::var>& captions)
    {
        if(auto* mixer=dynamic_cast<MixerView*>(&root)){verifyMixer(*mixer);captions.add(bridge::object({{"caption",mixer->host_.getButtonText()},{"visible",mixer->isShowing()}}));}
        for(auto* child:root.getChildren())collectMixers(*child,captions);
    }
    static void selectLanguageRow(LanguageSettings& settings)
    {
        settings.setFilter(juce::String(u8"日本語"));settings.list_.selectRow(0);
        require(l10n::Localization::instance().language()=="ja-JP","Actual language list selection applies locale without recursive callbacks");
        settings.setFilter("de-DE");settings.list_.selectRow(0);
        require(l10n::Localization::instance().language()=="de-DE","Actual language list can switch back");
        settings.setFilter("");
    }
    static juce::var action(MainComponent& main,const juce::var& request,const juce::File& directory)
    {
        const auto before=main.commands_.snapshot().revision;const auto remoteBefore=main.aiBridge_.clusterMasterSync().remoteStatus();
        auto& service=l10n::Localization::instance();const auto operation=request["operation"].toString();
        if(operation=="language")
        {
            const auto locale=request["locale"].toString();const auto& installed=service.catalogs();
            const auto selected=std::find_if(installed.begin(),installed.end(),[&](const auto& c){return c.locale==locale;});
            require(selected!=installed.end(),"Select installed locale through real Options menu");
            main.menuItemSelected(MainComponent::languageLocaleFirst+int(selected-installed.begin()),8);
            require(service.language()==locale,"Actual local language menu works in home and remote views");
            main.menuItemSelected(MainComponent::languageSettingsAction,8);
            auto* panel=dynamic_cast<LanguageSettings*>(main.languageWindow_->getContentComponent());require(panel,"Real language dialog");
            panel->setFilter(request["filter"].toString());
            capture(*panel,directory.getChildFile("gui-language-"+service.language()+".png"));
        }
        else if(operation=="about")
        {
            main.menuItemSelected(MainComponent::aboutApp,9);require(bool(main.aboutWindow_),"Real About window");
            auto* content=dynamic_cast<AboutDialog*>(main.aboutWindow_->getContentComponent());require(content,"About replaces AlertWindow");
            capture(*content,directory.getChildFile("gui-about-"+service.language()+".png"));
        }
        else if(operation=="closeLanguageDialogs")
        {delete main.languageWindow_.getComponent();delete main.aboutWindow_.getComponent();}
        else throw std::runtime_error("Unknown local language QA operation");
        require(main.commands_.snapshot().revision==before,"Local language/dialog action does not edit song");
        const auto remoteAfter=main.aiBridge_.clusterMasterSync().remoteStatus();
        require(remoteBefore["peer"]==remoteAfter["peer"] && remoteBefore["view"]==remoteAfter["view"],"Display locale retains selected remote view");
        auto result=bridge::object({{"language",service.language()},{"catalogs",int(service.catalogs().size())},{"revision",bridge::id(before)},{"remote",remoteAfter},{"menu",main.getMenuBarNames()[0]}});
        if(main.aboutWindow_)if(auto* content=dynamic_cast<AboutDialog*>(main.aboutWindow_->getContentComponent()))result.getDynamicObject()->setProperty("about",content->testState());
        if(main.languageWindow_)result.getDynamicObject()->setProperty("languageTitle",main.languageWindow_->getName());
        juce::Array<juce::var> mixers;collectMixers(main,mixers);require(!mixers.isEmpty(),"Actual main/remote mixer captions inspected");result.getDynamicObject()->setProperty("mixerHosts",mixers);
        return result;
    }
};
juce::var language40GuiAction(MainComponent& main,const juce::var& request,const juce::File& directory)
{return Languages40TestAccess::action(main,request,directory);}

bool runLanguages40Tests(const juce::String& mode,const juce::File& directory)
{
    auto& service=l10n::Localization::instance();require(service.catalogs().size()==40,"Exactly forty installed catalogs");
    if(mode=="language_search")
    {
        {LanguageSettings settings;require(settings.visibleLocales().size()==40,"All native names are listed");
        settings.setFilter("HI-in");require(settings.visibleLocales()==std::vector<juce::String>{"hi-IN"},"Locale search ignores case");
        settings.setFilter(juce::String(u8"日本語"));require(settings.visibleLocales()==std::vector<juce::String>{"ja-JP"},"Native Unicode search");
        settings.setFilter("not-an-installed-language");require(settings.visibleLocales().empty(),"Empty search result");
        settings.setFilter("");require(settings.visibleLocales().size()==40,"Clear filter restores all languages");
        Languages40TestAccess::selectLanguageRow(settings);}
        const auto preference=directory.getChildFile("language.txt");require(service.initialise(catalogs(),preference),"Isolated local persistence");
        for(const auto* locale:{"ja-JP","ar-SA","he-IL","hi-IN","th-TH","sr-Latn-RS"})
        {require(service.setLanguage(locale),"Persist non-Latin and script-tagged locales");require(service.initialise(catalogs(),preference) && service.language()==locale,"Reload exact local preference");}
        require(preference.loadFileAsString().trim()=="sr-Latn-RS","Preference contains locale only");
    }
    else if(mode=="about_dialog" || mode=="unicode_rtl" || mode=="about_dpi")
    {
        AboutDialog dialog;require(bool(dialog.testState()["logo"]),"Actual packaged OpenDAW logo");
        juce::Array<juce::var> rows;
        for(const auto& catalog:service.catalogs())
        {
            require(service.setLanguage(catalog.locale),"Live About language change");
            const auto state=dialog.testState();require(state["copy"].toString()==service.translate("about.copy"),"Open About copy button updates immediately");
            if(!bool(state["textFitsBody"]))directory.getChildFile("overflow-"+catalog.locale+".json").replaceWithText(juce::JSON::toString(state));
            require(bool(state["textFitsBody"]),("Actual shaped About glyphs fit the content width: "+catalog.locale).toRawUTF8());
            require(state["version"].toString()==build::productVersion && juce::String(build::productVersion)==OPENDAW_VERSION,"Product version matches central build source");
            require(state["build"].toString()==build::developmentBuild,"Only actual configured build metadata");
            require(state["platform"].toString().contains(build::architecture),"Compile-target architecture");
            for(const auto& text:*state["rows"].getArray())require(!text.toString().isEmpty() && !text.toString().contains("[about."),"Every visible About row is translated");
            if(mode=="unicode_rtl")
            {
                const auto* texts=state["rows"].getArray();const auto* metrics=state["layoutMetrics"].getArray();
                for(int row=0;row<texts->size();++row)
                {
                    const auto text=(*texts)[row].toString();const auto metric=(*metrics)[row];
                    juce::detail::ShapedText shaped(text,juce::detail::ShapedText::Options{}.withFont(l10n::fontForLocale(catalog.locale,float(metric["size"]))).withWordWrapWidth(float(metric["available"])).withTrailingWhitespacesShouldFit(false));
                    int expected=0;std::vector<bool> covered(size_t(text.length()),false);
                    for(int64_t i=0;i<shaped.getNumGlyphs();++i)
                    {
                        const auto range=shaped.getTextRange(i);for(auto c=range.getStart();c<range.getEnd();++c)if(c>=0 && c<text.length())covered[size_t(c)]=true;
                    }
                    shaped.accessTogetherWith([&](auto glyphs,auto,auto,auto,auto){for(const auto& glyph:glyphs)if(!glyph.isPlaceholderForLigature())++expected;});
                    require(expected==int(metric["glyphs"]),"Every shaped About glyph reaches the rendered arrangement, including complex-script tails");
                    require(std::all_of(covered.begin(),covered.end(),[](bool v){return v;}),"All About source characters participate in shaping, including mixed RTL/Latin text");
                }
                capture(dialog,directory.getChildFile("about-"+catalog.locale+".png"));
                require(directory.getChildFile("about-"+catalog.locale+"-layout.json").replaceWithText(juce::JSON::toString(state)),"Complete About layout evidence");
                const auto text=service.translate("about.subtitle");juce::AttributedString attributed;attributed.setReadingDirection(juce::AttributedString::natural);
                attributed.append(text,l10n::fontForLocale(catalog.locale,18.f),juce::Colours::white);juce::TextLayout layout;layout.createLayout(attributed,600.f);
                require(layout.getNumLines()>0 && layout.getHeight()>0,"Shaped Unicode text produces a layout");int glyphs=0,missing=0;
                for(int line=0;line<layout.getNumLines();++line)for(const auto* run:layout.getLine(line).runs)for(const auto& glyph:run->glyphs){++glyphs;if(glyph.glyphCode==0)++missing;}
                require(glyphs>0 && missing==0,("Missing shaped glyphs for "+catalog.locale).toRawUTF8());
                rows.add(bridge::object({{"locale",catalog.locale},{"glyphs",glyphs},{"missing",missing},{"direction","natural"}}));
            }
        }
        if(mode=="about_dpi")
        {
            require(service.setLanguage("de-DE"),"Long-label fixture");
            for(int width:{500,760,1200})
            {
                dialog.setSize(width,380);const auto state=dialog.testState();require(!bool(state["horizontalOverflow"]),"Wrapped About content never overflows horizontally");
                require(bool(state["textFitsBody"]),"Wrapped glyphs fit at every tested dialog width");
                require(int(state["bodyHeight"])>int(state["viewportHeight"]),"Short dialog scrolls the complete content");
                capture(dialog,directory.getChildFile("about-"+juce::String(width)+"-200percent.png"),2.f);
            }
        }
        else if(mode=="about_dialog")
        {
            const auto originalClipboard=juce::SystemClipboard::getTextFromClipboard();
            struct Restore {juce::String text;~Restore(){juce::SystemClipboard::copyTextToClipboard(text);}} restore{originalClipboard};
            bool clicked=false;
           #if JUCE_WINDOWS
            // Hold the OS clipboard across the first click. A silent single
            // OpenClipboard failure must not be reported as a successful copy.
            std::promise<bool> locked;auto lockReady=locked.get_future();std::atomic<bool> release{};
            std::jthread clipboardOwner([&](std::stop_token token)
            {
                bool acquired=false;for(int i=0;i<100 && !acquired;++i){acquired=::OpenClipboard(nullptr)!=0;if(!acquired)std::this_thread::sleep_for(std::chrono::milliseconds(2));}
                locked.set_value(acquired);if(acquired){while(!release && !token.stop_requested())std::this_thread::sleep_for(std::chrono::milliseconds(1));::CloseClipboard();}
            });
            require(lockReady.get(),"Controlled Windows clipboard contention fixture");
           #endif
            for(auto* child:dialog.getChildren())if(auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getButtonText()==service.translate("about.copy")){button->onClick();clicked=true;}
           #if JUCE_WINDOWS
            release=true;clipboardOwner.join();
           #endif
            const auto until=juce::Time::getMillisecondCounterHiRes()+1000.;
            while(juce::SystemClipboard::getTextFromClipboard()!=dialog.diagnosticText() && juce::Time::getMillisecondCounterHiRes()<until)
                juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
            require(clicked && juce::SystemClipboard::getTextFromClipboard()==dialog.diagnosticText(),"Actual copy button copies exact allowlisted diagnostics after bounded asynchronous retry");
            bool closed=false;dialog.onClose=[&]{closed=true;};
            for(auto* child:dialog.getChildren())if(auto* button=dynamic_cast<juce::TextButton*>(child);button && button->getButtonText()==service.translate("common.close"))button->onClick();
            require(closed,"Actual translated close button requests close");
            const auto text=dialog.diagnosticText();require(!text.containsIgnoreCase("certificate") && !text.containsIgnoreCase("private") && !text.containsIgnoreCase("token") && !text.contains("192.168."),"Diagnostic schema excludes credentials and pairing data");
            capture(dialog,directory.getChildFile("about-dialog.png"));
        }
        if(mode=="unicode_rtl")
        {
            require(directory.getChildFile("glyphs.json").replaceWithText(juce::JSON::toString(rows)),"Glyph evidence");
            engine::AudioEngine audio;control::CommandService commands(audio);
            MixerView mixer(commands);mixer.setHostLabel("QA Host");
            auto arranger=std::make_unique<ArrangerView>(commands);arranger->setSize(1200,500);
            auto piano=std::make_unique<PianoRollView>(commands);piano->setSize(1200,500);
            const auto zoom=arranger->timelineZoom(),start=arranger->viewStartTick();
            const int left=piano->songX(0),right=piano->songX(960);const auto revision=commands.snapshot().revision;
            for(const auto* locale:{"ar-SA","he-IL","hi-IN","th-TH","ja-JP","zh-CN","en-US","de-DE"})
            {
                require(service.setLanguage(locale),"Change script with open musical editors");
                Languages40TestAccess::verifyMixer(mixer);
                require(arranger->timelineZoom()==zoom && zoom>0 && arranger->viewStartTick()==start,"RTL language never reverses or scrolls arranger time");
                require(piano->songX(0)==left && piano->songX(960)==right && right>left,"RTL language never reverses piano time or key layout");
                require(commands.snapshot().revision==revision,"Script change does not alter musical project");
            }
        }
    }
    else return false;
    return true;
}
}
