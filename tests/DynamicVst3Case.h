// Included after the native HostFixture and existing processor-trace reader.
void phase5cNativeParts(HostFixture& f,const PluginDescription& description,const std::filesystem::path& directory)
{
    const auto styles=f.commands.arrangerStyles();check(!styles.empty(),"native dynamic style source");f.command(LoadArrangerStyle{styles.front().path});f.command(SetTempo{400});
    ArrangerPartsEdit add;add.name="Dynamic VST3";add.value.role=ArrangerRole::phrase;add.value.channel=11;const auto originalTrack=f.command(add);auto cfg=f.commands.arrangerSettings();std::uint64_t id=1;
    for(auto& section:cfg.style.sections){section.events={{5,0,960,1,0,100,0,id++}};section.parts[5]={};}
    for(std::size_t n=0;n<cfg.style.parts.size();++n)cfg.parts[n].enabled=n==5;
    f.command(ArrangerEdit{cfg});const auto originalSlot=f.command(PluginTransaction{{LoadPlugin{originalTrack,0,true,description}}});f.ready();
    ArrangerPartsEdit duplicate;duplicate.action=ArrangerPartsEdit::Action::duplicate;duplicate.part=5;duplicate.name="Independent VST3 copy";const auto copiedTrack=f.command(duplicate);f.ready();
    ObjectId copiedSlot{};for(const auto& slot:f.commands.pluginSlots().items)if(slot.channel==copiedTrack && slot.instrument)copiedSlot=slot.id;
    check(copiedSlot && copiedSlot!=originalSlot,"duplicate owns separate native VST3 processor slot");
    std::array<float,256> l{},r{};double energy{};
    auto render=[&](int blocks){for(int n=0;n<blocks;++n){f.audio->render(l.data(),r.data(),256);for(float value:l){check(std::isfinite(value),"finite native sixteen-part graph");energy+=value*value;}}};
    for(int section=0;section<8;++section){f.command(StylePreview{true,section,0,ChordType::major});render(80);f.command(StylePreview{false});render(40);}
    check(energy>.001,"dynamic VST3 source and copy produce actual PCM");
    for(auto slot:{originalSlot,copiedSlot})
    {
        const auto trace=readArrangerTrace(f,slot,directory/("dynamic-vst3-"+std::to_string(slot)+".csv"));int ons{},offs{};bool active=false;
        for(const auto& event:trace)
        {
            const auto kind=event.status&0xf0;if(kind!=0x90 && kind!=0x80)continue;
            check(event.accepted,"native processor accepted dynamic-part MIDI");check((event.status&15)==10,"part channel eleven reaches native processor");
            if(kind==0x90 && event.second){check(!active,"native part has no doubled attack");active=true;++ons;}
            else {check(active,"native part release has an attack");active=false;++offs;}
        }
        check(ons==8 && offs==8 && !active,"each native processor receives all eight sections and matching releases");
    }
    f.command(ArrangerPartsEdit{ArrangerPartsEdit::Action::remove,6});f.ready();check(f.commands.pluginSlots().items.size()==1,"removing unused duplicate frees its native processor slot");f.command(Undo{});f.ready();check(f.commands.pluginSlots().items.size()==2,"one Undo restores native duplicate metadata and state");
    std::ofstream report(directory/"dynamic-native.txt");report<<"source_track="<<originalTrack<<" copied_track="<<copiedTrack<<" sections=8 attacks_per_processor=8 releases_per_processor=8 energy="<<energy<<" human_listening=false\n";
}
