// worldsmith by worldsmithh: transaction-method provenance; GPL-3.0-or-later.
#include "workshop_money_receipt.hpp"
int main() {
    using namespace moneytx;
    if(observe(0,20000,20000)!=Observation::Increased)return 1;
    if(observe(19900,20000,1000)!=Observation::Increased)return 2; // real cap may give less
    if(observe(0,0,20000)!=Observation::Waiting)return 3; // transaction ID alone is insufficient
    if(observe(15000,15000,5000)!=Observation::Waiting)return 4;
    if(observe(15000,10000,5000)!=Observation::Invalid)return 5;
    if(observe(15000,25001,10000)!=Observation::Invalid)return 6;
    if(observe(-1,500,500)!=Observation::Invalid)return 7;
    if(observe(0,1,0)!=Observation::Invalid)return 8;
    return 0;
}
