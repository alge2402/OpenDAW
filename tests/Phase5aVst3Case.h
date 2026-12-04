// Included beside the existing native-host fixture; adds an independent case.
void phase5aNativeAudition(HostFixture& f,const PluginDescription& description,const std::filesystem::path& directory)
{
    const auto track=f.command(AddTrack{TrackKind::midi,"Native audition QA"});const auto clip=f.command(AddMidiClip{track,{1,1,0},3840});f.command(PluginTransaction{{LoadPlugin{track,0,true,description}}});f.ready();
    struct Window:juce::DocumentWindow{Window():DocumentWindow("OpenDAW native audition QA",juce::Colours::black,allButtons){setUsingNativeTitleBar(true);}void closeButtonPressed() override{}} window;
    ui::PianoRollView piano(f.commands);window.setContentNonOwned(&piano,false);window.centreWithSize(1100,650);window.setVisible(true);check(piano.openClip(clip),"native piano clip");check(piano.runAuditionSmokeTest(*f.audio),"native VST3 piano edge notes and zoom mapping");
    check(f.commands.auditionNote(track,69,100),"native A4 audition");std::array<float,256> l{},r{};double energy=0;unsigned crosses=0;float previous=0;
    for(int block=0;block<100;++block){f.audio->render(l.data(),r.data(),256);for(float value:l){if(block>=10){energy+=value*value;if(previous<=0 && value>0)++crosses;}previous=value;}}
    const auto hz=crosses*48000.0/(90*256);check(energy>1e-6 && std::abs(hz-440)<5,"native assigned VST3 A4 actual PCM pitch");f.commands.stopAudition();for(int i=0;i<100;++i)f.audio->render(l.data(),r.data(),256);check(std::all_of(l.begin(),l.end(),[](float x){return std::abs(x)<1e-6f;}),"native mouse release leaves no hanging note");
    window.setVisible(false);window.setContentNonOwned(nullptr,false);std::ofstream report(directory/"audition-native.txt");report<<"midi_notes=0,12,36,48,60,72,96,127 row_heights=8,14,28,40\nA4_hz="<<hz<<" energy="<<energy<<"\nhuman_listening=not_performed\n";std::cout<<"PASS phase5a native VST3 audition\n";
}
