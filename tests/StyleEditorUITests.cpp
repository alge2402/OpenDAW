#include "ArrangerAudioUITests.h"
#include <fstream>
#include <iostream>
#include <opendaw/model/Diagnostics.h>
#include <opendaw/ui/StyleEditorView.h>
#include <opendaw/ui/MainComponent.h>
#include <opendaw/ui/KeyboardArrangerView.h>
namespace
{
using namespace opendaw;
constexpr const char* legacyLedSettings = "OPENDAW_LIGHT_GUIDE_1\n1 1 1 4 44 24 52 16 4 \"retired-path\"\n";
void check(bool value, const char *message)
{
    if (!value)
        throw std::runtime_error(message);
}
class Session final : public ArrangerAudioTest, private juce::Timer
{
  public:
    Session(const juce::StringArray &args, std::function<void(bool)> done) : done_(std::move(done))
    {
        check(args.size() == 3, "Style UI arguments");
        mode_ = args[1].toStdString();
        dir_ = std::filesystem::u8path(args[2].unquoted().toStdString());
        std::filesystem::create_directories(dir_);
        check(audio_.prepare(48000), "Prepare editor engine");
        api_ = std::make_unique<control::CommandService>(audio_, dir_ / "plugins", dir_ / "presets");
        check(api_->execute(control::StyleLibrary{control::StyleLibrary::Action::create, {}, "GUI Teststyle"})
                  .ok(),
              "New user style");
        if (mode_ == "no_lightguide")
        {
            std::ofstream legacy(dir_ / "s61-light-guide.txt", std::ios::binary);
            legacy << legacyLedSettings;
            legacy.close();
            main_ = std::make_unique<ui::MainComponent>(*api_, dir_ / "workspace.txt");
            const auto menu = main_->getMenuForIndex(10, "Modus");
            bool editorPresent = false;
            for (juce::PopupMenu::MenuItemIterator it(menu, true); it.next();)
            {
                const auto& item = it.getItem();
                check(item.itemID != 353 && !item.text.containsIgnoreCase("Light Guide"),
                      "No retired LED action or menu remains");
                editorPresent |= item.itemID == 354 && item.text.contains("Style-Editor");
            }
            check(editorPresent, "Complete Style Editor menu action retained");
        }
        view_ = std::make_unique<ui::StyleEditorView>(*api_);
        window_ = std::make_unique<juce::DocumentWindow>("OpenDAW Style Editor QA", juce::Colours::black,
                                                         juce::DocumentWindow::closeButton);
        window_->setContentNonOwned(view_.get(), true);
        window_->centreWithSize(1260, 930);
        window_->setVisible(true);
        render_ = std::jthread([this](std::stop_token stop) {
            std::array<float, 256> l{}, r{};
            while (!stop.stop_requested())
            {
                audio_.render(l.data(), r.data(), 256);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
        start_ = last_ = juce::Time::getMillisecondCounterHiRes();
        startTimer(10);
    }
    ~Session() override
    {
        stopTimer();
        render_.request_stop();
        if (render_.joinable())
            render_.join();
        window_->clearContentComponent();
        window_.reset();
        view_.reset();
        main_.reset();
        api_.reset();
        audio_.shutdown();
    }

  private:
    void timerCallback() override
    {
        try
        {
            const auto now = juce::Time::getMillisecondCounterHiRes();
            maximum_ = std::max(maximum_, now - last_);
            last_ = now;
            ++beats_;
            check(now - start_ < 15000, "Style GUI bounded completion");
            if (phase_ == 0)
            {
                if(!initialSmokeDone_)
                {
                    check(view_->runSmokeTest(mode_ == "piano"),
                          "Actual editor controls, gestures, all sections and undo");
                    initialSmokeDone_=true;if(mode_=="dynamic")return;
                }
                if(mode_=="dynamic" && dynamicStep_==0){check(view_->runDynamicPartsSmokeTest(),"shared dynamic-part controls and all eight pattern destinations");++dynamicStep_;return;}
                if(mode_=="dynamic" && dynamicStep_==1)
                {
                    if(api_->arrangerSettings().style.parts.size()<model::maxArrangerParts){control::ArrangerPartsEdit add;add.name="UI Part "+std::to_string(api_->arrangerSettings().style.parts.size()+1);check(api_->execute(add).ok(),"populate sixteen GUI parts");return;}
                    ++dynamicStep_;return;
                }
                if(mode_=="dynamic" && dynamicStep_==2)
                {
                    ui::MidiInputRouter router(*api_,dir_/"dynamic-midi.map");ui::KeyboardArrangerView performance(*api_,router);juce::DocumentWindow keyboardWindow("Dynamic Keyboard QA",juce::Colours::black,juce::DocumentWindow::closeButton);keyboardWindow.setContentNonOwned(&performance,false);keyboardWindow.centreWithSize(1280,900);keyboardWindow.setVisible(true);check(performance.runSmokeTest(),"all sixteen performance rows, scrolling and actual final-part edits");
                    auto out=juce::File(juce::String((dir_/"dynamic-keyboard.png").wstring().c_str())).createOutputStream();juce::PNGImageFormat png;check(out && out->setPosition(0) && out->truncate().wasOk() && png.writeImageToStream(performance.createComponentSnapshot(performance.getLocalBounds()),*out),"dynamic keyboard screenshot");keyboardWindow.setVisible(false);keyboardWindow.setContentNonOwned(nullptr,false);
                    ++dynamicStep_;return;
                }
                {
                    std::ofstream data(dir_ / "edited-style.odstyle");
                    check(model::writeArrangerStyle(data, api_->arrangerSettings().style),
                          "GUI style artifact");
                    for (auto *child : view_->getChildren())
                        if (auto *viewport = dynamic_cast<juce::Viewport *>(child))
                        {
                            auto *canvas = viewport->getViewedComponent();
                            std::cout << "viewport_y=" << viewport->getViewPositionY()
                                      << " height=" << viewport->getHeight()
                                      << " canvas=" << canvas->getHeight() << std::endl;
                            auto out = juce::File(juce::String(dir_.wstring().c_str()))
                                           .getChildFile("pattern-canvas.png")
                                           .createOutputStream();
                            juce::PNGImageFormat png;
                            check(out && out->setPosition(0) && out->truncate().wasOk() &&
                                      png.writeImageToStream(
                                          canvas->createComponentSnapshot(canvas->getLocalBounds()), *out),
                                  "Pattern canvas artifact");
                        }
                }
                phase_ = 1;
                return;
            }
            if (audio_.telemetry().activeRevision != api_->snapshot().revision)
                return;
            if (phase_ == 1)
            {
                check(api_->execute(control::StylePreview{true, 5, 9, model::ChordType::minor}).ok(),
                      "Unsaved preview from GUI project");
                phase_ = 2;
                settled_ = now;
                return;
            }
            if (now - settled_ < 500)
                return;
            if (mode_ == "no_lightguide")
            {
                main_.reset();
                std::ifstream legacy(dir_ / "s61-light-guide.txt", std::ios::binary);
                const std::string bytes((std::istreambuf_iterator<char>(legacy)), {});
                check(bytes == legacyLedSettings, "Legacy LED file ignored and preserved across startup/shutdown");
                for (auto* child : view_->getChildren())
                    if (auto* button = dynamic_cast<juce::Button*>(child))
                        check(!button->getButtonText().containsIgnoreCase("Light Guide"),
                              "No LED button in the preserved Style Editor");
            }
            std::cout << "style_gui_measured_gap_ms=" << maximum_ << " callbacks=" << beats_ << std::endl;
            check(beats_ >= 15 && maximum_ < 500, "Style GUI heartbeat under 500 ms");
            check(diagnostics::realtimeViolations() == 0, "No GUI work in audio callback");
            check(api_->execute(control::StylePreview{false}).ok(), "Stop preview");
            for (auto *child : view_->getChildren())
                if (auto *v = dynamic_cast<juce::Viewport *>(child))
                    std::cout << "viewport_finish_y=" << v->getViewPositionY()
                              << " canvas_y=" << v->getViewedComponent()->getY() << std::endl;
            auto *component = view_.get();
            auto stream = juce::File(juce::String(dir_.wstring().c_str()))
                              .getChildFile("style-editor.png")
                              .createOutputStream();
            juce::PNGImageFormat png;
            const auto screenshot = component->createComponentSnapshot(component->getLocalBounds());
            if (mode_ == "piano")
                for (auto *child : view_->getChildren())
                    if (auto *v = dynamic_cast<juce::Viewport *>(child))
                    {
                        const auto point =
                            view_->getLocalPoint(v->getViewedComponent(), juce::Point<int>(245, 446));
                        const auto pixel = screenshot.getPixelAt(point.x, point.y);
                        std::cout << "note_screen_point=" << point.toString()
                                  << " pixel=" << pixel.toDisplayString(false) << std::endl;
                        check(pixel.getGreen() > pixel.getRed() * 1.3 &&
                                  pixel.getBlue() > pixel.getRed() * 1.3 && pixel.getGreen() > 90,
                              "Visible saved piano note after viewport scroll");
                    }
            check(stream && stream->setPosition(0) && stream->truncate().wasOk() &&
                      png.writeImageToStream(screenshot, *stream),
                  "GUI screenshot");
            if (mode_ == "gestures")
                check(view_->runGenerationGuardSmokeTest(),
                      "Stale editor cannot modify or stop another project");
            std::cout << "STYLE_GUI mode=" << mode_ << " callbacks=" << beats_
                      << " maximum_gap_ms=" << maximum_ << std::endl;
            stopTimer();
            done_(true);
        }
        catch (const std::exception &e)
        {
            std::cerr << "STYLE_GUI failure=" << e.what() << std::endl;
            stopTimer();
            done_(false);
        }
    }
    engine::AudioEngine audio_;
    std::unique_ptr<control::CommandService> api_;
    std::unique_ptr<ui::StyleEditorView> view_;
    std::unique_ptr<ui::MainComponent> main_;
    std::unique_ptr<juce::DocumentWindow> window_;
    std::jthread render_;
    std::function<void(bool)> done_;
    std::filesystem::path dir_;
    std::string mode_;
    int phase_{}, beats_{};
    bool initialSmokeDone_{};int dynamicStep_{};
    double start_{}, last_{}, maximum_{}, settled_{};
};
} // namespace
std::unique_ptr<ArrangerAudioTest> startStyleEditorTest(const juce::StringArray &args,
                                                        std::function<void(bool)> done)
{
    return std::make_unique<Session>(args, std::move(done));
}
