// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/bridge/ship_console.h"
#include "afu/chart_text.h"
#include "afu/language.h"
#include "afu/away/panel.h"

#include <algorithm>
#include <cstdio>

namespace afu::bridge {
namespace {
using sprite::Canvas;
using away::draw_frame;
using away::text_width;
constexpr int kRows = 7;

void copy(Canvas& dst, const Canvas& src, int sx, int sy, int w, int h, int x, int y, int dw = 0, int dh = 0) {
  if (!dw) dw = w;
  if (!dh) dh = h;
  for (int j = 0; j < dh; ++j) {
    const auto* row = src.pixels.data() + (sy + j*h/dh)*src.width + sx;
    if (dw == w && x >= 0 && x+w <= dst.width && y+j >= 0 && y+j < dst.height)
      std::copy_n(row,w,dst.pixels.data()+(y+j)*dst.width+x);
    else for (int i = 0; i < dw; ++i) dst.put(x+i,y+j,row[i*w/dw]);
  }
}

std::string decimal(double v) {
  char buffer[48];
  std::snprintf(buffer,sizeof buffer,"%.1f",v);
  return buffer;
}

struct Painter {
  Canvas& c;
  const Font& blue;
  const Font& lit;
  const Font& title;
  std::uint8_t line;
  void fill(int x, int y, int w, int h, int colour = 128) {
    for (int j = y; j < y+h; ++j)
      for (int i = x; i < x+w; ++i) c.put(i,j,std::uint8_t(colour));
  }
  void border(int x, int y, int w, int h) {
    fill(x,y,w,h,line);
    fill(x+1,y+1,w-2,h-2);
  }
  void text(int x, int y, std::string s, int width, bool bright = false, bool center = false, bool head = false) {
    const auto& f = head ? title : bright ? lit : blue;
    s = language::pack.get(s,"panel");
    while (!s.empty() && text_width(f,s) > width) pop_letter(s);
    const int w = text_width(f,s);
    if (center) x += (width-w)/2;
    away::draw_text(c,f,x,y,s);
    if (head && bright) {
      // Keep font4's 19-pixel glyphs and shading. Only translate its blue
      // ramp to the light greys used by font3 (which is three pixels shorter).
      constexpr std::uint8_t grey[] = {130,132,135,137,140,142};
      for (int j = std::max(0,y); j < std::min(c.height,y+f.height); ++j)
        for (int i = std::max(0,x); i < std::min(c.width,x+w); ++i) {
          auto& ink = c.pixels[j*c.width+i];
          if (ink >= 168 && ink <= 173) ink = grey[ink-168];
        }
    }
  }
  void arrow(int x, int y, bool down, bool enabled = true) {
    for (int j = 0; j < 7; ++j)
      fill(x-j,y+(down ? 6-j : j),2*j+1,1,enabled ? line : 128);
  }
};
}  // namespace

void ShipConsole::configure(sprite::ShipView view, bool transporter) {
  if (!view || transporter_ != transporter || view.cols != view_.cols) {
    buttons_.clear();
    close();
    kit_ = pad_ = 0;
    picture_ = -2;
  }
  view_ = view;
  transporter_ = transporter;
}

bool ShipConsole::close() {
  const bool was = modal();
  popup_ = Popup::None;
  top_ = 0;
  return was;
}

ShipConsole::Target ShipConsole::hit(Point pt) const {
  for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
    if (!it->contains(pt)) continue;
    auto t = it->target;
    if (t.action == Action::Original) {
      t.original.x += pt.x-it->x;
      t.original.y += pt.y-it->y;
    }
    return t;
  }
  return {modal() ? Action::Close : Action::None};
}

bool ShipConsole::scroll(Point pt, int step) {
  if (modal()) {
    top_ = std::clamp(top_+step,0,limit_);
    return true;
  }
  if (!transporter_) return false;
  const bool tray = view_.ultra ? pt.x >= 807 : pt.x >= 4 && pt.x < 242 && pt.y >= 295;
  if (tray) kit_ = std::clamp(kit_+step*(view_.ultra ? 2 : 4),0,kit_limit_);
  return tray;
}

