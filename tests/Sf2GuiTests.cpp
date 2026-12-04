#include "Sf2GuiTests.h"
#include "SamplerFixtures.h"
#include "SoundFontFixtures.h"
#include <opendaw/ui/SoundFontEditorView.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/control/SoundFontEditor.h>
#include <iostream>
bool runSf2GuiTests(const juce::StringArray& args)
{
    using namespace opendaw;
    try
    {
        const auto check=[](bool b,const char* message){if(!b)throw std::runtime_error(message);};check(args.size()==3,"directory locale");const auto dir=std::filesystem::absolute(std::filesystem::u8path(args[1].unquoted().toStdString()));std::filesystem::create_directories(dir);check(ui::l10n::Localization::instance().setLanguage(args[2]),"SoundFont locale");samplerqa::wave(dir/"LowTone.wav",*samplerqa::tone(48000,1,9600));samplerqa::wave(dir/"BrightTone.wav",*samplerqa::tone(44100,2,9600));const auto first=sfFixtures::read(dir/"LowTone.wav"),second=sfFixtures::read(dir/"BrightTone.wav");
        auto audio=std::make_unique<engine::AudioEngine>();check(audio->prepare(48000),"prepare audio");control::CommandService commands(*audio,dir/"presets",dir/"samplers");check(audio->waitForGraph(0),"initial graph");std::array<float,1> l{},r{};audio->render(l.data(),r.data(),0);
        {
            ui::MainComponent main(commands,dir/"view.pref");const auto menu=main.getMenuForIndex(11,"Tools");bool found=false;for(juce::PopupMenu::MenuItemIterator i(menu,true);i.next();)if(i.getItem().text==juce::String(ui::l10n::tr("sf.editor_menu")))found=true;check(found,"production Tools menu exposes SoundFont editor");
        }
        struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW SoundFont QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed() override{}} window;auto view=std::make_unique<ui::SoundFontEditorView>(commands);window.setContentNonOwned(view.get(),false);window.centreWithSize(1280,1000);window.setVisible(true);check(view->runSmokeTest(dir,*audio),"SoundFont GUI workflow");window.setVisible(false);window.setContentNonOwned(nullptr,false);view.reset();
        check(sfFixtures::read(dir/"LowTone.wav")==first && sfFixtures::read(dir/"BrightTone.wav")==second,"GUI import, waveform edits and export leave source bytes unchanged");commands.soundFontEditor().poll();std::cout<<"PASS SoundFont GUI "<<args[2]<<" human_listening=false\n";return true;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return false;}
}
