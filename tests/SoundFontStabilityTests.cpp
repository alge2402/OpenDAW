#include <opendaw/control/CommandService.h>
#include <opendaw/model/Diagnostics.h>
#include "SoundFontFixtures.h"
#include <iostream>
#include <stdexcept>
using namespace opendaw;
namespace
{
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
void inspect(const std::filesystem::path& path)
{
    const auto loaded=instruments::loadSoundFont(path);
    std::cout<<diagnostics::assetName(path)<<": "<<(loaded.bank?"OK":loaded.error)<<'\n';
    check(loaded.bank!=nullptr,"SoundFont rejected: "+loaded.error);
    std::cout<<"presets="<<loaded.bank->presets.size()<<" bytes="<<loaded.bank->bytes<<'\n';
    for(std::size_t n=0;n<std::min<std::size_t>(3,loaded.bank->presets.size());++n)
        std::cout<<loaded.bank->presets[n].bank<<":"<<loaded.bank->presets[n].program<<" "<<loaded.bank->presets[n].name<<'\n';
    instruments::SoundFontSynth synth(loaded.bank,loaded.bank->presets[0].bank,loaded.bank->presets[0].program);
    synth.sampleRate(48000);check(synth.noteOn(1,1,60,100),"Note start");float peak=0;
    for(int n=0;n<48000;++n){const auto sample=synth.render();check(std::isfinite(sample[0]) && std::isfinite(sample[1]),"Non-finite SF PCM");peak=std::max(peak,std::abs(sample[0]));}
    check(peak>0.00001f,"SoundFont produced silence");std::cout<<"peak="<<peak<<'\n';

    instruments::SoundFontSynth sparse(loaded.bank,loaded.bank->presets[0].bank,loaded.bank->presets[0].program);
    sparse.sampleRate(48000);
    for (model::ObjectId id=1; id<=32; ++id)
        check(sparse.noteOn(id,1,60,100),"Fill lower SoundFont voice slots");
    check(sparse.noteOn(33,2,60,100),"Start a voice above the lower slots");
    sparse.silence(1);
    auto blockPeak=[&]
    {
        float result=0;
        for(int n=0;n<512;++n)result=std::max(result,std::abs(sparse.render()[0]));
        return result;
    };
    check(blockPeak()>0.00001f,"Higher SoundFont voice survives clearing lower slots");
    sparse.silence(2);
    check(blockPeak()==0,"No active SoundFont output survives clearing both channels");
    check(sparse.noteOn(34,1,60,100) && blockPeak()>0.00001f,"A new note restores output after the voice extent reaches zero");
}
}
int main(int argc,char** argv)
{
    try
    {
        if(argc==3 && std::string(argv[1])=="--inspect"){inspect(std::filesystem::u8path(argv[2]));return 0;}
        check(argc==3,"Expected output and fixture directory");const auto dir=std::filesystem::u8path(argv[1]),source=std::filesystem::u8path(argv[2]);
        std::filesystem::create_directories(dir);diagnostics::configure(dir/"diagnostics");
        const auto unicode=dir/std::filesystem::path(u8"Klänge_日本語");std::filesystem::create_directories(unicode);
        for(const auto extension:{"SF2","SF3"})
        {
            const auto path=unicode/(std::string("Generated.")+extension);sfFixtures::write(path,sfFixtures::font(std::string(extension)=="SF3",source));inspect(path);
        }
        engine::AudioEngine audio;control::CommandService api(audio);
        auto edit=[&](control::SessionEdit e){return api.execute(control::SessionTransaction{{std::move(e)}});};
        const auto track=api.execute(control::AddTrack{model::TrackKind::midi,"Retained instrument"}).id;
        const auto font=edit(control::LoadSoundFont{unicode/"Generated.SF2","Valid"}).id;
        check(font && audio.waitForGraph(api.snapshot().revision),"Load valid graph");
        check(edit(control::AssignInstrument{track,{model::InstrumentKind::soundFont,font,0,0}}).ok(),"Assign valid instrument");
        const auto revision=api.snapshot().revision;const auto ref=api.soundFonts().items[0];const auto instrument=api.tracks().items[0].instrument;
        const auto broken=dir/"broken.sf2";sfFixtures::write(broken,{1,2,3,4,5});
        check(!edit(control::RelinkSoundFont{font,broken}).ok(),"Corrupt replacement was committed");
        check(api.snapshot().revision==revision && api.soundFonts().items[0].path==ref.path && api.tracks().items[0].instrument==instrument,"Invalid replacement damaged instrument reference");
        check(!edit(control::LoadSoundFont{broken,"Broken"}).ok() && api.soundFonts().items.size()==1,"Invalid new library was committed");
        const auto sf3=edit(control::LoadSoundFont{unicode/"Generated.SF3","SF3 switch"}).id;
        check(sf3 && edit(control::AssignInstrument{track,{model::InstrumentKind::soundFont,sf3,1,5}}).ok(),"SF2 to SF3 instrument switch");
        check(audio.waitForGraph(api.snapshot().revision) && api.soundFontPresets(sf3).items.size()==128,"Switched SF3 catalog");
        auto corrupt=sfFixtures::font(true,source);
        const std::array<std::uint8_t,4> ogg{'O','g','g','S'};const auto marker=std::search(corrupt.begin(),corrupt.end(),ogg.begin(),ogg.end());
        check(marker!=corrupt.end(),"Expected Vorbis fixture");*marker='X';sfFixtures::write(dir/"bad-vorbis.sf3",corrupt);
        check(!instruments::loadSoundFont(dir/"bad-vorbis.sf3").bank,"Corrupt Vorbis accepted");
        auto unsupported=sfFixtures::font(false,source);unsupported[8]='D';unsupported[9]='L';unsupported[10]='S';unsupported[11]=' ';
        sfFixtures::write(dir/"unsupported.sf2",unsupported);check(!instruments::loadSoundFont(dir/"unsupported.sf2").bank,"Unsupported DLS accepted as SoundFont");
        check(instruments::loadSoundFont(dir/"missing.sf3").code==instruments::FontError::io,"Missing file error code");
        // Explicit reload must retry even when a file was replaced with identical
        // size and timestamp, bypassing both decoded caches and cached failures.
        const auto sf3path=unicode/"Generated.SF3";const auto stamp=std::filesystem::last_write_time(sf3path);
        auto original=sfFixtures::read(sf3path),invalid=original;invalid[0]='X';sfFixtures::write(sf3path,invalid);std::filesystem::last_write_time(sf3path,stamp);
        check(api.execute(control::ReloadSoundFonts{}).ok() && audio.waitForGraph(api.snapshot().revision),"Reload invalid asset graph");
        check(!audio.buildStatus()->fonts.back().error.empty(),"Reload reused a stale valid bank");
        sfFixtures::write(sf3path,original);std::filesystem::last_write_time(sf3path,stamp);
        check(api.execute(control::ReloadSoundFonts{}).ok() && audio.waitForGraph(api.snapshot().revision),"Retry repaired asset");
        check(audio.buildStatus()->fonts.back().error.empty() && api.tracks().items[0].instrument.soundFontId==sf3,"Reload did not repair cached error or preserve assignment");
        std::cout<<"PASS soundfont.stability\n";return 0;
    }
    catch(const std::exception& e){std::cerr<<"FAIL soundfont: "<<e.what()<<'\n';return 1;}
}