ShipConsole::Point ShipConsole::press(Point pt, BridgeScreen& bridge, Transporter& tp, away::LoadedRoom& room) {
  const auto t = hit(pt);
  if (t.action == Action::Original) return t.original;
  if (t.action == Action::View) return {540,446};
  if (transporter_ && !transporter_ready(tp)) { close(); return {-1,-1}; }
  switch (t.action) {
    case Action::History: close(); popup_ = Popup::History; break;
    case Action::Record:
      close();
      if (t.value >= 0 && t.value < int(bridge.records.size())) {
        const int first = std::min(t.value,std::max(0,int(bridge.records.size())-3));
        bridge.list_offset = first;
        current_ = t.value;
        return {200,427+20*(current_-first)};
      }
      break;
    case Action::Pad: pad_ = t.value; popup_ = Popup::Crew; break;
    case Action::Crew: case Action::Clear:
      transporter_assign(tp,room,physical_pad(pad_),t.action == Action::Clear ? -1 : t.value);
      break;
    case Action::Equipment: close(); popup_ = Popup::Equipment; break;
    case Action::Take: case Action::Return:
      transporter_transfer(tp,room,t.action == Action::Take,t.value);
      break;
    case Action::Scroll: scroll(pt,t.value); break;
    case Action::Close: close(); break;
    default: break;
  }
  return {-1,-1};
}

// Draw the opposite view once per change of scene, without switching the live
// bridge, starting its sounds, or advancing any of its animation clocks.
void ShipConsole::preview(away::LoadedRoom& r, const BridgeScreen& b, int frame) {
  if (b.ship.travelling) frame = b.ship.at_warp_picture ? 0x30b : 0x30f;
  else if (frame < 0) frame = b.ship.system == -1 ? 0x30f : 0x336;
  const int w = view_.edge_x(839)-view_.edge_x(760);
  const int h = view_.edge_y(290)-view_.edge_y(245);
  const bool viewer = b.viewscreen || b.talk.on;
  if (viewer_ == viewer && picture_ == frame && thumbnail_w_ == w && thumbnail_h_ == h) return;
  viewer_ = viewer;
  picture_ = frame;
  std::fill(preview_.pixels.begin(),preview_.pixels.end(),0);
  FullPalette colours = b.viewscreen ? b.saved_palette : b.talk.on ? b.talk.palette : r.palette;
  if (viewer_) {
    const auto& background = b.viewscreen ? b.saved_background : b.talk.background;
    if (background.size() >= 640*364) std::copy_n(background.begin(),640*364,preview_.pixels.begin());
    for (int i : b.crew_actor) {
      if (i < 0 || i >= int(r.room.actors.size())) continue;
      auto actor = r.room.actors[i];
      actor.s[sprite::spr::kFlags] |= sprite::spr::kVisible;
      sprite::draw_sprite(preview_,actor.s,*r.bank);
    }
  } else {
    away::Room still;
    still.on_palette = [&](std::uint32_t data) {
      for (auto& rgb : colours) {
        auto component = [&] { return std::uint8_t(r.bank->data8(data++) << 2); };
        rgb = {component(),component(),component()};
      }
    };
    auto add = [&](const std::string& name) {
      int f = r.bank->load(name);
      if (f < 0) return;
      still.actors.push_back(away::make_actor(*r.bank,f,still.clock));
      away::start_animation(*r.bank,still.actors.back(),0);
    };
    add("viewscr.spr");
    if (frame >= 0 && frame < int(r.sprite_names.size())) add(r.sprite_names[frame]+".SPR");
    away::update(still,*r.bank);
    for (auto& a : still.actors) away::draw_actor(preview_,a,*r.bank);
  }
  // Resolve in the miniature's own palette. Integrate source pixel coverage
  // at the physical output size so palette dithering averages into real colour.
  thumbnail_w_ = w;
  thumbnail_h_ = h;
  thumbnail_.resize(w*h);
  for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
    const int l = x*640, t = y*364;
    int red = 0, green = 0, blue = 0;
    for (int j = t/h; j*h < t+364; ++j) {
      const int weight = std::min(t+364,(j+1)*h)-std::max(t,j*h);
      for (int i = l/w; i*w < l+640; ++i) {
        const int area = weight*(std::min(l+640,(i+1)*w)-std::max(l,i*w));
        auto rgb = colours[preview_.pixels[j*640+i]];
        red += rgb.r*area;
        green += rgb.g*area;
        blue += rgb.b*area;
      }
    }
    auto channel = [](int sum) { return (sum+640*182)/(640*364); };
    thumbnail_[y*w+x] = (channel(red)<<16) | (channel(green)<<8) | channel(blue);
  }
}

