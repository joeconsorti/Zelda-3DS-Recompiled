// Copyright 2016-2026 Citra Emulator Project / Azahar Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later
// Included by both Android backends. The caller supplies a register view,
// checked memory, presentation settings, a clock and the save-file policy.
        if(swi>=OOT3D::MasterQuest::FirstSVC &&
           swi<OOT3D::MasterQuest::FirstSVC+OOT3D::MasterQuest::Sites.size()) {
            oot_master_quest.Handle(guest,GuestCPU().Regs(),swi-OOT3D::MasterQuest::FirstSVC,
                uiTime(),UiFiles{});
            return;
        }
        if(swi>=OOT3D::MinimapControl::FirstSVC && swi<=OOT3D::MinimapControl::FirstSVC+3) {
            if(swi!=OOT3D::MinimapControl::FirstSVC) {
                oot_hud_routing.minimap_fade.Handle(guest,GuestCPU().Regs(),
                    swi-OOT3D::MinimapControl::FirstSVC,OOT3D::visible.load(),
                    uiTime());
                return;
            }
            OOT3D::MinimapControl::ToggleHook hook;
            hook.Handle(guest,GuestCPU().Regs(),OOT3D::OrbitCamera::input_allowed.load() &&
                !OOT3D::visible.load() && OOT3D::DPad::Gameplay(guest));
            return;
        }
        if(swi>=OOT3D::FileSelectTiming::FirstSVC &&
           swi<OOT3D::FileSelectTiming::FirstSVC+OOT3D::FileSelectTiming::Sites.size()) {
#ifndef SARIA_NATIVE_PRESENTATION
            if(swi==OOT3D::FileSelectTiming::FirstSVC) {
                OOT3D::Randomizer::runtime.CheckEpoch();
                if(OOT3D::Randomizer::runtime.room_import.Frame(guest,GuestCPU().Regs()))return;
                if(OOT3D::Randomizer::runtime.ShutdownBeforeFrame(guest,GuestCPU().Regs()))return;
                OOT3D::Randomizer::runtime.Frame(guest);
            }
#endif
            if(swi==OOT3D::FileSelectTiming::FirstSVC &&
               oot_file_select.name_save.FileDispatch(guest,GuestCPU().Regs()))return;
            if(swi==OOT3D::FileSelectTiming::FirstSVC && OOT3D::MasterQuest::CodeMatches(guest) &&
               oot_master_quest.Dispatch(guest,GuestCPU().Regs(),
                   uiTime(),UiFiles{}))return;
            u32 flags=GuestCPU().Cpsr();
            oot_pause_framerate.file.Handle(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),
                swi-OOT3D::FileSelectTiming::FirstSVC,&flags);
            GuestCPU().SetCpsr(flags);
            return;
        }
        if(swi>=OOT3D::BossChallenge::FirstSVC && swi<OOT3D::BossChallenge::FirstSVC+OOT3D::BossChallenge::Sites.size()) {
            auto& r=GuestCPU().Regs();
            const unsigned site=swi-OOT3D::BossChallenge::FirstSVC;
            const bool supported=uiSupported();
            if(site==0)oot_boss_challenge.Top(guest,r,supported,
                oot_hud_routing.fade.initialized?oot_hud_routing.fade.opacity:0.f,
                uiTime());
            else oot_boss_challenge.Input(guest,r,site,supported);
            return;
        }
        if(swi>=OOT3D::DeathMenu::FirstSVC && swi<OOT3D::DeathMenu::FirstSVC+OOT3D::DeathMenu::Sites.size()) {
            auto& r=GuestCPU().Regs();
            const bool supported=uiSupported();
            if(swi==OOT3D::DeathMenu::FirstSVC) {
                const auto loading=[&] {
                    oot_death_loading.Begin(guest,r,OOT3D::DeathMenu::Sites[0].pc,true,supported,false,
                        uiTime());
                };
                if(oot_death_loading.Pending()) {oot_death_loading.Resume(guest,r);return;}
                if(oot_death_prompts.Pending()) {
                    oot_death_prompts.Resume(guest,r);
                    if(!oot_death_prompts.Pending())loading();
                    return;
                }
                oot_death_menu.Top(guest,r,supported);
                if(oot_death_menu.stage==OOT3D::DeathMenu::Hook::Stage::Idle) {
                    const auto state=oot_death_menu.state;
                    if(supported && oot_death_menu.route && OOT3D::DeathMenu::on_top.load() &&
                       state>=3 && state<=15 && state!=12) {
                        const auto pane=oot_death_menu.routed_panes[5];
                        oot_death_prompts.BeginDialog(guest,r,OOT3D::DeathMenu::Sites[0].pc,
                            guest.Read(pane+0x64).value_or(0),oot_death_menu.animation.buttons,state<12);
                    }
                    if(!oot_death_prompts.Pending())loading();
                }
            } else if(swi==OOT3D::DeathMenu::FirstSVC+1) {
                if(oot_boss_challenge.SkipBottom(guest,r))r[15]=OOT3D::DeathMenu::Sites[1].pc+4;
                else oot_death_menu.BottomPane(guest,r);
            }
            else if(swi==OOT3D::DeathMenu::FirstSVC+4) {
                OOT3D::TextboxOpening::Apply(guest,r,supported);
                oot_death_menu.PaneAnimation(guest,r,supported);
            }
            else if(swi==OOT3D::DeathMenu::FirstSVC+5)oot_death_menu.Update(guest,r,supported);
            else if(swi==OOT3D::DeathMenu::FirstSVC+6)oot_death_menu.ControlUpdate(guest,r);
            else if(swi>=OOT3D::DeathMenu::FirstSVC+7)
                oot_death_menu.Input(guest,r,swi-OOT3D::DeathMenu::FirstSVC,supported);
            else oot_death_menu.Transition(guest,r,swi-OOT3D::DeathMenu::FirstSVC,supported);
            return;
        }
        if(swi>=OOT3D::FileSelect::FirstSVC && swi<OOT3D::FileSelect::FirstSVC+OOT3D::FileSelect::Sites.size()) {
            auto& regs=GuestCPU().Regs();
            if(swi>=OOT3D::FileSelect::FirstSVC+15)oot_file_select.KeyboardTyping(guest,regs,swi-OOT3D::FileSelect::FirstSVC);
            else if(swi==OOT3D::FileSelect::FirstSVC)oot_file_select.Bottom(guest,regs);
            else if(swi==OOT3D::FileSelect::FirstSVC+6)oot_file_select.NameSubmit(guest,regs);
            else if(swi==OOT3D::FileSelect::FirstSVC+7)OOT3D::FileSelect::AcceptName(guest,regs);
            else if(swi==OOT3D::FileSelect::FirstSVC+14) {
                const bool supported=uiSupported();
                oot_file_select.NameDispatch(guest,regs,supported,
                    uiTime());
            }
            else if(swi==OOT3D::FileSelect::FirstSVC+13) {
                const bool supported=uiSupported();
                oot_file_select.KeyboardDelete(guest,regs,supported);
            }
            else if(swi>=OOT3D::FileSelect::FirstSVC+11) {
                const bool supported=uiSupported();
                OOT3D::FileSelect::KeyboardCursor(guest,regs,GuestCPU().ExtRegs(),swi-OOT3D::FileSelect::FirstSVC,supported);
            }
            else if(swi>=OOT3D::FileSelect::FirstSVC+8) {
                const bool supported=uiSupported();
                oot_file_select.KeyboardNavigation(guest,regs,swi-OOT3D::FileSelect::FirstSVC,supported);
            }
            else if(swi>=OOT3D::FileSelect::FirstSVC+4) {
                const bool supported=uiSupported();
                oot_file_select.NativeDecoration(guest,regs,swi-OOT3D::FileSelect::FirstSVC,supported);
            }
            else if(swi==OOT3D::FileSelect::FirstSVC+2)oot_file_select.NameBottom(regs);
            else if(swi==OOT3D::FileSelect::FirstSVC+3) {
                const bool supported=uiSupported();
                oot_file_select.Top(guest,regs,supported,uiTime());
                // Read-only, bounded diagnostics for keyboards disappearing
                // after file operations. Report only settled frame changes;
                // never log names, saves, or every animation frame.
                if(!oot_file_select.Pending()) {
                    auto& file=oot_file_select;
                    if(!file.name_frame) {
                        oot_keyboard_frames=0;oot_keyboard_signature={};
                    } else if(file.name_editable && file.name_progress>=1 &&
                              ++oot_keyboard_frames%60==0 && oot_keyboard_reports<64) {
                        constexpr u32 owner=OOT3D::FileSelect::NameOwner;
                        auto& mesh=file.keyboard_text;
                        const u32 state=guest.Read(owner+4).value_or(0),mode=guest.Read(owner+8).value_or(0);
                        const u32 helper=guest.Read(owner+(mode==3?0x70:0x6c)).value_or(0);
                        const u32 colors=guest.Read(helper+0x18).value_or(0);
                        const std::array<u32,10> signature{state,mode,file.source,file.keyboard_quads,
                            std::bit_cast<u32>(file.keyboard_alpha),u32(file.keyboard_submitted),
                            u32(mesh.Owned(guest)),u32(mesh.creation_failed),u32(mesh.failed_stage),mesh.texture};
                        if(signature!=oot_keyboard_signature) {
                            oot_keyboard_signature=signature;++oot_keyboard_reports;
                            bool samples_match=!mesh.pixels.empty() && mesh.texture!=0;
                            for(unsigned i=0;samples_match && i<mesh.pixels.size();i+=257)
                                samples_match=guest.Read(mesh.texture+i*4)==mesh.pixels[i];
                            const auto b=file.keyboard_bounds;
                            LOG_INFO(Core,"OoT keyboard draw: state={} mode={} quads={} alpha={} submitted={} owned={} failed={}/{} source={:08x} model={:08x} texture={:08x} texture_samples_match={} bounds=({},{},{},{}) native_alpha={:08x} source_tint={:08x}/{:08x}/{:08x}/{:08x}",
                                state,mode,file.keyboard_quads,file.keyboard_alpha,file.keyboard_submitted,
                                signature[6],signature[7],signature[8],file.source,mesh.model,mesh.texture,samples_match,
                                b.left,b.top,b.right,b.bottom,guest.Read(colors+12).value_or(0),
                                guest.Read(file.source+0xf0).value_or(0),guest.Read(file.source+0xf4).value_or(0),
                                guest.Read(file.source+0xf8).value_or(0),guest.Read(file.source+0xfc).value_or(0));
                        }
                    }
                }
            } else if(!oot_file_select.NativeDrawing()) {
                regs[14]=OOT3D::FileSelect::Sites[1].pc+4;regs[15]=regs[1]; // Displaced BLX.
            }
            return;
        }
        if(swi>=OOT3D::Ocarina::FirstSVC && swi<OOT3D::Ocarina::FirstSVC+OOT3D::Ocarina::Sites.size()) {
            auto& r=GuestCPU().Regs();const auto site=swi-OOT3D::Ocarina::FirstSVC;
            const bool supported=uiSupported();
            if(site==0)OOT3D::Ocarina::input.Update(guest,r);
            else if(site==1)OOT3D::Ocarina::input.Navigate(guest,r,supported && OOT3D::Ocarina::on_top.load(),
                uiTime());
            else if(site==2)OOT3D::Ocarina::input.AfterSound(guest,r);
            else if(site==3)oot_ocarina.Bottom(r);
            else if(site==4 && !oot_ocarina.NativeDrawing()) {r[14]=OOT3D::Ocarina::Sites[4].pc+4;r[15]=r[1];}
            else if(site==5)OOT3D::Ocarina::input.BeginList(guest,r,supported);
            else if(site==6)OOT3D::Ocarina::input.FinishList(guest,r,supported);
            else if(site==7) {
                OOT3D::Ocarina::DrawMessage(guest,r,supported);
                // Bounded diagnostics for an instruction box that survives
                // the free-play guard; no per-frame logging after the cap.
                static unsigned reports=0;
                if(reports<8 && r[0]==OOT3D::Ocarina::Message &&
                   guest.Read(r[0]+0xf40)==std::optional<u32>{0x86e} && r[15]!=r[14]) {
                    ++reports;
                    const auto play=guest.Read(0x5043e0).value_or(0);
                    LOG_INFO(Core_ARM11,"OoT ocarina prompt retained: supported={} play={:08x} context={:08x} action={:08x} phase={:08x} type={:08x} list={}",
                        supported,play,guest.Read(play+0x100).value_or(0),
                        guest.Read(play+0x2b80).value_or(0),guest.Read(play+0x2a90).value_or(0),
                        guest.Read(r[0]).value_or(0),OOT3D::Ocarina::State(guest));
                }
            }
            else if(site==8)OOT3D::Ocarina::StartRecognition(guest,r,supported);
            else if(site==9)OOT3D::Ocarina::NativeCameraLens(guest,r,GuestCPU().ExtRegs(),supported);
            return;
        }
        if(swi>=OOT3D::PauseFramerate::SaveFirstSVC &&
           swi<OOT3D::PauseFramerate::SaveFirstSVC+OOT3D::PauseFramerate::SaveSites.size()) {
            u32 cpsr=GuestCPU().Cpsr();
            oot_pause_framerate.HandleSave(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),cpsr,
                swi-OOT3D::PauseFramerate::SaveFirstSVC);
            GuestCPU().SetCpsr(cpsr);
            return;
        }
        if(swi>=OOT3D::PauseFramerate::FirstSVC &&
           swi<OOT3D::PauseFramerate::FirstSVC+OOT3D::PauseFramerate::Sites.size()) {
            if(swi==OOT3D::PauseFramerate::FirstSVC &&
               GuestCPU().Regs()[5]==OOT3D::PauseFramerate::Renderer) {
                const auto now=uiTime();
                OOT3D::GameControlOptions::Update(guest);
#ifndef SARIA_NATIVE_PRESENTATION
                const auto save_page=guest.Read(0x50a508+0x28).value_or(~0u);
                const auto save_state=guest.Read(0x50a508+0x24).value_or(~0u);
                if(const auto sample=oot_save_wait.Poll(save_page==2 && save_state==9,now)) {
                    if(sample->exited) {
                        LOG_INFO(Core,"OoT save wait exited: elapsed_us={} page={} state={} (menu transition only)",
                            sample->elapsed,save_page,save_state);
                    } else {
                        const auto job=guest.Read(0x50bb58).value_or(0);
                        // Bounds/alignment checked before optional reads; never dump paths,
                        // save contents, or the buffer addressed by the job.
                        const auto process=parent.system.Kernel().GetCurrentProcess();
                        const bool valid_job=OOT3D::TitleScreen::Pointer(job,0x118);
                        const auto field=[&](u32 offset) {
                            return valid_job && process && memory.IsValidVirtualAddress(*process,job+offset)
                                ?guest.Read(job+offset).value_or(~0u):~0u;
                        };
                        LOG_INFO(Core,"OoT save wait: elapsed_us={} tick={} fast={} job={:08X} result={:08X} flags={:08X} op={} tail={:08X} queue_ring={:08X} capacity={} head={} count={} waiters={} producers={} worker_state={}",
                            sample->elapsed,guest.Read(0x50a508+0x2c).value_or(~0u),
                            oot_pause_framerate.fast,job,field(0),field(8),field(12),field(0x114),
                            guest.Read(0x565510).value_or(~0u),
                            guest.Read(0x565530).value_or(~0u),guest.Read(0x565534).value_or(~0u),
                            guest.Read(0x565538).value_or(~0u),guest.Read(0x56553c).value_or(~0u),
                            guest.Read(0x565540).value_or(~0u),guest.Read(0x5bdde0+0x488).value_or(~0u));
                        if(sample->elapsed>=2000000) {
                            for(u32 core=0;core<parent.system.GetNumCores();++core) {
                                for(const auto& thread:parent.system.Kernel().GetThreadManager(core).GetThreadList()) {
                                    if(thread->owner_process.lock()!=process)continue;
                                    LOG_INFO(Core,"OoT save wait thread: core={} id={} status={} entry={:08X} saved_pc={:08X} saved_lr={:08X} arbiter={:08X} wait_objects={} priority={}",
                                        core,thread->thread_id,static_cast<unsigned>(thread->status),
                                        thread->entry_point,thread->context.GetProgramCounter(),
                                        thread->context.GetLinkRegister(),thread->wait_address,
                                        thread->wait_objects.size(),thread->current_priority);
                                }
                            }
                        }
                    }
                }
                const auto previous_sample=oot_graphics_memory.sample_at;
                const auto s=oot_graphics_memory.Poll(guest,now);
                if(previous_sample!=oot_graphics_memory.sample_at) {
                    OOT3D::GraphicsMemory::live_diagnostics.Publish(oot_graphics_memory.latest,now);
                    ReportGraphicsAllocations();
                }
                if(s) {
                    LOG_INFO(Core,"OoT graphics pool: us={} valid={} capacity_bytes={} occupied_including_overhead={} free_bytes={} largest_block={} free_blocks={} sampled_peak_occupied={} sampled_min_largest={} samples={} font_failures={} pressure={} file_state={} save_page={} save_state={} items_state={} gear_state={} map_state={}",
                        now,s->free.valid,s->free.capacity,s->occupied,s->free.bytes,
                        s->free.largest,s->free.blocks,s->peak_occupied,s->min_largest,
                        s->samples,s->failures,s->pressure,
                        guest.Read(0x504fa0+0x10).value_or(~0u),
                        guest.Read(0x50a508+0x28).value_or(~0u),
                        guest.Read(0x50a508+0x24).value_or(~0u),
                        guest.Read(0x5066f8+0x34).value_or(~0u),
                        guest.Read(0x50446c+0x18).value_or(~0u),
                        guest.Read(0x506cb0+0x38).value_or(~0u));
                }
#endif
            }
            u32 cpsr=GuestCPU().Cpsr();
            oot_pause_framerate.Handle(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),cpsr,
                swi-OOT3D::PauseFramerate::FirstSVC,uiTime());
            GuestCPU().SetCpsr(cpsr);
            return;
        }
        if(swi>=OOT3D::PauseDescription::FirstSVC &&
           swi<OOT3D::PauseDescription::FirstSVC+OOT3D::PauseDescription::Sites.size()) {
            const bool supported=uiSupported();
            if(swi==OOT3D::PauseDescription::FirstSVC+6) {
                u32 flags=GuestCPU().Cpsr(),fpscr=GuestCPU().Fpscr();
                const auto now=uiTime();
                oot_description.Present(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),flags,fpscr,now,supported);
                GuestCPU().SetCpsr(flags);GuestCPU().SetFpscr(fpscr);
                return;
            }
            oot_description.Handle(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),
                swi-OOT3D::PauseDescription::FirstSVC,supported,
                oot_pause_framerate.fast || oot_pause_framerate.death_fast || oot_pause_framerate.boss_fast,
                !OOT3D::PauseMenu::Active(guest) && oot_shop_description.Active(guest),
                uiTime());
            return;
        }
        if(swi>=OOT3D::PauseHeader::FirstSVC &&
           swi<=OOT3D::PauseHeader::LastSVC) {
            const bool supported=uiSupported();
            if(swi>=OOT3D::PauseHeader::FloorFirstSVC) {
                oot_header.FloorStep(guest,GuestCPU().Regs(),swi-OOT3D::PauseHeader::FloorFirstSVC,supported);
            } else if(swi==OOT3D::PauseHeader::DungeonEntrySVC) {
                oot_header.EnterDungeon(guest,supported);
            } else if(swi==OOT3D::PauseHeader::BackdropSVC) {
                oot_header.Backdrop(guest,GuestCPU().Regs(),supported);
                if(OOT3D::PauseHeader::DiagnosticLine())
                    LOG_INFO(Core_ARM11,"OoT save backdrop: animate={} pause={} main={} page={} sub={} tick={} custom={} native={}",
                        OOT3D::SaveMenu::animate,OOT3D::PauseMenu::Active(guest),
                        guest.Read(0x50af34+0x34).value_or(0),
                        guest.Read(OOT3D::SaveMenu::Owner+0x28).value_or(0),
                        guest.Read(OOT3D::SaveMenu::Owner+0x24).value_or(0),
                        guest.Read(OOT3D::SaveMenu::Owner+0x2c).value_or(0),
                        OOT3D::SaveMenu::BackdropActive(guest)?OOT3D::SaveMenu::BackdropOpacity(guest):0.f,
                        GuestCPU().Regs()[15]==0x3339e8);
            } else if(swi==OOT3D::PauseHeader::LocationSetupSVC) {
                oot_header.PrepareLocation(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),supported);
            } else if(swi>=OOT3D::PauseHeader::CarryFirstSVC) {
                oot_header.CarryMap(guest,GuestCPU().Regs(),supported);
            } else if(swi>=OOT3D::PauseHeader::FirstSVC+2) {
                oot_header.CloseStep(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),
                    swi-OOT3D::PauseHeader::FirstSVC-2,supported);
            } else if(swi==OOT3D::PauseHeader::FirstSVC) {
                const auto now=uiTime();
                const auto previous=oot_header.last_time;
                oot_pause_textbox.reset();
                oot_header.Update(guest,now,supported);
                if(OOT3D::PauseHeader::DiagnosticActive()) {
                    const auto& cost=oot_dungeon_sides.parchment.timings;
                    LOG_INFO(Core_ARM11, "OoT map performance: wall_us={} game_us={} active={} main_state={} map_state={} open={} progress={} observes={} rebuilds={} uploads={} read_ms={} decode_ms={} compose_ms={} observe_ms={} upload_ms={}",
                        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(),
                        now,OOT3D::PauseMenu::Active(guest),guest.Read(0x50af34+0x34).value_or(0),
                        guest.Read(0x506cb0+0x38).value_or(0),guest.Read(0x54ac4c).value_or(0)>>24,
                        oot_header.slide.progress,cost.observations,cost.rebuilds,cost.uploads,
                        cost.read_ms,cost.decode_ms,cost.compose_ms,cost.observe_ms,cost.upload_ms);
                }
                if(OOT3D::PauseHeader::DiagnosticLine()) {
                    const auto location=guest.Read(OOT3D::MapLocation::Owner+0x38).value_or(0);
                    LOG_INFO(Core_ARM11, "OoT map banner tick: us={} active={} map={} items={} gear={} map_state={} entrance={} progress={} alpha={} y={} owner={:08x} paper={:08x} name={:08x}",
                        now,OOT3D::PauseMenu::Active(guest),OOT3D::PauseMenu::MapPage(guest),
                        guest.Read(0x5066f8+0x34).value_or(0),guest.Read(0x50446c+0x18).value_or(0),
                        guest.Read(0x506cb0+0x38).value_or(0),oot_header.map_open_entrance,
                        oot_header.slide.progress,OOT3D::PauseMenu::world_location_alpha.load(),
                        OOT3D::PauseMenu::world_location_y.load(),location,
                        location?guest.Read(location+0x10).value_or(0):0,
                        location?guest.Read(location+4).value_or(0):0);
                }
                if(OOT3D::PauseHeader::DiagnosticLine())
                    LOG_INFO(Core_ARM11, "OoT save banner tick: us={} dt={} fast={} pause={} save={} sub={} timer={} open={} progress={} y={} duration={} hidden={}",
                        now,previous?now-previous:0,oot_pause_framerate.fast,OOT3D::PauseMenu::Active(guest),
                        guest.Read(OOT3D::SaveMenu::Owner+0x28).value_or(0),
                        guest.Read(OOT3D::SaveMenu::Owner+0x24).value_or(0),
                        guest.Read(OOT3D::SaveMenu::Owner+0x2c).value_or(0),
                        guest.Read(0x54ac4c).value_or(0)>>24,oot_header.slide.progress,oot_header.offset,
                        OOT3D::PauseMenu::GetLayout().transition_seconds,OOT3D::SaveMenu::HideHeader(guest));
                oot_pause.Animate(guest);
                oot_pause.show_contents=oot_header.ShowContents();
            } else {
                auto& regs=GuestCPU().Regs();
                if((oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Draw ||
                    oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Banner) && OOT3D::PauseHeader::DiagnosticLine())
                    LOG_INFO(Core_ARM11, "OoT save banner draw: us={} icon={} model={:08x} y={} buffer={} vertices_y={}",
                        uiTime(),
                        oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Banner,regs[0],oot_header.offset,
                        guest.Read(oot_header.block+0x124).value_or(0),
                        std::bit_cast<float>(guest.Read(oot_header.block+OOT3D::PauseHeader::Positions+4).value_or(0)));
                if(OOT3D::PauseHeader::DiagnosticActive() &&
                   OOT3D::MapLocation::Select(guest,regs[0])==OOT3D::PauseMenu::LocationBanner &&
                   OOT3D::PauseHeader::DiagnosticLine())
                    LOG_INFO(Core_ARM11, "OoT map banner draw: us={} model={:08x} deferred={} alpha={}",
                        uiTime(),regs[0],
                        oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Foreground,
                        OOT3D::PauseMenu::world_location_alpha.load());
                if(supported && oot_pause.drawing && !oot_dungeon_sides.Drawing())oot_map_edges.Observe(guest,regs[0]);
                if(supported && oot_pause.drawing && !oot_dungeon_sides.Drawing()) {
                    oot_dungeon_sides.parchment.Observe(guest,regs[0],uiPixel);
                    if(oot_dungeon_sides.parchment.ready) {
                        const auto& p=oot_dungeon_sides.parchment.prepared.positions;
                        oot_map_edges.bounds=OOT3D::PauseShadow::ToTop({p[0]+1,p[1]+1,p[3]-1,p[7]-1},{});
                    }
                }
                if(oot_boss_challenge.rounding.NativeDraw(guest,regs,
                    supported && oot_boss_challenge.active && oot_boss_challenge.presenting &&
                    oot_boss_challenge.stage==OOT3D::BossChallenge::Hook::Stage::Native &&
                    (oot_boss_challenge.pane==1 || oot_boss_challenge.pane==2),
                    oot_boss_challenge.frame_layout.corner_radius,!oot_boss_challenge.frame_layout.border_bottom))return;
                if(oot_tab_shadow.NativeDraw(guest,regs,supported && oot_pause.drawing))return;
                if(oot_arrow_shadow.NativeDraw(guest,regs,supported && oot_pause.drawing))return;
                const unsigned map_warm_hits=oot_world_map.warm_hits;
                const bool world_map_handled=oot_world_map.NativeDraw(guest,regs,supported && oot_pause.drawing,
                    uiPixel);
                if(oot_world_map.warm_hits!=map_warm_hits)
                    LOG_INFO(Core_ARM11,"OoT world map: used preloaded artwork (hit {})",oot_world_map.warm_hits);
                if(world_map_handled)return;
                if(guest.Read(0x506cb4)==regs[0] && oot_world_map.diagnostic && oot_world_map.diagnostic_reports++<4)
                    LOG_WARNING(Core_ARM11,"OoT world map fallback: {} image_block={:08x} texture={:08x} failed_stage={} foreground_block={:08x}",
                        oot_world_map.diagnostic,oot_world_map.image.block,oot_world_map.image.texture,
                        unsigned(oot_world_map.image.failed_stage),oot_world_map.contents.block);
                if(oot_world_clouds.NativeDraw(guest,regs,supported && oot_pause.drawing,
                    uiPixel))return;
                if(oot_dungeon_sides.NativeDraw(guest,regs,supported && oot_pause.drawing))return;
                oot_header.NativeDraw(guest,regs,supported);
                if(supported && oot_pause.drawing && OOT3D::SaveMenu::BackdropActive(guest) &&
                   guest.Read(OOT3D::PauseMenu::UI+0x10)==std::optional<u32>{regs[0]})
                    regs[15]=regs[14];
                if(supported && OOT3D::PauseMenu::Active(guest) &&
                   (OOT3D::ScreenModels::HideDuringPause(guest,regs[0]) ||
                    OOT3D::ScreenModels::HideSpecialBWhenPaused(guest,regs[0])))regs[15]=regs[14];
            }
            return;
        }
        if(swi>=OOT3D::PauseMenu::FirstSVC && swi<OOT3D::PauseMenu::FirstSVC+OOT3D::PauseMenu::Sites.size()) {
            const bool supported=uiSupported();
            const auto site=swi-OOT3D::PauseMenu::FirstSVC;
            if(site==21) {
                u32 flags=GuestCPU().Cpsr(),fpscr=GuestCPU().Fpscr();
                oot_quit_backdrop.Handle(guest,GuestCPU().Regs(),GuestCPU().ExtRegs(),
                    flags,fpscr,OOT3D::PauseMenu::Sites[21].pc,supported);
                GuestCPU().SetCpsr(flags);GuestCPU().SetFpscr(fpscr);
                return;
            }
            if(site==19 && oot_boss_challenge.rounding.immediate) {
                oot_boss_challenge.rounding.ResumeNative(guest,GuestCPU().Regs());return;
            }
            if(site==19 && oot_tab_shadow.Pending()) {
                oot_tab_shadow.ResumeNative(guest,GuestCPU().Regs());return;
            }
            if(site==19 && oot_arrow_shadow.Pending()) {
                oot_arrow_shadow.ResumeNative(guest,GuestCPU().Regs());return;
            }
            if(site==19 && oot_world_map.Pending()) {
                oot_world_map.Resume(guest,GuestCPU().Regs());
                if(!oot_world_map.Pending() && oot_world_map.diagnostic && oot_world_map.diagnostic_reports++<4)
                    LOG_WARNING(Core_ARM11,"OoT world map setup: {} image_block={:08x} texture={:08x} failed_stage={} foreground_block={:08x} foreground_failed_stage={}",
                        oot_world_map.diagnostic,oot_world_map.image.block,oot_world_map.image.texture,
                        unsigned(oot_world_map.image.failed_stage),oot_world_map.contents.block,unsigned(oot_world_map.contents.failed_stage));
                return;
            }
            if(site==19 && oot_world_clouds.Pending()) {
                oot_world_clouds.Resume(guest,GuestCPU().Regs());return;
            }
            if(site==19 && oot_dungeon_sides.immediate>=0) {
                oot_dungeon_sides.ResumeImmediate(guest,GuestCPU().Regs());return;
            }
            if(site==19) {
                auto& regs=GuestCPU().Regs();
                const auto now=uiTime();
                if(oot_save_loading.Pending()) {oot_save_loading.Resume(guest,regs);return;}
                if(oot_ocarina.Pending()) {oot_ocarina.Resume(guest,regs);return;}
                if(oot_pause_prompts.Pending()) {
                    oot_pause_prompts.Resume(guest,regs);
                    if(!oot_pause_prompts.Pending())oot_save_loading.Begin(guest,regs,
                        OOT3D::PauseMenu::Sites[19].pc,false,supported,oot_pause.routed,now);
                    return;
                }
                oot_pause.Handle(guest,regs,site,supported);
                if(supported)oot_pause_prompts.Begin(guest,regs,OOT3D::PauseMenu::Sites[19].pc,
                                                    oot_pause.routed,uiTime());
                if(!oot_pause_prompts.Pending()) {
                    oot_save_loading.Begin(guest,regs,OOT3D::PauseMenu::Sites[19].pc,false,supported,oot_pause.routed,now);
                    if(!oot_save_loading.Pending())oot_ocarina.Begin(guest,regs,OOT3D::PauseMenu::Sites[19].pc,supported,now);
                }
                return;
            }
            if(site==0) {oot_world_map.replaced=false;oot_dungeon_sides.Reset();oot_map_edges.Reset();oot_map_extension.ResetFrame();OOT3D::Ocarina::on_top.store(false);}
            const bool side_resuming=site==1 && oot_dungeon_sides.Finishing();
            if(side_resuming) {
                oot_dungeon_sides.Finish(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[1].pc);
                if(oot_dungeon_sides.Pending())return;
            }
            const bool map_extension_resuming=site==1 && oot_map_extension.Pending();
            if(map_extension_resuming) {
                oot_map_extension.Resume(guest,GuestCPU().Regs());
                if(oot_map_extension.Pending())return;
            }
            const bool map_shadow_resuming=site==1 && oot_map_shadow.Pending();
            if(map_shadow_resuming) {
                oot_map_shadow.Resume(guest,GuestCPU().Regs());
                if(oot_map_shadow.Pending())return;
            }
            if(site==14 && oot_gear_panel.Pending()) {
                oot_gear_panel.Resume(guest,GuestCPU().Regs());return;
            }
            if(site==5 && oot_panel_shadow.Pending()) {
                oot_panel_shadow.Resume(guest,GuestCPU().Regs());
                if(!oot_panel_shadow.Pending() && supported)
                    oot_map_particles.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[5].pc);
                return;
            }
            if(site==5 && oot_map_particles.Pending()) {
                oot_map_particles.Resume(guest,GuestCPU().Regs());return;
            }
            if(site==1 && oot_header_shadow.Pending()) {
                oot_header_shadow.Resume(guest,GuestCPU().Regs());
                if(!oot_header_shadow.Pending())oot_header.Handle(guest,GuestCPU().Regs(),oot_pause.routed);
                return;
            }
            if(site==1 && oot_header.stage!=OOT3D::PauseHeader::Hook::Stage::Idle) {
                oot_header.Handle(guest,GuestCPU().Regs(),oot_pause.routed);return;
            }
            if(site==1 && (OOT3D::PauseMenu::Active(guest) || OOT3D::SaveMenu::Active(guest)))
                OOT3D::RemoteNames::Reset();
            const bool draw_map=site==1 && supported &&
                (oot_pause.drawing || map_extension_resuming || map_shadow_resuming) && !side_resuming;
            if(!map_shadow_resuming && !map_extension_resuming && !side_resuming)
                oot_pause.Handle(guest,GuestCPU().Regs(),site,supported);
            if(site==10 && supported) {
                auto& regs=GuestCPU().Regs();
                if(OOT3D::AtlasSeams::Copy(guest,regs[4],regs[0],regs[7],regs[6]))
                    regs[15]=0x317db8;
            }
            if(site==9 && supported) {
                auto& regs=GuestCPU().Regs();
                const float opacity=OOT3D::MinimapControl::Opacity();
                if(OOT3D::MinimapControl::CopyArrows(guest,regs[4],regs[0],regs[8],regs[7],opacity))
                    regs[15]=0x2f99f0; // Same native tail-copy return as the slot tint.
            }
            if(draw_map) {
                if(!map_extension_resuming && !map_shadow_resuming && !oot_world_map.replaced) {
                    oot_map_extension.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[1].pc);
                    if(oot_map_extension.Pending())return;
                }
                if(!map_shadow_resuming && OOT3D::PauseMenu::MapPage(guest)) {
                    oot_map_shadow.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[1].pc,
                        oot_map_edges.Make(OOT3D::PauseMenu::GetLayout()));
                    if(oot_map_shadow.Pending())return;
                }
            }
            if(site==14 && supported && oot_pause.drawing) {
                oot_gear_panel.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[14].pc,
                    OOT3D::GearPanel::Current(guest,OOT3D::PauseMenu::GetLayout()));
            }
            if(site==5 && supported && oot_pause.drawing && !oot_pause.background_copy) {
                oot_panel_shadow.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[5].pc,
                    OOT3D::PauseShadow::Panels(guest,OOT3D::PauseMenu::GetLayout(),oot_header.slide.progress,oot_pause_textbox));
                if(!oot_panel_shadow.Pending())
                    oot_map_particles.Begin(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[5].pc);
            }
            if(site==1 && supported) {
                if(!side_resuming) {
                    oot_dungeon_sides.Finish(guest,GuestCPU().Regs(),OOT3D::PauseMenu::Sites[1].pc);
                    if(oot_dungeon_sides.Pending())return;
                }
                if(oot_header.presenting && oot_header.slide.progress>0 && !OOT3D::SaveMenu::HideHeader(guest)) {
                    oot_header_shadow.Begin(guest,GuestCPU().Regs(),OOT3D::PauseHeader::Entry,
                        OOT3D::PauseShadow::Header(OOT3D::PauseMenu::GetLayout(),oot_header.offset,OOT3D::Widescreen::Active()));
                }
                if(!oot_header_shadow.Pending())oot_header.Handle(guest,GuestCPU().Regs(),oot_pause.routed);
            }
            return;
        }
        if (swi >= OOT3D::ScreenModels::FirstSVC &&
            swi < OOT3D::ScreenModels::FirstSVC + OOT3D::ScreenModels::Sites.size()) {
            const auto page=OOT3D::Interpolation::menu_page.load();
            if(page!=OOT3D::Interpolation::MenuPage::None && OOT3D::Interpolation::Replaying() &&
               OOT3D::Interpolation::TargetFPS()>60) {
                const u32 model=GuestCPU().Regs()[0];
                const auto resolve=[&](u32 at){return guest.Mapped(at,12)?memory.GetPointer(at):nullptr;};
                if(page==OOT3D::Interpolation::MenuPage::FileSelect && oot_file_select.quest.Drawing() &&
                   model==oot_file_select.quest.model) {
                    OOT3D::Interpolation::MenuCursor::Record(guest,model,model,oot_file_select.quest_selection,0,resolve);
                } else if(page==OOT3D::Interpolation::MenuPage::Death &&
                          oot_death_menu.stage==OOT3D::DeathMenu::Hook::Stage::Panes &&
                          OOT3D::DeathMenu::CursorPane(oot_death_menu.current_pane)) {
                    OOT3D::Interpolation::MenuCursor::Record(guest,model,oot_death_menu.owner,
                        oot_death_menu.selection,oot_death_menu.current_pane,resolve);
                } else {
                    const u32 source=page==OOT3D::Interpolation::MenuPage::Map?
                        oot_dungeon_sides.ForegroundSource(model):model;
                    OOT3D::Interpolation::MenuCursor::Capture(guest,page,model,source,resolve);
                }
            }
            oot_playback_note_filter.Restore(guest);
            oot_interpolation.Apply(guest,GuestCPU().Regs()[1],uiTime(),
                uiSupported());
            if(oot_description.indicator.Transform(guest,GuestCPU().Regs(),
                    uiTime(),
                    uiSupported(),&oot_description.close) ||
               oot_description.choice.Transform(guest,GuestCPU().Regs(),
                    uiTime(),
                    uiSupported(),&oot_description.close)) {
                OOT3D::TextboxInterpolation::Capture(guest,GuestCPU().Regs()[0],GuestCPU().Regs()[1]);
                return;
            }
            if(oot_description.close.Transform(guest,GuestCPU().Regs(),
                    uiTime())) {
                if(OOT3D::PauseMenu::Active(guest))
                    OOT3D::PauseShadow::ObserveTextbox(guest,GuestCPU().Regs()[0],GuestCPU().Regs()[1],oot_pause_textbox);
                OOT3D::TextboxInterpolation::Capture(guest,GuestCPU().Regs()[0],GuestCPU().Regs()[1]);
                return;
            }
            if(OOT3D::Ocarina::HidePlaybackNote(guest,GuestCPU().Regs()[0],
                uiSupported())) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,0,0,0,0,true});
                return;
            }
            if(oot_ocarina.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                oot_ocarina.CaptureSlide(guest,regs[0],regs[1]);
                if(OOT3D::OcarinaSlide::DiagnosticActive() && oot_ocarina.atlas.Drawing() && OOT3D::Interpolation::Replaying() &&
                   oot_ocarina.slide.progress>0 && oot_ocarina.slide.progress<1 &&
                   OOT3D::OcarinaSlide::capture_logs.fetch_add(1)<200) {
                    using namespace OOT3D;
                    LOG_INFO(Core, "OoT song slide capture: frame={} time={} progress={} offset={} midpoint={} attempts={} published={} desc={:08x} vertices={} indices={}",
                        Interpolation::guest_frames.load(),uiTime(),
                        oot_ocarina.slide.progress,oot_ocarina.offset,oot_ocarina.midpoint_shift,
                        OcarinaSlide::capture_attempts.load(),OcarinaSlide::capture_published.load(),
                        OcarinaSlide::capture_desc.load(),OcarinaSlide::capture_vertices.load(),OcarinaSlide::capture_indices.load());
                }
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],oot_ocarina.ModelTransform(guest,regs[0]));
                return;
            }
            if(oot_boss_challenge.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                if(oot_boss_challenge.StatTextDraw()) {
                    using namespace OOT3D::Interpolation::MenuCursor;
                    const auto pane=guest.Read(OOT3D::BossChallenge::NativeLayout+0x418+4*oot_boss_challenge.pane).value_or(0);
                    const bool shadow=guest.Read(pane+0x68)==regs[0] && guest.Read(pane+0x64)!=regs[0];
                    Record(guest,regs[0],shadow?2:1,0,0,
                        [&](u32 at){return guest.Mapped(at,12)?memory.GetPointer(at):nullptr;},boss_text);
                }
                oot_boss_challenge.PromptModel(guest,regs[0]);
                oot_boss_challenge.SelectionModel(guest,regs[0]);
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],oot_boss_challenge.DrawTransform(guest,regs[0]));
                oot_boss_challenge.ObservePreview(guest,regs[0]);
                oot_boss_challenge.FilterTitleAtDraw(guest,regs[0]);
                return;
            }
            if(oot_save_loading.Drawing() || oot_death_loading.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                const bool bottom=oot_save_loading.Drawing() && oot_save_loading.bottom_projection;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,bottom?.8f:1.f,1,0,0,true});
                return;
            }
            if(const auto fade=oot_death_menu.NativeFadeTransform(guest,GuestCPU().Regs()[0])) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],*fade);
                return;
            }
            if(oot_death_menu.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],oot_death_menu.ModelTransform(guest,regs[0]));
                return;
            }
            if(oot_file_select.Drawing() || oot_file_select.PromptDrawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
#ifdef OOT3D_DEV_NATIVE_PROMPT_TRACE
                if(oot_file_select.NativeDrawing())
                    oot_native_prompts.Draw(guest,memory,regs[0],
                        uiTime()/16667);
#endif
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                    oot_file_select.ModelTransform(guest,regs[0]));
                return;
            }
            if(oot_pause_prompts.Drawing() || oot_death_prompts.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                const float sx=oot_pause_prompts.Drawing() && oot_pause_prompts.bottom_projection?.8f:1.f;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,sx,1,0,0,true});
                return;
            }

            if(oot_dungeon_sides.Drawing() || oot_world_map.Drawing() || oot_world_clouds.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                    {0,OOT3D::PauseMenu::OffsetY,.8f*OOT3D::PauseMenu::Scale,OOT3D::PauseMenu::Scale,160,120,true});
                return;
            }
            if(oot_dungeon_sides.blocks.Drawing() || oot_dungeon_sides.top_fade.Drawing() || oot_dungeon_sides.top_shadow.Drawing() || oot_dungeon_sides.floor_line.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,.8f,1,0,0,true});
                return;
            }
            if(oot_map_particles.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,.8f,1,0,0,true});
                return;
            }
            if(oot_tab_shadow.Drawing() || oot_arrow_shadow.Drawing() || oot_panel_shadow.Drawing() || oot_header_shadow.Drawing() || oot_map_shadow.Drawing() || oot_map_extension.Drawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                const float x_scale=(oot_tab_shadow.Drawing() || oot_arrow_shadow.Drawing() || oot_panel_shadow.Drawing() || oot_map_shadow.Drawing() || oot_map_extension.Drawing() || oot_pause.routed)?.8f:1.f;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,x_scale,1,0,0,true});
                return;
            }
            if(oot_header.ForegroundGeometryDrawing()) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                    {0,0,oot_header.bottom_projection?.8f:1.f,1,0,0,true});
                return;
            }
            if(oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Draw ||
               oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Banner ||
               oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Foreground) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                const float x_scale=oot_header.bottom_projection?.8f:1.f;
                if(oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Draw) {
                    OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],{0,0,x_scale,1,0,0,true});
                } else if(oot_header.stage==OOT3D::PauseHeader::Hook::Stage::Foreground) {
                    if(oot_header.DungeonIcons(guest,regs[0])) {
                        OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                            {200*x_scale-160,OOT3D::PauseMenu::OffsetY,
                             x_scale*OOT3D::PauseMenu::Scale,OOT3D::PauseMenu::Scale,160,120,true});
                    } else if(oot_header.ApplyForegroundDescription(guest,regs[1],regs[0])) {
                        // The deferred message has its own projection correction and editor pose.
                    } else if(const auto part=OOT3D::MapLocation::Select(guest,regs[0]))
                        OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                            OOT3D::MapLocation::Transform(*part,OOT3D::PauseMenu::GetLayout(),
                                                        oot_header.bottom_projection));
                } else {
                    const auto p=OOT3D::PauseMenu::GetLayout()[OOT3D::PauseMenu::Titles];
                    if(OOT3D::PauseMenu::Valid(p))OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                        {p.x*x_scale+200*(x_scale-1),p.y+oot_header.offset,
                         p.scale*x_scale,p.scale,200,24,true});
                }
                return;
            }
            if(oot_pause.drawing) {
                auto& regs=GuestCPU().Regs();
                regs[2]=regs[0]+0xc;
                // Bottom UI uses a 320-wide projection. Match top pixel scale,
                // leaving room above the panel for the native page title.
                auto pose=OOT3D::PauseMenu::Pose{};
                oot_map_edges.Observe(guest,regs[0]);
                oot_map_extension.Observe(guest,regs[0],uiPixel);
                if(guest.Read(OOT3D::PauseMenu::UI+0x10)==std::optional<u32>{regs[0]}) {
                    pose=oot_pause.BackgroundPose(guest,OOT3D::PauseMenu::GetLayout());
                }
                OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                    {.8f*pose.x,OOT3D::PauseMenu::OffsetY+pose.y,
                     .8f*OOT3D::PauseMenu::Scale*pose.scale,OOT3D::PauseMenu::Scale*pose.scale,160,120,true});
                if(OOT3D::PauseMenu::DungeonContentModel(guest,regs[0])) {
                    const auto p=OOT3D::PauseMenu::GetLayout()[OOT3D::PauseMenu::DungeonContents];
                    if(OOT3D::PauseMenu::Valid(p))OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                        {(p.x+OOT3D::PauseMenu::motion_x.load())/OOT3D::PauseMenu::Scale,
                         p.y/OOT3D::PauseMenu::Scale,p.scale,p.scale,160,120,true});
                }
                if(OOT3D::SaveMenu::Active(guest))if(const auto part=OOT3D::SaveMenu::PromptPart(guest,regs[0])) {
                    const auto layout=OOT3D::SaveMenu::GetLayout();
                    if(OOT3D::SaveMenu::Valid(layout[*part]) && OOT3D::SaveMenu::Valid(layout[OOT3D::SaveMenu::Prompt])) {
                        const auto p=OOT3D::SaveMenu::ControlPose(*part,layout);
                        const auto anchor=OOT3D::SaveMenu::Anchors[*part];
                        OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                            {p.x/.8f,p.y/.8f,p.scale,p.scale,anchor[0],anchor[1],true});
                    }
                }
                return;
            }
            if(OOT3D::PauseMenu::Active(guest)) {
                auto& regs=GuestCPU().Regs();regs[2]=regs[0]+0xc;
                const auto layout=OOT3D::PauseMenu::GetLayout();
                if(guest.Read(0x4fc648+0x28)==std::optional<u32>{regs[0]}) {
                    const auto p=layout[OOT3D::PauseMenu::Titles];
                    if(OOT3D::PauseMenu::Valid(p))OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],
                        {p.x,p.y,p.scale,p.scale,200,24,true});
                } else {
                    const auto p=layout[OOT3D::PauseMenu::DungeonPage(guest)?
                        OOT3D::PauseMenu::DungeonDescription:OOT3D::PauseMenu::Description];
                    const OOT3D::Textboxes::Layout description{
                        p.x,p.y,OOT3D::Textboxes::GetLayout().width,{},p.scale};
                    if(auto t=OOT3D::ScreenModels::Select(guest,regs[0],description,{}))
                        OOT3D::ScreenModels::Apply(guest,regs[1],regs[0],*t);
                }
                OOT3D::PauseShadow::ObserveTextbox(guest,regs[0],regs[1],oot_pause_textbox);
                oot_description.close.Capture(guest,regs[0],regs[1],uiTime());
                OOT3D::TextboxInterpolation::Capture(guest,regs[0],regs[1]);
                return;
            }
            OOT3D::ScreenModels::Handle(guest, GuestCPU().Regs(),
                OOT3D::Textboxes::GetLayout(),
                OOT3D::MinimapControl::LayoutPose(guest,OOT3D::HUD::GetEffectiveLayout()));
            oot_description.close.Capture(guest,GuestCPU().Regs()[0],GuestCPU().Regs()[1],uiTime());
            OOT3D::TextboxInterpolation::Capture(guest,GuestCPU().Regs()[0],GuestCPU().Regs()[1]);
            return;
        }
        if(swi==OOT3D::Music::SVC) {
            const auto& regs=GuestCPU().Regs();
            OOT3D::Music::Store(guest,regs[4],regs[5],GuestCPU().ExtRegs()[19]);return;
        }
        if(swi>=OOT3D::Prices::FirstSVC && swi<OOT3D::Prices::FirstSVC+OOT3D::Prices::Sites.size()) {
            OOT3D::Prices::Handle(guest,GuestCPU().Regs(),swi-OOT3D::Prices::FirstSVC);
            return;
        }
        if (swi >= OOT3D::HUD::FirstSVC &&
            swi < OOT3D::HUD::FirstSVC + OOT3D::HUD::Sites.size()) {
            auto& regs=GuestCPU().Regs();
            const auto site=swi-OOT3D::HUD::FirstSVC;
            const bool minigame=OOT3D::HUD::MinigameActive(guest);
            const bool paused=OOT3D::PauseMenu::Active(guest);
            unsigned touch_items=0;
#if defined(ANDROID) || defined(SARIA_NATIVE_PRESENTATION)
            using namespace OOT3D::AndroidTouchItems;
            if (site == 0) {
                oot_touch_items=OOT3D::AndroidTouchItems::Controls();
                if (oot_touch_items && (paused || OOT3D::HUD::UsesBLayout(guest) ||
                    !OOT3D::HUDFade::GameplayReady(guest,guest.Read(OOT3D::HUDFade::UI+0xc).value_or(0))))
                    oot_touch_items=0;
            }
            touch_items=!paused && oot_touch_items ? oot_touch_items & OOT3D::AndroidTouchItems::Controls() : 0;
#endif
            if(site==4 && oot_hud_buttons.Pending()) {oot_hud_buttons.Resume(guest,regs);return;}
            if(site==4)for(auto& mesh:oot_dpad)if(mesh.Pending()) {
                mesh.Resume(guest,regs);
                if(!mesh.Pending())oot_hud_buttons.Begin(guest,regs,OOT3D::HUD::Sites[4].pc,oot_hud_routing.fade.opacity,touch_items);
                return;
            }
            const bool draw_dpad=site==4 && regs[0]==OOT3D::HUDFade::Queue && regs[1]==5;
            OOT3D::HUD::Handle(guest, regs,
                site, OOT3D::HUD::GetEffectiveLayout(), oot_hud_routing,
                paused, uiTime(),
                site==0 && OOT3D::BossChallenge::InBattle(guest), touch_items);
#if defined(ANDROID) || defined(SARIA_NATIVE_PRESENTATION)
            bool touch_dpad=false;
            if (draw_dpad) {
                const auto items=touch_items && !paused ?
                    ReadItems(guest,OOT3D::GroundJump::ReservesX(guest)) :
                    std::array<unsigned,SlotCount>{};
                snapshot.store(touch_items && !paused ?
                    Pack(guest,items,touch_items,oot_hud_routing.fade.opacity) : 0,std::memory_order_release);
                namespace D=OOT3D::DPad;
                touch_dpad=DpadRequested() && !paused && !minigame &&
                    D::GetLayout().enabled && D::Gameplay(guest) && D::CodeMatches(guest);
                if (touch_dpad) {
                    const auto now=uiTime();
                    const auto directional_items=D::TouchSlots(guest,oot_hud_routing.fade.opacity,
                        now,OOT3D::Interpolation::generation.load(),oot_navi_display);
                    dpad_snapshot.store(PackDpad(guest,directional_items),std::memory_order_release);
                } else {
                    dpad_snapshot.store(0,std::memory_order_release);
                }
            }
#endif
            if(site==8) {
                if(OOT3D::HUD::RoutingCapture::Active() &&
                   guest.Read(regs[4]+0x354)==guest.Read(OOT3D::HUD::Main+0xc)) {
                    if(const auto mesh=OOT3D::HUD::Mesh(guest,guest.Read(OOT3D::HUD::Main+4).value_or(0));
                       mesh && OOT3D::HUD::RoutingCapture::Take())
                        LOG_INFO(Core_ARM11,"OoT HUD routing capture material: frame={} top_model={:08x} mesh={:016x} geometry={:016x} xyz={:016x} uv={:016x} rgba={:016x}",
                            OOT3D::Interpolation::guest_frames.load(),oot_hud_routing.drawing_top_model,
                            mesh->hash,mesh->geometry_hash,mesh->attributes[0],mesh->attributes[1],mesh->attributes[2]);
                }
                OOT3D::PauseMenu::DungeonRoomMaterial(guest,guest.Read(regs[4]+0x354).value_or(0),regs[13]+0x2c);
                OOT3D::MapLocation::Material(guest,guest.Read(regs[4]+0x354).value_or(0),regs[13]+0x38);
                oot_description.indicator.Material(guest,guest.Read(regs[4]+0x354).value_or(0),regs[13]+0x38,
                    uiTime(),
                    uiSupported());
                oot_description.choice.Material(guest,guest.Read(regs[4]+0x354).value_or(0),regs[13]+0x38,
                    uiTime(),
                    uiSupported());
                if(OOT3D::PauseHeader::DiagnosticActive() &&
                   OOT3D::MapLocation::Select(guest,guest.Read(regs[4]+0x354).value_or(0))==OOT3D::PauseMenu::LocationBanner &&
                   OOT3D::PauseHeader::DiagnosticLine())
                    LOG_INFO(Core_ARM11, "OoT map banner material: us={} model={:08x} alpha={}",
                        uiTime(),guest.Read(regs[4]+0x354).value_or(0),
                        std::bit_cast<float>(guest.Read(regs[13]+0x38).value_or(0)));
                oot_file_select.Material(guest,regs[13]+0x38,guest.Read(regs[4]+0x354).value_or(0));
                oot_ocarina.Material(guest,regs[13]+0x38);
                oot_playback_note_filter.Material(guest,regs[4]);
                oot_boss_challenge.PreviewMaterial(guest,regs[13]+0x2c);
                oot_boss_challenge.DrawMaterial(guest,regs[4],regs[13]+0x38);
                oot_boss_challenge.SelectionAlpha(guest,guest.Read(regs[4]+0x354).value_or(0),regs[13]+0x38);
                oot_death_menu.Material(guest,regs[13]+0x38,guest.Read(regs[4]+0x354).value_or(0));
                if(oot_hud_buttons.Drawing())guest.Write(regs[13]+0x38,std::bit_cast<u32>(1.f));
            }
            if(site==8)for(auto& mesh:oot_dpad) {
                // The D-pad carries the shared HUD fade in its vertex colors.
                // Its borrowed native material must not multiply the A fade again.
                if(mesh.Drawing() && guest.Read(regs[4]+0x354)==std::optional<u32>{mesh.model})
                    guest.Write(regs[13]+0x38,std::bit_cast<u32>(1.f));
            }
            if(draw_dpad && !minigame &&
#if defined(ANDROID) || defined(SARIA_NATIVE_PRESENTATION)
               !touch_dpad &&
#endif
               OOT3D::DPad::CodeMatches(guest)) {
                const auto variant=OOT3D::DPad::TextureVariant(guest);
                if(auto image=OOT3D::DPad::GetTexture(variant)) {
                    const auto geometry=OOT3D::DPad::MakeGeometry(guest,OOT3D::DPad::GetEffectiveLayout(),
                        oot_hud_routing.fade.opacity,uiTime(),
                        &oot_navi_display,OOT3D::Interpolation::generation.load());
                    oot_dpad[variant].Begin(guest,regs,OOT3D::HUD::Sites[4].pc,geometry,*image,
                        guest.Read(OOT3D::HUD::Action+0x20).value_or(0));
                }
            }
            if(draw_dpad && !minigame && std::none_of(oot_dpad.begin(),oot_dpad.end(),
                [](const auto& mesh){return mesh.Pending();}))
                oot_hud_buttons.Begin(guest,regs,OOT3D::HUD::Sites[4].pc,oot_hud_routing.fade.opacity,touch_items);
            return;
        }
        if (swi >= OOT3D::TitleScreen::FirstSVC &&
            swi < OOT3D::TitleScreen::FirstSVC + OOT3D::TitleScreen::Sites.size()) {
            auto& regs=GuestCPU().Regs();
            const unsigned site=swi-OOT3D::TitleScreen::FirstSVC;
            if(site==4) {OOT3D::RoomJoin::ReturnToTitle();OOT3D::RemoteNames::Reset();}
            const auto layout=OOT3D::TitleScreen::GetLayout();
            if(site==3)oot_title_prompt.Observe(guest,regs,layout);
            if(site==7 && oot_title_prompt.Return(guest,regs))return;
            OOT3D::TitleScreen::Handle(guest,regs,site,layout,oot_title_fade);
            return;
        }
