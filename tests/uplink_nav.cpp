#include "../src/nh_port/UplinkNav.h"
#include <cassert>
using namespace NHUplink;
using NHLink::NavAction;
int main(){
 Nav nav;
 unsigned opened=99;
 // Focus wraps over the six existing Home cards in both directions.
 assert(nav.apply(NavAction::FocusNext,opened)==NavEffect::Focus&&nav.focus()==1);
 assert(nav.apply(NavAction::FocusNext,opened)==NavEffect::Focus&&nav.focus()==2);
 assert(nav.apply(NavAction::FocusPrev,opened)==NavEffect::Focus&&nav.focus()==1);
 assert(nav.apply(NavAction::FocusPrev,opened)==NavEffect::Focus&&nav.focus()==0);
 assert(nav.apply(NavAction::FocusPrev,opened)==NavEffect::Focus&&nav.focus()==5);
 assert(nav.apply(NavAction::FocusNext,opened)==NavEffect::Focus&&nav.focus()==0);
 // Open reports the focused card and does not move focus.
 assert(nav.apply(NavAction::Open,opened)==NavEffect::Open&&opened==0);
 nav.apply(NavAction::FocusNext,opened);
 assert(nav.apply(NavAction::Open,opened)==NavEffect::Open&&opened==1);
 assert(nav.focus()==1);
 // View and mirror actions never open a card.
 opened=99;
 assert(nav.apply(NavAction::Home,opened)==NavEffect::Home&&opened==99);
 assert(nav.apply(NavAction::Terminal,opened)==NavEffect::Terminal&&opened==99);
 assert(nav.apply(NavAction::MirrorOn,opened)==NavEffect::MirrorOn);
 assert(nav.apply(NavAction::MirrorOff,opened)==NavEffect::MirrorOff);
 assert(nav.apply(static_cast<NavAction>(0),opened)==NavEffect::None);
 assert(nav.apply(static_cast<NavAction>(200),opened)==NavEffect::None);
 // A shorter surface cannot focus outside its own cards.
 Nav two(2);
 assert(two.apply(NavAction::FocusPrev,opened)==NavEffect::Focus&&two.focus()==1);
 assert(two.apply(NavAction::FocusNext,opened)==NavEffect::Focus&&two.focus()==0);
 Nav single(0);
 assert(single.apply(NavAction::FocusNext,opened)==NavEffect::Focus&&single.focus()==0);
}
