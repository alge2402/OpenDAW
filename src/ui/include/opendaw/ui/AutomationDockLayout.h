#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <filesystem>

namespace opendaw::ui
{
// Presentation only: never changes the song, history, or its revision.
struct AutomationDockPreference
{
    int height{260};
    bool open{};
    std::filesystem::path path;
    void load(std::filesystem::path file)
    {
        path=std::move(file);if(path.empty())return;
        const auto bytes=path.u8string();juce::File source(juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.c_str())));
        if(!source.existsAsFile() || source.getSize()>512)return;
        const auto value=juce::JSON::parse(source.loadFileAsString());
        if(value["height"].isInt() && value["open"].isBool())
        {height=std::clamp(int(value["height"]),140,900);open=bool(value["open"]);}
    }
    void save() const
    {
        if(path.empty())return;
        const auto bytes=path.u8string();juce::File target(juce::String::fromUTF8(reinterpret_cast<const char*>(bytes.c_str())));
        if(target.getParentDirectory().createDirectory().failed())return;
        auto value=juce::var(new juce::DynamicObject());value.getDynamicObject()->setProperty("height",height);value.getDynamicObject()->setProperty("open",open);
        juce::TemporaryFile temporary(target);
        if(temporary.getFile().replaceWithText(juce::JSON::toString(value),false,false,"\n"))temporary.overwriteTargetFileWithTemporary();
    }
};
struct AutomationDockLayout
{
    juce::Rectangle<int> editor,automation,automationGrip,mixer,mixerGrip;
    static AutomationDockLayout arrange(juce::Rectangle<int> area,bool automationOpen,bool mixerOpen,
                                        int automationHeight,int mixerHeight,int minimumEditor=300,bool resizeMixer=true)
    {
        AutomationDockLayout result;
        const int minimumTotal=(automationOpen?148:0)+(mixerOpen?100+(resizeMixer?8:0):0);
        const double scale=minimumTotal>0?std::min(1.,std::max(0,area.getHeight())/double(minimumTotal)):1.;
        const int mixerMin=mixerOpen?int(100*scale):0;
        const int automationGrip=automationOpen?int(8*scale):0,mixerGrip=mixerOpen&&resizeMixer?int(8*scale):0;
        const int editorMin=std::min(minimumEditor,std::max(0,area.getHeight()-mixerMin-(automationOpen?int(140*scale):0)-automationGrip-mixerGrip));
        const int height=automationOpen?std::clamp(automationHeight,int(140*scale),std::max(int(140*scale),area.getHeight()-editorMin-(mixerOpen?mixerMin:0)-automationGrip-mixerGrip)):0;
        if(mixerOpen)
        {
            const int maximum=std::max(0,area.getHeight()-editorMin-height-automationGrip-mixerGrip);
            result.mixer=area.removeFromBottom(std::clamp(mixerHeight,std::min(mixerMin,maximum),maximum));
            result.mixerGrip=area.removeFromBottom(mixerGrip);
        }
        if(automationOpen){result.automation=area.removeFromBottom(height);result.automationGrip=area.removeFromBottom(automationGrip);}
        result.editor=area;return result;
    }
};
}
