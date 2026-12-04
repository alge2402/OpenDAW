#pragma once
#include <opendaw/ui/Localization.h>
namespace opendaw::ui::l10n
{
// Package-owned fonts; no OS font installation and no audio-thread access.
juce::Typeface::Ptr scriptTypeface(const juce::String& locale);
inline juce::Font fontForLocale(const juce::String& locale,float height)
{
    // Script fonts include generous ascender/descender space. Use an em-sized
    // font here so letters retain a readable size; shaped layout measures the
    // resulting full line height before the viewport is sized.
    if(auto face=scriptTypeface(locale))return juce::Font(juce::FontOptions(face).withPointHeight(height*.85f).withFallbackEnabled(true));
    return juce::Font(juce::FontOptions(height).withFallbackEnabled(true));
}
class InternationalLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    juce::Font getTextButtonFont(juce::TextButton&,int height) override
    {return fontForLocale(Localization::instance().language(),std::min(16.f,float(height)*.6f));}
    juce::Font getPopupMenuFont() override{return fontForLocale(Localization::instance().language(),17.f);}
    juce::Font getMenuBarFont(juce::MenuBarComponent&,int,const juce::String&) override
    {return fontForLocale(Localization::instance().language(),16.f);}
    juce::Font getLabelFont(juce::Label& label) override
    {return fontForLocale(Localization::instance().language(),label.getFont().getHeight());}
    juce::Font getComboBoxFont(juce::ComboBox& combo) override
    {return fontForLocale(Localization::instance().language(),std::min(16.f,float(combo.getHeight())*.7f));}
    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& font) override
    {
        if(font.getTypefaceName()==juce::Font::getDefaultSansSerifFontName())
            if(auto face=scriptTypeface(Localization::instance().language()))return face;
        return juce::LookAndFeel_V4::getTypefaceForFont(font);
    }
};
}
