// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/bridge/stations.h"
#include "afu/away/panel.h"
#include "afu/language.h"

namespace afu::bridge {
namespace {
constexpr int rows = 7;
std::string two(int i) { return (i < 10 ? "0" : "") + std::to_string(i); }

struct Rail {
  int x, start = 49, step, end, height, travel, y, limit;
  explicit Rail(const Stations& s) {
    x = s.view.ultra ? 939 : 187;
    step = s.view.ultra ? 33 : 53;
    end = start+step*rows;
    limit = std::max(0,int(s.films.size())-rows);
    height = std::max(18,(end-start-50)*rows/(rows+limit));
    travel = end-start-50-height;
    y = start+25+(limit ? s.first*travel/limit : 0);
  }
};
}  // namespace

void Stations::configure(Name name, const sprite::Layout& l) {
  if (l.pad < sprite::Layout::kControlsPad) name = None;
  bool u = l.pad >= 200;
  if (name != active || u != view.ultra) {
    slices_.clear();
    entry_ = grab_ = -1;
    text_top_ = 0;
  }
  active = name;
  if (name == None) view = {};
  else if (!u) view = sprite::ShipView::panel(l,854,480);
  else if (name == Engineering) view = sprite::ShipView::panel(l,896,384);
  else if (name == Holodeck || name == Astrogation) view = sprite::ShipView::panel(l,966,414);
  else view = sprite::ShipView::panel(l,1120,480);
}

Stations::Point Stations::map(Point p) const {
  for (auto i = slices_.rbegin(); i != slices_.rend(); ++i) {
    int x = p.x-i->x, y = p.y-i->y;
    if (x >= 0 && y >= 0 && x < i->w && y < i->h)
      return {i->sx + x*i->sw/i->w,i->sy + y*i->sh/i->h};
  }
  return {-1,-1};
}

bool Stations::film_scroll(int n) {
  int old = first;
  first = std::clamp(first+n,0,std::max(0,int(films.size())-rows));
  return old != first;
}

void Stations::choose(int index) {
  selected = std::clamp(index,0,std::max(0,int(films.size())-1));
  first = std::clamp(first,std::max(0,selected-rows+1),selected);
  film_scroll(0);
}

int Stations::film_press(Point p) {
  const Rail bar(*this);
  if (p.x >= bar.x-11 && p.x <= bar.x+11 && bar.limit && p.y >= bar.start && p.y < bar.end) {
    if (p.y < bar.start+25) film_scroll(-1);
    else if (p.y >= bar.end-25) film_scroll(1);
    else if (p.y < bar.y) film_scroll(-rows);
    else if (p.y >= bar.y+bar.height) film_scroll(rows);
    else grab_ = p.y-bar.y;
    return -2;
  }
  const int x = view.ultra ? 640 : 0;
  if (p.x >= x+10 && p.x < bar.x-(bar.limit ? 11 : -15) && p.y >= bar.start && p.y < bar.end) {
    int i = first+(p.y-bar.start)/bar.step;
    if (i < int(films.size())) { choose(i); return -2; }
  }
  const int play = view.ultra ? 668 : 703, y = view.ultra ? 360 : 383;
  if (p.x >= play && p.x < play+119 && p.y >= y && p.y < y+40 && !films.empty()) return selected;
  return -1;
}

void Stations::film_move(Point p) {
  if (grab_ < 0 || p.y < 0) return;
  Rail bar(*this);
  const int pos = p.y-grab_-bar.start-25;
  if (bar.travel > 0) film_scroll((pos*bar.limit+bar.travel/2)/bar.travel-first);
}

int Stations::root_row(Point p) const {
  if (!branch || p.x < 12 || p.x >= 171 || p.y < 53 || p.y >= 398) return -1;
  return (p.y-53)/23;
}

bool Stations::scroll_text(int step) {
  const int before = text_top_;
  text_top_ = std::clamp(text_top_+step,0,text_limit_);
  return before != text_top_;
}

struct Deck {
  Stations& s;
  sprite::Layers& layers;
  sprite::Canvas& c;
  const sprite::Canvas& src;
  const away::SpeechArt& art;
  const Font& lit;
  const Font& title;
  int w, h;
  bool ultra;
  void box(int x,int y,int width,int height,int col = 128) {
    for (int j = y; j < y+height; ++j)
      for (int i = x; i < x+width; ++i) c.put(i,j,std::uint8_t(col));
  }
  void label(int x,int y,std::string t,int width,bool white=false,bool centre=false,bool head=false) {
    const auto& font = head ? title : white ? lit : art.font;
    t = language::pack.get(t,"panel");
    while (!t.empty() && away::text_width(font,t)>width) pop_letter(t);
    if (centre) x += (width-away::text_width(font,t))/2;
    away::draw_text(c,font,x,y,t);
  }
  void slice(int sx,int sy,int sw,int sh,int x,int y,int dw=0,int dh=0,bool input=true) {
    if (!dw) dw=sw;
    if (!dh) dh=sh;
    if (input) s.slices_.push_back({sx,sy,sw,sh,x,y,dw,dh});
    for (int j=0;j<dh;++j) {
      auto* from = src.pixels.data()+(sy+j*sh/dh)*640+sx;
      auto* to = c.pixels.data()+(y+j)*w+x;
      if (dw == sw) std::copy_n(from,sw,to);
      else for (int i=0;i<dw;++i) to[i]=from[i*sw/dw];
    }
  }
  void scene(int sx,int sy,int sw,int sh,int x,int y,int dw,int dh) {
    slice(sx,sy,sw,sh,x,y,dw,dh);
    layers.scenes.push_back(s.slices_.back());
  }
  void heading(int x,int y,int width,std::string name) {
    name = language::pack.get(name,"panel");
    for(int j=0;j<=9;++j) {
      constexpr int edge[]={0,0,0,0,1,1,2,3,4,6};
      int a=edge[j];
      box(x+a,y+9-j,width-2*a,1,0xac);
      box(x+a,y+9+j,width-2*a,1,0xac);
    }
    int n=away::text_width(title,name)+8;
    box(x+(width-n)/2,y,n,19);
    label(x,y,name,width,false,true,true);
  }
  void holodeck() {
    const int grid = ultra ? 0 : 214, x = ultra ? 640 : 0, side = w-640;
    slice(0,0,640,364,grid,0,0,0,false);
    box(x,0,side,h,src.pixels[388*640+542]);
    if (!ultra) slice(0,364,640,116,grid,364);
    else {
      box(0,364,640,50,src.pixels[388*640+542]);
      slice(489,430,119,40,819,360);
      slice(617,368,14,110,952,326,14,88,false);
      away::draw_frame(c,art,16,368,611,42);
    }
    away::draw_frame(c,art,x+4,4,side-8,ultra?320:h-8);
    heading(x+14,19,side-28,"PROGRAMS");
    const Rail bar(s);
    int width = side-(bar.limit?55:37);
    for(int j=0;j<rows && j+s.first<int(s.films.size());++j) {
      int i=s.first+j,y=bar.start+j*bar.step;
      box(x+16,y,width+1,1,i==s.selected?0x90:0xac);
      auto lines=away::wrap_words(art.font,s.films[i],width);
      int ty=y+(bar.step-int(lines.size())*18)/2+2;
      for (const auto& line : lines) { label(x+18,ty,line,width,i==s.selected);ty+=18; }
    }
    if (bar.limit) {
      int a=bar.x;
      box(a-2,bar.start+25,5,bar.end-bar.start-50,0xac);
      box(a-4,bar.y,9,bar.height,0xac);
      box(a-4,bar.y,1,bar.height,0x90);
      for(int j=-1;j<=1;++j) box(a-2,bar.y+bar.height/2+j*4,5,1,128);
      for (int d : {-1,1}) {
        bool on=d>0 ? s.first<bar.limit : s.first>0;
        int y=d>0 ? bar.end-12 : bar.start+12;
        for(int j=0;j<8;++j) box(a-j,y+d*(4-j),2*j+1,1,on?0x90:0xac);
      }
      box(x+16,bar.end,width,1,0xac);
      label(x,bar.end+(ultra?8:13),two(s.first+1)+" - "+two(s.first+rows)+" / "+two(int(s.films.size())),side,false,true);
    }
    int play=ultra?668:703,py=ultra?360:383;
    slice(489,430,119,40,play,py,0,0,false);
    const auto metal=src.pixels[445*640+502];
    box(play+18,py+8,83,24,metal);
    label(play,py+10,"PLAY",119,false,true,true);
    for(int j=py+9;j<py+30;++j) for(int i=play+19;i<play+100;++i) {
      auto v=c.pixels[j*w+i];
      if (v!=metal) c.put(i,j,v==128?metal:128);
    }
    if (s.films.empty()) { label(x+20,70,"No programs",width);return; }
    int ax=ultra?34:253,ay=ultra?381:418;
    label(ax,ay,language::pack.get("PROGRAM","panel")+" "+two(s.selected+1),111);
    label(ax+116,ay,s.films[s.selected],ultra?450:277,true,true);
  }
  void engineering(int page) {
    auto shown=[](const char* t) { return language::pack.get(t,"engineering"); };
    if (ultra) {
      slice(0,0,640,365,0,10);
      box(646,0,250,h,src.pixels[397*640+269]);
      slice(616,373,19,99,881,0,15,h,false);
      slice(0,384,252,96,644,29);
      slice(296,388,151,73,689,163);
      slice(489,388,124,73,701,285);
      return;
    }
    slice(0,0,367,218,0,0);
    slice(367,0,244,24,367,0,458,24);
    slice(611,0,29,24,825,0);
    auto pair=[&](int y,int height) {
      slice(367,y,4,height,367,y);
      slice(371,y,120,height,371,y,222,height);
      slice(491,y,19,height,593,y);
      slice(510,y,120,height,612,y,232,height);
      slice(630,y,10,height,844,y);
    };
    pair(24,194);
    box(367,32,471,23);
    label(370,37,shown("Repair"),200);label(611,37,shown("Power"),200);
    if (!page) {
      slice(0,218,317,147,0,218);
      for(int i=0;i<2;++i) {
        int sx=i?507:317,x=i?614:317;
        slice(sx,218,4,147,x,218);
        slice(sx+4,218,120,147,x+4,218,227,147);
        slice(sx+124,218,i?9:66,147,x+231,218);
        box(x,242,226,22);label(x,246,shown("Repair"),220);
        box(x,299,226,24);label(x,304,shown("Reactor Output"),220);
      }
      box(255,218,579,21);
      label(258,223,shown("Matter/Antimatter Reactor"),285);label(556,223,shown("Fusion Reactors"),270);
    } else {
      slice(0,218,367,147,0,218);
      pair(218,147);
      if (page==1) {
        box(367,245,471,31);label(370,257,shown("Repair"),207);label(611,257,shown("Loaded"),200);
        for(int y : {279,306}) {
          box(610,y,221,20);
          for(int j=0;j<10;++j) slice(511+10*j,y,10,20,612+j*22,y);
        }
      }
    }
    slice(274,367,12,113,0,367,w,113,false);
    slice(0,367,253,113,0,367);
    slice(295,387,151,74,415,387);
    slice(480,367,160,113,w-160,367);
  }
  void library(Computer& db) {
    const bool branch=ultra && db.rows[1].shown && !db.rows[1].child;
    if (branch!=s.branch) s.entry_=-1;
    s.branch=branch;
    int m=branch?175:0, x=m+200, width=w-x-26;
    slice(0,0,425,24,0,0,w-215,24,false);
    slice(425,0,215,24,w-215,0);
    slice(0,26,196,454,m,26);
    slice(196,29,40,24,m+196,29,w-m-196,24,false);
    slice(196,358,118,122,m+196,358);
    slice(304,358,6,122,m+314,358,w-m-639,122,false);
    slice(315,358,325,122,w-325,358);
    if (branch && !db.lib.nodes.empty()) {
      // The first column already carries the root. Move each submenu up
      // one row with its original selection, not just the visible captions.
      slice(0,76,175,322,m,53);
      box(m,375,168,24);
      box(m+14,375,154,1,0xac);
      box(m+14,375,1,24,0xac);
      s.slices_.push_back({0,0,1,1,m,375,168,24});
      // Keep the primary core available alongside the current branch.
      slice(0,26,174,374,0,26,0,0,false);
      box(0,46,174,354);
      auto row=[&](int n,int id,bool active) {
        int y=53+23*n;
        auto text=db.lib.nodes[id].name;
        for(char& ch:text) if(ch>='a' && ch<='z') ch-=32;
        box(14,y,155,1,0xac);
        if (active) box(4,y,10,23,0xac);
        label(21,y+4,text,145,!active);
      };
      row(0,0,db.selected==0);
      int n=1;
      for(int id:db.lib.nodes[0].children) {
        if(db.lib.nodes[id].flags&1) continue;
        if(n>=15) break;
        row(n++,id,db.rows[1].entry==id&&!db.rows[1].child);
      }
      for(;n<=15;++n) box(14,53+23*n,155,1,0xac);
      box(14,53,1,347,0xac);box(168,53,1,347,0xac);
      slice(14,400,35,80,14,400,155,80,false);
    }
    if (db.shown<0 || db.shown>=int(db.lib.nodes.size())) return;
    const auto& node=db.lib.nodes[db.shown];
    int y=62;
    for(const auto& line:db.heading) {label(x,y,line,width,false,true);y+=17;}
    if ((node.flags&2)&&node.picture) {
      away::blit(c,*node.picture,x+(width-int(node.picture->width))/2,y+10);
      y+=node.picture->height+20;
    } else y+=17;
    if(s.entry_!=db.shown) {
      s.entry_=db.shown;
      s.text_top_=0;
      std::string text=node.text;
      std::replace(text.begin(),text.end(),'\r','\n');
      s.lines_=away::wrap_words(art.font,text,width);
    }
    s.text_limit_=std::max(0,int(s.lines_.size())-std::max(1,(358-y)/17));
    s.scroll_text(0);
    for(int i=s.text_top_;i<int(s.lines_.size())&&y<=341;++i,y+=17)
      label(x,y,s.lines_[i],width);
    // Both the wheel and the physical rocker scroll the reflowed article.
    for(int d : {-1,1}) {
      bool on=d<0 ? s.text_top_>0 : s.text_top_<s.text_limit_;
      if(on) for(int i=0;i<7;++i) box(m+246-i,440+d*(16-i),1+2*i,1,0x90);
    }
  }

