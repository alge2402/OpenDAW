#include "AccessibilityLifetimeTests.h"
#include <iostream>
#if JUCE_WINDOWS
#include <windows.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <juce_core/native/juce_ComSmartPtr_windows.h>
#include <juce_gui_basics/native/accessibility/juce_AccessibilityElement_windows.h>
#endif

struct AccessibilityLifetimeAudit::Impl
{
    std::vector<juce::Component::SafePointer<juce::Component>> roots;
    bool valid{true};
    int count{}, values{};
#if JUCE_WINDOWS
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    struct Entry
    {
        juce::String title;
        Ptr<IRawElementProviderSimple> native;
        Ptr<IToggleProvider> toggle;
        Ptr<IValueProvider> value;
    };
    std::vector<Entry> entries;
    void visit(juce::Component& component)
    {
        if(auto* handler=component.getAccessibilityHandler())
        {
            const bool hasToggle=handler->getCurrentState().isCheckable()
                && (handler->getActions().contains(juce::AccessibilityActionType::toggle)
                    || handler->getActions().contains(juce::AccessibilityActionType::press));
            const bool hasValue=handler->getValueInterface()!=nullptr;
            if(hasToggle || hasValue)
            {
                Entry entry;
                entry.title=handler->getTitle();
                const auto hr=handler->getNativeImplementation()->QueryInterface(IID_PPV_ARGS(entry.native.GetAddressOf()));
                if(FAILED(hr))
                { valid=false; return; }
                if(hasToggle)
                {
                    Ptr<IUnknown> pattern;
                    if(FAILED(entry.native->GetPatternProvider(UIA_TogglePatternId,pattern.GetAddressOf()))
                        || !pattern || FAILED(pattern.As(&entry.toggle)))
                    { valid=false; return; }
                    ToggleState state{};
                    valid=SUCCEEDED(entry.toggle->get_ToggleState(&state)) && valid;
                    ++count;
                }
                if(hasValue)
                {
                    Ptr<IUnknown> pattern;
                    if(FAILED(entry.native->GetPatternProvider(UIA_ValuePatternId,pattern.GetAddressOf()))
                        || !pattern || FAILED(pattern.As(&entry.value)))
                    { valid=false; return; }
                    BSTR value=nullptr;
                    BOOL readOnly{};
                    valid=SUCCEEDED(entry.value->get_Value(&value)) && valid;
                    SysFreeString(value);
                    valid=SUCCEEDED(entry.value->get_IsReadOnly(&readOnly)) && valid;
                    ++values;
                }
                entries.push_back(std::move(entry));
            }
        }
        for(auto* child:component.getChildren())visit(*child);
    }
#endif
};
AccessibilityLifetimeAudit::AccessibilityLifetimeAudit():impl_(std::make_unique<Impl>()){}
AccessibilityLifetimeAudit::~AccessibilityLifetimeAudit()=default;
void AccessibilityLifetimeAudit::capture(juce::Component& root)
{
    impl_->roots.emplace_back(&root);
#if JUCE_WINDOWS
    impl_->visit(root);
#endif
}
int AccessibilityLifetimeAudit::toggleCount() const{return impl_->count;}
int AccessibilityLifetimeAudit::valueCount() const{return impl_->values;}
bool AccessibilityLifetimeAudit::verifyDestroyed()
{
    bool ok=impl_->valid;
    for(const auto& root:impl_->roots)
        if(root){std::cerr<<"Live root: "<<root->getName()<<'\n';ok=false;}
#if JUCE_WINDOWS
    // A foreign COM reference may outlive the Component. It must be invalid,
    // and releasing our final pattern reference must destroy that provider.
    for(auto& entry:impl_->entries)
    {
        if(entry.toggle)
        {
            ToggleState state{};
            const auto stateResult=entry.toggle->get_ToggleState(&state);
            const auto refs=entry.toggle.Detach()->Release(); // Exactly our own reference.
            if(stateResult!=UIA_E_ELEMENTNOTAVAILABLE || refs!=0)
            {std::cerr<<"Toggle after close: "<<entry.title<<" HRESULT="<<std::hex<<stateResult<<std::dec<<" remaining refs="<<refs<<'\n';ok=false;}
        }
        if(entry.value)
        {
            BSTR value=nullptr;
            BOOL readOnly{};
            const auto valueResult=entry.value->get_Value(&value);
            SysFreeString(value);
            const auto readOnlyResult=entry.value->get_IsReadOnly(&readOnly);
            const auto refs=entry.value.Detach()->Release(); // Exactly our own reference.
            if(valueResult!=UIA_E_ELEMENTNOTAVAILABLE || readOnlyResult!=UIA_E_ELEMENTNOTAVAILABLE || refs!=0)
            {std::cerr<<"Value after close: "<<entry.title<<" HRESULT="<<std::hex<<valueResult<<'/'<<readOnlyResult<<std::dec<<" remaining refs="<<refs<<'\n';ok=false;}
        }
    }
    for(auto& entry:impl_->entries)entry.native.Reset();
    impl_->entries.clear();
#endif
    impl_->roots.clear();
    if(!ok)std::cerr<<"FAIL accessibility: live component, valid stale provider, or retained COM reference\n";
    else std::cerr<<"PASS accessibility: components destroyed, "<<impl_->count<<" Toggle and "<<impl_->values<<" Value providers invalidated and released\n";
    return ok;
}
