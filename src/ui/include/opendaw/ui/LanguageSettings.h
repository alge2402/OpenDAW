#pragma once
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/Theme.h>
#include <opendaw/ui/FontSupport.h>
namespace opendaw::ui
{
class LanguageSettings final : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    LanguageSettings()
    {
        title_.setText(l10n::tr("language.title"),juce::dontSendNotification);
        hint_.setText(l10n::tr("language.local"),juce::dontSendNotification);
        search_.setTitle(l10n::tr("language.search"));search_.setTextToShowWhenEmpty(l10n::tr("language.search"),theme::muted);
        list_.setModel(this);list_.setRowHeight(38);list_.setMultipleSelectionEnabled(false);list_.setColour(juce::ListBox::backgroundColourId,theme::background);
        for(auto* c:std::initializer_list<juce::Component*>{&title_,&search_,&list_,&hint_,&status_})addAndMakeVisible(c);
        search_.onTextChange=[this]{rebuild();};
        l10n::Localization::instance().addChangeListener(this);rebuild();setSize(640,630);
    }
    ~LanguageSettings() override{l10n::Localization::instance().removeChangeListener(this);list_.setModel(nullptr);}
    void setFilter(const juce::String& query){search_.setText(query,false);rebuild();}
    std::vector<juce::String> visibleLocales() const
    {std::vector<juce::String> result;for(const auto* c:filtered_)result.push_back(c->locale);return result;}
    void resized() override
    {
        auto area=getLocalBounds().reduced(20);title_.setBounds(area.removeFromTop(32));area.removeFromTop(8);
        search_.setBounds(area.removeFromTop(36));area.removeFromTop(10);status_.setBounds(area.removeFromBottom(34));
        hint_.setBounds(area.removeFromBottom(60));area.removeFromBottom(8);list_.setBounds(area);
    }
    void paint(juce::Graphics& g) override{g.fillAll(theme::panel);}
private:
    friend struct Languages40TestAccess;
    int getNumRows() override{return int(filtered_.size());}
    void paintListBoxItem(int row,juce::Graphics& g,int width,int height,bool selected) override
    {
        if(row<0 || row>=int(filtered_.size()))return;
        const auto& catalog=*filtered_[size_t(row)];if(selected){g.setColour(theme::accent.withAlpha(.16f));g.fillAll();}
        const bool current=catalog.locale==l10n::Localization::instance().language();
        g.setColour(current?theme::accent:theme::text);g.setFont(juce::FontOptions(16.f).withFallbackEnabled(true));
        g.drawText(current?juce::String(u8"✓"):juce::String{},8,0,24,height,juce::Justification::centred);
        g.setFont(l10n::fontForLocale(catalog.locale,16.f));g.drawText(catalog.nativeName,40,0,std::max(40,width-180),height,juce::Justification::centredLeft);
        g.setColour(theme::muted);g.setFont(juce::FontOptions(13.f));g.drawText(catalog.locale,width-130,0,120,height,juce::Justification::centredRight);
    }
    void selectedRowsChanged(int row) override
    {
        if(rebuilding_ || row<0 || row>=int(filtered_.size()))return;
        const auto locale=filtered_[size_t(row)]->locale;
        const bool saved=l10n::Localization::instance().setLanguage(locale);
        status_.setText(l10n::tr(saved?"language.saved":"language.error"),juce::dontSendNotification);
    }
    void changeListenerCallback(juce::ChangeBroadcaster*) override{rebuild();}
    void rebuild()
    {
        const juce::ScopedValueSetter<bool> guard(rebuilding_,true);filtered_.clear();
        const auto query=search_.getText().trim();const auto& service=l10n::Localization::instance();int selected=-1;
        for(const auto& catalog:service.catalogs())if(query.isEmpty() || catalog.nativeName.containsIgnoreCase(query) || catalog.locale.containsIgnoreCase(query))
        {if(catalog.locale==service.language())selected=int(filtered_.size());filtered_.push_back(&catalog);}
        list_.updateContent();list_.deselectAllRows();if(selected>=0)list_.selectRow(selected,false,true);
        list_.repaint();title_.setText(l10n::tr("language.count",{{"count",juce::String(int(service.catalogs().size()))}}),juce::dontSendNotification);
        if(filtered_.empty())status_.setText(l10n::tr("language.none"),juce::dontSendNotification);
        else status_.setText("",juce::dontSendNotification);
    }
    l10n::Label title_,hint_,status_;
    l10n::TextEditor search_;
    juce::ListBox list_;
    std::vector<const l10n::Catalog*> filtered_;
    bool rebuilding_{};
};
}
