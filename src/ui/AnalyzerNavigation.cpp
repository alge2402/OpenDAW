#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/AnalyzerPanel.h>
#include <opendaw/ui/PluginUtilityWindow.h>

namespace opendaw::ui
{
AnalyzerPanel* MainComponent::analyzerPanelForTest(){return analyzerWindow_?dynamic_cast<AnalyzerPanel*>(analyzerWindow_->getContentComponent()):nullptr;}
void MainComponent::showAnalyzer()
{
    if(analyzerWindow_){analyzerWindow_->toFront(true);return;}
    auto panel=std::make_unique<AnalyzerPanel>(commands_,arranger_.selectedTrackId());
    panel->onNavigate=[this](const analyzer::Finding& f){navigateAnalysisFinding(f);};
    analyzerWindow_=new PluginUtilityWindow("OpenDAW - Audio & MIDI Analyzer",std::move(panel),*this,false);
    analyzerWindow_->setResizeLimits(1000,800,2400,1600);
}
bool MainComponent::navigateAnalysisFinding(const analyzer::Finding& f)
{
    if(f.tick<0 || f.tick>model::maxTimelineTicks)return false;
    const auto result=dispatch(control::Seek{f.tick});if(!result.ok())return false;
    if(f.track)arranger_.selectTrack(f.track);
    if(f.clip && commands_.clip(f.clip).result.ok()){arranger_.selectClip(f.clip);openPiano(f.clip);if(f.note)pianoRoll_.focusAnalysisNote(f.note,double(f.tick));}
    else arranger_.revealAnalysisTick(double(f.tick));
    return true;
}
}
