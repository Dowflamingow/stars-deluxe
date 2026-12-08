#pragma once
#include <cstdint>
namespace OneScreen {
// Screenshot-confirmed, normal move-screen power buttons only. No item inference.
// Burst: Necrozma's Ultra Burst button. It sits where the Mega button does and is tapped the same
// way (battle_moves.mega), so the action layer sees it as Mega; only the HD label differs.
enum class BattlePower : uint8_t { None, Mega, Z, Burst };
struct BattlePowerPixel { uint8_t r, g, b; };
struct BattlePowerPoint { int x, y; };
inline constexpr BattlePowerPoint BattlePowerPoints[2][8] = {
    // Mega: the white plate around the Mega symbol, never the lettering ("MEGA EVOLUTION" is
    // "MEGAEVOLUCIÓN" in Spanish).
    {{2,35},{17,38},{29,44},{44,53},{59,56},{26,62},{59,71},{20,74}},
    // Z: the gold plate and the cream Z emblem, never the lettering. "Z-POWER" is "PODER Z",
    // "POUVOIR Z", ... in other languages (Spanish tester, beta.8: no HD Z-Power at all).
    {{8,46},{5,52},{47,43},{8,61},{59,103},{47,106},{62,127},{56,139}},
};
inline constexpr BattlePowerPixel BattlePowerReference[2][8] = {
    {{255,255,235},{255,253,251},{249,249,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255},{255,255,255}},
    {{234,209,52},{229,204,47},{114,90,0},{221,196,31},{237,229,163},{237,229,163},{237,229,163},{237,229,163}},
};
// Mega: eight static plate points, all must match (still in every frame, English and Spanish;
// 138 other bottom screens: at most 2). Z: the whole button pulses and a shine sweeps over it, so a frame
// counts when 6 of the 8 points match (still frames: 8/8, English and Spanish; shine frames:
// 3-6; 119 other bottom screens: at most 2). 3-5 is a shine frame: keep the earlier answer.
inline unsigned BattleZScore(const BattlePowerPixel *pixels) {
    if (!pixels) return 0;
    unsigned score = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const auto near = [](int a, int b) { return a - b <= 24 && b - a <= 24; };
        const auto &a = pixels[8 + i]; const auto &b = BattlePowerReference[1][i];
        score += near(a.r,b.r) && near(a.g,b.g) && near(a.b,b.b);
    }
    return score;
}
inline BattlePower ProbeBattlePower(const BattlePowerPixel *pixels, BattlePower previous = BattlePower::None) {
    if (!pixels) return BattlePower::None;
    bool mega = true;
    for (unsigned i = 0; i < 8; ++i) {
        const auto near = [](int a, int b) { return a - b <= 16 && b - a <= 16; };
        const auto &a = pixels[i]; const auto &b = BattlePowerReference[0][i];
        mega = mega && near(a.r,b.r) && near(a.g,b.g) && near(a.b,b.b);
    }
    if (mega) return BattlePower::Mega;
    const unsigned z = BattleZScore(pixels);
    if (z >= 6 || (z >= 3 && previous == BattlePower::Z)) return BattlePower::Z;
    return BattlePower::None;
}
// Ultra Burst: the white diamond outline and the black diamond inside it, above the lettering
// ("Ultra Burst" in English; other languages differ). Still across frames (6 shots, 12/12);
// 156 other bottom screens: at most 5 of 12. 10 of 12 must match.
inline constexpr BattlePowerPoint BattleBurstPoints[12] = {
    {12,20},{24,25},{32,29},{63,43},{68,45},{67,67},{53,52},{66,78},{47,90},{23,101},{87,110},{40,70}};
inline constexpr BattlePowerPixel BattleBurstReference[12] = {
    {251,251,250},{253,253,252},{251,251,249},{255,255,253},{255,255,253},{247,247,246},
    {14,14,6},{1,1,1},{18,18,18},{4,4,4},{5,5,5},{0,0,0}};
