#include "NativeEditorSurface.h"
#include <opendaw/control/PluginProgress.h>
#import <Cocoa/Cocoa.h>
#include <map>
#include <cmath>
// A view-local scroll event; it is delivered directly, never posted globally.
@interface ODScopedScroll : NSEvent
@property(nonatomic) NSPoint scopedPoint;
@property(nonatomic) CGFloat scopedX;
@property(nonatomic) CGFloat scopedY;
@property(nonatomic,assign) NSWindow* scopedWindow;
@property(nonatomic) NSEventModifierFlags scopedFlags;
@end
@implementation ODScopedScroll
-(NSEventType)type{return NSEventTypeScrollWheel;}
-(NSPoint)locationInWindow{return self.scopedPoint;}
-(CGFloat)deltaX{return self.scopedX;}
-(CGFloat)deltaY{return self.scopedY;}
-(CGFloat)scrollingDeltaX{return self.scopedX;}
-(CGFloat)scrollingDeltaY{return self.scopedY;}
-(BOOL)hasPreciseScrollingDeltas{return NO;}
-(NSWindow*)window{return self.scopedWindow;}
-(NSInteger)windowNumber{return self.scopedWindow.windowNumber;}
-(NSEventModifierFlags)modifierFlags{return self.scopedFlags;}
-(NSTimeInterval)timestamp{return NSProcessInfo.processInfo.systemUptime;}
-(NSEventPhase)phase{return NSEventPhaseNone;}
-(NSEventPhase)momentumPhase{return NSEventPhaseNone;}
-(BOOL)isDirectionInvertedFromDevice{return NO;}
@end
namespace opendaw::plugins
{
namespace
{
class ViewSurface final:public NativeEditorSurface
{
public:
    explicit ViewSurface(juce::Component& editor):root_((NSView*)editor.getPeer()->getNativeHandle()){}
    ~ViewSurface() override{for(const auto& [button,target]:buttons_)[target release];for(const auto& [key,target]:keys_)[target release];}
    juce::String name() const override{return "macOS NSView cacheDisplay / view-local NSEvent (experimental; GPU views may be unsupported)";}
    NativeEditorCapture capture(juce::Component& editor) override
    {
        @autoreleasepool
        {
            if(!valid(editor))return {{},0,0,0,0,juce::String::fromUTF8("Freigegebene NSView nicht mehr verfügbar")};
            const auto start=std::chrono::steady_clock::now();const auto rect=area(editor);
            const auto scale=root_.window.backingScaleFactor;const int width=int(std::ceil(rect.size.width*scale)),height=int(std::ceil(rect.size.height*scale));
            if(width<1 || height<1 || std::uint64_t(width)*height>8*1024*1024)return {{},0,0,0,0,juce::String::fromUTF8("Pluginfenster ist zu groß")};
            NSBitmapImageRep* bitmap=[root_ bitmapImageRepForCachingDisplayInRect:rect];
            if(!bitmap)return {{},0,0,0,0,"NSView kann nicht sicher aufgenommen werden; Parametersteuerung verwenden"};
            [root_ cacheDisplayInRect:rect toBitmapImageRep:bitmap];
            auto cg=bitmap.CGImage;if(!cg)return {{},0,0,0,0,"NSView-Aufnahme fehlgeschlagen; Parametersteuerung verwenden"};
            juce::Image image(juce::Image::ARGB,width,height,true,juce::SoftwareImageType());
            {juce::Image::BitmapData pixels(image,juce::Image::BitmapData::writeOnly);CGColorSpaceRef colour=CGColorSpaceCreateDeviceRGB();
                CGContextRef context=CGBitmapContextCreate(pixels.data,size_t(width),size_t(height),8,size_t(pixels.lineStride),colour,kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Little);
                CGColorSpaceRelease(colour);if(!context)return {};
                CGContextDrawImage(context,CGRectMake(0,0,width,height),cg);CGContextRelease(context);}
            return {image,editor.getWidth(),editor.getHeight(),double(control::pluginProgressClock()),std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count(),{}};
        }
    }
    bool input(juce::Component& editor,const control::EditorInput& input,juce::String& error,control::Error&) override
    {
        @autoreleasepool
        {
            if(input.kind==control::EditorInputKind::release)
            {if(editor.getPeer() && editor.getPeer()->getNativeHandle()==root_)release();else{for(const auto& [button,target]:buttons_)[target release];for(const auto& [key,target]:keys_)[target release];buttons_.clear();keys_.clear();}return true;}
            if(!valid(editor)){error=juce::String::fromUTF8("Freigegebene NSView nicht mehr gültig");return false;}
            NSWindow* window=root_.window;
            if(!NSApp.isActive || !window.isKeyWindow || window.attachedSheet || (NSApp.modalWindow && NSApp.modalWindow!=window))
            {error="Pluginfenster hat keinen Fokus oder ein separater Dialog ist offen (key="+juce::String(int(window.isKeyWindow))+", app="+juce::String(int(NSApp.isActive))+", sheet="+juce::String(int(window.attachedSheet!=nil))+", modal="+juce::String(int(NSApp.modalWindow && NSApp.modalWindow!=window))+")";return false;}
            const auto rect=area(editor);const auto x=input.x*rect.size.width/std::max(1,editor.getWidth()),y=input.y*rect.size.height/std::max(1,editor.getHeight());NSPoint local=NSMakePoint(rect.origin.x+x,root_.isFlipped?rect.origin.y+y:NSMaxY(rect)-y);
            NSPoint point=[root_ convertPoint:local toView:nil];NSView* target=[root_ hitTest:local];
            if(!target || ![target isDescendantOf:root_]){error=juce::String::fromUTF8("Eingabeziel außerhalb der freigegebenen NSView");return false;}
            NSEventModifierFlags flags=(input.modifiers&1?NSEventModifierFlagShift:0)|(input.modifiers&2?NSEventModifierFlagControl:0)|(input.modifiers&4?NSEventModifierFlagOption:0)|(input.modifiers&8?NSEventModifierFlagCommand:0);
            const auto kind=input.kind;
            if(kind==control::EditorInputKind::down && ([target isKindOfClass:[NSControl class]] || [target isKindOfClass:[NSText class]]))
            {error=juce::String::fromUTF8("Dieses AppKit-Steuerelement verwendet eine eigene Maus-Tracking-Schleife. Scoped Eingabe nicht sicher unterstützt; Parametersteuerung verwenden.");return false;}
            if(kind==control::EditorInputKind::keyDown || kind==control::EditorInputKind::keyUp)
            {
                NSResponder* responder=window.firstResponder;
                if(![responder isKindOfClass:[NSView class]] || ![(NSView*)responder isDescendantOf:root_])
                {error=juce::String::fromUTF8("Tastaturfokus außerhalb der freigegebenen NSView");return false;}
                const auto code=keyCode(input.key);if(code<0){error=juce::String::fromUTF8("Taste auf macOS nicht unterstützt");return false;}
                NSString* characters=[NSString stringWithUTF8String:input.text.c_str()];if(!characters.length)characters=character(input.key);
                NSEvent* event=[NSEvent keyEventWithType:kind==control::EditorInputKind::keyDown?NSEventTypeKeyDown:NSEventTypeKeyUp location:point modifierFlags:flags timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber context:nil characters:characters charactersIgnoringModifiers:characters isARepeat:NO keyCode:(unsigned short)code];
                if(kind==control::EditorInputKind::keyDown){if(keys_.contains(input.key))[keys_[input.key] release];keys_[input.key]=[responder retain];[responder keyDown:event];}
                else{if(keys_.contains(input.key)){NSResponder* held=keys_[input.key];if([held isKindOfClass:[NSView class]] && [(NSView*)held isDescendantOf:root_])[held keyUp:event];[held release];keys_.erase(input.key);}}return true;
            }
            if(kind==control::EditorInputKind::wheel)
            {ODScopedScroll* event=[ODScopedScroll new];event.scopedPoint=point;event.scopedX=input.wheelX;event.scopedY=input.wheelY;event.scopedWindow=window;event.scopedFlags=flags;[target scrollWheel:event];[event release];return true;}
            if(kind==control::EditorInputKind::down){[window makeFirstResponder:target];if(buttons_.contains(input.button))[buttons_[input.button] release];buttons_[input.button]=[target retain];}
            if(kind==control::EditorInputKind::move && !buttons_.empty())target=buttons_.begin()->second;
            if(kind==control::EditorInputKind::up && buttons_.contains(input.button))target=buttons_[input.button];
            if(![target isDescendantOf:root_]){error="Eingabeziel wurde aus dem Pluginfenster entfernt";return false;}
            NSEventType type=NSEventTypeMouseMoved;
            if(kind==control::EditorInputKind::down)type=input.button==1?NSEventTypeLeftMouseDown:input.button==2?NSEventTypeRightMouseDown:NSEventTypeOtherMouseDown;
            else if(kind==control::EditorInputKind::up)type=input.button==1?NSEventTypeLeftMouseUp:input.button==2?NSEventTypeRightMouseUp:NSEventTypeOtherMouseUp;
            else if(!buttons_.empty())type=buttons_.contains(1)?NSEventTypeLeftMouseDragged:buttons_.contains(2)?NSEventTypeRightMouseDragged:NSEventTypeOtherMouseDragged;
            NSEvent* event=[NSEvent mouseEventWithType:type location:point modifierFlags:flags timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber context:nil eventNumber:NSInteger(input.sequence) clickCount:input.clicks pressure:kind==control::EditorInputKind::up?0:1];
            if(type==NSEventTypeLeftMouseDown)[target mouseDown:event];else if(type==NSEventTypeRightMouseDown)[target rightMouseDown:event];else if(type==NSEventTypeOtherMouseDown)[target otherMouseDown:event];
            else if(type==NSEventTypeLeftMouseUp)[target mouseUp:event];else if(type==NSEventTypeRightMouseUp)[target rightMouseUp:event];else if(type==NSEventTypeOtherMouseUp)[target otherMouseUp:event];
            else if(type==NSEventTypeLeftMouseDragged)[target mouseDragged:event];else if(type==NSEventTypeRightMouseDragged)[target rightMouseDragged:event];else if(type==NSEventTypeOtherMouseDragged)[target otherMouseDragged:event];else [target mouseMoved:event];
            if(kind==control::EditorInputKind::up){if(buttons_.contains(input.button))[buttons_[input.button] release];buttons_.erase(input.button);}last_=point;return true;
        }
    }
private:
    NSView* root_{};NSPoint last_{};std::map<int,NSView*> buttons_;std::map<int,NSResponder*> keys_;
    bool valid(juce::Component& editor) const{return editor.getPeer() && editor.getPeer()->getNativeHandle()==root_ && editor.isShowing() && root_.window;}
    NSRect area(juce::Component& editor) const{const auto b=editor.getTopLevelComponent()->getLocalArea(&editor,editor.getLocalBounds());return NSMakeRect(b.getX(),root_.isFlipped?b.getY():root_.bounds.size.height-b.getBottom(),b.getWidth(),b.getHeight());}
    static int keyCode(int key)
    {static const std::map<int,int> codes{{'A',0},{'B',11},{'C',8},{'D',2},{'E',14},{'F',3},{'G',5},{'H',4},{'I',34},{'J',38},{'K',40},{'L',37},{'M',46},{'N',45},{'O',31},{'P',35},{'Q',12},{'R',15},{'S',1},{'T',17},{'U',32},{'V',9},{'W',13},{'X',7},{'Y',16},{'Z',6},{'0',29},{'1',18},{'2',19},{'3',20},{'4',21},{'5',23},{'6',22},{'7',26},{'8',28},{'9',25},{8,51},{9,48},{13,36},{16,56},{17,59},{18,58},{27,53},{32,49},{33,116},{34,121},{35,119},{36,115},{37,123},{38,126},{39,124},{40,125},{46,117}};const auto at=codes.find(key);return at==codes.end()?-1:at->second;}
    static NSString* character(int key){switch(key){case 8:return @"\b";case 9:return @"\t";case 13:return @"\r";case 27:return @"\x1b";case 32:return @" ";default:if(key>=48 && key<=90)return [NSString stringWithFormat:@"%c",key];return @"";}}
    void release()
    {
        for(const auto& [button,target]:buttons_)if([target isDescendantOf:root_])
        {const auto time=NSProcessInfo.processInfo.systemUptime;const auto point=NSMakePoint(-32768,-32768);auto leave=[NSEvent enterExitEventWithType:NSEventTypeMouseExited location:point modifierFlags:0 timestamp:time windowNumber:root_.window.windowNumber context:nil eventNumber:0 trackingNumber:0 userData:nullptr];[target mouseExited:leave];auto event=[NSEvent mouseEventWithType:button==1?NSEventTypeLeftMouseUp:button==2?NSEventTypeRightMouseUp:NSEventTypeOtherMouseUp location:point modifierFlags:0 timestamp:time windowNumber:root_.window.windowNumber context:nil eventNumber:0 clickCount:0 pressure:0];if(button==1)[target mouseUp:event];else if(button==2)[target rightMouseUp:event];else [target otherMouseUp:event];}
        for(const auto& [key,target]:keys_)if([target isKindOfClass:[NSView class]] && [(NSView*)target isDescendantOf:root_])
        {[target keyUp:[NSEvent keyEventWithType:NSEventTypeKeyUp location:last_ modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:root_.window.windowNumber context:nil characters:character(key) charactersIgnoringModifiers:character(key) isARepeat:NO keyCode:(unsigned short)keyCode(key)]];}
        for(const auto& [button,target]:buttons_)[target release];for(const auto& [key,target]:keys_)[target release];buttons_.clear();keys_.clear();
    }
};
}
std::unique_ptr<NativeEditorSurface> createNativeEditorSurface(juce::Component& editor){if(!editor.getPeer())return {};return std::make_unique<ViewSurface>(editor);}
bool activateNativeEditorTestApplication()
{
    JUCE_ASSERT_MESSAGE_THREAD;
    // CTest starts the executable directly. A process with prohibited
    // activation cannot receive key-window focus even if its windows are visible.
    if(NSApp.activationPolicy==NSApplicationActivationPolicyProhibited &&
       ![NSApp setActivationPolicy:NSApplicationActivationPolicyRegular])return false;
    [NSApp activateIgnoringOtherApps:YES];
    return true;
}
}
