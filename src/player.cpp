// Kerosene - Player.
//
// Every option here uses the natives and the re-apply rhythm ViceMenu ships with (tried in game on
// 2026-11-30): the game's own scripts set these states back, so toggles are re-applied every 500 ms
// (move rate every frame) and switching one off applies the "off" value once.
#include "kerosene.h"
#include "workshop_language.hpp"

namespace player {
namespace {
State S;
double g_nextSlow = 0;
int g_savedMaxWanted = -1;

void heal() {
    Ped p = game::me();
    ENTITY::SET_ENTITY_HEALTH(p, ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE), Entity{}, FALSE, FALSE);
    for (int i = 0; i < 6; ++i) {  // the six per-ped vitals {current, max}
        float mx = PED::VI_GET_PED_VITAL_MAX(p, i);
        if (mx > 0) PED::VI_SET_PED_VITAL(p, mx, i);
    }
}

void setWanted(int level) {
    Ped p = game::me();
    if (!p.valid()) return;
    if (S.neverWanted) {
        State before = S;
        S.neverWanted = false;
        applyOffs(before);
    }
    const int cap = PLAYER::GET_MAX_WANTED_LEVEL();
    if (level > 0 && cap <= 0) { util::notify("Wanted cap is zero; the game currently blocks escalation"); return; }
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
    if (level > 0) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(p, std::min(level, cap));
}

void neverWantedChanged() {
    Ped p = game::me();
    if (S.neverWanted) {
        g_savedMaxWanted = PLAYER::GET_MAX_WANTED_LEVEL();
        PLAYER::SET_MAX_WANTED_LEVEL(0);
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
    } else {
        PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(p, FALSE);
        PLAYER::SET_MAX_WANTED_LEVEL(g_savedMaxWanted >= 0 ? g_savedMaxWanted : 5);
    }
}
}  // namespace

// Run Speed. Why the old slider did nothing: SET_PED_MOVE_RATE_OVERRIDE drops any value above 1.15 (its handler
// at game+0x4BE35C0 returns early when rate > 1.15f), and Kerosene sent 1.1-3.0. In GTA VI the player's on-foot
// speed comes from the animation (root motion): SET_ENTITY_VELOCITY is overwritten the next frame and warping the
// ped every frame stops it dead. What does move a sprinting player is a small relative forward force of type 1
// (measured in game 2026-12-02: sprint peak 7.0 m/s -> 7.5 m/s at 0.6, 7.8 m/s at 1.0; a type-0 push of 3.0 flung
// the player 230 m, so pushes are kept small and stop in the air or above the target speed).
// So: the move rate goes to min(mult, 1.15) and a proportional push holds about mult x the normal speed, up to
// what the engine allows (roughly +15-20%).
void runBoost(const Ped& p, float mult) {
    PED::SET_PED_MOVE_RATE_OVERRIDE(p, std::min(mult, 1.15f));
    if (mult <= 1.001f) return;
    if (!PED::IS_PED_ON_FOOT(p) || ENTITY::IS_ENTITY_IN_AIR(p) || PED::IS_PED_RAGDOLL(p) || PED::IS_PED_SWIMMING(p) ||
        PED::IS_PED_CLIMBING(p) || PED::IS_PED_FALLING(p))
        return;
    const float base = TASK::IS_PED_SPRINTING(p) ? 7.0f : TASK::IS_PED_RUNNING(p) ? 4.5f : TASK::IS_PED_WALKING(p) ? 1.6f : 0.f;
    if (base <= 0.f) return;
    const float hs = ENTITY::GET_ENTITY_SPEED(p);
    const float target = base * mult;
    if (hs < 0.8f || hs > target + 0.5f || hs > 12.f) return;
    const float f = std::max(0.f, std::min(1.5f, 0.6f * (target - hs) + 0.3f));
    ENTITY::APPLY_FORCE_TO_ENTITY(p, 1, game::vec(0.f, f, 0.f), game::vec(0, 0, 0), 0, TRUE, TRUE, TRUE, FALSE, TRUE);
}