  void astro(int mode) {
    const int left=ultra?182:0, right=w-252, span=right-left;
    const int shift=ultra?24:0;
    // Leave course, display and info at their native dimensions. Never split
    // a chart from its own selection or scale the planet into an ellipse.
    slice(388,0,252,365,right,0);
    slice(0,0,10,365,left,0,10,365+shift*2);
    slice(10,0,378,19,left+10,0);
    int x=left+(span-378)/2;
    if(mode==2) {
      // The star sits at the chart's left edge, its sister at the right one. The planets, their
      // moons, letters and the selection's mark stay in one piece: with planets in the sister's
      // place, that whole side moves to the right edge together with the picture below.
      const int move=s.sister && s.crowded ? right-388 : x-10;
      const int last=s.sister && !s.crowded ? 350 : 388;
      struct Band { int y,h,star; };
      for(const Band& b : {Band{19,108,38},Band{127,37,48}}) {  // the star's magnitude is wider than the star
        slice(10,b.y,b.star-10,b.h,left+10,b.y+shift);
        slice(b.star,b.y,last-b.star,b.h,b.star+move,b.y+shift);
        if (last<388) slice(last,b.y,388-last,b.h,right-388+last,b.y+shift);
      }
      slice(38,76,1,1,left+38,76+shift,move-left,1,false);  // the planets' line goes on to the star
      slice(10,164,378,201,10+move,164+shift);
      // Only the planet and its air come from the graphics card: a wider part would bring the
      // chart's frame along, blended in by the upscaling, and cover the ultrawide position display.
      scene(130,164,140,140,130+move,164+shift,140,140);
    } else {
      if (mode==3) {
        // The GPU can reproject the sector to the wider field at native
        // symbol size. The inverse mapping still picks the original stars.
        scene(10,19,378,323,left+10,19+shift,span-10,323);
        layers.scenes.back().sw=span-10;
      } else scene(10,19,378,323,x,19+shift,378,323);
      slice(10,342,184,23,left+10,342+2*shift);
      slice(194,342,194,23,right-194,342+2*shift);
    }
    // Fill unused chart margins with a continuation of the drag area.
    s.slices_.insert(s.slices_.begin(),{10,19,374,320,left+10,19,span-14,323+shift*2});
    auto metal=src.pixels[384*640+115];
    if (!ultra) {
      box(0,367,w,113,metal);
      slice(0,367,116,113,0,367);
      slice(181,367,115,113,327,367);
      slice(300,367,182,113,477,367);
      slice(484,367,156,113,w-156,367);
    } else {
      box(0,0,left,h,metal);
      slice(4,369,108,108,36,7);
      slice(182,369,113,109,34,236);
      // Keep the complete 365-line info panel when the course page is open.
      // Engineering sits under the controls, Bridge and Computer under info.
      box(right,365,252,49,metal);
      slice(490,374,120,33,right+4,373);
      slice(490,406,120,33,right+128,373);
      slice(490,438,120,34,31,366);
      int middle=left+span/2;
      slice(305,402,93,41,middle-52,369);
      for(int i=0;i<9;++i) slice(313-i,402,1,41,middle+41+i,369);
    }
    const char* names[]={"GALAXY","SECTOR","SYSTEM"};
    if (mode==3) mode=1;
    for(int i=0;i<3;++i) {
      int a=ultra?8:145, y=ultra?123+36*i:374+33*i;
      slice(121,374+33*i,55,33,a,y);
      box(a+56,y+1,110,30,mode==i?0x90:128);
      box(a+57,y+2,108,28);
      label(a+57,y+8,names[i],108,i==mode,true);
      s.slices_.push_back({144,388+32*i,1,1,a,y,166,33});
    }
  }

