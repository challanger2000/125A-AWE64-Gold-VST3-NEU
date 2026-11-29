cmake_minimum_required(VERSION 3.25)
project(AWE64_Gold_DOSBoxX VERSION 1.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest)

# Transport tests are portable and do not pretend that DOSBox-X is connected.
if(BUILD_TESTING)
  add_executable(IsaAuditionTest tests/IsaAuditionTest.cpp)
  add_test(NAME IsaAuditionTest COMMAND IsaAuditionTest)
  add_executable(WavToSf2Test tests/WavToSf2Test.cpp)
  target_include_directories(WavToSf2Test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/gui")
  add_test(NAME WavToSf2Test COMMAND WavToSf2Test)
  find_package(Threads REQUIRED)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_executable(CreativeGeneratorCapacityTest tests/CreativeGeneratorCapacityTest.cpp)
  target_include_directories(CreativeGeneratorCapacityTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME CreativeGeneratorCapacityTest COMMAND CreativeGeneratorCapacityTest)
  add_executable(PresetPublishPolicyTest tests/PresetPublishPolicyTest.cpp)
  target_include_directories(PresetPublishPolicyTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME PresetPublishPolicyTest COMMAND PresetPublishPolicyTest)
  add_executable(ResidentStartupPolicyTest tests/ResidentStartupPolicyTest.cpp)
  target_include_directories(ResidentStartupPolicyTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME ResidentStartupPolicyTest COMMAND ResidentStartupPolicyTest)
  add_executable(ResidentBankMailboxTest tests/ResidentBankMailboxTest.cpp)
  target_include_directories(ResidentBankMailboxTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(ResidentBankMailboxTest PRIVATE Threads::Threads)
  add_test(NAME ResidentBankMailboxTest COMMAND ResidentBankMailboxTest)
  foreach(resident IN ITEMS ResidentBankDrainTest ResidentBankAdapterTest ResidentMidiStateTest)
    add_executable(${resident} tests/${resident}.cpp)
    target_include_directories(${resident} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/integration")
    target_link_libraries(${resident} PRIVATE Threads::Threads)
    add_test(NAME ${resident} COMMAND ${resident})
  endforeach()
  add_executable(AuditAsyncBankLoadTest tests/AuditAsyncBankLoadTest.cpp)
  target_include_directories(AuditAsyncBankLoadTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(AuditAsyncBankLoadTest PRIVATE Threads::Threads)
  add_test(NAME AuditAsyncBankLoadTest COMMAND AuditAsyncBankLoadTest)
  add_executable(AuditDisplayStatusTest tests/AuditDisplayStatusTest.cpp)
  target_include_directories(AuditDisplayStatusTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/gui")
  add_test(NAME AWE64_BankLoadBootPolicy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bank_load_boot_policy.py")
  add_test(NAME AWE64_DisplayStatus COMMAND AuditDisplayStatusTest)
  add_test(NAME AWE64_DisplayGeometry COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_display_geometry.py")
  add_test(NAME AWE64_NeutralBundleSpacePaths COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_neutral_bundle_cmake.py")
  execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/MakeAuditSf2Cases.py" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2" RESULT_VARIABLE audit_fixture_result)
  if(NOT audit_fixture_result EQUAL 0)
    message(FATAL_ERROR "Synthetic audit SF2 fixture generation failed")
  endif()
  foreach(audit IN ITEMS AuditGuestDemandTest AuditAdapterDemandTest AuditMidiTimelineTest AuditControlTimelineTest AuditHostEventPlanTest AuditHostDemandSessionTest AuditSrcPredictionTest AuditProcessTimedFragmentTest AuditCpuMeasurementTest AuditScheduledCpuTimeTest AuditMasterGainTest)
    add_executable(${audit} tests/${audit}.cpp)
    target_include_directories(${audit} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/integration")
    target_link_libraries(${audit} PRIVATE Threads::Threads)
    add_test(NAME ${audit} COMMAND ${audit})
  endforeach()
  add_executable(AuditMidiRecoveryTest tests/probe_midi_recovery.cpp)
  target_include_directories(AuditMidiRecoveryTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/integration")
  add_test(NAME AuditMidiRecoveryTest COMMAND AuditMidiRecoveryTest)
  add_executable(Sf2LegacyStageDump tests/Sf2LegacyStageDump.cpp)
  target_include_directories(Sf2LegacyStageDump PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AuditSf2LegacyLoopCompatibility COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_legacy_loops.py" $<TARGET_FILE:Sf2LegacyStageDump>)
  add_executable(AuditSf2PreflightTest tests/probe_sf2_preflight.cpp)
  target_include_directories(AuditSf2PreflightTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AuditSf2Positive COMMAND AuditSf2PreflightTest accept "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/valid.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/accept_rom_only.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/accept_sf201.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/accept_repeated_rom_sample.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/accept_sample_start_offset.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/accept_sample_pitch255.sf2")
  add_test(NAME AuditSf2Negative COMMAND AuditSf2PreflightTest reject "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/missing_sample_and_hydra.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/invalid_signature.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_duplicate_phdr.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_duplicate_smpl.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_ibag.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_igen.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_imod.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_inst.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_pbag.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_pgen.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_phdr.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_pmod.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_sample_link.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_sdta.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_missing_shdr.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_pbag_gen_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_pbag_mod_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_phdr_bag_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_end_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_start_after_end.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_zero_rate.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_absurd_rate.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_pitch254.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_correction127.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_loop_end_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_loop_start_oob.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_reversed_loop.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_start_offset.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_end_coarse_offset.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_sample_loop_offset.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_terminal_instrument_reference.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_terminal_sample_reference.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_wrong_terminal.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_conflicting_rom_sample.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_repeated_ram_sample.sf2" "${CMAKE_CURRENT_BINARY_DIR}/audit-sf2/reject_terminal_rom_sample.sf2")
  add_executable(awe64_creative_sysex_repair_test tests/CreativeSysexRepairTest.cpp)
  target_include_directories(awe64_creative_sysex_repair_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AWE64_CreativeSysexRepair COMMAND awe64_creative_sysex_repair_test)
  add_executable(awe64_host_rate_converter_test tests/HostRateConverterTest.cpp)
  target_include_directories(awe64_host_rate_converter_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AWE64_HostRateConverter COMMAND awe64_host_rate_converter_test)
  add_executable(awe64_realtime_queues_test tests/RealtimeQueuesTest.cpp)
  target_include_directories(awe64_realtime_queues_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(awe64_realtime_queues_test PRIVATE Threads::Threads)
  add_test(NAME AWE64_RealtimeQueues COMMAND awe64_realtime_queues_test)
  add_executable(awe64_sf2_compatibility_test tests/Sf2CompatibilityTest.cpp)
  target_include_directories(awe64_sf2_compatibility_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AWE64_Sf2Compatibility COMMAND awe64_sf2_compatibility_test)
  add_executable(awe64_creative_dos_mailbox_test tests/CreativeDosMailboxTest.cpp)
  target_include_directories(awe64_creative_dos_mailbox_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AWE64_CreativeDosMailbox COMMAND awe64_creative_dos_mailbox_test)
  add_executable(awe64_creative_dos_dispatch_test tests/CreativeDosDispatchTest.c)
  target_include_directories(awe64_creative_dos_dispatch_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/guest")
  set_target_properties(awe64_creative_dos_dispatch_test PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
  add_test(NAME AWE64_CreativeDosDispatch COMMAND awe64_creative_dos_dispatch_test)
  add_executable(awe64_creative_midi_bank_select_test tests/CreativeMidiBankSelectTest.cpp)
  target_include_directories(awe64_creative_midi_bank_select_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_test(NAME AWE64_CreativeMidiBankSelect COMMAND awe64_creative_midi_bank_select_test)
  add_executable(awe64_dosbox_host_adapter_test tests/DosBoxHostAdapterTest.cpp)
  target_include_directories(awe64_dosbox_host_adapter_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/integration")
  add_test(NAME AWE64_DosBoxHostAdapter COMMAND awe64_dosbox_host_adapter_test)
  if(MSVC)
    foreach(audit_stack_target IN ITEMS awe64_realtime_queues_test awe64_dosbox_host_adapter_test awe64_creative_dos_mailbox_test AuditMidiRecoveryTest AuditAdapterDemandTest AuditProcessTimedFragmentTest)
      target_link_options(${audit_stack_target} PRIVATE /STACK:8388608)
    endforeach()
  endif()
endif()

# The DEV plugin is deliberately not a product release: VST3 activation
# reports a missing DOSBox runtime until that actual embedded backend exists.
option(AWE64_BUILD_VST3_DEV "Build Windows VST3 UI/host-integration scaffolding (no guest runtime)" OFF)
if(AWE64_BUILD_VST3_DEV)
  if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Windows x64 is required for the AWE64 VST3.")
  endif()
  set(AWE64_VST3SDK "" CACHE PATH "Absolute path to pinned Steinberg VST3 SDK 3.7.12")
  if(NOT EXISTS "${AWE64_VST3SDK}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
    message(FATAL_ERROR "Steinberg VST3 SDK 3.7.12 not found: ${AWE64_VST3SDK}")
  endif()
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gui/resource/125A_P165_Original_Faceplate_1000x708.png")
    message(FATAL_ERROR "Original P165 frontplate missing; refuse substitution.")
  endif()
  # Never fetch arbitrary artwork during builds. Verify locally committed blob.
  execute_process(
    COMMAND git hash-object "gui/resource/125A_P165_Original_Faceplate_1000x708.png"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE AWE64_FACEPLATE_BLOB
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE AWE64_FACEPLATE_GIT_RESULT)
  if(NOT AWE64_FACEPLATE_GIT_RESULT EQUAL 0 OR
     NOT AWE64_FACEPLATE_BLOB STREQUAL "7e57ef8e0c90d84fa4c951bea7815b0233762ca7")
    message(FATAL_ERROR "Original owner-approved faceplate hash mismatch.")
  endif()

  # Do not run the validator automatically during link: the DOSBox DLL and
  # synthetic guest assets are staged afterwards. CI explicitly runs the
  # full pinned official SDK validator on the actual staged VST3.
  set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
  set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON CACHE BOOL "" FORCE)
  set(SMTG_ENABLE_VSTGUI_SUPPORT ON CACHE BOOL "" FORCE)
  set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
  # The stock SDK resource/icon commands are not safe for a spaced bundle name.
  # Keep the actual SDK moduleinfotool, invoked with explicit VERBATIM arguments.
  set(SMTG_CREATE_MODULE_INFO OFF CACHE BOOL "" FORCE)
  add_subdirectory("${AWE64_VST3SDK}" "${CMAKE_BINARY_DIR}/vst3sdk")
  # Windows Explorer decoration is not part of the clean plugin payload.
  # Suppress the SDK helper for this single product target (not SDK targets).
  function(smtg_target_add_folder_icon target icon)
  endfunction()
  # The custom resource target below creates the complete directory itself.
  function(smtg_target_create_resources_folder target)
  endfunction()
  include(cmake/NeutralBundle.cmake)

  # Preserve approved P165 artwork and the recovered P168 display corrections. Old SDK VSTGUI 4 lacks
  # getVisibleClientRect(), so build ONLY an ephemeral compatibility copy.
  execute_process(
    COMMAND git hash-object "gui/PresetBrowserView.cpp"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE AWE64_APPROVED_GUI_BLOB
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT AWE64_APPROVED_GUI_BLOB STREQUAL "f28e371ba3c8275ed0bcbe7eb7d165dbac967c2f")
    message(FATAL_ERROR "Approved P165 display-corrected GUI changed unexpectedly; verify before continuing.")
  endif()
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/gui/PresetBrowserView.cpp" AWE64_GUI_SRC)
  set(AWE64_OLD_VIEWPORT "browser->getVisibleClientRect().getWidth()")
  set(AWE64_NEW_VIEWPORT "(browser->getViewSize().getWidth() - ((browser->getActiveScrollbars() & VSTGUI::CScrollView::kVerticalScrollbar) ? browser->getScrollbarWidth() : 0.))")
  string(FIND "${AWE64_GUI_SRC}" "${AWE64_OLD_VIEWPORT}" AWE64_VIEWPORT_INDEX)
  if(AWE64_VIEWPORT_INDEX EQUAL -1)
    message(FATAL_ERROR "Owner GUI viewport compat anchor missing.")
  endif()
  string(REPLACE "${AWE64_OLD_VIEWPORT}" "${AWE64_NEW_VIEWPORT}"
    AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  # Approved P165 layout and image bytes remain unchanged. Fix only legacy
  # P007 Win95/86Box messages in the compiler's temporary compatibility copy.
  string(FIND "${AWE64_GUI_SRC}" "Creative-Windows-95-SoundFont-Laden" AWE64_OLD_W95)
  string(FIND "${AWE64_GUI_SRC}" "automatisch durch 86Box" AWE64_OLD_86BOX)
  if(AWE64_OLD_W95 EQUAL -1 OR AWE64_OLD_86BOX EQUAL -1)
    message(FATAL_ERROR "Original P165 Win95/86Box dialog anchors not found")
  endif()
  # Only replace the original nonfunctional dialog body, not P165 graphics.
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::ChooseSf2() {" AWE64_SF2_BEGIN)
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::ChooseRom() {" AWE64_SF2_END)
  if(AWE64_SF2_BEGIN LESS 0 OR AWE64_SF2_END LESS AWE64_SF2_BEGIN)
    message(FATAL_ERROR "Approved SF2 dialog anchors missing")
  endif()
  string(SUBSTRING "${AWE64_GUI_SRC}" 0 ${AWE64_SF2_BEGIN} AWE64_GUI_BEFORE)
  string(SUBSTRING "${AWE64_GUI_SRC}" ${AWE64_SF2_END} -1 AWE64_GUI_AFTER)
  set(AWE64_SF2_DIALOG [=[
void PresetBrowserView::ChooseSf2() {
#if defined(_WIN32)
    wchar_t filename[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize=sizeof(dialog);
    dialog.hwndOwner=GetForegroundWindow();
    dialog.lpstrFilter=L"SoundFont or WAV (*.sf2;*.wav)\0*.sf2;*.wav\0SoundFont (*.sf2)\0*.sf2\0WAV sample (*.wav)\0*.wav\0\0";
    dialog.lpstrFile=filename;
    dialog.nMaxFile=32768;
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&dialog))return;
    const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,filename,-1,nullptr,0,nullptr,nullptr);
    if(n<=1)return;
    std::string path(static_cast<size_t>(n), '\0');
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,filename,-1,path.data(),n,nullptr,nullptr))return;
    path.pop_back();
    if(!sf2LoadRequest_||!sf2LoadRequest_(path)) {
        MessageBoxW(dialog.hwndOwner,L"A bank load is already running or could not be started.",
            L"125A AWE64 Gold",MB_OK|MB_ICONERROR);
        return;
    }
    lastStatus_.clear();SyncSf2Status();
#endif
}
]=])
  set(AWE64_GUI_SRC "${AWE64_GUI_BEFORE}${AWE64_SF2_DIALOG}${AWE64_GUI_AFTER}")
  string(REPLACE [=[kLoadSf2,"SF2")]=] [=[kLoadSf2,"SF2/WAV")]=] AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE [=[L"Das originale AWE-ROM liegt bereits im privaten VST3 und wird "]=]
      [=[L"Das AWE-Wave-ROM muss im privaten VST3-Ordner liegen. "]=]
      AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE [=[L"automatisch durch 86Box verwendet. Ein Austausch des ROMs "]=]
      [=[L"Es wird beim DOSBox-X-Start geladen. Ein ROM-Wechsel "]=]
      AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE [=[L"im laufenden Windows-95-Gast ist noch nicht implementiert."]=]
      [=[L"waehrend des DOS-Gastbetriebs ist noch nicht implementiert."]=]
      AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  # ROM button restores the original ROM-backed GM bank via the same
  # non-RT guest restart, without changing the approved faceplate.
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::ChooseRom() {" AWE64_ROM_BEGIN)
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::valueChanged(" AWE64_ROM_END)
  if(AWE64_ROM_BEGIN LESS 0 OR AWE64_ROM_END LESS AWE64_ROM_BEGIN)
    message(FATAL_ERROR "Approved ROM dialog anchors missing")
  endif()
  string(SUBSTRING "${AWE64_GUI_SRC}" 0 ${AWE64_ROM_BEGIN} AWE64_GUI_BEFORE)
  string(SUBSTRING "${AWE64_GUI_SRC}" ${AWE64_ROM_END} -1 AWE64_GUI_AFTER)
  set(AWE64_ROM_DIALOG [=[
void PresetBrowserView::ChooseRom() {
#if defined(_WIN32)
    if(!romLoadRequest_||!romLoadRequest_(std::string{}))
        MessageBoxW(GetForegroundWindow(),L"A bank load is already running or could not be started.",
            L"125A AWE64 Gold",MB_OK|MB_ICONERROR);
    lastStatus_.clear();SyncSf2Status();
#endif
}
]=])
  set(AWE64_GUI_SRC "${AWE64_GUI_BEFORE}${AWE64_ROM_DIALOG}${AWE64_GUI_AFTER}")
  # Original effect-type menus now route documented SysEx through the
  # unchanged Creative guest. No modifications to the approved artwork.
  string(REPLACE "reverbMenu_->setMouseEnabled(false)" "reverbMenu_->setMouseEnabled(true)" AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE "chorusMenu_->setMouseEnabled(false)" "chorusMenu_->setMouseEnabled(true)" AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE "    // Retain the disabled historic presets without claiming DAW recall." [=[
    if(reverbMenu_)reverbMenu_->setValue(static_cast<float>(std::lround(controller_->getParamNormalized(kReverbType)*7.)));
    if(chorusMenu_)chorusMenu_->setValue(static_cast<float>(std::lround(controller_->getParamNormalized(kChorusType)*7.)));
]=] AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  # Two original send knobs now control real EMU8000 voice-send registers.
  string(REPLACE "for(auto* knob:controls_)if(knob)knob->setMouseEnabled(false);" "for(auto* knob:controls_)if(knob)knob->setMouseEnabled(true);" AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE "if(reset_)reset_->setMouseEnabled(false);" "if(reset_)reset_->setMouseEnabled(true);" AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE [=[values_[size_t(i)]->setText("--"); // original Creative bridge unimplemented]=] [=[values_[size_t(i)]->setText(label);]=] AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  # A12: preserve the approved artwork and original source blob, replacing
  # only the generated editor's host-gesture/selection behavior.
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::controlBeginEdit(" AWE64_EDIT_BEGIN)
  string(FIND "${AWE64_GUI_SRC}" "void PresetBrowserView::RebuildActiveMenus()" AWE64_EDIT_END)
  if(AWE64_EDIT_BEGIN LESS 0 OR AWE64_EDIT_END LESS AWE64_EDIT_BEGIN)
    message(FATAL_ERROR "Approved host-edit anchors missing")
  endif()
  string(SUBSTRING "${AWE64_GUI_SRC}" 0 ${AWE64_EDIT_BEGIN} AWE64_GUI_BEFORE)
  string(SUBSTRING "${AWE64_GUI_SRC}" ${AWE64_EDIT_END} -1 AWE64_GUI_AFTER)
  set(AWE64_EDIT_CODE [=[
void PresetBrowserView::controlBeginEdit(CControl* control) {
    if(!control||!controller_)return;
    const int index=GestureIndex(control->getTag());
    if(index<0)return;
    const auto i=static_cast<size_t>(index);
    if(activeHostGestures_[i]||rejectedHostGestures_[i])return;
    const auto tag=static_cast<Steinberg::Vst::ParamID>(control->getTag());
    activeHostGestures_[i]=controller_->beginEdit(tag)==Steinberg::kResultOk;
    rejectedHostGestures_[i]=!activeHostGestures_[i];
}
void PresetBrowserView::controlEndEdit(CControl* control) {
    if(!control||!controller_)return;
    const int index=GestureIndex(control->getTag());
    if(index<0)return;
    const auto i=static_cast<size_t>(index);
    rejectedHostGestures_[i]=false;
    if(activeHostGestures_[i]){
        activeHostGestures_[i]=false;
        (void)controller_->endEdit(static_cast<Steinberg::Vst::ParamID>(control->getTag()));
    }
}
bool PresetBrowserView::ChangeParameter(Steinberg::Vst::ParamID tag,double norm) {
    if(!controller_)return false;
    norm=std::clamp(norm,0.,1.);
    const int index=GestureIndex(static_cast<int>(tag));
    const bool editing=index>=0&&activeHostGestures_[static_cast<size_t>(index)];
    if(index>=0&&rejectedHostGestures_[static_cast<size_t>(index)])return false;
    if(!editing&&controller_->beginEdit(tag)!=Steinberg::kResultOk)return false;
    const auto old=controller_->getParamNormalized(tag);
    bool accepted=false;
    if(controller_->setParamNormalized(tag,norm)==Steinberg::kResultOk) {
        accepted=controller_->performEdit(tag,norm)==Steinberg::kResultOk;
        if(!accepted)(void)controller_->setParamNormalized(tag,old);
    }
    // A refused end cannot undo a perform already accepted by the host.
    if(!editing)(void)controller_->endEdit(tag);
    return accepted;
}
void PresetBrowserView::Select(uint16_t bank,uint8_t program) {
    if(!controller_)return;
    const bool sameHostBank=std::lround(controller_->getParamNormalized(kBankParam)*127.)==bank;
    bool ok=ChangeParameter(kBankParam,double(bank)/127.);
    if(ok&&sameHostBank)ok=browserBankReselect_&&browserBankReselect_(bank);
    if(ok)ok=ChangeParameter(kProgram,double(program)/127.);
    // Always paint the authoritative controller selection, even when the
    // clicked row was highlighted before an edit was rejected.
    lastStatus_.clear();
    Sync();
    SyncActiveMenuSelection();
    SyncBrowserSelection();
    if(!ok&&hint_){
        hint_->setText("Host rejected the preset selection.");
        hint_->setFontColor(CColor(255,143,122,255));
    }
}
]=])
  set(AWE64_GUI_SRC "${AWE64_GUI_BEFORE}${AWE64_EDIT_CODE}${AWE64_GUI_AFTER}")
  # A rejected physical edit must also restore the visible control during
  # the gesture, when the ordinary idle sync intentionally skips it.
  string(REPLACE [=[        ChangeParameter(static_cast<Steinberg::Vst::ParamID>(tag),
            double(std::clamp(int(std::lround(control->getValue())),0,7))/7.);]=]
    [=[        if(!ChangeParameter(static_cast<Steinberg::Vst::ParamID>(tag),
            double(std::clamp(int(std::lround(control->getValue())),0,7))/7.)){
            control->setValue(static_cast<float>(std::lround(controller_->getParamNormalized(tag)*7.)));
            control->invalid();
        }]=] AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE [=[        ChangeParameter(static_cast<Steinberg::Vst::ParamID>(tag),
                        std::clamp(double(control->getValue()),0.,1.));]=]
    [=[        if(!ChangeParameter(static_cast<Steinberg::Vst::ParamID>(tag),
                        std::clamp(double(control->getValue()),0.,1.))){
            control->setValue(static_cast<float>(controller_->getParamNormalized(tag)));
            control->invalid();
        }]=] AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REPLACE "if(!control||syncing_)return;" "if(!control||!controller_||syncing_)return;" AWE64_GUI_SRC "${AWE64_GUI_SRC}")
  string(REGEX MATCHALL [=[if\(!ChangeParameter\(static_cast<Steinberg::Vst::ParamID>\(tag\)]=] AWE64_EDIT_MATCHES "${AWE64_GUI_SRC}")
  list(LENGTH AWE64_EDIT_MATCHES AWE64_EDIT_COUNT)
  if(NOT AWE64_EDIT_COUNT EQUAL 3)
    message(FATAL_ERROR "Expected three GUI control rejection paths")
  endif()
  set(AWE64_GUI_COMPAT_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/PresetBrowserViewSdkCompat.cpp")
  file(WRITE "${AWE64_GUI_COMPAT_SOURCE}" "${AWE64_GUI_SRC}")

  smtg_add_vst3plugin(AWE64GoldDOSBoxDev PACKAGE_NAME "125A AWE64 Gold" SOURCES_LIST
    src/DosBoxVst3Shell.hpp
    src/DosBoxVst3Shell.cpp
    src/DosBoxVst3Factory.cpp
    src/RealtimeQueues.hpp
    src/CreativeMidiBankSelect.hpp
    src/DosBoxRuntimeHost.hpp
    integration/DosBoxHostAdapter.hpp
    integration/AWE64_DOSBOX_ABI.h
    src/CreativeDosMailbox.hpp
    gui/PresetBrowserView.h "${AWE64_GUI_COMPAT_SOURCE}"
    gui/PresetCatalog.h gui/PresetBrowserModel.h gui/IbkBank.h
    "${AWE64_VST3SDK}/public.sdk/source/vst/vstsinglecomponenteffect.cpp"
    "${AWE64_VST3SDK}/public.sdk/source/main/dllmain.cpp")
  target_include_directories(AWE64GoldDOSBoxDev PRIVATE
    "${AWE64_VST3SDK}" "${CMAKE_CURRENT_SOURCE_DIR}/gui"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/integration")
  target_link_libraries(AWE64GoldDOSBoxDev PRIVATE sdk vstgui_support comdlg32 bcrypt)
  target_compile_features(AWE64GoldDOSBoxDev PRIVATE cxx_std_20)
  # The real Steinberg factory/process() is exercised on Windows with a
  # PUBLIC synthetic DOS executable: NO original Creative assets in CI.
  # This is a transport gate, never a substitute EMU8000/Creative synth.
  add_executable(awe64_vst3_host_pcm_smoke tests/WindowsVst3HostPcmSmoke.cpp
    "${AWE64_VST3SDK}/public.sdk/source/common/memorystream.cpp")
  target_include_directories(awe64_vst3_host_pcm_smoke PRIVATE "${AWE64_VST3SDK}")
  target_link_libraries(awe64_vst3_host_pcm_smoke PRIVATE sdk sdk_hosting base user32 ole32 advapi32 gdi32)
  target_compile_features(awe64_vst3_host_pcm_smoke PRIVATE cxx_std_20)

  smtg_target_configure_version_file(AWE64GoldDOSBoxDev)
  awe64_stage_bundle_resources(AWE64GoldDOSBoxDev
    "${CMAKE_CURRENT_SOURCE_DIR}/gui/resource/p007_p165.uidesc")
  awe64_write_module_info(AWE64GoldDOSBoxDev)
  # Numeric Windows resources avoid RC string-name quoting and VSTGUI path
  # fallback. Keep the approved PNG source bytes; do not stage loose PNGs.
  set(AWE64_RESOURCE_RC "${CMAKE_CURRENT_BINARY_DIR}/awe64_p165_assets.rc")
  file(WRITE "${AWE64_RESOURCE_RC}"
    "#include \"${CMAKE_CURRENT_SOURCE_DIR}/gui/EmbeddedArtworkIds.h\"\n")
  set(AWE64_ARTWORK_IDS AWE64_ART_FACEPLATE AWE64_ART_BUTTONS AWE64_ART_KNOB_STANDARD AWE64_ART_KNOB_MASTER)
  set(AWE64_ARTWORK_FILES
    "125A_P165_Original_Faceplate_1000x708.png"
    "125A_Button_Atlas_Hardware_Normal_Pressed.png"
    "125A_Knob_Standard_33frames_58px.png"
    "125A_Knob_Master_33frames_134px.png")
  get_target_property(AWE64_PACKAGE_DIR AWE64GoldDOSBoxDev SMTG_PLUGIN_PACKAGE_PATH)
  foreach(AWE64_ART_ID AWE64_ASSET IN ZIP_LISTS AWE64_ARTWORK_IDS AWE64_ARTWORK_FILES)
    file(APPEND "${AWE64_RESOURCE_RC}"
      "${AWE64_ART_ID} PNG DISCARDABLE \"${CMAKE_CURRENT_SOURCE_DIR}/gui/resource/${AWE64_ASSET}\"\n")
    # Remove only the four known redundant files from incremental builds.
    add_custom_command(TARGET AWE64GoldDOSBoxDev POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E rm -f
        "${AWE64_PACKAGE_DIR}/Contents/Resources/${AWE64_ASSET}"
      VERBATIM)
  endforeach()
  target_sources(AWE64GoldDOSBoxDev PRIVATE "${AWE64_RESOURCE_RC}"
    gui/EmbeddedArtwork.hpp gui/EmbeddedArtworkIds.h)
endif()