inline bool ProbeBattleBurst(const BattlePowerPixel *pixels) {
    if (!pixels) return false;
    unsigned score = 0;
    for (unsigned i = 0; i < 12; ++i) {
        const auto near = [](int a, int b) { return a - b <= 16 && b - a <= 16; };
        const auto &a = pixels[i]; const auto &b = BattleBurstReference[i];
        score += near(a.r,b.r) && near(a.g,b.g) && near(a.b,b.b);
    }
    return score >= 10;
}
// Gold Z bars retain their original row (centres y41/95/145/195).
// Sample below move names, away from the type/effectiveness plates.
inline constexpr BattlePowerPoint BattleZPoints[4][3] = {
    {{220,53},{260,53},{300,53}}, {{220,103},{260,103},{300,103}},
    {{220,153},{260,153},{300,153}}, {{220,203},{260,203},{300,203}}
};
inline uint8_t ProbeBattleZSlots(const BattlePowerPixel *pixels) {
    if (!pixels) return 0;
    uint8_t mask = 0;
    for (unsigned row = 0; row < 4; ++row) {
        unsigned gold = 0;
        for (unsigned col = 0; col < 3; ++col) {
            const auto &p = pixels[row * 3 + col];
            gold += p.r >= 180 && p.g >= 140 && p.b < 135 && p.r > p.b + 80 && p.g > p.b + 60;
        }
        if (gold >= 2) mask |= 1u << row; // tolerate one animated white sparkle
    }
    return mask;
}
// Unknown rules must never be presented as a verified wild encounter.
enum class BattleKind : uint8_t { Unknown, Wild, Trainer, Royal };
// Battle+0x92C84: type 1 (or format 2) routes to the trainer Run refusal.
// Format 2 is the Battle Royal: checked live 2026-11-28 (Battle Royal Dome, Normal rank).
inline BattleKind DecodeBattleKind(uint8_t type, uint8_t style) {
    if (type == 255 || style > 3) return BattleKind::Unknown;
    if (style == 2) return BattleKind::Royal;
    if (type == 0) return BattleKind::Wild;
    // 2: the Battle Tree (seen 2026-11-24, singles and doubles against trainers), 3 the
    // other facilities: trainer battles too.
    if (type >= 1) return BattleKind::Trainer;
    return BattleKind::Unknown;
}
struct BattleTargetRef { uint8_t client, record; };
// Client lists include fainted history (and, on our side, benched Pokemon).
template<class Mon> inline bool LiveBattleRecord(const Mon &mon) {
    return mon.address && mon.species >= 1 && mon.species <= 807
        && mon.hp > 0 && mon.hp <= mon.maxHp;
}
// Follow identity through SOS reorder; never retain a fainted selection.
template<class Mon> inline uint8_t LiveFoeRecord(const Mon (&mons)[6], uint32_t preferred) {
    uint8_t first = 0xFF;
    for (uint8_t i = 0; i < 6; i++) {
        if (!LiveBattleRecord(mons[i])) continue;
        if (mons[i].address == preferred) return i;
        if (first == 0xFF) first = i;
    }
    return first;
}
inline bool TargetOccupied(BattleKind kind, uint8_t format, uint8_t plate) {
    // SOS has no own ally; single trainer battles also have a bench at r1.
    return plate != 3 || kind == BattleKind::Royal
        || (kind == BattleKind::Trainer && format == 1);
}
inline BattleTargetRef TargetRecord(BattleKind kind, uint8_t plate) {
    if (kind == BattleKind::Royal) {
        constexpr uint8_t clients[] = {3, 2, 0, 1};
        return {clients[plate < 4 ? plate : 2], 0};
    }
    constexpr uint8_t clients[] = {1, 1, 0, 0};
    constexpr uint8_t records[] = {1, 0, 0, 1};
    const uint8_t safe = plate < 4 ? plate : 2;
    return {clients[safe], records[safe]};
}
// Conservative known spread attacks; unknown moves keep ordinary target choice.
inline bool IsSpreadMove(unsigned move) {
    switch (move) {
    case 13: case 39: case 43: case 45: case 51: case 57: case 59: case 75:
    case 81: case 89: case 129: case 153: case 157: case 196: case 222:
    case 230: case 239: case 257: case 284: case 304: case 323: case 330:
    case 435: case 436: case 482: case 523: case 539: case 545: case 572:
    case 586: case 591: case 605: case 614: case 617: case 618: case 619:
    case 691: case 720: return true;
    default: return false;
    }
}
// The Battle Royal's own command screen draws RUN too, but the game's code sends format 2 to
// the trainer refusal (Battle+0x92C84), so it is refused here as in trainer battles.
inline bool BattleCanRun(BattleKind kind) { return kind != BattleKind::Trainer && kind != BattleKind::Royal; }
inline bool BattleHasBag(BattleKind kind) { return kind != BattleKind::Royal; }
// The battle facilities (type 2 the Battle Tree, 3 the others) allow no items: the game's command
// screen has no Bag there (Battle Tree double, 8 Dec: Pokemon / Fight / Run only).
inline bool BattleHasBag(BattleKind kind, uint8_t type) { return BattleHasBag(kind) && (type < 2 || type == 255); }
inline unsigned CaughtByte(unsigned species) { return (species - 1) >> 3; }
inline unsigned CaughtMask(unsigned species) { return 1u << ((species - 1) & 7); }
inline bool CaughtBit(unsigned species, uint8_t byte) {
    return species >= 1 && species <= 807 && (byte & CaughtMask(species)) != 0;
}
}
