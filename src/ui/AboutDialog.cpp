#include <opendaw/ui/AboutDialog.h>
#include <opendaw/ui/FontSupport.h>
#include <OpenDAWBrand.h>

namespace opendaw::ui
{
namespace
{
juce::GlyphArrangement layoutText(const juce::String& text,float size,juce::Colour,int width)
{
    // Use the complete shaped glyph stream. TextLayout's attributed colour
    // ranges can truncate complex-script runs when glyph and character counts
    // differ in the pinned JUCE version. GlyphArrangement retains natural bidi,
    // ligatures, fallback fonts and wrapping without that colour-range mapping.
    juce::GlyphArrangement layout;
    layout.addJustifiedText(l10n::fontForLocale(l10n::Localization::instance().language(),size),text,0,0,float(std::max(80,width)),juce::Justification::left);
    const auto bounds=layout.getBoundingBox(0,-1,true);layout.moveRangeOfGlyphs(0,-1,-bounds.getX(),-bounds.getY());return layout;
}
float layoutHeight(const juce::GlyphArrangement& layout){return layout.getBoundingBox(0,-1,true).getHeight();}
juce::String translated(const char* key) { return l10n::Localization::instance().translate(key); }
}
void AboutDialog::Body::update()
{
    rows.clear();
    const auto append=[this](const char* key,float size=15.f,juce::Colour colour=theme::text){rows.push_back({translated(key),size,colour});};
    append("about.subtitle",20.f,theme::accent);
    rows.push_back({translated("about.version")+": "+build::productVersion,16.f,theme::text});
    rows.push_back({translated("about.build")+": "+(juce::String(build::developmentBuild).isEmpty()?translated("about.build_unspecified"):juce::String(build::developmentBuild)),16.f,theme::text});
    rows.push_back({translated("about.platform")+": "+build::operatingSystem+" "+build::architecture+" / "+juce::SystemStats::getOperatingSystemName(),15.f,theme::muted});
    rows.push_back({translated("about.languages")+": "+juce::String(int(l10n::Localization::instance().catalogs().size())),15.f,theme::muted});
    append("about.features",20.f,theme::accent);
    for(const auto* key:{"about.audio_midi","about.mixer","about.instruments","about.cluster","about.remote","about.transport"})append(key);
    append("about.license_title",20.f,theme::accent);
    append("about.license",14.f,theme::muted);append("about.third_party",14.f,theme::muted);append("about.privacy",14.f,theme::muted);
}
int AboutDialog::Body::requiredHeight(int width) const
{
    float height=12;
    for(const auto& row:rows)height+=layoutHeight(layoutText(row.text,row.size,row.colour,width-24))+15;
    return int(std::ceil(height))+12;
}
void AboutDialog::Body::paint(juce::Graphics& g)
{
    float y=12;
    for(const auto& row:rows)
    {
        const auto layout=layoutText(row.text,row.size,row.colour,getWidth()-24);
        g.setColour(row.colour);layout.draw(g,juce::AffineTransform::translation(12.f,y));y+=layoutHeight(layout)+15;
    }
}
AboutDialog::AboutDialog()
{
    logo_=juce::ImageCache::getFromMemory(OpenDAWBrand::opendaw512_png,OpenDAWBrand::opendaw512_pngSize);
    addAndMakeVisible(viewport_);viewport_.setViewedComponent(&body_,false);viewport_.setScrollBarsShown(true,false);
    for(auto* c:std::initializer_list<juce::Component*>{&copy_,&close_,&feedback_})addAndMakeVisible(c);
    copy_.onClick=[this]{pendingDiagnostics_=diagnosticText();copyAttempts_=0;copy_.setEnabled(false);timerCallback();};
    close_.onClick=[this]{if(onClose)onClose();};
    l10n::Localization::instance().addChangeListener(this);body_.update();setSize(760,800);
}
AboutDialog::~AboutDialog(){stopTimer();l10n::Localization::instance().removeChangeListener(this);viewport_.setViewedComponent(nullptr,false);}
void AboutDialog::timerCallback()
{
    juce::SystemClipboard::copyTextToClipboard(pendingDiagnostics_);
    if(juce::SystemClipboard::getTextFromClipboard()==pendingDiagnostics_)
    {stopTimer();copy_.setEnabled(true);pendingDiagnostics_.clear();feedback_.setText(l10n::tr("about.copied"),juce::dontSendNotification);}
    else if(++copyAttempts_<6)startTimer(40);
    else
    {stopTimer();copy_.setEnabled(true);pendingDiagnostics_.clear();feedback_.setText(l10n::tr("plugins.error")+": "+l10n::tr("about.copy"),juce::dontSendNotification);}
}
void AboutDialog::changeListenerCallback(juce::ChangeBroadcaster*){body_.update();feedback_.setText("",juce::dontSendNotification);resized();repaint();body_.repaint();}
void AboutDialog::resized()
{
    auto area=getLocalBounds().reduced(24);area.removeFromTop(96);
    auto buttons=area.removeFromBottom(42);const auto gap=12;const int half=(buttons.getWidth()-gap)/2;
    copy_.setBounds(buttons.removeFromLeft(half));buttons.removeFromLeft(gap);close_.setBounds(buttons);
    feedback_.setBounds(area.removeFromBottom(32));area.removeFromBottom(8);viewport_.setBounds(area);
    const int width=std::max(80,viewport_.getWidth()-viewport_.getScrollBarThickness());body_.setSize(width,body_.requiredHeight(width));
}
void AboutDialog::paint(juce::Graphics& g)
{
    g.fillAll(theme::background);g.setColour(theme::line);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),12.f,1.f);
    if(logo_.isValid())g.drawImageWithin(logo_,24,22,72,72,juce::RectanglePlacement::centred);
    g.setColour(theme::text);g.setFont(juce::FontOptions("Arial",32.f,juce::Font::bold));g.drawText("OpenDAW",112,28,getWidth()-136,58,juce::Justification::centredLeft);
}
juce::String AboutDialog::diagnosticText() const
{
    return "OpenDAW\nproduct_version="+juce::String(build::productVersion)+"\ndevelopment_build="+build::developmentBuild+
        "\nplatform="+build::operatingSystem+" "+build::architecture+"\nos="+juce::SystemStats::getOperatingSystemName()+
        "\njuce_version="+juce::SystemStats::getJUCEVersion()+"\nlanguage="+l10n::Localization::instance().language()+
        "\navailable_languages="+juce::String(int(l10n::Localization::instance().catalogs().size()))+"\n";
}
juce::var AboutDialog::testState() const
{
    auto state=new juce::DynamicObject;state->setProperty("version",build::productVersion);state->setProperty("build",build::developmentBuild);
    state->setProperty("platform",juce::String(build::operatingSystem)+" "+build::architecture);state->setProperty("logo",logo_.isValid());
    state->setProperty("copy",copy_.getButtonText());state->setProperty("close",close_.getButtonText());state->setProperty("bodyHeight",body_.getHeight());
    state->setProperty("viewportHeight",viewport_.getHeight());state->setProperty("horizontalOverflow",body_.getWidth()>viewport_.getWidth());
    juce::Array<juce::var> rows,metrics;bool fits=true;
    for(const auto& row:body_.rows)
    {
        rows.add(row.text);const int available=std::max(80,body_.getWidth()-24);const auto layout=layoutText(row.text,row.size,row.colour,available);int glyphs=0;float left=0,right=0;
        for(const auto& glyph:layout)
        {++glyphs;if(!glyph.isWhitespace()){left=std::min(left,glyph.getLeft());right=std::max(right,glyph.getRight());}}
        fits=fits && glyphs>0 && left>=-1.f && right<=float(available)+1.f;auto metric=new juce::DynamicObject;
        metric->setProperty("characters",row.text.length());metric->setProperty("size",row.size);metric->setProperty("glyphs",glyphs);metric->setProperty("left",left);metric->setProperty("right",right);metric->setProperty("available",available);metric->setProperty("width",right-left);metric->setProperty("height",layoutHeight(layout));metrics.add(metric);
    }
    state->setProperty("rows",rows);state->setProperty("layoutMetrics",metrics);state->setProperty("textFitsBody",fits);return state;
}
}
