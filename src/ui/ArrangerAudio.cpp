#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/ArrangerView.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <cmath>

namespace opendaw::ui
{
ArrangerView::~ArrangerView(){stopTimer();audioChooser_.reset();}

juce::String ArrangerView::selectedAudioDescription() const
{
    const auto found=audioClips_.find(selectedClip_);if(found==audioClips_.end())return {};
    const auto& clip=found->second;const auto status=commands_.audioBuildStatus();
    juce::String format="Audio",mode="Vorbereitung";
    if(!status->building && status->revision==revision_)for(const auto& info:status->audioClips)if(info.clipId==clip.id)
    {
        if(!info.error.empty())return juce::String::fromUTF8(info.error.c_str());
        format=juce::String::fromUTF8(info.format.c_str());mode=info.streaming?"Streaming":"RAM";
        if(const auto stream=info.streamResource.lock();stream && stream->failed())return "Streaming-Lesefehler: Audiodatei neu zuordnen.";
        break;
    }
    return format+" | "+juce::String(clip.sourceSampleRate)+" Hz | "+juce::String(clip.sourceChannels)+juce::String::fromUTF8(" Kanäle | ")
        +juce::String(double(model::audioClipFrames(clip))/clip.sourceSampleRate,3)+" s | "+mode+" | "+juce::String::fromUTF8(clip.name.c_str());
}

bool ArrangerView::isInterestedInFileDrag(const juce::StringArray& files)
{
    for(const auto& file:files)
        if(juce::File(file).hasFileExtension("wav;wave;rf64;aif;aiff;aifc;flac;mp3;ogg;oga"))return true;
    return false;
}
void ArrangerView::filesDropped(const juce::StringArray& files,int x,int y)
{
    const auto row=rowAt(y);
    if(row<0 || tracks_[static_cast<std::size_t>(row)].info.kind!=model::TrackKind::audio)return;
    const auto track=tracks_[static_cast<std::size_t>(row)].info.id;
    selectTrack(track);
    importAudioFiles(files,track,snap(tickAt(std::max(x,trackWidth))));
}
void ArrangerView::chooseAudioImport(model::ObjectId track,model::Tick tick,model::ObjectId replace)
{
    if(audioChooser_ || importJob_)return;
    audioChooser_=std::make_unique<juce::FileChooser>(replace?"Audiodatei neu zuordnen":"Audiodatei importieren",
        juce::File{},"*.wav;*.wave;*.rf64;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg;*.oga",true,false,this);
    const auto generation=commands_.projectGeneration();
    juce::Component::SafePointer<ArrangerView> safe(this);
    audioChooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles
        |(replace?0:juce::FileBrowserComponent::canSelectMultipleItems),[safe,track,tick,replace,generation](const auto& chooser)
    {
        juce::StringArray paths;for(const auto& file:chooser.getResults())paths.add(file.getFullPathName());
        juce::MessageManager::callAsync([safe,paths,track,tick,replace,generation]
        {
            if(!safe)return;
            safe->audioChooser_.reset();
            if(generation==safe->commands_.projectGeneration() && !paths.isEmpty())safe->importAudioFiles(paths,track,tick,replace);
        });
    });
}
void ArrangerView::importAudioFiles(const juce::StringArray& files,model::ObjectId track,model::Tick tick,model::ObjectId replace)
{
    if(importJob_ || importNextPending_){importMessage_="Audioimport bereits aktiv";repaint();return;}
    if(files.size()>256){importMessage_="Maximal 256 Dateien pro Import";repaint();return;}
    importGeneration_=commands_.projectGeneration();
    importFiles_=files;importIndex_=0;importTrack_=track;importTick_=tick;replaceClip_=replace;
    startNextImport();
}
void ArrangerView::startNextImport()
{
    importNextPending_=false;
    if(importGeneration_!=commands_.projectGeneration()){importFiles_.clear();importMessage_="Import wegen Projektwechsel beendet";return;}
    if(importIndex_>=importFiles_.size()){importMessage_="Audio importiert";importFiles_.clear();return;}
    if(audioImportReady && !audioImportReady()){importNextPending_=true;return;}importNextPending_=false;
    const auto result=send(control::ImportWav{importTrack_,std::filesystem::u8path(importFiles_[importIndex_].toStdString()),
        model::fromTicks(importTick_,meter_),replaceClip_});
    if(!result.ok()){importMessage_=l10n::errorText(result.error);importFiles_.clear();repaint();return;}
    importJob_=result.id;
    importMessage_="Audioimport "+juce::String(importIndex_+1)+"/"+juce::String(importFiles_.size());repaint();
}
void ArrangerView::timerCallback()
{
    if(revision_!=commands_.snapshot().revision)refresh();
    updateAudioRecordingControls();
    updateClusterJobs();
    const auto status=commands_.audioBuildStatus();
    if(status!=audioStatus_){audioStatus_=status;repaint();}
    if(importNextPending_ && !importJob_)startNextImport();
    if(!importJob_)return;
    const auto job=commands_.importStatus(importJob_);
    if(!job || job->phase==control::ImportPhase::queued)return;
    importJob_=0;
    if(job->phase==control::ImportPhase::failed)
    {importMessage_=juce::String::fromUTF8(job->message.c_str());importFiles_.clear();repaint();return;}
    refresh();
    if(!replaceClip_)
    {
        const auto found=audioClips_.find(job->result.id);
        if(found==audioClips_.end()){importFiles_.clear();return;}
        const auto& clip=found->second;
        importTick_=*model::toTicks(clip.position,meter_)+clip.lengthTicks;
        selectClip(clip.id);
    }
    ++importIndex_;startNextImport();repaint();
}
void ArrangerView::showAudioMenu(model::ObjectId track,model::Tick tick)
{
    const auto id=selectedClip_;const auto found=audioClips_.find(id);
    const bool audio=found!=audioClips_.end();
    juce::PopupMenu menu;
    menu.addItem(1,juce::String::fromUTF8("Audiodatei importieren\xe2\x80\xa6"),!importJob_ && !audioChooser_);
    if(audio)
    {
        menu.addSeparator();menu.addItem(2,"Audiodatei neu zuordnen...",!importJob_ && !audioChooser_);
        menu.addItem(3,l10n::tr("clip.copy"));menu.addItem(4,l10n::tr("clip.delete").render());
        menu.addItem(5,"Clip stummschalten",true,!found->second.enabled);
        juce::PopupMenu gain;gain.addItem(6,"-6 dB",true,found->second.gain==0.5);gain.addItem(7,"0 dB",true,found->second.gain==1);gain.addItem(8,"+6 dB",true,found->second.gain==2);menu.addSubMenu("Clip-Gain",gain);
    }
    juce::Component::SafePointer<ArrangerView> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(this),[safe,track,tick,id](int item)
    {
        if(!safe)return;
        if(item==1){safe->chooseAudioImport(track,tick);return;}
        if(item==2){safe->chooseAudioImport(track,tick,id);return;}
        const auto clip=safe->audioClips_.find(id);if(clip==safe->audioClips_.end())return;
        const auto source=clip->second;
        if(item==3)safe->send(control::CopyAudioClip{id,track,model::fromTicks(*model::toTicks(source.position,safe->meter_)+source.lengthTicks,safe->meter_)});
        else if(item==4)safe->send(control::DeleteAudioClip{id});
        else if(item==5)safe->send(control::SetAudioClip{id,source.gain,!source.enabled});
        else if(item>=6 && item<=8)safe->send(control::SetAudioClip{id,item==6?0.5:item==7?1.0:2.0,source.enabled});
    });
}
void ArrangerView::drawAudioWaveform(juce::Graphics& g,const model::MidiClipSummary& summary,juce::Rectangle<int> bounds)
{
    const auto source=audioClips_.find(summary.id);if(source==audioClips_.end())return;
    const engine::AudioClipInfo* info=nullptr;
    if(audioStatus_ && !audioStatus_->building && audioStatus_->revision==revision_)
        for(const auto& item:audioStatus_->audioClips)if(item.clipId==summary.id){info=&item;break;}
    const auto visible=bounds.withTrimmedTop(23).reduced(2,2).getIntersection(timeline());
    if(visible.isEmpty())return;
    g.setColour(theme::background.withAlpha(0.8f));
    const auto stream=info?info->streamResource.lock():nullptr;
    if(!info || !info->error.empty() || (stream && stream->failed()))
    {
        const bool unavailable=source->second.sourcePath.starts_with("remote-media-unavailable:");
        g.drawText(unavailable?"Clip vorhanden | Audiodaten fehlen":info?"Medium fehlt / Lesefehler":"Wellenform wird geladen...",visible,juce::Justification::centredLeft);
        return;
    }
    const auto& clip=source->second;
    if(!clip.enabled){g.drawText("Stumm",visible,juce::Justification::centredLeft);return;}
    const auto start=*model::toTicks(summary.position,meter_);
    const auto origin=commands_.songSeconds(start);
    // Choose a precomputed pyramid level for the visible sample density.
    const auto width=std::max(1.0,summary.lengthTicks*pixelsPerTick());
    std::size_t bins=512;
    const auto framesPerPixel=double(model::audioClipFrames(clip))/width;
    while(bins>1 && double(clip.sourceFrames)/bins<framesPerPixel)bins/=2;
    for(int x=visible.getX();x<visible.getRight();++x)
    {
        const auto tick=static_cast<model::Tick>(viewStart_+(x-trackWidth)/pixelsPerTick());
        const auto frame=clip.sourceOffsetFrames+std::max(0.0,commands_.songSeconds(tick)-origin)*clip.sourceSampleRate;
        const auto bin=std::min(bins-1,static_cast<std::size_t>(frame/clip.sourceFrames*bins));
        const auto& peak=info->peaks[bins+bin];
        const auto centre=visible.getCentreY();const auto normalise=1/std::max(0.001f,std::max(-info->peaks[1][0],info->peaks[1][1]));const auto scale=visible.getHeight()*0.48f;
        g.drawVerticalLine(x,centre-std::clamp(peak[1]*normalise*static_cast<float>(clip.gain),0.0f,1.0f)*scale,
            centre-std::clamp(peak[0]*normalise*static_cast<float>(clip.gain),-1.0f,0.0f)*scale);
    }
}
}
