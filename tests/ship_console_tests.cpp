// SPDX-License-Identifier: GPL-3.0-or-later
#include "afu/bridge/ship_console.h"
#include "afu/bridge/stations.h"
#include "afu/away/speech.h"
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
  using namespace afu;
  using namespace afu::bridge;
  using sprite::Layout;
  using sprite::ShipView;
  CHECK(!ShipView::fit(Layout::fit(640,480),false));
  CHECK(!ShipView::fit(Layout::fit(1920,1080,false),true));
  auto layout = Layout::fit(1280,720);
  auto wide = ShipView::fit(layout,false);
  CHECK(wide.cols == 752 && wide.rows == 423 && wide.width == 1280 && !wide.ultra);
  CHECK(wide.locate(layout,320,240).x == 376);
  CHECK(wide.pixel(1280,719).x == -1);
  auto ultra = ShipView::fit(Layout::fit(3440,1440),false);
  CHECK(ultra.cols == 850 && ultra.rows == 364 && ultra.ultra);
  auto pads = ShipView::fit(Layout::fit(5120,1440),true);
  CHECK(pads.cols == 966 && pads.rows == 414 && pads.ultra);
  CHECK(pads.pixel(pads.left-1,0).x == -1 && pads.pixel(pads.left,0).x == 0);

  ShipConsole console;
  BridgeScreen b;
  Transporter t;
  away::LoadedRoom r;
  r.room.background.resize(640*480);
  away::SpeechArt art;
  art.dialog.resize(8);
  sprite::Layers layers;
  sprite::Canvas source;
  auto draw = [&] { console.draw(layers,source,r,art,art.font,nullptr,b,t,-1,{-1,-1},120); };
  auto click = [&](int x,int y) { return console.press({x,y},b,t,r); };
  b.records.resize(12);
  console.configure(wide,false);
  draw();
  CHECK(click(376,100).x == 320);
  CHECK(click(675,390).x == 539);
  click(150,410);
  CHECK(console.modal());
  draw();
  CHECK(console.scroll({200,150},20));
  draw();
  auto entry = click(200,330);
  CHECK(!console.modal() && b.list_offset == 9 && entry.y == 467);

  // Hover changes only the ink, even when the highlight font has different metrics.
  console.configure(ultra,false);
  r.bank = std::make_unique<away::SpriteBank>(r.folders);
  r.palette = {};
  Font title, lit;
  title.first = lit.first = 'A';
  title.type = lit.type = 1;
  title.height = 19;
  lit.height = 16;
  title.glyphs.assign(26,FontGlyph{2,std::vector<std::uint8_t>(38,172)});
  lit.glyphs.assign(26,FontGlyph{3,std::vector<std::uint8_t>(48,140)});
  for (bool viewer : {false,true}) {
    b.viewscreen = viewer;
    console.draw(layers,source,r,art,lit,&title,b,t,-1,{-1,-1},120);
    auto expected = layers.sides.pixels;
    int count = 0;
    for (int y = 291; y < 349; ++y)
      for (int x = 760; x < 839; ++x) {
        auto& ink = expected[y*ultra.cols+x];
        if (ink == 172) { ink = 140; ++count; }
      }
    CHECK(count == (viewer ? 6 : 10)*2*19);
    console.draw(layers,source,r,art,lit,&title,b,t,-1,{790,260},120);
    CHECK(layers.sides.pixels == expected);
  }
  b.viewscreen = false;

  t.open = true;
  t.mission = 6;  // crew can be moved without a live sprite bank
  t.crew = {{0},{1},{5}};
  t.equip = {{0x7000},{0x7004},{0x7005}};
  console.configure(wide,true);
  draw();
  CHECK(click(645,318).y == 316);
  click(20,80);
  CHECK(console.modal());
  draw();
  click(156,119);
  CHECK(t.pads[0].on == 0);
  transporter_assign(t,r,2,5);
  CHECK(t.kit.size() == 2 && t.team.size() == 2);
  transporter_assign(t,r,0,5);
  CHECK(t.pads[0].on == 5 && t.pads[2].on == 0 && t.kit.size() == 2);
  transporter_assign(t,r,0,-1);
  CHECK(t.kit.empty() && t.team.size() == 1 && t.team.front().id == 0);
  transporter_transfer(t,r,true,0x7005);
  CHECK(t.kit.size() == 1 && t.equip.size() == 2);
  t.energize_y = 1;
  transporter_transfer(t,r,false,0x7005);
  transporter_assign(t,r,2,1);
  CHECK(t.kit.size() == 1 && t.pads[2].on == 0);
  t.energize_y = -1;
  console.configure(pads,true);
  CHECK(!console.modal());
  draw();
  click(860,88);
  draw();
  click(500,71);
  CHECK(t.kit.empty() && t.equip.size() == 3);
  Stations s;
  Computer db;
  s.configure(Stations::Holodeck,Layout::fit(640,480));
  CHECK(!s.view);
  for (bool u : {false,true}) {
    auto l=Layout::fit(u?3440:1920,u?1440:1080);
    auto paint=[&](Stations::Name name,int page=0) {
      s.configure(name,l);
      s.draw(layers,source,art,art.font,art.font,page,db);
    };
    s.films.assign(27,"Film");
    s.choose(0);
    paint(Stations::Holodeck);
    CHECK(s.film_scroll(3) && s.first==3 && s.selected==0);
    CHECK(s.film_press({u?720:40,56})==-2 && s.selected==3);
    CHECK(s.film_press({u?680:716,u?380:395})==3);
    s.choose(26);
    CHECK(s.first==20 && !s.film_scroll(1));
    int x=u?939:187;
    s.film_press({x,u?236:380});
    s.film_move({x,52});
    s.release();
    CHECK(s.first==0 && s.selected==26);
    CHECK(s.map({u?844:742,u?375:446}).x>=484);
    s.films.resize(4);
    s.choose(0);
    CHECK(!s.film_scroll(1));
    for(int page=0;page<5;++page) {
      paint(Stations::Engineering,page);
      CHECK(s.map({194,30+(u?10:0)+35*page}).x==194);
      auto p=s.map({u?510:612,u?74:64});
      CHECK(p.x==510 && p.y==64);
    }
    paint(Stations::LibraryView);
    CHECK(s.map({s.view.cols-100,455}).x==540);
    for(int mode=0;mode<4;++mode) {
      paint(Stations::Astrogation,mode);
      for(int i=0;i<3;++i) {
        auto p=s.map({u?100:205,u?137+36*i:389+33*i});
        CHECK(p.x==144 && p.y==388+32*i);
      }
      CHECK(layers.scenes.size()==1);
    }
    // The system view: planets in the sister star's place are never cut in two.
    for(int kind=0;kind<4;++kind) {
      s.sister=(kind&1)!=0;
      s.crowded=(kind&2)!=0;
      paint(Stations::Astrogation,2);
      const int left=u?182:0,right=s.view.cols-252,y=76+(u?24:0);
      const int centred=left+(right-left-378)/2-10;
      const int move=kind==3?right-388:centred;
      CHECK(s.map({left+20,y}).x==20);
      CHECK(s.map({move+60,y}).x==60 && s.map({move+349,y}).x==349);
      CHECK(s.map({(kind==1?right-388:move)+351,y}).x==351);
      CHECK(s.map({left+45,y+70}).x==45);  // all of the star's magnitude
      CHECK(layers.scenes.front().x==move+130);
      CHECK(!u || layers.scenes.front().y+layers.scenes.front().h<=369);  // the ship's position stays free
    }
    s.sister=s.crowded=false;
    for(int page=0;page<6;++page) for(int full : {0,8}) {
      paint(Stations::Tactical,page|full);
      CHECK(layers.scenes.size()==1);
      auto scene=layers.scenes.front();
      auto p=s.map({scene.x+scene.w/2,scene.y+scene.h/2});
      CHECK(std::abs(p.x-(full?320:479))<=1);
    }
  }
  return 0;
}
