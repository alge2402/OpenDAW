#pragma once
#include <opendaw/ui/MixerView.h>
#include <opendaw/ui/TrackAutomationView.h>
namespace opendaw::ui
{
inline void ArrangerClusterTestAccess::run34(ArrangerView& view,bridge::Bridge& bridge,const juce::String& mode,const std::filesystem::path& root)
{
    const auto require=[](bool b,const char* text){if(!b)throw std::runtime_error(text);};
    view.setClusterBridge(&bridge);view.setSize(1200,680);view.addCluster_.onClick();const auto host=view.selectedTrack_;
    auto& commands=view.commands_;const auto initial=commands.snapshot().revision;
    if(mode=="performance")
    {
        const auto child=commands.execute(control::AddTrack{model::TrackKind::midi,"Editable cluster MIDI"}).id;require(commands.execute(control::ConfigureClusterTrack{child,{},host}).ok(),"Assign combined MIDI");
        const auto clip=commands.execute(control::AddMidiClip{child,{},3840,"Piano roll"}).id;require(commands.execute(control::CreateNotes{clip,{{60,0,960,100,1}}}).ok(),"Create combined MIDI notes");
        const auto path=root/"render.wav";std::vector<float> waveform(384000);for(std::size_t n=0;n<waveform.size();++n)waveform[n]=.5f*float(std::sin(double(n/2)*6.283185307179586*220/48000));fixtures::wave(path,48000,2,waveform);model::ClusterRender result;result.path=fixtures::utf8(path);result.hash=bridge::cluster::contentHash(path,512ull<<20).toStdString();result.sourceDigest=std::string(64,'1');result.bytes=std::filesystem::file_size(path);result.frames=192000;result.sampleRate=48000;result.channels=2;
        require(commands.execute(control::MixerTransaction{{control::SetClusterPlayback{host,{model::ClusterPlaybackMode::render,result}}}}).ok(),"Combined render metadata");
        auto& engine=commands.clusterAudioEngine();require(engine.prepare(48000) && engine.waitForGraph(commands.snapshot().revision),"Combined waveform graph ready");engine.render(nullptr,nullptr,0);view.refresh();view.timerCallback();
        bool opened{};view.onOpenMidiClip=[&](auto id){opened=id==clip;};
        for(int width:{640,1024,1920})
        {
            view.setSize(width,680);view.refresh();require(view.clusterModes_.at(host)->getSelectedId()==3 && view.clusterRenderButtons_.at(host)->isVisible(),"Mode and render action are directly on cluster track");
            const auto point=juce::Point<int>(view.trackWidth+20,view.timeline().getY()+24);require(view.clusterMidiHit(point)==clip,"Combined upper MIDI maps to actual editable clip");
            juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),point.toFloat(),juce::ModifierKeys{},1,0,0,0,0,&view,&view,juce::Time::getCurrentTime(),point.toFloat(),juce::Time::getCurrentTime(),2,false);view.mouseDoubleClick(event);
            require(opened,"Double-click opens the real piano-roll clip");juce::FileOutputStream file(juce::File(fixtures::utf8(root/("cluster-combined-"+std::to_string(width)+".png"))));require(juce::PNGImageFormat{}.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),file),"Combined MIDI/audio screenshot");
        }
        // A real popup selection posts an asynchronous ComboBox notification.
        // A timer refresh can run first; it must not replace the queued choice
        // with the unchanged confirmed Render value before onChange reads it.
        auto* selector=view.clusterModes_.at(host).get();const auto original=selector->onChange;int chosen{};
        selector->onChange=[&]{chosen=selector->getSelectedId();};
        selector->setSelectedId(2,juce::sendNotificationAsync);view.updateClusterControls();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);selector->onChange=original;
        require(chosen==2,"Queued Render to Live selection survives background confirmed-state refresh");
        selector->setSelectedId(3,juce::dontSendNotification);
        auto note=commands.notes(clip).items[0];note.pitch=64;require(commands.execute(control::UpdateNotes{clip,{note}}).ok() && commands.clusterMasterTrack(host)->clusterPlayback.rendered->stale,"Piano-roll edit marks cached waveform stale even before rejoin");
        view.clusterModes_.at(host)->setSelectedId(1,juce::sendNotificationSync);require(commands.clusterMasterTrack(host)->clusterPlayback.mode==model::ClusterPlaybackMode::disabled,"Offline cached track can return to local editing");
        view.onOpenMidiClip={};
    }
    else if(mode=="fader" || mode=="layout")
    {
        for(const int width:{640,1024,1920})
        {
            view.setSize(width,680);view.refresh();require(view.addMidi_.getRight()<view.addCluster_.getX() && view.addCluster_.getRight()<view.trackName_.getX(),"Existing toolbar order and position");
            const auto& slider=*view.clusterFaders_.at(host);require(slider.isVisible() && slider.getBottom()<=view.timeline().getBottom(),"Host dB fader visible in lane");
            require(slider.getRange().getStart()==0 && slider.getRange().getEnd()==2,"Same physical linear gain range as ordinary submix");
        }
        view.clusterFaders_.at(host)->setValue(.5,juce::sendNotificationSync);require(commands.clusterMasterTrack(host)->mixer.volume==.5,"Arranger fader uses ordinary command");
        require(commands.execute(control::SetTrackMixerParameter{host,model::MixerParameter::volume,.375}).ok(),"External accepted model change");
        view.timerCallback();require(view.clusterFaders_.at(host)->getValue()==.375,"Timer refreshes confirmed external fader without local command");

        if(mode=="layout")
        {
            const auto submix=view.send(control::AddTrack{model::TrackKind::submix,"Ordinary submix"}).id;
            view.selectTrack(host);view.addAudio_.onClick();const auto audio=view.selectedTrack_;
            view.addMidi_.onClick();const auto midi=view.selectedTrack_;
            const auto project=commands.clusterProject();
            for(auto id:{audio,midi})
            {
                const auto child=std::find_if(project->tracks.begin(),project->tracks.end(),[&](const auto& t){return t.id==id;});
                require(child!=project->tracks.end() && child->clusterHostId==host,"Normal Audio/MIDI buttons inherit selected cluster group");
            }
            require(commands.execute(control::MixerTransaction{{control::SetChannelColour{host,0xff123456}}}).ok(),"Set group colour");view.refresh();
            require(view.clusterFaders_.at(host)->getWidth()==view.clusterFaders_.at(submix)->getWidth() && view.groupPans_.at(host)->getWidth()==view.groupPans_.at(submix)->getWidth(),"Cluster and ordinary submix share fader and pan geometry");
            bool automationOpened{};view.onClusterAutomation=[&](auto id){automationOpened=id==submix;};view.groupAutomation_.at(submix)->onClick();require(automationOpened,"Same automation entry on ordinary submix");view.onClusterAutomation={};
            const auto image=view.createComponentSnapshot(view.getLocalBounds());
            for(std::size_t row=0;row<view.tracks_.size();++row)if(view.tracks_[row].info.id==host || view.tracks_[row].info.id==audio || view.tracks_[row].info.id==midi)
            {
                const auto y=view.timeline().getY()+int(row)*view.rowHeight-juce::roundToInt(view.scrollY_);
                require(image.getPixelAt(1,y+3).getARGB()==0xff123456 && image.getPixelAt(1,y+view.rowHeight-3).getARGB()==0xff123456,"Full left mark inherits one group colour on all child kinds");
            }
            juce::FileOutputStream file(juce::File(fixtures::utf8(root/"c34-arranger.png")));require(juce::PNGImageFormat{}.writeImageToStream(view.createComponentSnapshot(view.getLocalBounds()),file),"Host arranger screenshot");
        }
    }
    else if(mode=="collapse")
    {
        const auto child=commands.execute(control::AddTrack{model::TrackKind::midi,"Assigned child"});require(child.ok(),"Normal child");
        require(commands.execute(control::ConfigureClusterTrack{child.id,{},host}).ok(),"Existing offline host assignment");view.refresh();require(view.tracks_.size()==2,"Host child shown once");
        require(commands.execute(control::MixerTransaction{{control::SetSubmixCollapsed{host,true}}}).ok(),"Normal collapse command");view.refresh();require(view.tracks_.size()==1 && commands.snapshot().trackCount==2,"Collapse changes display only");
        require(commands.execute(control::Undo{}).ok(),"Undo collapse");view.refresh();require(view.tracks_.size()==2,"Undo restores display with unchanged IDs");
    }
    else if(mode=="mixer")
    {
        MixerView mixer(commands);mixer.setSize(1000,550);bool opened{};mixer.onAutomationRequested=[&](model::ObjectId id){opened=id==host;};
        require(mixer.runClusterHostSmokeTest(host) && opened,"Submix mixer controls and normal automation editor action");
        juce::FileOutputStream file(juce::File(fixtures::utf8(root/"c34-mixer.png")));require(juce::PNGImageFormat{}.writeImageToStream(mixer.createComponentSnapshot(mixer.getLocalBounds()),file),"Host mixer screenshot");
    }
    else if(mode=="range")
    {
        TrackAutomationView editor(commands);editor.setSize(1200,400);require(editor.runRangeSmokeTest(host),"Normal range copy/cut/paste preserves shapes and Undo");
    }
    else if(mode=="languages")
    {
        auto& service=l10n::Localization::instance();const auto previous=service.language();
        for(const auto& catalog:service.catalogs())
        {
            require(service.setLanguage(catalog.locale),"Switch language");int count{};
            for(const auto& [key,value]:catalog.messages)if(key.startsWith("cluster.sync.")){require(value.isNotEmpty() && !value.containsChar('?'),"Complete UTF-8 sync translations");++count;}
            require(count>=30,"All C3.4 language terms present");view.refresh();
        }
        service.setLanguage(previous);
    }
    else throw std::runtime_error("Unknown C3.4 GUI case");
    require(commands.snapshot().revision>=initial,"Project revision remains monotonic");
}
}