void ShipConsole::draw(sprite::Layers& layers, const Canvas& source, away::LoadedRoom& r,
                       const away::SpeechArt& art, const Font& lit, const Font* heading,
                       const BridgeScreen& b, Transporter& t, int view_frame, Point pointer, std::uint8_t blue) {
  auto& c = layers.sides;
  layers.ship = view_;
  layers.preview = {};
  std::fill(layers.ui.begin(),layers.ui.end(),0);
  c.width = view_.cols;
  c.height = view_.rows;
  c.clip_right = c.width-1;
  c.clip_bottom = c.height-1;
  c.pixels.assign(c.width*c.height,128);
  buttons_.clear();
  const bool ultra = view_.ultra;
  const int left = (c.width-640)/2;
  const int height = transporter_ ? 289 : 364;
  copy(c,source,0,0,640,height,left,0);
  Painter p{c,art.font,lit,heading ? *heading : art.font,blue};
  auto original = [&](int x, int y, int w, int h, int sx, int sy) {
    buttons_.push_back({x,y,w,h,{Action::Original,0,{sx,sy}}});
  };
  auto button = [&](int x,int y,int w,int h,Action action,int value = 0) {
    Box box{x,y,w,h,{action,value}};
    buttons_.push_back(box);
    return box.contains(pointer);
  };
  original(left,0,640,height,0,0);

  if (!transporter_) {
    const bool viewer = b.viewscreen || b.talk.on;
    // Hails load viewscr.rm, whose lower panel is empty. Reuse the actual
    // bridge controls while the dialogue runner owns input.
    if (b.talk.on && b.talk.background.size() >= 640*480) {
      scratch_.pixels = b.talk.background;
      if (b.transp.size() > 0x12) away::blit(scratch_,b.transp[0x12],3,421);
      if (b.sensor.size() > 1) away::blit(scratch_,b.sensor[1],484,426);
      if (b.advice>=0 && b.advice<int(r.room.actors.size())) {
        auto icon=r.room.actors[b.advice];
        icon.s[sprite::spr::kFlags] |= sprite::spr::kVisible;
        away::draw_actor(scratch_,icon,*r.bank);
      }
    }
    const auto& deck = b.talk.on ? scratch_ : source;
    const int sector = sector_of(b.ship);
    const auto name = sector >= 0 && sector < int(b.sectors.size()) ? b.sectors[sector] : "-";
    const auto dest = b.ship.destination.empty() ? "-" : shown_destination(b);
    const auto speed = decimal(b.ship.warp / (b.ship.impulse ? 10. : 100.));
    const auto distance = decimal(b.ship.travelling ? std::max(0.,(1.-b.ship.progress)*b.ship.length) : 0.);
    const int count = int(b.records.size());
    if (current_ >= count) current_ = 0;
    if (!ultra) {
      copy(c,deck,260,364,100,9,0,364,752,59);
      copy(c,deck,4,421,105,59,4,364);
      original(4,364,45,59,4,421);
      original(50,364,59,59,50,421);
      copy(c,deck,489,429,119,43,625,373);
      original(625,373,119,43,489,429);
      p.fill(111,368,508,55);
      auto field = [&](int x,int w,const std::string& text,bool bright = false) {
        p.border(x,370,w,23);
        p.text(x+5,373,text,w-8,bright);
      };
      field(113,147,language::pack.get("SECTOR:")+" "+name);
      field(259,148,language::pack.get(b.ship.travelling ? "DEST:" : "ARR:")+" "+dest);
      field(406,94,language::pack.get(b.ship.impulse ? "IMPL:" : "WARP:")+" "+speed,true);
      field(499,118,language::pack.get("LEFT:","panel")+" "+distance+" "+language::pack.get("LY","panel"),true);
      bool over = button(113,394,504,26,Action::History);
      p.border(113,395,504,23);
      p.text(119,398,"PREVIOUS DESTINATIONS",201,over);
      p.fill(324,396,1,21,blue);
      p.text(338,398,count ? language::chart(b.records[current_].title) : "-",235,true);
      p.fill(577,396,1,21,blue);
      p.arrow(596,403,modal());
    } else {
      draw_frame(c,art,1,0,99,364);
      draw_frame(c,art,750,0,99,364);
      auto field = [&](int y,const char* label,const std::string& value) {
        p.text(13,y,label,77);
        p.text(13,y+19,value,77,true);
        p.fill(12,y+41,76,1,blue);
      };
      field(17,"SECTOR",name);
      field(69,b.ship.travelling ? "DEST." : "ARRIVED",dest);
      field(121,b.ship.impulse ? "IMPULSE" : "WARP",speed);
      field(173,"LY LEFT",distance);
      copy(c,deck,4,421,45,59,27,227);
      copy(c,deck,50,421,59,59,21,294);
      original(27,227,45,59,4,421);
      original(21,294,59,59,50,421);
      bool history = button(757,7,85,220,Action::History);
      p.text(759,14,"PREVIOUS",81,false,true,true);
      p.text(759,36,"DEST.",81,false,true,true);
      for (int i = 0; i < std::min(3,count); ++i) {
        int k = i == 2 && current_ > 2 ? current_ : i;
        int y = 65+42*i;
        p.fill(761,y,77,1,blue);
        auto s = language::chart(b.records[k].title);
        auto split = s.find(' ');
        if (text_width(art.font,s) > 77 && split != std::string::npos) {
          p.text(762,y+4,s.substr(0,split),77,k==current_);
          p.text(762,y+21,s.substr(split+1),77,k==current_);
        } else p.text(762,y+12,s,77,k==current_);
      }
      p.fill(761,191,77,1,blue);
      p.text(764,201,language::pack.get("ALL","panel")+" "+std::to_string(count),54,history);
      p.arrow(825,205,modal());
      preview(r,b,view_frame);
      p.border(759,244,81,106);
      layers.preview = {view_.edge_x(760),view_.edge_y(245),thumbnail_w_,thumbnail_h_,thumbnail_};
      p.fill(760,290,79,1,blue);
      // Map the whole thumbnail and caption to the same original panel button.
      const bool over = button(758,242,84,109,Action::View);
      if (viewer) p.text(760,310,"BRIDGE",79,over,true,true);
      else {
        p.text(760,298,"VIEW",79,over,true,true);
        p.text(760,321,"SCREEN",79,over,true,true);
      }
    }
    if (!modal() && !viewer && !b.status.empty() && hit(pointer).original.y >= 0 &&
        hit(pointer).original.y < height) {
      const int width = std::min(304,text_width(lit,b.status)+20);
      const int x = (c.width-width)/2;
      p.border(x,height-26,width,23);
      p.text(x+5,height-23,b.status,width-10,true,true);
    }
    if (popup_ == Popup::History) {
      buttons_.clear();
      limit_ = std::max(0,count-kRows);
      top_ = std::clamp(top_,0,limit_);
      int rows = std::clamp(count,1,kRows), h = 51+30*rows;
      int x = ultra ? 452 : 113, y = ultra ? 22 : 359-h;
      draw_frame(c,art,x,y,292,h);
      p.text(x+14,y+13,"PREVIOUS DESTINATIONS",242);
      p.text(x+264,y+13,"X",20,true);
      if (!count) p.text(x+18,y+47,"No destinations",225,true);
      for (int i = 0; i < rows && i+top_ < count; ++i) {
        int yy = y+40+30*i, k = i+top_;
        bool over = button(x+8,yy,247,30,Action::Record,k);
        p.fill(x+12,yy,242,1,blue);
        p.text(x+16,yy+7,std::to_string(k+1),31);
        p.text(x+52,yy+7,language::chart(b.records[k].title),201,over || k==current_);
      }
      if (limit_) for (int i : {0,1}) {
        int yy = y + (i ? h-40 : 40);
        p.arrow(x+269,yy+10,i);
        button(x+255,yy,28,30,Action::Scroll,i ? 1 : -1);
      }
    }
    return;
  }

  // The game's pads are stored outside-in. Present them in left-to-right order.
  auto who = [&](int i) { return t.pads[physical_pad(i)].on; };
  for (int i = 0; i < 4; ++i) {
    constexpr int pads[4] = {225,276,327,378};
    button(left+pads[i],85,51,146,Action::Pad,i);
  }
  auto name = [&](int id) { return id < 0 ? std::string("Empty") : t.name_of ? t.name_of(id) : std::string(); };
  auto icon = [&](const TransporterItem& item,int x,int y,int w,int h,bool portrait) {
    if (item.icon < 0 || item.icon >= int(t.stage.actors.size())) return;
    auto actor = t.stage.actors[item.icon];
    // Draw the original icon on a scratch tile. Don't move the live drag actor.
    for (int j = 0; j < 56; ++j) std::fill_n(scratch_.pixels.begin()+j*640,56,13);
    away::move_to(actor,28,54);
    actor.s[sprite::spr::kFlags] |= sprite::spr::kVisible;
    sprite::draw_sprite(scratch_,actor.s,*r.bank);
    const int size = portrait ? 55 : 50;
    for (int dy = 0; dy < h; ++dy)
      for (int dx = 0; dx < w; ++dx) {
        auto v = scratch_.pixels[(55-size+dy*size/h)*640+28-size/2+dx*size/w];
        if (v != 13) c.put(x+dx,y+dy,v);
      }
  };
  auto face = [&](int id,int x,int y,int size) {
    if (id == -1) { p.text(x,y+size/2-8,"+",size,true,true); return; }
    for (const auto* list : {&t.crew,&t.team})
      for (const auto& member : *list)
        if (member.id == id) { icon(member,x,y,size,size,true); return; }
  };
  const int slots = ultra ? 12 : 8, cols = ultra ? 2 : 4;
  const int excess = std::max(0,int(t.kit.size())-slots);
  kit_limit_ = (excess+cols-1)/cols*cols;
  kit_ = std::clamp(kit_,0,kit_limit_);
  if (!ultra) {
    for (int i = 0; i < 4; ++i) {
      int x = i < 2 ? 0 : 696, y = 47+(i%2)*110;
      face(who(i),x+1,y+4,54);
      p.fill(x+3,y+60,50,1,blue);
      bool over = button(x,y,56,83,Action::Pad,i);
      p.text(x,y+63,"0"+std::to_string(i+1),56,over || i==pad_,true);
    }
    // Continuous metal deck, with the full map and levers below the room.
    p.fill(0,289,752,134,r.room.background[430*640+180]);
    for (int x : {4,244,621}) {
      int width = x == 4 ? 238 : x == 244 ? 375 : 130;
      p.fill(x,295,width,124);
    }
    copy(c,source,50,295,367,119,248,298);
    copy(c,source,420,294,124,122,624,296);
    original(624,296,124,122,420,294);
  } else {
    draw_frame(c,art,2,0,157,414);
    draw_frame(c,art,807,0,157,414);
    p.text(12,15,"AWAY TEAM",137,false,true,true);
    p.fill(14,43,132,1,blue);
    for (int i = 0; i < 4; ++i) {
      int y = 51+88*i;
      face(who(i),16,y+12,54);
      bool over = button(9,y,142,83,Action::Pad,i);
      p.text(78,y+12,language::pack.get("PAD","panel")+" "+std::to_string(i+1),73,over || i==pad_);
      p.text(78,y+37,name(who(i)),73);
      p.fill(15,y+80,130,1,blue);
    }
    p.text(817,15,"EQUIPMENT",137,false,true,true);
    p.fill(820,43,131,1,blue);
    button(817,7,137,36,Action::Equipment);
    p.fill(163,289,640,125,r.room.background[430*640+180]);
    p.fill(208,292,550,122);
    copy(c,source,6,298,44,118,210,294);
    button(210,294,44,59,Action::Pad,pad_);
    copy(c,source,50,295,367,119,256,293);
    copy(c,source,420,294,124,122,631,292);
    original(631,292,124,122,420,294);
  }
  for (int i = 0; i < slots; ++i) {
    const int w = ultra ? 56 : 50, h = ultra ? (kit_limit_ ? 51 : 56) : 54;
    const int x = (ultra ? 829 : 9)+(i%cols)*w, y = (ultra ? 54 : 303)+(i/cols)*h;
    // The composite may already contain an item here. Start with the empty slot.
    if (r.room.background.size() >= 640*480)
      for (int j = 0; j < h; ++j)
        for (int k = 0; k < w; ++k) c.put(x+k,y+j,r.room.background[(421+j*55/h)*640+178+k*54/w]);
    if (kit_+i < int(t.kit.size())) icon(t.kit[kit_+i],x+(w-46)/2,y+(h-46)/2,46,46,false);
    button(x,y,w,h,Action::Equipment);
  }
  if (kit_limit_) for (int i : {0,1}) {
    int x = ultra ? 829+56*i : 211, y = ultra ? 362 : 303+i*54;
    int w = ultra ? 56 : 26, h = ultra ? 28 : 54;
    p.fill(x,y,w-1,h-1,r.room.background[430*640+180]);
    p.arrow(x+w/2,y+h/2-4,i,i ? kit_ < kit_limit_ : kit_ > 0);
    button(x,y,w,h,Action::Scroll,i ? 1 : -1);
  }

  if (popup_ == Popup::Crew) {
    buttons_.clear();
    int x = (c.width-552)/2, y = 32;
    draw_frame(c,art,x,y,552,221);
    p.text(x+16,y+13,"AWAY TEAM",146,false,false,true);
    p.text(x+336,y+13,"CLEAR PAD",120,button(x+322,y+6,126,30,Action::Clear));
    p.text(x+479,y+13,"DONE",60,true);
    for (int i = 0; i < 4; ++i) {
      int a = x+15+i*130;
      p.border(a,y+40,128,23);
      button(a,y+37,128,30,Action::Pad,i);
      p.text(a+6,y+43,"0"+std::to_string(i+1)+" "+name(who(i)),117,i==pad_);
    }
    int n = 0;
    for (int id = 0; id < 9; ++id) {
      int member = -1;
      for (int i = 0; i < 4; ++i) if (who(i)==id) member = i;
      if (member < 0 && std::none_of(t.crew.begin(),t.crew.end(),[&](auto item){return item.id == id;})) continue;
      int a = x+22+n%3*172, btm = y+73+n/3*46;
      ++n;
      face(id,a,btm,40);
      bool over = button(a,btm,167,42,Action::Crew,id);
      p.text(a+50,btm+1,name(id),114,over || member==pad_);
      if (member>=0) p.text(a+50,btm+20,language::pack.get("PAD","panel")+" 0"+std::to_string(member+1),101,true);
    }
  } else if (popup_ == Popup::Equipment) {
    buttons_.clear();
    const int x = (c.width-536)/2, y = 21;
    draw_frame(c,art,x,y,536,248);
    p.text(x+16,y+14,"SHIP'S EQUIPMENT",215,false,false,true);
    p.text(x+263,y+14,"AWAY KIT",144,false,false,true);
    p.text(x+464,y+14,"DONE",60,true);
    limit_ = std::max(0,int(std::max(t.kit.size(),t.equip.size()))-kRows);
    top_ = std::clamp(top_,0,limit_);
    for (int side : {0,1}) {
      const auto& list = side ? t.kit : t.equip;
      int a = x+16+side*246;
      for (int i = 0; i < kRows; ++i) {
        int yy = y+42+25*i;
        p.fill(a,yy,231,1,blue);
        if (top_+i >= int(list.size())) continue;
        int id = list[top_+i].id;
        bool over = button(a,yy,231,25,side ? Action::Return : Action::Take,id);
        p.text(a+4,yy+4,name(id),222,over);
      }
    }
    if (limit_) for (int i : {0,1}) {
      int yy = y+(i ? 178 : 42);
      button(x+494,yy,32,32,Action::Scroll,i ? 1 : -1);
      p.arrow(x+510,yy+12,i);
    }
    p.text(x+16,y+222,"Click an item to move it between lists.",500,true);
  }
}

}  // namespace afu::bridge
