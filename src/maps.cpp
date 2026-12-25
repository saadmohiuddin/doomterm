#include "maps.hpp"

namespace doom {

bool LevelData::is_solid_for_movement(int x, int y) const {
    TileType t = tile_at(x, y);
    if (t == TileType::Empty) return false;
    if (t == TileType::Door || t == TileType::DoorBlue ||
        t == TileType::DoorRed || t == TileType::DoorYellow ||
        t == TileType::SecretWall) {
        const DoorState* d = find_door(x, y);
        return !d || d->open_amount < 0.72f;
    }
    return true;
}

bool LevelData::is_opaque_tile(int x, int y) const {
    TileType t = tile_at(x, y);
    if (t == TileType::Empty) return false;
    if (t == TileType::Door || t == TileType::DoorBlue ||
        t == TileType::DoorRed || t == TileType::DoorYellow ||
        t == TileType::SecretWall) {
        const DoorState* d = find_door(x, y);
        return !d || d->open_amount < 0.85f;
    }
    return true;
}

static Enemy make_enemy(EnemyKind kind, float x, float y) {
    Enemy e;
    e.kind = kind;
    e.pos = {x, y};
    switch (kind) {
        case EnemyKind::Zombieman:
            e.hp = e.max_hp = 30;
            e.radius = 0.30f;
            break;
        case EnemyKind::Imp:
            e.hp = e.max_hp = 55;
            e.radius = 0.32f;
            break;
        case EnemyKind::Pinky:
            e.hp = e.max_hp = 95;
            e.radius = 0.36f;
            break;
        case EnemyKind::Cacodemon:
            e.hp = e.max_hp = 135;
            e.radius = 0.38f;
            break;
    }
    return e;
}

static LevelData parse_level(const std::string& code, const std::string& name,
                             bool hell_theme, int par_seconds, float start_angle,
                             const std::vector<std::string>& rows) {
    LevelData lvl;
    lvl.code = code;
    lvl.name = name;
    lvl.hell_theme = hell_theme;
    lvl.par_seconds = par_seconds;
    lvl.player_angle = start_angle;
    lvl.height = static_cast<int>(rows.size());
    lvl.width = 0;
    for (const auto& r : rows) {
        if (static_cast<int>(r.size()) > lvl.width) lvl.width = static_cast<int>(r.size());
    }

    size_t n = static_cast<size_t>(lvl.width) * static_cast<size_t>(lvl.height);
    lvl.tiles.assign(n, TileType::Empty);
    lvl.floors.assign(n, FloorType::Tech);
    lvl.outdoor.assign(n, false);
    lvl.flicker.assign(n, false);
    lvl.hazard.assign(n, false);
    lvl.discovered.assign(n, false);

    for (int y = 0; y < lvl.height; ++y) {
        const std::string& row = rows[static_cast<size_t>(y)];
        for (int x = 0; x < lvl.width; ++x) {
            char ch = (x < static_cast<int>(row.size())) ? row[static_cast<size_t>(x)] : '#';
            size_t idx = static_cast<size_t>(y) * static_cast<size_t>(lvl.width) + static_cast<size_t>(x);
            float cx = x + 0.5f;
            float cy = y + 0.5f;

            switch (ch) {
                case '#': lvl.tiles[idx] = TileType::WallTech; break;
                case 'B': lvl.tiles[idx] = TileType::WallBrick; break;
                case 'C': lvl.tiles[idx] = TileType::WallComp; break;
                case 'M': lvl.tiles[idx] = TileType::WallMarble; break;
                case 'X': lvl.tiles[idx] = TileType::ExitWall; break;
                case 'S':
                    lvl.tiles[idx] = TileType::SecretWall;
                    lvl.doors.push_back({x, y, 0.0f, 0, 0.0f, true, 0});
                    break;
                case 'D':
                    lvl.tiles[idx] = TileType::Door;
                    lvl.doors.push_back({x, y, 0.0f, 0, 0.0f, false, 0});
                    break;
                case 'b':
                    lvl.tiles[idx] = TileType::DoorBlue;
                    lvl.doors.push_back({x, y, 0.0f, 0, 0.0f, false, 1});
                    break;
                case 'r':
                    lvl.tiles[idx] = TileType::DoorRed;
                    lvl.doors.push_back({x, y, 0.0f, 0, 0.0f, false, 2});
                    break;
                case 'y':
                    lvl.tiles[idx] = TileType::DoorYellow;
                    lvl.doors.push_back({x, y, 0.0f, 0, 0.0f, false, 3});
                    break;
                case ',':
                    lvl.outdoor[idx] = true;
                    break;
                case '~':
                    lvl.floors[idx] = hell_theme ? FloorType::Hell : FloorType::Nukage;
                    lvl.hazard[idx] = true;
                    break;
                case 'f':
                    lvl.flicker[idx] = true;
                    break;
                case '@':
                    lvl.player_start = {cx, cy};
                    break;
                case 'Z':
                    lvl.enemies.push_back(make_enemy(EnemyKind::Zombieman, cx, cy));
                    break;
                case 'I':
                    lvl.enemies.push_back(make_enemy(EnemyKind::Imp, cx, cy));
                    break;
                case 'P':
                    lvl.enemies.push_back(make_enemy(EnemyKind::Pinky, cx, cy));
                    break;
                case 'O':
                    lvl.enemies.push_back(make_enemy(EnemyKind::Cacodemon, cx, cy));
                    break;
                case 'H':
                    lvl.pickups.push_back({PickupKind::Medkit, {cx, cy}, false});
                    break;
                case 'h':
                    lvl.pickups.push_back({PickupKind::Stimpack, {cx, cy}, false});
                    break;
                case 'A':
                    lvl.pickups.push_back({PickupKind::Armor, {cx, cy}, false});
                    break;
                case 's':
                    lvl.pickups.push_back({PickupKind::Shells, {cx, cy}, false});
                    break;
                case 'c':
                    lvl.pickups.push_back({PickupKind::Cells, {cx, cy}, false});
                    break;
                case '1':
                    lvl.pickups.push_back({PickupKind::KeyBlue, {cx, cy}, false});
                    break;
                case '2':
                    lvl.pickups.push_back({PickupKind::KeyRed, {cx, cy}, false});
                    break;
                case '3':
                    lvl.pickups.push_back({PickupKind::KeyYellow, {cx, cy}, false});
                    break;
                case 'E':
                    lvl.barrels.push_back({{cx, cy}, 20, true, 0.0f});
                    break;
                case 'L':
                    lvl.decorations.push_back({SPR_LAMP, {cx, cy}, true});
                    break;
                default:
                    break;
            }
        }
    }

    // Propagate outdoor flag to entities sitting inside outdoor courtyards
    for (int y = 1; y < lvl.height - 1; ++y) {
        for (int x = 1; x < lvl.width - 1; ++x) {
            size_t idx = static_cast<size_t>(y) * static_cast<size_t>(lvl.width) + static_cast<size_t>(x);
            if (!lvl.outdoor[idx] && lvl.tiles[idx] == TileType::Empty) {
                int out_neighbors = 0;
                if (lvl.outdoor[idx - 1]) ++out_neighbors;
                if (lvl.outdoor[idx + 1]) ++out_neighbors;
                if (lvl.outdoor[idx - lvl.width]) ++out_neighbors;
                if (lvl.outdoor[idx + lvl.width]) ++out_neighbors;
                if (out_neighbors >= 3) lvl.outdoor[idx] = true;
            }
        }
    }

    return lvl;
}

int get_level_count() {
    return 3;
}

LevelData load_level(int index) {
    int clamped = ((index % 3) + 3) % 3;

    if (clamped == 0) {
        // E1M1: PHOBOS HANGAR (22x18)
        // Open hangar start with immediate enemies & barrels in sight -> courtyard -> blue key -> exit
        const std::vector<std::string> map = {
            "######################",
            "#C..L.....#,,,,#..L.C#",
            "#..@....Z...I..D.Z..1#",
            "#..s...E..#,,,,#..E..#",
            "#C...Z....#,,I,#.h..C#",
            "###..###..###..####D##",
            "#..f...#,,E,,..#..Z..#",
            "#..Z.E.#,,P,,..#..I..#",
            "#..h...###D####..E..B#",
            "#S###....Z......f...B#",
            "#c.H#..L....I...#Z..B#",
            "#...#.....E.....#...B#",
            "#####..P...Z....###b##",
            "#C..#...........#...C#",
            "#..sD..f...L....D.I.X#",
            "#..P#..Z..h..I..#.P.C#",
            "#C..#############...C#",
            "######################"
        };
        return parse_level("E1M1", "PHOBOS HANGAR", false, 90, 0.0f, map);
    }

    if (clamped == 1) {
        // E1M2: NUKAGE REFINERY (24x19)
        // Open reactor hall with enemies across nukage vats -> Blue & Red keycards -> exit
        const std::vector<std::string> map = {
            "########################",
            "#CC..L....~~~~...Z.L.CC#",
            "#..@..s...~E~~...I..E.1#",
            "#.....Z...~~~~...Z.h..C#",
            "#CC...h...~~~~........C#",
            "####..####~~~~######D###",
            "#..f.....#....#....f...#",
            "#..Z..E..D.P..D..I...E.#",
            "#..I.....#..s.#..Z.....#",
            "###D######.##.#####b####",
            "#B..c..#...Z....#..H..B#",
            "#..I...D...L....D..P..B#",
            "#..2..Z#..~~~~..#..E..B#",
            "#B..A..#..~c~~..#..s.IB#",
            "#####S##..~~~~..###r####",
            "#H..c..#..P.....#..Z..C#",
            "#..L...D.Z.E.I..D.O...X#",
            "#......#...h....#..I..C#",
            "########################"
        };
        return parse_level("E1M2", "NUKAGE REFINERY", false, 120, 0.0f, map);
    }

    // E1M3: HELL'S GATE CITADEL (24x20)
    // Open crimson blood-sky courtyard with Imps, Pinky & Cacodemon immediately ahead
    const std::vector<std::string> map = {
        "########################",
        "#MM..L....,,,,...O.L.MM#",
        "#..@..A...,I,,...P..E.3#",
        "#..s..c...,,E,...I.h..M#",
        "#MM....Z..,,,,........M#",
        "####..####,~~,######D###",
        "#B.f.....#,~~,#....f..B#",
        "#B.P..E..D,,,,D..O..E.B#",
        "#B..I....#,,,,#..Z....B#",
        "###y######.##.#####D####",
        "#M..H..#...I....#..c..M#",
        "#..O...D..~~~~..D..P..M#",
        "#..2..P#..~LL~..#..I..M#",
        "#M..s..#..~~~~..#..A.OM#",
        "#####S##........###r####",
        "#H.c.s.#..E..E..#..L..M#",
        "#..L...D..O..P..D..O..X#",
        "#......#..I..I..#.PH..M#",
        "#MMMMMM#...h....#MMMMMM#",
        "########################"
    };
    return parse_level("E1M3", "HELLS GATE CITADEL", true, 150, 0.0f, map);
}

} // namespace doom
