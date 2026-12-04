#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/SoundFontEditorView.h>
#include <opendaw/ui/PluginUtilityWindow.h>
namespace opendaw::ui
{
void MainComponent::showSoundFontEditor()
{
    if(soundFontWindow_){soundFontWindow_->setMinimised(false);soundFontWindow_->toFront(true);return;}
    auto view=std::make_unique<SoundFontEditorView>(commands_);view->onMidiSettings=[this]{menuItemSelected(midiSettingsAction,8);};
    soundFontWindow_=new PluginUtilityWindow(l10n::tr("sf.editor"),std::move(view),*this,true);soundFontWindow_->setResizeLimits(1000,760,2800,2000);
}
}
