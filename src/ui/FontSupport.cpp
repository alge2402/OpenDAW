#include <opendaw/ui/FontSupport.h>
#include <OpenDAWFonts.h>
namespace opendaw::ui::l10n
{
namespace
{
struct FontBank final : juce::DeletedAtShutdown
{
    juce::Typeface::Ptr arabic=juce::Typeface::createSystemTypefaceFor(OpenDAWFonts::NotoSansArabic_ttf,OpenDAWFonts::NotoSansArabic_ttfSize);
    juce::Typeface::Ptr hebrew=juce::Typeface::createSystemTypefaceFor(OpenDAWFonts::NotoSansHebrew_ttf,OpenDAWFonts::NotoSansHebrew_ttfSize);
    juce::Typeface::Ptr devanagari=juce::Typeface::createSystemTypefaceFor(OpenDAWFonts::NotoSansDevanagari_ttf,OpenDAWFonts::NotoSansDevanagari_ttfSize);
    juce::Typeface::Ptr thai=juce::Typeface::createSystemTypefaceFor(OpenDAWFonts::NotoSansThai_ttf,OpenDAWFonts::NotoSansThai_ttfSize);
    juce::Typeface::Ptr korean=juce::Typeface::createSystemTypefaceFor(OpenDAWFonts::NotoSansKR_ttf,OpenDAWFonts::NotoSansKR_ttfSize);
    static FontBank* bank;
    ~FontBank() override{bank=nullptr;}
};
FontBank* FontBank::bank{};
}
juce::Typeface::Ptr scriptTypeface(const juce::String& locale)
{
    jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
    if(!locale.startsWith("ar-") && !locale.startsWith("he-") && !locale.startsWith("hi-") && !locale.startsWith("th-") && !locale.startsWith("ko-"))return {};
    if(!FontBank::bank)FontBank::bank=new FontBank;
    if(locale.startsWith("ar-"))return FontBank::bank->arabic;
    if(locale.startsWith("he-"))return FontBank::bank->hebrew;
    if(locale.startsWith("hi-"))return FontBank::bank->devanagari;
    if(locale.startsWith("ko-"))return FontBank::bank->korean;
    return FontBank::bank->thai;
}
}