// The story wallet is inventory item 7C407083 in slot F8248DC6 of your story character; the record's quantity (+0x30) is the
// cash on the HUD (2480 -> 2447 when 33 was spent, 2026-12). This read is for the display; wallet.cpp changes it (research\cash\NOTES.md).
bool walletRecord(uint64_t guid[2], uint32_t* qty) {
    constexpr uint32_t kWalletItem = 0x7C407083u, kWalletSlot = 0xF8248DC6u;
    const int inv = vh::invoke<int>(0x5C09919CEC2DCB5Dull, game::basePed());  // _INVENTORY_GET_INVENTORY_ID_FROM_PED
    if (inv == -1) return false;
    alignas(16) uint64_t zero[8] = {}, g[8] = {}, d[16] = {};
    if (!vh::invoke<BOOL>(0xE7A37576779202C1ull, inv, zero, kWalletItem, kWalletSlot, g)) return false;  // INVENTORY_GET_GUID_FROM_ITEMID
    if (!vh::invoke<BOOL>(0x3B546F7668FF1710ull, inv, g, d, FALSE)) return false;                        // INVENTORY_GET_INVENTORY_ITEM
    guid[0] = g[0];
    guid[1] = g[1];
    memcpy(qty, reinterpret_cast<const uint8_t*>(d) + 0x30, 4);
    return true;
}

namespace {
std::string g_moneyStatus = "Not checked";
// Player > Cash: "$12,345", refreshed at most twice a second while the row is on screen.
std::string cashText() {
    static double s_next = 0;
    static std::string s_text;
    const double t = util::now();
    if (t < s_next) return s_text;
    s_next = t + 0.5;
    int64_t q = 0;
    if (wallet::read(&q) != wallet::Result::Ok) return s_text = "n/a";
    std::string digits = std::to_string(q), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return s_text = "$" + out;
}
}  // namespace

namespace {
int g_cashIdx = 3;  // $10,000
const int64_t kCashSteps[] = {1000, 2500, 5000, 10000, 15000, 20000};
std::string money(int64_t v) {
    std::string d = std::to_string(v), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return "$" + out;
}
std::vector<std::string> cashLabels() {
    std::vector<std::string> v;
    for (int64_t a : kCashSteps) v.push_back(money(a));
    return v;
}
int g_buckIdx = 0;  // $1,000
const int64_t kBuckSteps[] = {1000, 2500, 5000, 10000, 15000};
std::vector<std::string> buckLabels() {
    std::vector<std::string> v;
    for (int64_t a : kBuckSteps) v.push_back(money(a));
    return v;
}
// Player > BuckMe: your bank balance as the game counts it (every bank account), at most once a second while on screen.
std::string buckText() {
    static double s_next = 0;
    static std::string s_text;
    const double t = util::now();
    if (t < s_next) return s_text;
    s_next = t + 1.0;
    int64_t checking = 0;
    return s_text = wallet::readBucket(wallet::Bucket::Bank, &checking) == wallet::Result::Ok ? money(checking) : "n/a";
}
void buckChange(bool absolute) {
    const int64_t amount = kBuckSteps[std::max(0, std::min(g_buckIdx, int(sizeof kBuckSteps / sizeof *kBuckSteps) - 1))];
    int64_t before = 0, after = 0;
    const wallet::Result r = absolute ? wallet::set(amount, &before, &after, wallet::Bucket::Bank)
                                      : wallet::add(amount, &before, &after, wallet::Bucket::Bank);
    g_moneyStatus = r == wallet::Result::Ok ? "Inventory changed; purchase not verified" : wallet::text(r);
    if (r == wallet::Result::Ok) {
        util::notify("Checking balance %s -> %s. Purchase acceptance is not verified", money(before).c_str(), money(after).c_str());
        if (after < before + amount && !absolute) util::notify("BuckMe holds at most %s here", money(wallet::kBuckMeCap).c_str());
    }
    else if (r == wallet::Result::AtLimit) util::notify("BuckMe is already at %s", money(wallet::kBuckMeCap).c_str());
    else util::notify("BuckMe not changed: %s", wallet::text(r));
}
void cashChange(bool absolute, int64_t overrideAmount = 0) {
    const int64_t amount = overrideAmount > 0 ? overrideAmount : kCashSteps[std::max(0, std::min(g_cashIdx, int(sizeof kCashSteps / sizeof *kCashSteps) - 1))];
    int64_t before = 0, after = 0;
    const wallet::Result r = absolute ? wallet::set(amount, &before, &after) : wallet::add(amount, &before, &after);
    g_moneyStatus = r == wallet::Result::NoCashItem ? "Empty wallet: collect cash once" :
        r == wallet::Result::AtLimit ? "Wallet is full ($20,000)" :
        r == wallet::Result::Ok ? "Inventory changed; purchase not verified" : wallet::text(r);
    if (r == wallet::Result::Ok) {
        util::notify("Cash %s -> %s. The game shows it after your next purchase or shop visit", money(before).c_str(), money(after).c_str());
        if (after < before + amount && !absolute) util::notify("The wallet holds at most %s; bigger purchases come out of your BuckMe account", money(wallet::kWalletCap).c_str());
    }
    else util::notify("Cash not changed: %s", workshop::russian(g_moneyStatus).c_str());
}
}  // namespace

