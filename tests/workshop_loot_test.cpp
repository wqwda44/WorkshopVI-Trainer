#include "kerosene.h"
#include "workshop_loot.hpp"
#include <array>
#include <map>
namespace {
std::vector<ui::Menu> menus;
std::array<uint64_t,16> result{};
std::vector<uint64_t> args;
uint64_t nativeId=0, foundKey=0;
int queries=0, labels=0;
bool available=true, hidden=false, wrongModel=false, objectExists=true, dead=false;
Vector3 location={10,0,0};
Entity entity(uint64_t a) { Entity e; e.a=a; return e; }
}
extern "C" uint32_t getGameVersion() { return KEROSENE_GAME_BUILD; }
extern "C" void nativeInit(uint64_t id) { nativeId=id;args.clear();result.fill(0); }
extern "C" void nativePush64(uint64_t v) { args.push_back(v); }
extern "C" uint64_t* nativeCall() {
 if(nativeId==0xB6C9BC961EBC05DDull) {
  ++queries;
  if(args.size()!=7 || args[3]<=0xFFFFFFFFull) std::abort();
  foundKey=args[3]; result[0]=2;
 }
 if(nativeId==0x18AFB44582A4E077ull) result[0]=dead;
 if(nativeId==0x3374F13934AF2850ull) {
  *reinterpret_cast<float*>(args[2])=0.5f;
  *reinterpret_cast<float*>(args[3])=0.5f;result[0]=1;
 }
 return result.data();
}
namespace util {
std::string fmt(const char* format, ...) { char b[256];va_list a;va_start(a,format);vsnprintf(b,sizeof b,format,a);va_end(a);return b; }
void notify(const char*,...) {}
uint64_t modelKey(const std::string& n) { uint64_t h=0x100000000ull;for(auto c:n)h=h*31+c;return h; }
}
namespace game {
Ped me() {return entity(1);}
bool exists(const Entity& e) {return e.a==1 || (objectExists && e.a==2);}
bool nativeOk(uint64_t) {return available;}
Vector3 coords(const Entity& e) {return e.a==1 ? Vector3{} : location;}
float dist(Vector3 a,Vector3 b) {return std::hypot(std::hypot(a.x-b.x,a.y-b.y),a.z-b.z);}
uint64_t modelOf(const Entity&) {return wrongModel ? 0 : foundKey;}
}
namespace ui {
int create(const char* title, const char*) { menus.emplace_back(); menus.back().title = title; return int(menus.size() - 1); }
Menu& get(int id) { return menus.at(std::size_t(id)); }
void refresh() {}
Menu& Menu::action(std::string label, std::string desc, std::function<void()> fn) {
    Item item; item.label = label; item.desc = desc; item.fn = fn; items.push_back(item); return *this;
}
Menu& Menu::link(std::string label, int target, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().target = target; return *this;
}
Menu& Menu::info(std::string label, std::string desc, std::function<std::string()> value) {
    action(label, desc, {}); items.back().value = value; return *this;
}
Menu& Menu::toggle(std::string label, bool* state, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().b = state; return *this;
}
Menu& Menu::real(std::string label, float* value, float, float, float, const char*, std::string desc, std::function<void()> fn) {
    action(label, desc, fn); items.back().f = value; return *this;
}
Menu& Menu::na() { items.back().badge = Badge::NA; return *this; }
Menu& Menu::val(std::function<std::string()> value) { items.back().value = value; return *this; }
}

namespace ui {
bool hidden() {return ::hidden;}
float PX(float p) {return p/1920;}
float PY(float p) {return p/1080;}
void rect(float,float,float,float,uint32_t) {}
void text(const std::string&,float,float,float,uint32_t,int) {++labels;}
}
int main() {
 const auto id=loot::buildMenu();
 auto item=[id](const char* n)->ui::Item& {for(auto& i:ui::get(id).items)if(i.label==n)return i;throw "missing loot command";};
 loot::tick(0); if(queries)return 1;
 *item("Show Loot Props").b=true;item("Show Loot Props").fn();
 loot::tick(1);if(queries!=2 || item("Detected Props").value()!="1")return 2; // dedupe same entity
 loot::tick(1.01);if(queries!=2)return 3; // budget interval
 loot::draw();if(labels!=1)return 4;
 hidden=true;loot::draw();if(labels!=1)return 5;hidden=false;
 location={200,0,0};loot::tick(2);if(item("Detected Props").value()!="0")return 6;
 location={10,0,0};wrongModel=true;loot::tick(3);if(item("Detected Props").value()!="0")return 7;
 wrongModel=false;loot::tick(4);if(item("Detected Props").value()!="1")return 8;
 objectExists=false;loot::tick(5);if(item("Detected Props").value()!="0")return 9;
 objectExists=true;*item("Safes").b=false;*item("Drug Packages").b=false;*item("Cash Props").b=false;
 const int before=queries;loot::tick(6);if(queries!=before)return 10;
 loot::reset();loot::tick(7);if(queries!=before)return 11;
 available=false;*item("Show Loot Props").b=true;item("Show Loot Props").fn();
 if(*item("Show Loot Props").b)return 12;
 return 0;
}
