#include <opendaw/model/NumberParsing.h>
#include <opendaw/ui/LocalizedErrors.h>
#include <opendaw/ui/Localization.h>
#include <opendaw/ui/MarkerList.h>
#include <opendaw/ui/Theme.h>
#include <algorithm>
#include <charconv>
namespace opendaw::ui
{
MarkerList::MarkerList(control::CommandService& c):commands_(c)
{
    for(auto* p:std::initializer_list<juce::Component*>{&table_,&name_,&position_,&nameLabel_,&positionLabel_,&status_,&add_,&update_,&remove_,&go_,&current_,&bar_,&beat_})addAndMakeVisible(p);
    const auto flags=juce::TableHeaderComponent::visible|juce::TableHeaderComponent::resizable;
    table_.getHeader().addColumn(l10n::tr("common.name"),1,230,80,1500,flags);
    table_.getHeader().addColumn("Position",2,140,90,500,flags);
    table_.getHeader().addColumn("Timecode (NDF)",3,170,120,500,flags);
    table_.setMultipleSelectionEnabled(false);table_.setRowHeight(26);
    nameLabel_.setText(l10n::tr("common.name"),juce::dontSendNotification);positionLabel_.setText("Takt:Beat:Tick",juce::dontSendNotification);
    name_.setTitle("Markername");position_.setTitle("Markerposition Takt:Beat:Tick");
    add_.setTooltip("Marker an der aktuellen Songposition setzen");
    current_.setTooltip(juce::String::fromUTF8("Gewählten Marker an die aktuelle Songposition setzen"));
    bar_.setTooltip(juce::String::fromUTF8("Gewählten Marker an den Anfang seines Taktes setzen"));
    beat_.setTooltip(juce::String::fromUTF8("Gewählten Marker auf das vorhandene Beat-Raster runden"));
    add_.onClick=[this]{const auto r=send(control::AddMarker{static_cast<model::Tick>(commands_.engineTelemetry().positionTicks)});if(r.ok())select(r.id);};
    update_.onClick=[this]{apply();};name_.onReturnKey=position_.onReturnKey=update_.onClick;
    remove_.onClick=[this]{if(auto m=selected())send(control::DeleteMarker{m->id});};
    go_.onClick=[this]{jump();};current_.onClick=[this]{move(false);};bar_.onClick=[this]{move(true);};beat_.onClick=[this]{move(false,true);};
    setSize(660,430);refresh();startTimerHz(10);
}
control::Result MarkerList::send(const control::Command& c)
{const auto r=onCommand?onCommand(c):commands_.execute(c);revision_=~std::uint64_t{};refresh();status_.setText(r.ok()?"":l10n::errorText(r.error),juce::dontSendNotification);return r;}
std::optional<model::SongMarker> MarkerList::selected() const
{for(const auto& m:markers_)if(m.id==selectedId_)return m;return {};}
void MarkerList::select(model::ObjectId id)
{if(revision_!=commands_.snapshot().revision)refresh();selectedId_=id;for(std::size_t i=0;i<markers_.size();++i)if(markers_[i].id==id){table_.selectRow(static_cast<int>(i));selectedRowsChanged(static_cast<int>(i));return;}selectedId_=0;table_.deselectAllRows();selectedRowsChanged(-1);}
void MarkerList::refresh()
{
    const auto revision=commands_.snapshot().revision;if(revision_==revision)return;revision_=revision;
    const auto keep=selectedId_;markers_.clear();
    for(std::size_t at=0;;){auto page=commands_.markers(at,128,revision);if(!page.result.ok())break;markers_.insert(markers_.end(),page.items.begin(),page.items.end());if(!page.nextOffset)break;at=*page.nextOffset;}
    table_.updateContent();select(keep);table_.repaint();
}
void MarkerList::timerCallback(){refresh();}
void MarkerList::selectedRowsChanged(int row)
{
    const bool valid=row>=0 && row<static_cast<int>(markers_.size());selectedId_=valid?markers_[row].id:0;
    if(valid){const auto& m=markers_[row];const auto p=commands_.musicalPosition(m.tick);name_.setText(juce::String::fromUTF8(m.name.c_str()),false);position_.setText(juce::String(p.bar)+":"+juce::String(p.beat)+":"+juce::String(p.tick),false);}
    else {name_.clear();position_.clear();}
    for(auto* p:{&update_,&remove_,&go_,&current_,&bar_,&beat_})p->setEnabled(valid);
}
void MarkerList::apply()
{
    auto m=selected();if(!m)return;const auto parts=juce::StringArray::fromTokens(position_.getText(),":","");
    auto number=[]<class T>(const juce::String& s,T& value){const auto text=s.toStdString();return model::parseNumber(text,value);};
    model::MusicalPosition position;
    if(parts.size()!=3 || !number(parts[0],position.bar) || !number(parts[1],position.beat) || !number(parts[2],position.tick)){status_.setText(juce::String::fromUTF8("Position braucht Takt:Beat:Tick ohne Zahlenüberlauf"),juce::dontSendNotification);return;}
    const auto tick=commands_.musicalTick(position);
    if(!tick){status_.setText(juce::String::fromUTF8("Position außerhalb der Songzeitbasis"),juce::dontSendNotification);return;}
    m->tick=*tick;m->name=name_.getText().toStdString();send(control::UpdateMarker{*m});
}
void MarkerList::move(bool bar,bool beat)
{
    auto m=selected();if(!m)return;
    if(bar){auto p=commands_.musicalPosition(m->tick);p.beat=1;p.tick=0;const auto tick=commands_.musicalTick(p);if(!tick)return;m->tick=*tick;}
    else if(beat){const auto p=commands_.musicalPosition(m->tick);const auto unit=model::ticksPerBeat(commands_.musicalMeter(m->tick));m->tick=std::clamp(m->tick-p.tick+(p.tick>=unit/2?unit:0),model::Tick{0},model::maxTimelineTicks);}
    else m->tick=static_cast<model::Tick>(commands_.engineTelemetry().positionTicks);
    send(control::UpdateMarker{*m});
}
void MarkerList::jump(){if(auto m=selected())send(control::Seek{m->tick});}
void MarkerList::cellDoubleClicked(int row,int,const juce::MouseEvent&){if(row>=0 && row<getNumRows()){select(markers_[row].id);jump();}}
void MarkerList::paintRowBackground(juce::Graphics& g,int,int w,int h,bool selected)
{g.fillAll(selected?theme::header:theme::panel);g.setColour(theme::line);g.drawHorizontalLine(h-1,0,float(w));}
void MarkerList::paintCell(juce::Graphics& g,int row,int column,int w,int h,bool)
{
    if(row<0 || row>=getNumRows())return;const auto& m=markers_[row];juce::String text;
    if(column==1)text=juce::String::fromUTF8(m.name.c_str());
    if(column==2){const auto p=commands_.musicalPosition(m.tick);text=juce::String(p.bar)+":"+juce::String(p.beat)+":"+juce::String(p.tick);}
    if(column==3)text=juce::String::fromUTF8(commands_.timecode(double(m.tick)).c_str());
    g.setColour(theme::text);g.drawText(text,6,0,w-12,h,juce::Justification::centredLeft);
}
void MarkerList::resized()
{
    auto area=getLocalBounds().reduced(10);auto footer=area.removeFromBottom(22);status_.setBounds(footer);
    auto buttons=area.removeFromBottom(32);for(auto* p:{&add_,&update_,&remove_,&go_,&current_,&bar_,&beat_})p->setBounds(buttons.removeFromLeft(std::max(72,(getWidth()-20)/7)).reduced(2));
    auto fields=area.removeFromBottom(32);nameLabel_.setBounds(fields.removeFromLeft(45));name_.setBounds(fields.removeFromLeft(std::max(80,getWidth()/2-90)));positionLabel_.setBounds(fields.removeFromLeft(108));position_.setBounds(fields);table_.setBounds(area.reduced(0,4));
}
bool MarkerList::runSmokeTest()
{
    add_.onClick();if(!selected())return false;const auto id=selectedId_;
    name_.setText(u8"Refrain – Grüße 鼓",false);position_.setText("3:2:17",false);apply();
    if(!selected() || selected()->name!=std::string("Refrain \xe2\x80\x93 Gr\xc3\xbc\xc3\x9f" "e \xe9\xbc\x93"))return false;
    const auto tick=commands_.musicalTick({3,2,17});if(!tick || selected()->tick!=*tick)return false;
    const auto revision=commands_.snapshot().revision;position_.setText("18446744073709551617:1:0",false);apply();if(commands_.snapshot().revision!=revision)return false;
    move(true);if(selected()->tick!=*commands_.musicalTick({3,1,0}))return false;
    remove_.onClick();if(selected())return false;send(control::Undo{});select(id);if(!selected())return false;
    const auto external=commands_.execute(control::AddMarker{24000,"From ruler"});if(!external.ok())return false;select(external.id);return selected() && selectedId_==external.id;
}
}