  void tactical(int page) {
    bool full=(page&8)!=0, conn=(page&7)==3;
    bool sides=ultra&&conn;
    int left=sides?161:0, right=sides?w-180:w, bottom=sides?h:295;
    int a=full?left:left+318, vw=right-a;
    if(!full) {
      heading(left,0,302,"TACTICAL");
      slice(0,21,301,274,left,sides?95:21);
      slice(303,21,14,224,left+303,21,14,bottom-22);
      if(sides) label(left,427,"RELATIVE POSITION",301,false,true,true);
    }
    heading(a,0,vw-123,full?"TACTICAL   /   VIEW":"VIEW");
    heading(right-120,0,120,full?"SPLIT":"FULL");
    s.slices_.push_back({400,9,1,1,a,0,vw-122,20});
    s.slices_.push_back({550,9,1,1,right-122,0,122,20});
    int vh=bottom-24-(full?0:49);
    int sw=full?640:320,sh=full?276:220,sx=full?0:319,sy=full?19:23;
    // Use one scale for both axes to preserve projected shapes and targeting.
    int dw=std::min(vw,vh*sw/sh),dh=dw*sh/sw;
    // (full: the view sits on the panel's bottom edge, so the game's fire buttons there stay at the bottom;
    // the card fills the panel above it with the battle)
    int ox=a+(vw-dw)/2,oy=full?22+vh-dh:22+(vh-dh)/2;
    scene(sx,sy,sw,sh,ox,oy,dw,dh);
    // the card draws the battle over the whole panel (no bands above and below)
    layers.scenes.back().ax=a,layers.scenes.back().ay=22,layers.scenes.back().aw=vw,layers.scenes.back().ah=vh;
    box(a,22+vh,vw,2,0xac);
    if(!full) {
      int y=26+vh,b=(vw-84)/2;
      slice(318,250,119,44,a,y,b,44);
      slice(437,250,83,44,a+b,y);
      slice(520,250,119,44,a+b+83,y,vw-b-83,44);
      for(int i=0;i<2;++i) {
        int xx=i?a+b+83:a;
        box(xx+10,y+2,b-20,24,0xac);
        box(xx+(b-107)/2,y+3,107,22);
        label(xx,y+5,i?"TORPEDOES":"PHASERS",b,false,true,true);
      }
    }
    if(sides) {
      // left: SYSTEMS, CONN, and the alert status under CONN (moved up a little to make room for it)
      heading(0,0,154,"SYSTEMS");
      slice(0,297,119,183,17,26);
      heading(0,214,154,"CONN");
      slice(127,304,148,171,3,240);
      label(0,417,"ALERT STATUS:",154,false,true);
      slice(279,336,196,35,3,434,148,35,false);  // the five lights and their frame, to the column's width
      int r=right+5;
      // (the right panel's grey, which the DELEGATE and BRIDGE / ENGINEERING pieces sit on; 486,381 was the
      // darker seam at the panel's edge, so the pieces showed as lighter boxes)
      // (as narrow as its widest piece, DELEGATE's 155, allows: the rest of the width goes to the view)
      const int gw=w-11-r;
      box(r,0,gw,h,src.pixels[387*640+600]);
      slice(617,300,19,173,w-11,0,11,h,false);
      slice(492,303,120,66,r+(gw-120)/2,14);
      slice(294,388,155,74,r+(gw-155)/2,190);
      slice(490,387,121,76,r+(gw-121)/2,375);
    } else if(conn) {
      slice(0,297,278,183,0,297);
      slice(477,297,163,183,w-163,297);
      int width=w-441;
      slice(278,297,199,183,278,297,width,183);
      box(282,307,width-9,28);
      label(278,314,"ALERT STATUS:",width,false,true);
      box(286,381,width-22,86,src.pixels[381*640+290]);
      slice(294,388,155,74,278+(width-155)/2,388);
    } else {
      // Other system pages own the entire central bank of controls.
      int mid=(w-364)/2;
      slice(0,297,119,183,0,297);
      slice(119,297,364,183,mid,297);
      slice(483,297,157,183,w-157,297);
    }
  }
};

void Stations::draw(sprite::Layers& layers,const sprite::Canvas& src,const away::SpeechArt& art,
                    const Font& lit,const Font& title,int page,Computer& computer) {
  if(!view) return;
  layers.ship=view;
  layers.scenes.clear();
  std::fill(layers.ui.begin(),layers.ui.end(),0);
  slices_.clear();
  auto& c=layers.sides;
  c.width=view.cols;
  c.height=view.rows;
  c.clip_right=c.width-1;
  c.clip_bottom=c.height-1;
  c.pixels.assign(c.width*c.height,128);
  Deck d{*this,layers,c,src,art,lit,title,c.width,c.height,view.ultra};
  switch(active) {
    case Engineering: d.engineering(page);break;
    case Astrogation: d.astro(page);break;
    case Holodeck: d.holodeck();break;
    case LibraryView: d.library(computer);break;
    case Tactical: d.tactical(page);break;
    default: break;
  }
}
}  // namespace afu::bridge
