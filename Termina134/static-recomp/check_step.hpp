// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Offline, single-threaded ARM test host only. No driver or Android state.
// A fork holds the exact guest, compiled code, controls, mixer and file
// cursors in memory. This does not roll back files written after the fork.
// Use only on a disposable save directory and outside disk operations.
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
#include <sstream>
struct StepCheck {
    U at=getenv("MM_STEP_AT")?U(atoi(getenv("MM_STEP_AT"))):0;
    unsigned depth{};
    StepCheck(){if(at)setvbuf(stdin,nullptr,_IONBF,0);}
    template<typename B> bool run(B& b){
        if(!at || b.presents!=at)return true;
        while(true){
            printf("Step ready %u depth=%u post=%u/%u unknown=%u\n",at,depth,b.graphics.post.handled,
                   b.graphics.post.draws,b.graphics.post.unknown);
            fflush(stdout);
            char line[128];
            if(!fgets(line,sizeof(line),stdin))return false;
            std::istringstream in(line);
            std::string op;
            if(!(in>>op))continue;
            if(op=="resume"){at=0;return true;}
            if(op=="back" && depth)_exit(42);
            // "checkpoint" is interactive. Send one command at a time and
            // wait for Step ready. A failed child has no valid continuation,
            // but its untouched parent can still inspect the preceding frame.
            if((op=="save" || op=="checkpoint") && depth<4){
                fflush(nullptr);
                pid_t pid=fork();
                if(pid<0)return false;
                if(!pid){++depth;continue;}
                int status=0;
                while(waitpid(pid,&status,0)<0)if(errno!=EINTR)return false;
                if(WIFEXITED(status) && WEXITSTATUS(status)==42)continue;
                if(op=="checkpoint" && (!WIFEXITED(status) || WEXITSTATUS(status)!=0)){
                    printf("Step failed exit=%d signal=%d restored=%u\n",
                        WIFEXITED(status)?WEXITSTATUS(status):-1,
                        WIFSIGNALED(status)?WTERMSIG(status):0,at);
                    continue;
                }
                _exit(WIFEXITED(status)?WEXITSTATUS(status):1);
            }
            U n=0,buttons=0,touch=0;typename B::Stick stick{};
            if(op=="touch"){
                int x,y;
                if(!(in>>n>>x>>y) || !(touch=port::touchSample(x,y,true))){
                    puts("Expected touch COUNT X Y on the 320x240 lower screen");
                    continue;
                }
            }else if(op!="go" || !(in>>n>>stick.x>>stick.y>>std::hex>>buttons)){
                puts("Expected save, checkpoint, back, resume, touch COUNT X Y or go COUNT X Y HEX_BUTTONS");
                continue;
            }
            in>>std::ws;
            if(!in.eof() || !n || n>10000 || !(std::abs(stick.x)<=1 && std::abs(stick.y)<=1)){
                puts("Invalid duration, stick coordinates or trailing arguments");
                continue;
            }
            // Replace only this interval. A held point also releases on resume.
            b.touches.erase(b.touches.lower_bound(at),b.touches.lower_bound(at+n));
            if(touch || b.touchSample)b.touches[at]=touch;
            if(touch)b.touches.try_emplace(at+n,0);
            b.buttons.erase(b.buttons.lower_bound(at),b.buttons.end());
            b.stick.erase(b.stick.lower_bound(at),b.stick.end());
            b.stick[at]=stick;b.buttons[at]=buttons;
            at+=n;b.graphics.requested.insert(at);
            return true;
        }
    }
};
