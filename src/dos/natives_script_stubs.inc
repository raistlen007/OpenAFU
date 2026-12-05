// Generated from afu/script/results.h: ResultHost services not connected yet; each leaves the call to the original.
// NOLINTBEGIN
  bool world_flag0() override { throw NotHandled{"world_flag0"}; }
  std::int32_t world_field8() override { throw NotHandled{"world_field8"}; }
  std::int32_t now() override { throw NotHandled{"now"}; }
  void f3fa61(int kind, std::int32_t x, std::int32_t y, std::int32_t& out_field_c4, std::int32_t& out_value) override { throw NotHandled{"f3fa61"}; }
  void f24749(std::uint32_t sprite, std::int32_t value) override { throw NotHandled{"f24749"}; }
  void sprite_move(std::uint32_t sprite, std::int32_t x, std::int32_t y) override { throw NotHandled{"sprite_move"}; }
  void f124b8(std::uint32_t sprite, std::int32_t value) override { throw NotHandled{"f124b8"}; }
  void set_time(std::int32_t value) override { throw NotHandled{"set_time"}; }
  void set_global_210350(std::int32_t v) override { throw NotHandled{"set_global_210350"}; }
  void set_global_210354(std::int32_t v) override { throw NotHandled{"set_global_210354"}; }
  void queue_travel(std::int32_t id, std::int32_t start_time, std::int32_t duration, const std::int32_t from[3], const std::int32_t to[3]) override { throw NotHandled{"queue_travel"}; }
  void object_get(Object& o) override { throw NotHandled{"object_get"}; }
  void object_drop(Object& o) override { throw NotHandled{"object_drop"}; }
  void object_activate(Object& o) override { throw NotHandled{"object_activate"}; }
  void object_deactivate(Object& o) override { throw NotHandled{"object_deactivate"}; }
  void execute(Object* self, int event, std::int32_t a, std::int32_t b, std::int32_t x, std::int32_t y) override { throw NotHandled{"execute"}; }
  void f56c2(Object& o) override { throw NotHandled{"f56c2"}; }
  void f56a3() override { throw NotHandled{"f56a3"}; }
  void f570c(Object& o) override { throw NotHandled{"f570c"}; }
  void f57ad(Object& o) override { throw NotHandled{"f57ad"}; }
  bool timed_contains(Object& o) override { throw NotHandled{"timed_contains"}; }
  void timed_add(Object& o) override { throw NotHandled{"timed_add"}; }
  void timed_remove(Object& o) override { throw NotHandled{"timed_remove"}; }
  void f5fcf2() override { throw NotHandled{"f5fcf2"}; }
  void f24090(std::uint32_t sprite) override { throw NotHandled{"f24090"}; }
  void f20d30(std::uint32_t sprite) override { throw NotHandled{"f20d30"}; }
  void f24492(std::uint32_t sprite, std::int32_t value) override { throw NotHandled{"f24492"}; }
  void wait_for_sprite(std::uint32_t sprite, std::int32_t value) override { throw NotHandled{"wait_for_sprite"}; }
  void talk(std::int32_t world, Object& self, std::int32_t speaker, const char* text, std::int32_t a, std::int32_t b, std::int32_t c) override { throw NotHandled{"talk"}; }
  void faaf8e(std::int32_t who, Object& o) override { throw NotHandled{"faaf8e"}; }
  void fabe6a(Object& o) override { throw NotHandled{"fabe6a"}; }
  Object* object_from_sprite(std::uint32_t sprite) override { throw NotHandled{"object_from_sprite"}; }
  std::vector<Object*> away_team() override { throw NotHandled{"away_team"}; }
  std::vector<Object*> room_objects() override { throw NotHandled{"room_objects"}; }
  std::int32_t current_sector() override { throw NotHandled{"current_sector"}; }
  std::uint32_t rand_b1b57() override { throw NotHandled{"rand_b1b57"}; }
  std::int32_t f275d0(std::uint32_t sprite) override { throw NotHandled{"f275d0"}; }
  void damage(Object& o, std::int32_t slot, std::int8_t amount) override { throw NotHandled{"damage"}; }
  void fab55e(Object* self, Object& target) override { throw NotHandled{"fab55e"}; }
  void fa5415(Object& o) override { throw NotHandled{"fa5415"}; }
  void fa52f8(Object& o, int flag) override { throw NotHandled{"fa52f8"}; }
  void fa7eac(Object& o) override { throw NotHandled{"fa7eac"}; }
  std::int32_t fad7e4(std::int32_t id) override { throw NotHandled{"fad7e4"}; }
  void fad1a8(std::int32_t id) override { throw NotHandled{"fad1a8"}; }
  void fad301(Object& o, std::int32_t screen) override { throw NotHandled{"fad301"}; }
  void f62be4(const std::vector<std::uint32_t>& sprites, int a, int b) override { throw NotHandled{"f62be4"}; }
  void f23940(int a, int b) override { throw NotHandled{"f23940"}; }
  void f3f7b5(std::int32_t screen, std::int32_t entrance, std::int32_t index, std::int32_t& x, std::int32_t& y) override { throw NotHandled{"f3f7b5"}; }
  void remove_from_away_team(Object& o) override { throw NotHandled{"remove_from_away_team"}; }
  void remove_from_room(Object& o) override { throw NotHandled{"remove_from_room"}; }
  void remove_from_list_a4(Object& o) override { throw NotHandled{"remove_from_list_a4"}; }
  void remove_from_list_74(Object& o) override { throw NotHandled{"remove_from_list_74"}; }
  void dispose_sprite(std::uint32_t sprite) override { throw NotHandled{"dispose_sprite"}; }
  std::int32_t leader_id() override { throw NotHandled{"leader_id"}; }
  std::array<std::uint8_t, 36>* screen_info(std::int32_t id) override { throw NotHandled{"screen_info"}; }
  void f3c405(Object& o, std::int16_t x, std::int16_t y) override { throw NotHandled{"f3c405"}; }
  void wait_game_ticks(std::int32_t ticks) override { throw NotHandled{"wait_game_ticks"}; }
  void f24d94(std::uint32_t sprite) override { throw NotHandled{"f24d94"}; }
  void f3b38c(std::int32_t a, std::int32_t b) override { throw NotHandled{"f3b38c"}; }
  void f3ccc4(std::int32_t a, std::int32_t b) override { throw NotHandled{"f3ccc4"}; }
  void fad435(std::span<std::uint8_t> info) override { throw NotHandled{"fad435"}; }
  void fad6d4(std::span<std::uint8_t> info) override { throw NotHandled{"fad6d4"}; }
  void set_global_2114dc(std::int32_t v) override { throw NotHandled{"set_global_2114dc"}; }
  void f3ff40(std::int32_t v) override { throw NotHandled{"f3ff40"}; }
  void f3ff6e(std::int32_t v) override { throw NotHandled{"f3ff6e"}; }
  void f24b72(std::uint32_t sprite, std::uint32_t slot, std::span<std::uint8_t> path_data) override { throw NotHandled{"f24b72"}; }
  void start_conversation(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d, std::int8_t e) override { throw NotHandled{"start_conversation"}; }
  std::int32_t global_i32(std::uint32_t address) override { throw NotHandled{"global_i32"}; }
  void f19ec1(std::int32_t v) override { throw NotHandled{"f19ec1"}; }
  void f148f8() override { throw NotHandled{"f148f8"}; }
  void f345ba(std::int32_t a, std::int32_t b, std::int32_t c, std::int32_t d) override { throw NotHandled{"f345ba"}; }
  void f14964() override { throw NotHandled{"f14964"}; }
  void f23b58(std::int32_t v) override { throw NotHandled{"f23b58"}; }
  void set_flag_21066c() override { throw NotHandled{"set_flag_21066c"}; }
  void f505e4(std::int32_t v) override { throw NotHandled{"f505e4"}; }
  void f628e0(std::int32_t v) override { throw NotHandled{"f628e0"}; }
  void f76c9() override { throw NotHandled{"f76c9"}; }
  void f6ed42(std::int32_t a, std::int32_t b, std::int32_t c) override { throw NotHandled{"f6ed42"}; }
  void f70173() override { throw NotHandled{"f70173"}; }
  void f5732a(std::int32_t g, std::int32_t idx) override { throw NotHandled{"f5732a"}; }
  void f572f8(std::int32_t g, std::int32_t idx) override { throw NotHandled{"f572f8"}; }
  void f572c9(std::int32_t g, std::int32_t idx) override { throw NotHandled{"f572c9"}; }
  std::span<std::uint8_t> comm_globals() override { throw NotHandled{"comm_globals"}; }
  void fb09df(const char* name, std::int32_t& a, std::int32_t& b) override { throw NotHandled{"fb09df"}; }
  void f659b0() override { throw NotHandled{"f659b0"}; }
  std::int16_t choice_dialog(std::int32_t a, std::int32_t b, const char* title, const char* option0, const char* option1, std::int32_t c) override { throw NotHandled{"choice_dialog"}; }
  void f1be4d_after_choice() override { throw NotHandled{"f1be4d_after_choice"}; }
  bool list_contains(std::size_t list, Object& o) override { throw NotHandled{"list_contains"}; }
  void list_remove(std::size_t list, Object& o) override { throw NotHandled{"list_remove"}; }
  void list_push_front(std::size_t list, Object& o) override { throw NotHandled{"list_push_front"}; }
  void list_append(std::size_t list, Object& o) override { throw NotHandled{"list_append"}; }
  void f3986f(std::int32_t id) override { throw NotHandled{"f3986f"}; }
  void f39be9(std::int32_t id) override { throw NotHandled{"f39be9"}; }
  void queue_event(Object& o, int event) override { throw NotHandled{"queue_event"}; }
// NOLINTEND
