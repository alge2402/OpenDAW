#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <set>

namespace opendaw::ui::l10n
{
using Arguments = std::map<juce::String, juce::String>;
struct Catalog
{
    juce::String locale, nativeName;
    std::map<juce::String, juce::String> messages;
};
// This service belongs to the message thread. It is never called by the engine.
class Localization final : public juce::ChangeBroadcaster
{
public:
    static Localization& instance();
    static bool parseCatalog(const juce::MemoryBlock&, Catalog&, juce::String& error);
    static bool placeholders(const juce::String&, std::set<juce::String>&);
    static juce::String format(const juce::String&, const Arguments&);
    bool initialise(const juce::File& directory, const juce::File& preference = {});
    bool setLanguage(const juce::String& locale);
    juce::String language() const { return language_; }
    juce::String translate(const juce::String& key, const Arguments& = {}) const;
    const std::vector<Catalog>& catalogs() const { return catalogs_; }
    const juce::StringArray& diagnostics() const { return diagnostics_; }
    const std::set<juce::String>& missingKeys() const { return missing_; }
    bool persistenceFailed() const { return persistenceFailed_; }
private:
    juce::String language_{"de-DE"};
    juce::File preference_;
    std::vector<Catalog> catalogs_;
    juce::StringArray diagnostics_;
    mutable std::set<juce::String> missing_;
    bool persistenceFailed_{};
};

// A presentation value retains its translation expression. User data is a
// literal value, even when it happens to equal a catalog key or translated word.
class Text
{
public:
    Text() = default;
    explicit Text(const juce::String& value) : literal_(value) {}
    Text(const char* value) : literal_(juce::String::fromUTF8(value)) {}
    Text(const char8_t* value) : literal_(value) {}
    Text(const std::string& value) : Text(juce::String::fromUTF8(value.c_str())) {}
    Text(std::function<juce::String()> render) : render_(std::move(render)) {}
    juce::String render() const { return render_ ? render_() : literal_; }
    operator juce::String() const { return render(); }
    bool translated() const { return bool(render_); }
private:
    juce::String literal_;
    std::function<juce::String()> render_;
};
inline Text tr(const juce::String& key, Arguments args = {})
{ return Text([key, args = std::move(args)] { return Localization::instance().translate(key, args); }); }
inline Text operator+(const Text& a, const Text& b)
{ return Text([a,b] { return a.render() + b.render(); }); }
inline Text operator+(const Text& a, const juce::String& b) { return a + Text(b); }
inline Text operator+(const juce::String& a, const Text& b) { return Text(a) + b; }
inline Text operator+(const Text& a, const char* b) { return a + Text(b); }
inline Text operator+(const char* a, const Text& b) { return Text(a) + b; }
inline juce::StringArray strings(std::initializer_list<Text> values)
{ juce::StringArray result;for(const auto& value:values)result.add(value.render());return result; }

template<class Base> class Widget : public Base, private juce::ChangeListener
{
public:
    Widget() { Localization::instance().addChangeListener(this); }
    ~Widget() override { Localization::instance().removeChangeListener(this); }
    template<class T> void setTitle(const T& value) { title_=Text(value); Base::setTitle(title_.render()); }
    template<class T> void setTooltip(const T& value) { tooltip_=Text(value); Base::setTooltip(tooltip_.render()); }
protected:
    void fullTextTooltip(const Text& text)
    { if(tooltip_.render().isEmpty())Base::setTooltip(text.render()); }
    virtual void updateText() = 0;
    void changeListenerCallback(juce::ChangeBroadcaster*) override
    { if(title_.translated())Base::setTitle(title_.render()); if(tooltip_.translated())Base::setTooltip(tooltip_.render()); updateText(); this->repaint(); }
private:
    Text title_,tooltip_;
};
class TextButton : public Widget<juce::TextButton>
{
public:
    TextButton(const Text& text = {}) { setButtonText(text); }
    TextButton(const juce::String& text) : TextButton(Text(text)) {}
    TextButton(const char* text) : TextButton(Text(text)) {}
    TextButton(const char8_t* text) : TextButton(Text(text)) {}
    template<class T> void setButtonText(const T& text) { text_=Text(text); updateText(); }
private:
    void updateText() override { juce::TextButton::setButtonText(text_.render()); fullTextTooltip(text_); }
    Text text_;
};
class ToggleButton : public Widget<juce::ToggleButton>
{
public:
    ToggleButton(const Text& text = {}) { setButtonText(text); }
    ToggleButton(const juce::String& text) : ToggleButton(Text(text)) {}
    ToggleButton(const char* text) : ToggleButton(Text(text)) {}
    ToggleButton(const char8_t* text) : ToggleButton(Text(text)) {}
    template<class T> void setButtonText(const T& text) { text_=Text(text); updateText(); }
private:
    void updateText() override { juce::ToggleButton::setButtonText(text_.render()); fullTextTooltip(text_); }
    Text text_;
};
class Label : public Widget<juce::Label>
{
public:
    Label(const juce::String& name = {}, const Text& text = {})
    { setName(name); setText(text,juce::dontSendNotification); }
    void setText(const Text& text, juce::NotificationType notification)
    { text_=text; juce::Label::setText(text_.render(),notification);fullTextTooltip(text_); }
    template<class T> void setText(const T& text, juce::NotificationType notification)
    { setText(Text(text),notification); }
private:
    void updateText() override
    { if(text_.translated() && !isBeingEdited()){juce::Label::setText(text_.render(),juce::dontSendNotification);fullTextTooltip(text_);} }
    Text text_;
};
class ComboBox : public Widget<juce::ComboBox>
{
public:
    ComboBox(const juce::String& name = {}) { setName(name); }
    template<class T> void addItem(const T& text,int id) { items_[id]=Text(text); juce::ComboBox::addItem(items_[id].render(),id); }
    void addItemList(std::initializer_list<Text> texts,int firstId)
    { addItems(texts,firstId); }
    template<class T> void addItemList(const T& texts,int firstId)
    { addItems(texts,firstId); }
    void clear(juce::NotificationType notification = juce::sendNotificationAsync)
    { items_.clear(); juce::ComboBox::clear(notification); }
    template<class T> void setTextWhenNothingSelected(const T& text) { empty_=Text(text); juce::ComboBox::setTextWhenNothingSelected(empty_.render()); }
private:
    template<class T> void addItems(const T& texts,int firstId)
    {
        // JUCE's single-item Debug check searches the complete menu each time.
        // Validate the same invariants in one pass before using its bulk API.
        std::set<int> ids;
        for(juce::PopupMenu::MenuItemIterator it(*getRootMenu(),true);it.next();)if(it.getItem().itemID)ids.insert(it.getItem().itemID);
        juce::StringArray rendered;int id=firstId;
        for(const auto& text:texts)
        {
            Text expression(text);const auto value=expression.render();
            const bool valid=value.isNotEmpty() && id!=0 && ids.insert(id).second;
            jassert(valid);
            if(!valid)return;
            items_[id++]=std::move(expression);rendered.add(value);
        }
        juce::ComboBox::addItemList(rendered,firstId);
    }
    void updateText() override
    {
        const int selected=getSelectedId();
        for(const auto& [id,text]:items_)if(text.translated())changeItemText(id,text.render());
        if(selected)setSelectedId(selected,juce::dontSendNotification);
        juce::ComboBox::setTextWhenNothingSelected(empty_.render());
    }
    std::map<int,Text> items_;
    Text empty_;
};
class Slider : public Widget<juce::Slider>
{
    void updateText() override {}
};
class TextEditor : public Widget<juce::TextEditor>
{
public:
    TextEditor(const juce::String& name = {}) { setName(name); }
    void setText(const Text& value,bool notify=true)
    { value_=value;juce::TextEditor::setText(value.render(),notify); }
    template<class T> void setText(const T& value,bool notify=true) { setText(Text(value),notify); }
    template<class T> void setTextToShowWhenEmpty(const T& text,juce::Colour colour)
    { empty_=Text(text);emptyColour_=colour;updateText(); }
private:
    void updateText() override
    { juce::TextEditor::setTextToShowWhenEmpty(empty_.render(),emptyColour_);if(isReadOnly() && value_.translated())juce::TextEditor::setText(value_.render(),false); }
    Text empty_;
    Text value_;
    juce::Colour emptyColour_;
};
}