State& state() { return S; }

void applyOffs(const State& b) {
    Ped p = game::me();
    if (!p.valid()) return;
    if (b.god && !S.god) { ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE); ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, TRUE); }
    if (b.invisible && !S.invisible) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    if (b.freeze && !S.freeze) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    if (b.policeIgnore && !S.policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(p, FALSE);
    if (b.everyoneIgnore && !S.everyoneIgnore) PLAYER::SET_EVERYONE_IGNORE_PLAYER(p, FALSE);
    if (b.noRagdoll && !S.noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    if (b.neverWanted != S.neverWanted) neverWantedChanged();
    if (std::fabs(b.runSpeed - 1.f) > 0.001f && std::fabs(S.runSpeed - 1.f) <= 0.001f) PED::SET_PED_MOVE_RATE_OVERRIDE(p, 1.0f);
    g_nextSlow = 0;  // apply the "on" side at once
}

void reset() {
    State before = S;
    S = State{};
    applyOffs(before);
}

int buildMenu() {
    int id = ui::create("Player", "player");
    // Each toggle remembers the state before the change so applyOffs() can undo exactly that.
    auto changed = [](bool State::*flag) {
        return [flag] { State b = S; b.*flag = !(S.*flag); applyOffs(b); };
    };
    ui::get(id)
        .toggle("God Mode", &S.god, "Invincible and immune to damage. Re-applied every half second, because the game's scripts reset it.",
                changed(&State::god))
        .toggle("Invisible", &S.invisible, "Hides your character.", changed(&State::invisible))
        .toggle("Freeze Player", &S.freeze, "Locks your character in place.", changed(&State::freeze));
    noclip::toggleRow(ui::get(id));
    firstperson::rows(ui::get(id));
    ui::get(id)
        .toggle("Police Ignore You", &S.policeIgnore, "Police won't react to you.", changed(&State::policeIgnore))
        .toggle("Everyone Ignores You", &S.everyoneIgnore, "No ped reacts to you.", changed(&State::everyoneIgnore))
        .toggle("Never Wanted", &S.neverWanted, "Suppresses the wanted level while enabled. Does not erase mission incidents, witnesses or recognition history.", changed(&State::neverWanted))
        .action("Clear Wanted Level", "Clears your current wanted level.", [] {
            PLAYER::CLEAR_PLAYER_WANTED_LEVEL(game::me());
            util::notify("Wanted level cleared");
        })
        .info("Current Wanted Level", "The real level returned for your character, not the requested slider value.", [] {
            return game::me().valid() ? std::to_string(PLAYER::GET_PLAYER_WANTED_LEVEL(game::me())) : "n/a";
        })
        .info("Wanted Score", "The law system score. It is not a count of stars or proof that all incidents are cleared.", [] {
            return game::me().valid() && game::nativeOk(0xB7E09B7422A029FEull) ? std::to_string(LAW::GET_WANTED_SCORE(game::me())) : "n/a";
        })
        .info("Active Witnesses", "Whether the law system reports active witnesses for your character.", [] {
            return game::me().valid() && game::nativeOk(0xD7790B74961E7E88ull) ? std::string(LAW::ARE_WITNESSES_ACTIVE(game::me()) ? "Yes" : "No") : "n/a";
        })
        .integer("Wanted Level", &S.wanted, 0, 5, 1, "%d", "Requested escalation level, limited by the current game cap. Incident and search states are controlled separately by game scripts.")
        .action("Set Wanted Level", "Disables Never Wanted, then requests the chosen level. Game scripts and mission incidents may override it.", [] {
            setWanted(S.wanted);
            util::notify("Wanted level %d", PLAYER::GET_PLAYER_WANTED_LEVEL(game::me()));
        })
        .info("Cash", "Your story character's wallet as the game's inventory reports it, refreshed twice a second. Add Cash and Set Cash "
              "below change it. n/a while it can't be read.", cashText).exp()
        .list("Cash Amount", &g_cashIdx, cashLabels(), "The amount Add Cash adds, or Set Cash sets your wallet to. GTA VI caps pocket cash at $20,000 per character: above that, shops reject your purchases.").exp();
    {
        std::string why;
        const bool ok = wallet::supported(&why);
        const char* tail = " The Cash row above shows the new amount at once, but the game's own cash display only catches up after your next "
                           "purchase or when you open a shop. The wallet holds at most $20,000 (the game's own limit; shops take cash for purchases up to $1,000 "
                           "and charge bigger ones to your BuckMe account). Needs at least $1 in your wallet first (the game removes an empty cash item). "
                           "Works through the game's inventory code on game build 1.0.2.1 only.";
        ui::get(id)
            .action("Add Cash", ok ? std::string("Adds the Cash Amount to your wallet.") + tail : "Not available: " + why + ".", [] { cashChange(false); });
        if (ok) ui::get(id).exp(); else ui::get(id).na();
        ui::get(id)
            .action("Set Cash", ok ? std::string("Sets your wallet to exactly the Cash Amount.") + tail : "Not available: " + why + ".", [] { cashChange(true); });
        if (ok) ui::get(id).exp(); else ui::get(id).na();
        ui::get(id)
            .info("Money Status", "At $0 the game may remove the wallet item. Collect cash normally once, then Fill Wallet works. BuckMe is a separate bank balance.", [] { return workshop::russian(g_moneyStatus); })
            .action("Check Wallet", "Read the real wallet balance and check whether an editable cash item exists.", [] {
                int64_t balance = 0, quantity = 0;
                const auto read = wallet::read(&balance);
                const auto item = read == wallet::Result::Ok ? wallet::readBucket(wallet::Bucket::Wallet, &quantity) : read;
                g_moneyStatus = item == wallet::Result::NoCashItem ? "Empty wallet: collect cash once" :
                    item == wallet::Result::Ok ? "Wallet is ready" : wallet::text(item);
                util::notify("Wallet balance: %s", read == wallet::Result::Ok ? money(balance).c_str() : "n/a");
                util::notify("%s", workshop::russian(g_moneyStatus).c_str());
            })
            .action("Fill Wallet", "Set an existing wallet to $20,000. Cannot recreate a wallet item removed at $0.", [] { cashChange(true, wallet::kWalletCap); });
        if (ok) ui::get(id).exp(); else ui::get(id).na();
        const char* buckTail = " Changes only the first checking stack, preserving savings. Conservative editing cap: $15,000; higher story-tier caps are not detected. A balance readback does not verify a purchase.";
        ui::get(id)
            .info("BuckMe", "First checking-account stack only. Savings and the aggregate bank display are separate.", buckText).exp()
            .list("BuckMe Amount", &g_buckIdx, buckLabels(), "The amount Add BuckMe adds to your BuckMe balance.").exp()
            .action("Add BuckMe", ok ? std::string("Adds the BuckMe Amount to your BuckMe balance.") + buckTail : "Not available: " + why + ".", [] { buckChange(false); });
        if (ok) ui::get(id).exp(); else ui::get(id).na();
        ui::get(id)
            .action("Restore Checking to $15,000", "Set the first checking stack to $15,000 without changing savings. This is a conservative repair for excessive trainer edits; purchase acceptance still needs testing.", [] {
                int64_t before=0, after=0;
                const auto result=wallet::set(wallet::kBuckMeCap,&before,&after,wallet::Bucket::Bank);
                g_moneyStatus=result==wallet::Result::Ok ? "Inventory changed; purchase not verified" : wallet::text(result);
                util::notify("%s", workshop::russian(g_moneyStatus).c_str());
            });
        if (ok) ui::get(id).exp(); else ui::get(id).na();
        ui::get(id).info("Bank Total (includes savings)", "Aggregate bank getter; do not treat it as the checking balance.", [] {
            int64_t balances[4]={};return wallet::balances(balances)==wallet::Result::Ok ? money(balances[1]) : "n/a";
        });
    }
    ui::get(id)
        .action("Heal & Restore Vitals", "Full health and all six vitals.", [] { heal(); util::notify("Healed"); })
        .real("Run Speed", &S.runSpeed, 1.0f, 1.5f, 0.05f, "%.2fx", "Faster walking, running and sprinting on foot. GTA VI drives on-foot speed from animation and ignores move rates above 1.15, so the gain tops out around +15-20%.",
              [] { if (std::fabs(S.runSpeed - 1.f) <= 0.001f) PED::SET_PED_MOVE_RATE_OVERRIDE(game::me(), 1.0f); })
        .toggle("No Ragdoll", &S.noRagdoll, "You don't fall over when hit.", changed(&State::noRagdoll))
        .toggle("Unlimited Stamina", &S.stamina, "Sprint forever.")
        .action("Bring Other Protagonist", "Moves the other story character in front of you.", [] {
            Ped o = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
            if (!game::exists(o)) return util::notify("The other character is not available");
            game::teleport(o, game::offset(game::me(), 0, 2.5f, 0));
            util::notify("Brought the other character");
        });
    return id;
}

void tick(double now) {
    Ped p = game::me();
    if (!p.valid()) return;
    S.runSpeed = std::max(1.0f, std::min(1.5f, S.runSpeed));  // older settings allowed up to 3.0
    if (std::fabs(S.runSpeed - 1.f) > 0.001f) runBoost(p, S.runSpeed);
    if (S.neverWanted) {
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
        PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(p, TRUE);
    }
    if (now < g_nextSlow) return;
    g_nextSlow = now + 0.5;
    if (S.god) { ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE); ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE); }
    if (S.invisible) ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    if (S.freeze) ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    if (S.policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(p, TRUE);
    if (S.everyoneIgnore) PLAYER::SET_EVERYONE_IGNORE_PLAYER(p, TRUE);
    if (S.neverWanted) PLAYER::SET_MAX_WANTED_LEVEL(0);
    if (S.noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    if (S.stamina) PED::_RESTORE_PED_STAMINA(p, 100.f);
}

}  // namespace player
