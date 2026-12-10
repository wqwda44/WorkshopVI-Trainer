// Workshop Trainer - what the extras files (workshop_extras*.cpp) share. Not for other modules: their API is the
// extras namespace in kerosene.h.
//
//   workshop_extras.cpp             shared helpers; the frame tick, reset and draw that call every part below
//   workshop_extras_player.cpp      super jump, health boost, auto heal, seatbelt, clean, time rewind, teleport rows
//   workshop_extras_vehicle.cpp     doors / lights, auto flip, moon car, autopilot, nitro, car jump, speed limiter
//   workshop_extras_weapons.cpp     silent aim, vehicle gun and rain, airstrikes, gravity gun, bullet time, ped rain
//   workshop_extras_chaos.cpp       area actions, meteors, black hole, hurricane, Florida Man, road rage, force field
//   workshop_extras_challenges.cpp  Speed Bomb and bounty contracts
#pragma once
#include "kerosene.h"

#include <functional>
#include <random>
#include <string>
#include <vector>

namespace extras::detail {

// ---- native ids (availability checks: a row whose native this build lacks shows N/A) ----
inline constexpr uint64_t kIsPedJumping = 0xFF5F4068312543A6ull, kDoorOpen = 0x5B98DBEDAAF31C6Dull, kDoorsShut = 0xA4EE0DA55B00329Bull,
                          kLights = 0x6AD351829D60F5F1ull, kExplodeVeh = 0x13A896288A231261ull, kVehGravity = 0x588ADBCC60B33179ull,
                          kTyreBurst = 0x7EBEF0D1E7E88C8Dull, kAlarm = 0xAF1B44ADE11A2AB3ull, kStopFire = 0x3BF3E1677C6F8AE2ull,
                          kClearBlood = 0x5A5BA7E8701DD98Aull, kClearWet = 0x255BC181638DF889ull, kKnockOff = 0xE4B883B7859ACA96ull,
                          kMaxHealth = 0xB0CBE62C0A09C873ull, kIndicators = 0x1561A233A564614Aull, kInteriorLight = 0x0A0EB658A09199B2ull,
                          kRollDown = 0x96BAA334B9DDFC73ull, kRollUp = 0xDA11EA31D6B94BA3ull, kDriveTo = 0x9A6288581D5D55D0ull,
                          kWander = 0x62CC82FFB7FEBD6Aull, kClearTasks = 0xE9500D321E10C3EDull, kExplosion = 0x6256DACF8290A709ull,
                          kVelocity = 0x91692E90E3664484ull, kUpsideDown = 0xBE5526B5EF621C25ull, kShootBullet = 0x389F90D37989AB34ull,
                          kMaxSpeed = 0x92685101D5F8B3BFull, kInCombat = 0x9959D871B7A60E03ull;

inline constexpr int kDriveStyleNormal = 786603;  // stop for lights and traffic, steer around cars and peds
inline constexpr int kDriveStyleRushed = 1074528293;

std::mt19937& rng();
float rnd(float lo, float hi);
template <class T>
T pick(const std::vector<T>& v) { return v[std::uniform_int_distribution<size_t>(0, v.size() - 1)(rng())]; }

Vehicle currentVehicle(bool tell = true);  // the vehicle you're in; tells you to get in one when there's none
bool driving(const Vehicle& v);            // you're in its driver seat
// Never touched by area effects: you, your story character while you're another ped, players, your bodyguards...
bool keptPed(const Ped& p);
// ...the vehicle you're in, your last vehicle, a hidden Vehicle Gun car and anything carrying one of those peds.
bool keptVehicle(const Vehicle& v);
bool isMag(const Vehicle& v);  // a hidden Vehicle Gun magazine car (workshop_extras_weapons.cpp)
void needs(ui::Menu& m, std::initializer_list<uint64_t> ids);  // the last row N/A when a native is missing
Vector3 velocityOf(const Entity& e);  // GET_ENTITY_VELOCITY under another name (0x95BE623A0D24F67E), as the lab uses
Vector3 camDir();                     // where the gameplay camera looks

extern const char* const kKeyNames[9];  // the keys Nitro, Car Jump and Time Rewind can use
extern const int kKeyVk[9];
std::vector<std::string> keyNames();

std::string ru(const char* s);  // the text in the menu's language
void drawBanner(const std::string& line, uint32_t rgba);  // the banner at the top of the screen

// The parts, called by workshop_extras.cpp. Short names on purpose: player::, weapons:: are other modules.
namespace pl { void tick(double now, const Ped& me); void reset(); void draw(); }
namespace veh { void tick(double now); void reset(); }
namespace guns { void tick(double now, const Ped& me); void reset(); }
namespace chaos { void tick(double now); void reset(); }
namespace chal { void tick(double now); void reset(); void draw(); }

}  // namespace extras::detail
