/* SPDX-License-Identifier: GPL-2.0-only */
#include "applet_mitm_viewermsg.hpp"
#include <cassert>
int main() {
    using namespace sft::viewermsg;
    const uint8_t request[]="SFTKSFTM";
    assert(Next(request,8).kind==Kind::Key);
    assert(Next(request+4,4).kind==Kind::Source);
    assert(Next(request+4,3).kind==Kind::Partial);
    const uint8_t unknown[]="SFTZ";
    assert(Next(unknown,4).kind==Kind::Skip);
    const uint8_t bye[]="SFTQ";
    assert(Next(bye,4).kind==Kind::Bye);
}
