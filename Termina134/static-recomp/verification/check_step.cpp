// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the offline test host without running the entire opening.
#include <cassert>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
using U=unsigned;
#include "../check_step.hpp"

struct Stub {
    U presents=81;
    struct Stick {float x,y;};
    std::map<U,U> buttons;
    std::map<U,Stick> stick;
    struct {
        struct {U handled{},draws{},unknown{};} post;
        std::set<U> requested;
    } graphics;
};
int main(){
    // Give the descendants a shared, unbuffered control stream as in QEMU.
    int fds[2];
    assert(pipe(fds)==0);
    constexpr char script[]="checkpoint\ngo 5 1 0 1\ncheckpoint\ngo 7 0 1 2\nsave\nback\ngo 9 0 0 4\n";
    assert(write(fds[1],script,sizeof(script)-1)==sizeof(script)-1);
    close(fds[1]);
    assert(dup2(fds[0],STDIN_FILENO)==STDIN_FILENO);
    close(fds[0]);
    setenv("MM_STEP_AT","81",1);
    StepCheck check;
    Stub b;
    assert(check.run(b));
    if(check.at==86)_exit(1);
    if(check.at==88)raise(SIGTERM);
    assert(check.depth==0 && check.at==90 && b.buttons.at(81)==4);
    assert(b.graphics.requested==std::set<U>{90});
    puts("Step checkpoint survived failure, signal and explicit rewind");
}
