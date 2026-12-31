// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/platform.hpp"
#include <memory>
namespace saria::port {
// Both the host smoke test and Android use this boundary. Validate the actual
// buffers handed to the executable, not a pathname that can later be replaced.
using VerifyInput=bool (*)(void*,const char*,const void*,size_t);
struct ReleaseSession {void operator()(Platform*)const;};
using LiveSession=std::unique_ptr<Platform,ReleaseSession>;
LiveSession openSession(const char* files,VerifyInput verify,void* user,unsigned seed=0);
const Assets& sessionScene(const Platform&);
using RequestName=bool (*)(Platform&,std::string&);
Status playSession(Platform&,RequestName=nullptr);
void sessionOrbit(Platform&,bool,float,float);
bool sessionFov(Platform&,unsigned);
void sessionMapCommand(Platform&,U command);
void sessionMenuTab(Platform&,U page);
bool sessionMenuHold(Platform&);
bool sessionHiddenPulse(Platform&);
void trimSession(Platform&);
}
