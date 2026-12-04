#include <juce_gui_basics/juce_gui_basics.h>
#include <objc/message.h>
#include <objc/runtime.h>

// Test only: cancel the actual native panel owned by this disposable QA process.
// No Apple Events, accessibility grants or system preferences are changed.
bool cancelPairingSaveNativePanel()
{
    auto get=reinterpret_cast<id(*)(id,SEL)>(objc_msgSend);
    auto count=reinterpret_cast<unsigned long(*)(id,SEL)>(objc_msgSend);
    auto at=reinterpret_cast<id(*)(id,SEL,unsigned long)>(objc_msgSend);
    auto kind=reinterpret_cast<bool(*)(id,SEL,Class)>(objc_msgSend);
    auto visible=reinterpret_cast<bool(*)(id,SEL)>(objc_msgSend);
    const auto windows=get(get(reinterpret_cast<id>(objc_getClass("NSApplication")),sel_registerName("sharedApplication")),sel_registerName("windows"));
    for(unsigned long i=0;i<count(windows,sel_registerName("count"));++i)
    {
        const auto panel=at(windows,sel_registerName("objectAtIndex:"),i);
        if(kind(panel,sel_registerName("isKindOfClass:"),objc_getClass("NSSavePanel"))&&visible(panel,sel_registerName("isVisible")))
        {
            reinterpret_cast<void(*)(id,SEL,id)>(objc_msgSend)(panel,sel_registerName("cancel:"),nullptr);return true;
        }
    }
    return false;
}
