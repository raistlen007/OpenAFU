// Building an away-team screen from the game files (newobj/screen.cpp, 0xa1c49 for the objects).
#pragma once
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "afu/away/room.h"
#include "afu/palette.h"

namespace afu::away {

// The crew's object ids are their sprite numbers in sprite.lst.
enum Crew { kPicard = 0, kRiker = 1, kData = 2, kTroi = 3, kWorf = 4, kCrusher = 5, kLaForge = 6 };
struct CrewSpot { int who; int x, y; };

struct LoadedRoom {
  Room room;
  std::unique_ptr<SpriteBank> bank;
  FullPalette palette;              // the background's local half + standard.pal
  std::vector<std::string> sprite_names;
  std::vector<std::string> log;     // what was placed (for tools)
  std::vector<std::filesystem::path> folders;  // where the game files are
  std::map<std::int32_t, std::string> icons;  // icon.map: object id -> sprite file (heads, carried items)
};

// The sprite for an object's icon or talking head (0x1cb23: icon.map, else "deficon.spr").
std::string icon_file(const LoadedRoom& r, std::int32_t id);

// Where the game's files come from when they are not in folders: the player's copy as found by the
// program (a folder, CD drive or CD image, read in place). When set, it is used for every file that
// the folders don't have.
using GameFileSource = std::function<std::optional<std::vector<std::uint8_t>>(const std::string& name)>;
void set_game_file_source(GameFileSource source);
// The last few names asked for that the game copy does not have, for the log when something cannot be loaded.
// (Alone they are no fault: many files are only tried.)
std::string missing_game_files();

// Finds a file by name in the folders (any letter case), else in the game file source.
std::optional<std::vector<std::uint8_t>> find_game_file(const std::vector<std::filesystem::path>& folders, const std::string& name);
// Where that file is (any letter case; folders holding sttng.zip first, as the original takes a loose file
// before the archive's copy, then the rest in order); the folders are listed once.
std::optional<std::filesystem::path> locate_game_file(const std::vector<std::filesystem::path>& folders, const std::string& name);

// Loads world/screen: background sbWWWSSS.scr, regions stWWWSSS.scr, the active objects of wWWSSobj.bst
// with their sprites, and the away team at the given spots. `active`: object ids to treat as active
// (empty: the objects' own flags). objects=false: leave them out (the script system sets them up). nullopt if the background is missing.
// `bank`: the session's sprite files, taken over (only when the screen loads) so that sprites made from them
// outside the room (the panel's portrait and items, a speaker's head) stay valid, as the original's pointers do.
std::optional<LoadedRoom> load_room(const std::vector<std::filesystem::path>& folders, int world, int screen,
                                    const std::vector<CrewSpot>& crew, const std::vector<std::int32_t>& active = {}, bool objects = true,
                                    std::unique_ptr<SpriteBank>* bank = nullptr);

// A ship room (bridge.rm, transp.rm, viewscr.rm, holodeck.rm: 0x1499c): its palette half and picture,
// sprite.lst and icon.map; no walk regions or objects.
std::optional<LoadedRoom> load_ship_room(const std::vector<std::filesystem::path>& folders, const std::string& rm);

// Adds a crew member standing at (x, y) (size from the region there, standing animation 0x4e).
void add_crew(LoadedRoom& r, int who, int x, int y);

}  // namespace afu::away
