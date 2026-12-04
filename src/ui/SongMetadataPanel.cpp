#include <opendaw/ui/Localization.h>
#include <opendaw/ui/SongMetadataPanel.h>
#include <opendaw/engine/SongCover.h>
#include <opendaw/ui/Theme.h>
namespace opendaw::ui
{
SongMetadataPanel::SongMetadataPanel(control::CommandService& commands):commands_(commands)
{
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&content_,false);
    const l10n::Text names[]{l10n::tr("common.title"),l10n::tr("metadata.artist"),l10n::tr("metadata.album"),l10n::tr("metadata.album_artist"),l10n::tr("metadata.date"),l10n::tr("metadata.genre"),l10n::tr("metadata.track_number"),l10n::tr("metadata.disc_number"),l10n::tr("metadata.composer"),l10n::tr("metadata.comment"),u8"Copyright",u8"ISRC"};
    for(std::size_t i=0;i<fields_.size();++i)
    {
        content_.addAndMakeVisible(labels_[i]);content_.addAndMakeVisible(fields_[i]);labels_[i].setText(names[i],juce::dontSendNotification);labels_[i].setColour(l10n::Label::textColourId,theme::text);
        fields_[i].setTitle("Song "+juce::String(names[i]));fields_[i].setInputRestrictions(int(i==9?model::maxMetadataCommentBytes:model::maxMetadataFieldBytes));
        if(i==9){fields_[i].setMultiLine(true);fields_[i].setReturnKeyStartsNewLine(true);}
    }
    for(auto* c:std::initializer_list<juce::Component*>{&preview_,&coverInfo_,&choose_,&clear_})content_.addAndMakeVisible(c);
    for(auto* c:std::initializer_list<juce::Component*>{&status_,&apply_,&reload_})addAndMakeVisible(c);
    coverInfo_.setColour(l10n::Label::textColourId,theme::text);status_.setColour(l10n::Label::textColourId,theme::text);
    choose_.onClick=[this]{chooseCover();};clear_.onClick=[this]{cover_.reset();refreshCover();};apply_.onClick=[this]{apply();};reload_.onClick=[this]{reload();};
    reload();setSize(730,740);
}
SongMetadataPanel::~SongMetadataPanel(){coverWorker_.request_stop();}
void SongMetadataPanel::paint(juce::Graphics& g){g.fillAll(theme::panel);}
void SongMetadataPanel::resized()
{
    auto a=getLocalBounds().reduced(14);auto buttons=a.removeFromBottom(32);apply_.setBounds(buttons.removeFromLeft(140));reload_.setBounds(buttons.removeFromLeft(140).reduced(5,0));status_.setBounds(a.removeFromBottom(66));viewport_.setBounds(a);
    content_.setSize(std::max(400,a.getWidth()-16),650);int y=0;
    for(std::size_t i=0;i<fields_.size();++i){const int height=i==9?72:30;labels_[i].setBounds(0,y,146,height);fields_[i].setBounds(150,y,content_.getWidth()-154,height);y+=height+6;}
    preview_.setBounds(150,y+4,144,144);coverInfo_.setBounds(304,y+4,content_.getWidth()-310,62);choose_.setBounds(304,y+74,160,28);clear_.setBounds(304,y+110,160,28);content_.setSize(content_.getWidth(),y+154);
}
void SongMetadataPanel::reload()
{
    if(loading_)return;loaded_=commands_.songMetadata();cover_=loaded_.cover;const auto values=model::metadataFields(loaded_);
    for(std::size_t i=0;i<fields_.size();++i)fields_[i].setText(juce::String::fromUTF8(values[i]->c_str()),false);refreshCover();
    status_.setText(u8"Leere Felder bleiben leer. Änderungen mit Übernehmen als einen Undo-Schritt speichern. Cover: PNG/JPEG bis 4 MiB, maximal 4096 × 4096 Pixel.",juce::dontSendNotification);
    if(cover_)preparePreview();
}
void SongMetadataPanel::apply()
{
    if(loading_)return;if(loaded_!=commands_.songMetadata()){status_.setText(u8"Song-Informationen wurden inzwischen anderweitig geändert. Neu laden oder das Fenster erneut öffnen.",juce::dontSendNotification);return;}
    auto value=loaded_;auto values=model::metadataFields(value);for(std::size_t i=0;i<fields_.size();++i)*values[i]=fields_[i].getText().toStdString();value.cover=cover_;
    const auto result=commands_.execute(control::SetSongMetadata{value});
    if(result.ok()){loaded_=std::move(value);status_.setText(u8"Song-Informationen übernommen. Undo/Redo und Projektspeicherung sind verfügbar.",juce::dontSendNotification);}
    else status_.setText(u8"Metadaten nicht übernommen: UTF-8, Feldgrenzen, Nummern (z. B. 1/12), Datumslänge und ISRC (12 Großbuchstaben/Ziffern) prüfen.",juce::dontSendNotification);
}
void SongMetadataPanel::refreshCover()
{
    if(!cover_)preview_.setImage({});
    coverInfo_.setText(cover_?juce::String(cover_->mime())+"\n"+juce::String(cover_->width())+" x "+juce::String(cover_->height())+" | "+juce::String(static_cast<juce::int64>(cover_->data().size()))+" Bytes":juce::String("Kein Cover vorhanden"),juce::dontSendNotification);
    clear_.setEnabled(!loading_ && bool(cover_));choose_.setEnabled(!loading_);apply_.setEnabled(!loading_);reload_.setEnabled(!loading_);
}
void SongMetadataPanel::preparePreview()
{
    if(loading_ || !cover_)return;loading_=true;refreshCover();juce::Component::SafePointer<SongMetadataPanel> safe(this);
    coverWorker_=std::jthread([safe,cover=cover_](std::stop_token stop){auto image=juce::ImageFileFormat::loadFrom(cover->data().data(),cover->data().size()).rescaled(144,144);if(stop.stop_requested())return;juce::MessageManager::callAsync([safe,image]{if(safe){safe->loading_=false;safe->preview_.setImage(image);safe->refreshCover();}});});
}
void SongMetadataPanel::chooseCover()
{
    chooser_=std::make_unique<juce::FileChooser>(u8"Albumcover auswählen (Original bleibt unverändert)",juce::File{},"*.png;*.jpg;*.jpeg");juce::Component::SafePointer<SongMetadataPanel> safe(this);
    chooser_->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& chooser){if(safe && chooser.getResult()!=juce::File())safe->loadCover(std::filesystem::u8path(chooser.getResult().getFullPathName().toStdString()));});
}
void SongMetadataPanel::loadCover(const std::filesystem::path& path)
{
    if(loading_)return;loading_=true;refreshCover();status_.setText(u8"Cover wird im Hintergrund gelesen und geprüft…",juce::dontSendNotification);juce::Component::SafePointer<SongMetadataPanel> safe(this);
    coverWorker_=std::jthread([safe,path](std::stop_token stop)
    {
        std::string error;auto image=engine::readSongCover(path,error);auto preview=image?juce::ImageFileFormat::loadFrom(image->data().data(),image->data().size()).rescaled(144,144):juce::Image{};if(stop.stop_requested())return;
        juce::MessageManager::callAsync([safe,image=std::move(image),preview,error=std::move(error)]{if(!safe)return;safe->loading_=false;if(image){safe->cover_=image;safe->preview_.setImage(preview);}safe->refreshCover();safe->status_.setText(image?juce::String(u8"Cover vorbereitet. Übernehmen speichert die Originalbytes im Projekt."):juce::String::fromUTF8(error.c_str()),juce::dontSendNotification);});
    });
}
bool SongMetadataPanel::runSmokeTest(const std::filesystem::path& cover)
{
    const auto revision=commands_.snapshot().revision;fields_[0].setText(juce::String(u8"Grüße – 夜"));fields_[1].setText(juce::String(u8"Prüf-Interpret"));fields_[9].setText("Zeile 1\nZeile 2");
    loadCover(cover);const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(loading_ && std::chrono::steady_clock::now()<deadline)juce::MessageManager::getInstance()->runDispatchLoopUntil(5);
    if(loading_ || !cover_)return false;apply();return commands_.snapshot().revision==revision+1 && commands_.songMetadata().title==reinterpret_cast<const char*>(u8"Grüße – 夜") && commands_.songMetadata().cover && preview_.getImage().isValid();
}
}
