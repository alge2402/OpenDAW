#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "PianoAutomationSyncTests.h"
#include <opendaw/ui/MainComponent.h>
#include <fstream>

bool runPianoAutomationSyncTests(const juce::StringArray& args)
{
    if(args.size()!=3)return false;
    const auto mode=args[1].unquoted().toStdString();const auto dir=std::filesystem::u8path(args[2].unquoted().toStdString());std::filesystem::create_directories(dir);
    if(mode=="reopen")
    {unsigned pid{};std::ifstream(dir/"seed-pid.txt")>>pid;if(!pid || pid==GetCurrentProcessId())return false;}
    auto audio=std::make_unique<opendaw::engine::AudioEngine>();opendaw::control::CommandService api(*audio,dir/"presets",dir/"samplers");
    struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW - Piano / Automation Sync QA",juce::Colour(0xff171a20),allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed()override{setVisible(false);}} window;
    opendaw::ui::MainComponent view(api,dir/"view.workspace");window.setContentNonOwned(&view,false);window.centreWithSize(1280,1050);window.setVisible(true);
    const bool ok=view.runPianoAutomationSyncTest(mode,dir,audio.get());window.clearContentComponent();
    if(ok){std::ofstream(dir/(mode+"-result.txt"))<<"PASS process "<<GetCurrentProcessId()<<'\n';if(mode=="seed")std::ofstream(dir/"seed-pid.txt")<<GetCurrentProcessId();}
    return ok;
}
